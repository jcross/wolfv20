//
//	ID_PM.C
//	Id Engine's Page Manager v1.0
//	Primary coder: Jason Blochowiak
//

#include "ID_HEADS.H"

// W200 "referenced but never assigned": the compiler does not see the stores
// that _asm blocks make to locals
#pragma disable_message(200)

//	Main Mem specific variables
	boolean			MainPresent;
	memptr			MainMemPages[PMMaxMainMem];
	PMBlockAttr		MainMemUsed[PMMaxMainMem];
	int				MainPagesAvail;

//	EMS specific variables
	boolean			EMSPresent;
	word			EMSAvail,EMSPagesAvail,EMSHandle,
					EMSPageFrame,EMSPhysicalPage;
	EMSListStruct	EMSList[EMSFrameCount];

//	XMS specific variables
	boolean			XMSPresent;
	word			XMSAvail,XMSPagesAvail,XMSHandle;
	longword		XMSDriver;
	int				XMSProtectPage = -1;

//	File specific variables
	char			PageFileName[13] = {"VSWAP."};
	int				PageFile = -1;
	word			ChunksInFile;
	word			PMSpriteStart,PMSoundStart;

//	General usage variables
	boolean			PMStarted,
					PMPanicMode,
					PMThrashing;
	word			XMSPagesUsed,
					EMSPagesUsed,
					MainPagesUsed,
					PMNumBlocks;
	long			PMFrameCount;
	PageListStruct	far *PMPages;
	memptr			PMSegPages;		// PageListStruct _seg *: the MM owner of PMPages

static	char		*ParmStrings[] = {"nomain","noems","noxms",nil};

/////////////////////////////////////////////////////////////////////////////
//
//	EMS Management code
//
/////////////////////////////////////////////////////////////////////////////


//
//	PML_MapEMS() - Maps a logical page to a physical page
//
void
PML_MapEMS(word logical,word physical)
{
	byte	status;

	_asm {
		mov	al,byte ptr physical
		mov	bx,logical
		mov	dx,EMSHandle
		mov	ah,EMS_MAPPAGE
		int	EMS_INT
		mov	status,ah
	}

	if (status)
		Quit("PML_MapEMS: Page mapping failed");
}

//
//	PML_StartupEMS() - Sets up EMS for Page Mgr's use
//		Checks to see if EMS driver is present
//      Verifies that EMS hardware is present
//		Make sure that EMS version is 3.2 or later
//		If there's more than our minimum (2 pages) available, allocate it (up
//			to the maximum we need)
//

	char	EMMDriverName[9] = "EMMXXXX0";

boolean
PML_StartupEMS(void)
{
	int		i;
	long	size;

	word	ok,frame,pages,handle;

	EMSPresent = false;			// Assume that we'll fail
	EMSAvail = 0;

	// The same DOS/EMS call sequence as the Borland pseudo-register code:
	// the device handle stays in BX for the info, status and close calls,
	// and a failed status check leaves the handle open, as it did.
	_asm {
		mov	ok,0
		mov	dx,offset EMMDriverName
		mov	ax,0x3d00
		int	0x21				// try to open EMMXXXX0 device
		jc	fail
		mov	bx,ax
		mov	ax,0x4400
		int	0x21				// get device info
		jc	fail
		and	dx,0x80
		jz	fail
		mov	ax,0x4407
		int	0x21				// get status
		jc	fail
		or	al,al
		jz	fail
		mov	ah,0x3e
		int	0x21				// close handle

		mov	ah,EMS_STATUS
		int	EMS_INT
		or	ah,ah
		jnz	fail				// make sure EMS hardware is present

		mov	ah,EMS_VERSION
		int	EMS_INT
		or	ah,ah
		jnz	fail
		cmp	al,0x32				// only work on EMS 3.2 or greater (silly, but...)
		jb	fail

		mov	ah,EMS_GETFRAME
		int	EMS_INT
		or	ah,ah
		jnz	fail				// find the page frame address
		mov	frame,bx

		mov	ah,EMS_GETPAGES
		int	EMS_INT
		or	ah,ah
		jnz	fail
		mov	pages,bx
		mov	ok,1
	fail:
	}
	if (!ok)
		goto error;
	EMSPageFrame = frame;
	if (pages < 2)
		goto error;         	// Require at least 2 pages (32k)
	EMSAvail = pages;

	// Don't hog all available EMS
	size = EMSAvail * (long)EMSPageSize;
	if (size - (EMSPageSize * 2) > (ChunksInFile * (long)PMPageSize))
	{
		size = (ChunksInFile * (long)PMPageSize) + EMSPageSize;
		EMSAvail = size / EMSPageSize;
	}

	_asm {
		mov	ah,EMS_ALLOCPAGES
		mov	bx,EMSAvail
		int	EMS_INT
		mov	ok,ax
		mov	handle,dx
	}
	if (ok >> 8)				// AH: error code
		goto error;
	EMSHandle = handle;

	mminfo.EMSmem += EMSAvail * (long)EMSPageSize;

	// Initialize EMS mapping cache
	for (i = 0;i < EMSFrameCount;i++)
		EMSList[i].baseEMSPage = -1;

	EMSPresent = true;			// We have EMS

error:
	return(EMSPresent);
}

//
//	PML_ShutdownEMS() - If EMS was used, deallocate it
//
void
PML_ShutdownEMS(void)
{
	byte	status;

	if (EMSPresent)
	{
		_asm {
			mov	ah,EMS_FREEPAGES
			mov	dx,EMSHandle
			int	EMS_INT
			mov	status,ah
		}
		if (status)
			Quit ("PML_ShutdownEMS: Error freeing EMS");
	}
}

/////////////////////////////////////////////////////////////////////////////
//
//	XMS Management code
//
/////////////////////////////////////////////////////////////////////////////

//
//	PML_StartupXMS() - Starts up XMS for the Page Mgr's use
//		Checks for presence of an XMS driver
//		Makes sure that there's at least a page of XMS available
//		Allocates any remaining XMS (rounded down to the nearest page size)
//
boolean
PML_StartupXMS(void)
{
	word	present,result,handle; SPEAR10_ONLY(byte xmsbl;)	// Spear v1.0 tested BL (gamesrc-ver-recreation)

	XMSPresent = false;					// Assume failure
	XMSAvail = 0;

	_asm {
		mov	ax,0x4300
		int	XMS_INT						// Check for presence of XMS driver
		mov	present,ax
	}
	if ((byte)present != 0x80)			// AL
		goto error;


	_asm {
		mov	ax,0x4310
		int	XMS_INT						// Get address of XMS driver
		mov	word ptr XMSDriver,bx
		mov	word ptr XMSDriver+2,es		// function pointer to XMS driver
		mov	ah,XMS_QUERYFREE
		call	dword ptr XMSDriver		// Find out how much XMS is available
		mov	result,ax
		SPEAR10_ONLY(mov xmsbl,bl)
	}
	XMSAvail = result;
	if (SPEAR10_ONLY(xmsbl) NOT_SPEAR10(!result))	// AJR: bugfix 10/8/92 (v1.0: BL, the error code)
		goto error;

	XMSAvail &= ~(PMPageSizeKB - 1);	// Round off to nearest page size
	if (XMSAvail < (PMPageSizeKB * 2))	// Need at least 2 pages
		goto error;

	_asm {
		mov	dx,XMSAvail
		mov	ah,XMS_ALLOC
		call	dword ptr XMSDriver		// And do the allocation
		mov	handle,dx
		mov	result,ax
		SPEAR10_ONLY(mov xmsbl,bl)
	}
	XMSHandle = handle;
	if (SPEAR10_ONLY(xmsbl) NOT_SPEAR10(!result))	// AJR: bugfix 10/8/92 (v1.0: BL, the error code)
	{
		XMSAvail = 0;
		goto error;
	}

	mminfo.XMSmem += XMSAvail * 1024;

	XMSPresent = true;
error:
	return(XMSPresent);
}

//
//	PML_XMSCopy() - Copies a main/EMS page to or from XMS
//		Will round an odd-length request up to the next even value
//
void
PML_XMSCopy(boolean toxms,byte far *addr,word xmspage,word length)
{
	longword	xoffset;
	word		result;
	struct
	{
		longword	length;
		word		source_handle;
		longword	source_offset;
		word		target_handle;
		longword	target_offset;
	} copy;

	if (!addr)
		Quit("PML_XMSCopy: zero address");

	xoffset = (longword)xmspage * PMPageSize;

	copy.length = (length + 1) & ~1;
	copy.source_handle = toxms? 0 : XMSHandle;
	copy.source_offset = toxms? (long)addr : xoffset;
	copy.target_handle = toxms? XMSHandle : 0;
	copy.target_offset = toxms? xoffset : (long)addr;

	// DS:SI -> copy: the struct is on the stack, so this relies on SS == DS,
	// as the Borland code did
	_asm {
		push	si
		lea	si,copy
		mov	ah,XMS_MOVE
		call	dword ptr XMSDriver
		pop	si
		mov	result,ax
	}
	if (!result)
		Quit("PML_XMSCopy: Error on copy");
}

#if 1
#define	PML_CopyToXMS(s,t,l)	PML_XMSCopy(true,(s),(t),(l))
#define	PML_CopyFromXMS(t,s,l)	PML_XMSCopy(false,(t),(s),(l))
#else
//
//	PML_CopyToXMS() - Copies the specified number of bytes from the real mode
//		segment address to the specified XMS page
//
void
PML_CopyToXMS(byte far *source,int targetpage,word length)
{
	PML_XMSCopy(true,source,targetpage,length);
}

//
//	PML_CopyFromXMS() - Copies the specified number of bytes from an XMS
//		page to the specified real mode address
//
void
PML_CopyFromXMS(byte far *target,int sourcepage,word length)
{
	PML_XMSCopy(false,target,sourcepage,length);
}
#endif

//
//	PML_ShutdownXMS()
//
void
PML_ShutdownXMS(void)
{
	byte	error;

	if (XMSPresent)
	{
		// Borland tested BL (the driver's error code), which a successful
		// call leaves as it was; BX is not set here either
		_asm {
			mov	dx,XMSHandle
			mov	ah,XMS_FREE
			call	dword ptr XMSDriver
			mov	error,bl
		}
		if (error)
			Quit("PML_ShutdownXMS: Error freeing XMS");
	}
}

/////////////////////////////////////////////////////////////////////////////
//
//	Main memory code
//
/////////////////////////////////////////////////////////////////////////////

//
//	PM_SetMainMemPurge() - Sets the purge level for all allocated main memory
//		blocks. This shouldn't be called directly - the PM_LockMainMem() and
//		PM_UnlockMainMem() macros should be used instead.
//
void
PM_SetMainMemPurge(int level)
{
	int	i;

	for (i = 0;i < PMMaxMainMem;i++)
		if (MainMemPages[i])
			MM_SetPurge(&MainMemPages[i],level);
}

/////////////////////////////////////////////////////////////////////////////
//
//	T60: the current level's wall pages in conventional memory
//
//	With an EMS that holds every wall and sprite page, the Page Mgr keeps its
//	conventional blocks (MainMemPages) for digitized sounds only (mainonly), and
//	in timedemo, which never preloads, they stay empty. Each texel read from the
//	EMS window costs 4 more clocks, and each EMS page a frame needs that is not in
//	one of the 4 physical pages costs an INT 67h map (about 1,500 clocks).
//	T60 reserves up to T60Reserve of the conventional blocks at each level start
//	(PM_CheckMainMem, which runs after SetupGameLevel and before PreloadGraphics)
//	and copies a wall page into one the first time the level asks for it. The page
//	keeps its EMS copy: the Page Mgr's own tables are unchanged, so a reserved
//	block that the Memory Mgr purges only sends the page back to EMS.
//	The reservation takes free blocks first, then the blocks of unlocked sound
//	pages (they reload from disk when played, as the preload already does for the
//	sound pages that do not fit), and always leaves T60KeepMain blocks to the
//	sounds (with none, a digitized sound would find no block to load into).
//	Only with at least T60MinEMS pages of EMS (1 MB): with less, a level's walls
//	and sprites do not fit in EMS and the conventional blocks are where they live.
//	(2 MB gives 512 pages, WL6 has 542 non-sound pages: a level's working set fits,
//	the whole file does not.)
//
//	T60S (with T60): when digitized sound is off (DigiMode sds_Off: sound off, or
//	AdLib only), no sound page is ever played, so every other block goes to the
//	level's sprite pages, copied on first use like the walls.
//
/////////////////////////////////////////////////////////////////////////////

#define	T60Reserve	32			// 128 KB: 36 of 60 WL6 levels show <= 32 wall pages
#define	T60KeepMain	4			// blocks never reserved: room for the digitized sound pages
// With digitized sound on, a playing sound keeps every page it has loaded locked until it stops
// (WL6: up to 7 pages), so the sounds need that many blocks plus one to evict; with only
// T60KeepMain, a long sound left PML_GiveLRUPage nothing (the NuXT, 2026-11-24).
word	far	T60DigiMax;			// the longest digitized sound, in pages (SDL_SetupDigi)
#define	T60MinEMS	256			// Page Mgr pages (4 KB) of EMS
#define	T60MaxPages	1024		// walls and sprites (WL6: PMSoundStart 542)

void PML_PutPageInXMS(int pagenum);

static	byte	far	t60blk[T60MaxPages];	// page -> 1 + MainMemPages index of its copy; 0: none
static	byte	far	t60own[PMMaxMainMem];	// block -> 0: not T60's, 1: reserved for a wall,
										//	2: holds a page, 3: reserved for a sprite
static	int			t60free;				// wall blocks still empty
static	int			t60sfree;				// sprite blocks still empty
#define	T60TAKEN	(t60free + t60sfree)
static	word		t60limit;				// pages below this are pages T60 may hold

//
//	T60_Take() - Reserve block i: for a wall while the walls want more, else a sprite
//
static void
T60_Take(int i,int walls)
{
	if (t60free < walls)
	{
		t60own[i] = 1;
		t60free++;
	}
	else
	{
		t60own[i] = 3;
		t60sfree++;
	}
}

//
//	T60_Reset() - Release the previous level's blocks and reserve new ones
//
void
T60_Reset(void)
{
	int				i,walls,total,keep;
	PMBlockAttr		*used;
	PageListStruct	far *page;

	for (i = 0,used = MainMemUsed;i < PMMaxMainMem;i++,used++)
	{
		if (t60own[i])
		{
			t60own[i] = 0;
			if (*used & pmba_Used)			// (PM_CheckMainMem clears a purged block's flags)
			{
				*used &= ~pmba_Used;
				MainPagesUsed--;
			}
		}
	}
	_fmemset(t60blk,0,sizeof(t60blk));
	t60free = 0;
	t60sfree = 0;
	t60limit = 0;

	if (!EMSPresent || EMSPagesAvail < T60MinEMS)
		return;
	keep = T60KeepMain;
	if (DigiMode != sds_Off && T60DigiMax + 1 > keep)
		keep = T60DigiMax + 1;
	walls = total = MainPagesAvail - keep;
	if (walls > T60Reserve)
		walls = T60Reserve;
	if (DigiMode != sds_Off)
		total = walls;
	t60limit = (total > walls)? PMSoundStart : PMSpriteStart;
	if (total <= 0)
	{
		t60limit = 0;
		return;
	}
	if (t60limit > T60MaxPages)
		t60limit = T60MaxPages;

	// free blocks first
	for (i = 0,used = MainMemUsed;i < PMMaxMainMem && T60TAKEN < total;i++,used++)
	{
		if ((*used & pmba_Allocated) && !(*used & pmba_Used) && MainMemPages[i])
		{
			*used |= pmba_Used;
			MainPagesUsed++;
			T60_Take(i,walls);
		}
	}
	// then the blocks of unlocked sound pages
	for (i = PMSoundStart,page = &PMPages[PMSoundStart];
		i < ChunksInFile && T60TAKEN < total;i++,page++)
	{
		if (page->mainPage != -1 && page->locked == pml_Unlocked
		&&	MainMemPages[page->mainPage])
		{
			PML_PutPageInXMS(i);			// as PML_TransferPageSpace does before a purge
			T60_Take(page->mainPage,walls);	// the block stays marked used
			page->mainPage = -1;
		}
	}
}

//
//	T60_DigiChanged() - The digitized sound device changed (the sound menu): during a level,
//		reserve again, so the sounds get their blocks (or T60S the sprites get them back)
//
void
T60_DigiChanged(void)
{
	if (t60limit)
		T60_Reset();
}

//
//	T60_Promote() - Copy a page into a block reserved for its kind; returns its address
//
memptr
T60_Promote(int pagenum,memptr src)
{
	int		i;
	byte	want;
	memptr	dst;

	want = ((word)pagenum < PMSpriteStart)? 1 : 3;
	for (i = 0;i < PMMaxMainMem;i++)
	{
		if (t60own[i] == want && (dst = MainMemPages[i]) != 0)
		{
			_fmemcpy(MEMPTR(dst),MEMPTR(src),PMPages[pagenum].length);
			t60own[i] = 2;
			t60blk[pagenum] = i + 1;
			if (want == 1)
				t60free--;
			else
				t60sfree--;
			return(dst);
		}
	}
	if (want == 1)
		t60free = 0;
	else
		t60sfree = 0;
	return(src);
}


//
//	PM_CheckMainMem() - If something besides the Page Mgr makes requests of
//		the Memory Mgr, some of the Page Mgr's blocks may have been purged,
//		so this function runs through the block list and checks to see if
//		any of the blocks have been purged. If so, it marks the corresponding
//		page as purged & unlocked, then goes through the block list and
//		tries to reallocate any blocks that have been purged.
//	This routine now calls PM_LockMainMem() to make sure that any allocation
//		attempts made during the block reallocation sweep don't purge any
//		of the other blocks. Because PM_LockMainMem() is called,
//		PM_UnlockMainMem() needs to be called before any other part of the
//		program makes allocation requests of the Memory Mgr.
//
void
PM_CheckMainMem(void)
{
	boolean			allocfailed;
	int				i,n;
	memptr			*p;
	PMBlockAttr		*used;
	PageListStruct	far *page;

	if (!MainPresent)
		return;

	for (i = 0,page = PMPages;i < ChunksInFile;i++,page++)
	{
		n = page->mainPage;
		if (n != -1)						// Is the page using main memory?
		{
			if (!MainMemPages[n])			// Yep, was the block purged?
			{
				page->mainPage = -1;		// Yes, mark page as purged & unlocked
				page->locked = pml_Unlocked;
			}
		}
	}

	// Prevent allocation attempts from purging any of our other blocks
	PM_LockMainMem();
	allocfailed = false;
	for (i = 0,p = MainMemPages,used = MainMemUsed;i < PMMaxMainMem;i++,p++,used++)
	{
		if (!*p)							// If the page got purged
		{
			if (*used & pmba_Allocated)		// If it was allocated
			{
				*used &= ~pmba_Allocated;	// Mark as unallocated
				MainPagesAvail--;			// and decrease available count
			}

			if (*used & pmba_Used)			// If it was used
			{
				*used &= ~pmba_Used;		// Mark as unused
				MainPagesUsed--;			// and decrease used count
			}

			if (!allocfailed)
			{
				MM_BombOnError(false);
				MM_GetPtr(p,PMPageSize);		// Try to reallocate
				if (mmerror)					// If it failed,
					allocfailed = true;			//  don't try any more allocations
				else							// If it worked,
				{
					*used |= pmba_Allocated;	// Mark as allocated
					MainPagesAvail++;			// and increase available count
				}
				MM_BombOnError(true);
			}
		}
	}
	if (mmerror)
		mmerror = false;
	T60_Reset();
}

//
//	PML_StartupMainMem() - Allocates as much main memory as is possible for
//		the Page Mgr. The memory is allocated as non-purgeable, so if it's
//		necessary to make requests of the Memory Mgr, PM_UnlockMainMem()
//		needs to be called.
//
void
PML_StartupMainMem(void)
{
	int		i,n;
	memptr	*p;

	MainPagesAvail = 0;
	MM_BombOnError(false);
	for (i = 0,p = MainMemPages;i < PMMaxMainMem;i++,p++)
	{
		MM_GetPtr(p,PMPageSize);
		if (mmerror)
			break;

		MainPagesAvail++;
		MainMemUsed[i] = pmba_Allocated;
	}
	MM_BombOnError(true);
	if (mmerror)
		mmerror = false;
	if (MainPagesAvail < PMMinMainMem)
		Quit("PM_SetupMainMem: Not enough main memory");
	MainPresent = true;
}

//
//	PML_ShutdownMainMem() - Frees all of the main memory blocks used by the
//		Page Mgr.
//
void
PML_ShutdownMainMem(void)
{
	int		i;
	memptr	*p;

	// DEBUG - mark pages as unallocated & decrease page count as appropriate
	for (i = 0,p = MainMemPages;i < PMMaxMainMem;i++,p++)
		if (*p)
			MM_FreePtr(p);
}

/////////////////////////////////////////////////////////////////////////////
//
//	File management code
//
/////////////////////////////////////////////////////////////////////////////

//
//	PML_ReadFromFile() - Reads some data in from the page file
//
void
PML_ReadFromFile(byte far *buf,long offset,word length)
{
	if (!buf)
		Quit("PML_ReadFromFile: Null pointer");
	if (!offset)
		Quit("PML_ReadFromFile: Zero offset");
	if (lseek(PageFile,offset,SEEK_SET) != offset)
		Quit("PML_ReadFromFile: Seek failed");
	if (!CA_FarRead(PageFile,buf,length))
		Quit("PML_ReadFromFile: Read failed");
}

//
//	PML_OpenPageFile() - Opens the page file and sets up the page info
//
void
PML_OpenPageFile(void)
{
	int				i;
	long			size;
	memptr			buf;
	longword		far *offsetptr;
	word			far *lengthptr;
	PageListStruct	far *page;

	PageFile = open(PageFileName,O_RDONLY + O_BINARY);
	if (PageFile == -1)
		Quit("PML_OpenPageFile: Unable to open page file");

	// Read in header variables
	read(PageFile,&ChunksInFile,sizeof(ChunksInFile));
	read(PageFile,&PMSpriteStart,sizeof(PMSpriteStart));
	read(PageFile,&PMSoundStart,sizeof(PMSoundStart));

	// Allocate and clear the page list
	PMNumBlocks = ChunksInFile;
	MM_GetPtr(&PMSegPages,sizeof(PageListStruct) * PMNumBlocks);
	MM_SetLock(&PMSegPages,true);
	PMPages = (PageListStruct far *)MEMPTR(PMSegPages);
	_fmemset(PMPages,0,sizeof(PageListStruct) * PMNumBlocks);

	// Read in the chunk offsets
	size = sizeof(longword) * ChunksInFile;
	MM_GetPtr(&buf,size);
	if (!CA_FarRead(PageFile,(byte far *)MEMPTR(buf),size))
		Quit("PML_OpenPageFile: Offset read failed");
	offsetptr = (longword far *)MEMPTR(buf);
	for (i = 0,page = PMPages;i < ChunksInFile;i++,page++)
		page->offset = *offsetptr++;
	MM_FreePtr(&buf);

	// Read in the chunk lengths
	size = sizeof(word) * ChunksInFile;
	MM_GetPtr(&buf,size);
	if (!CA_FarRead(PageFile,(byte far *)MEMPTR(buf),size))
		Quit("PML_OpenPageFile: Length read failed");
	lengthptr = (word far *)MEMPTR(buf);
	for (i = 0,page = PMPages;i < ChunksInFile;i++,page++)
		page->length = *lengthptr++;
	MM_FreePtr(&buf);
}

//
//  PML_ClosePageFile() - Closes the page file
//
void
PML_ClosePageFile(void)
{
	if (PageFile != -1)
		close(PageFile);
	if (PMSegPages)
	{
		MM_SetLock(&PMSegPages,false);
		MM_FreePtr(&PMSegPages);
	}
}


/////////////////////////////////////////////////////////////////////////////
//
//	Allocation, etc., code
//
/////////////////////////////////////////////////////////////////////////////

//
//	PML_GetEMSAddress()
//
// 		Page is in EMS, so figure out which EMS physical page should be used
//  		to map our page in. If normal page, use EMS physical page 3, else
//  		use the physical page specified by the lock type
//
#if 1
// DEBUG - remove lock parameter
memptr
PML_GetEMSAddress(int page,PMLockType lock)
{
	int		i,emspage;
	word	emsoff,emsbase,offset;

	emsoff = page & (PMEMSSubPage - 1);
	emsbase = page - emsoff;

	emspage = -1;
	// See if this page is already mapped in
	for (i = 0;i < EMSFrameCount;i++)
	{
		if (EMSList[i].baseEMSPage == emsbase)
		{
			emspage = i;	// Yep - don't do a redundant remapping
			break;
		}
	}

	// If page isn't already mapped in, find LRU EMS frame, and use it
	if (emspage == -1)
	{
		longword last = MAXLONG;
		for (i = 0;i < EMSFrameCount;i++)
		{
			if (EMSList[i].lastHit < last)
			{
				emspage = i;
				last = EMSList[i].lastHit;
			}
		}

		EMSList[emspage].baseEMSPage = emsbase;
		PML_MapEMS(page / PMEMSSubPage,emspage);
	}

	if (emspage == -1)
		Quit("PML_GetEMSAddress: EMS find failed");

	EMSList[emspage].lastHit = PMFrameCount;
	offset = emspage * EMSPageSizeSeg;
	offset += emsoff * PMPageSizeSeg;
	return((memptr)(EMSPageFrame + offset));
}
#else
memptr
PML_GetEMSAddress(int page,PMLockType lock)
{
	word	emspage;

	emspage = (lock < pml_EMSLock)? 3 : (lock - pml_EMSLock);

	PML_MapEMS(page / PMEMSSubPage,emspage);

	return((memptr)(EMSPageFrame + (emspage * EMSPageSizeSeg)
			+ ((page & (PMEMSSubPage - 1)) * PMPageSizeSeg)));
}
#endif

//
//	PM_GetPageAddress() - Returns the address of a given page
//		Maps in EMS if necessary
//		Returns nil if block isn't cached into Main Memory or EMS
//
//
memptr
PM_GetPageAddress(int pagenum)
{
	PageListStruct	far *page;

	page = &PMPages[pagenum];
	if (page->mainPage != -1)
		return(MainMemPages[page->mainPage]);
	else if (page->emsPage != -1)
		return(PML_GetEMSAddress(page->emsPage,page->locked));
	else
		return(0);
}

//
//	PML_GiveLRUPage() - Returns the page # of the least recently used
//		present & unlocked main/EMS page (or main page if mainonly is true)
//
/*
	LG3E: the LRU search in one assembly loop. With digitized sound a
	sound page is loaded into main memory (mainonly) once the main blocks are used: the C loop
	tested every one of ChunksInFile pages (663 in WL6) with a far pointer and a long compare,
	about 200 clocks a page, 131K clocks a call. The same test here: a page qualifies when
	lastHit < last (unsigned 32-bit, as C compares the longword with the long; last starts at
	MAXLONG and takes each qualifying page's lastHit), it is present (emsPage or mainPage not
	-1; with mainonly, mainPage not -1, which implies it), and locked == pml_Unlocked (0); the
	last qualifying page is the answer, -1 when there is none. The tests only read, so their
	order does not matter; the commonest reason to skip a page (not in main memory, or with
	mainonly not present) comes first. The answer is kept as CX (the pages left) at that page:
	lru = ChunksInFile - CX. PageListStruct (ID_PM.H): locked 8, emsPage 10, mainPage 12,
	lastHit 14, 18 bytes (LG3EOffsets).
*/
#include <stddef.h>
typedef char LG3EOffsets[(offsetof(PageListStruct,locked) == 8 && offsetof(PageListStruct,emsPage) == 10
	&& offsetof(PageListStruct,mainPage) == 12 && offsetof(PageListStruct,lastHit) == 14
	&& sizeof(PageListStruct) == 18 && sizeof(((PageListStruct *)0)->locked) == 2
	&& pml_Unlocked == 0 && MAXLONG == 0x7fffffffL) ? 1 : -1];

int LG3LRU (int mainonly);
#pragma aux LG3LRU =						\
	"les bx,PMPages"						\
	"mov cx,ChunksInFile"					\
	"mov di,0ffffh"							\
	"mov dx,7fffh"							\
	"xor si,si"								\
	"jcxz lrudone"							\
	"test ax,ax"							\
	"jz lruany"								\
"lrumain:"									\
	"cmp word ptr es:[bx+12],-1"			\
	"jne lrumtest"							\
"lrumnext:"									\
	"add bx,18"								\
	"loop lrumain"							\
	"jmp short lrudone"						\
"lrumtest:"									\
	"cmp es:[bx+16],dx"						\
	"ja lrumnext"							\
	"jb lrumlow"							\
	"cmp es:[bx+14],di"						\
	"jae lrumnext"							\
"lrumlow:"									\
	"cmp word ptr es:[bx+8],0"				\
	"jne lrumnext"							\
	"mov di,es:[bx+14]"						\
	"mov dx,es:[bx+16]"						\
	"mov si,cx"								\
	"jmp short lrumnext"					\
"lruany:"									\
	"cmp word ptr es:[bx+10],-1"			\
	"jne lruatest"							\
	"cmp word ptr es:[bx+12],-1"			\
	"jne lruatest"							\
"lruanext:"									\
	"add bx,18"								\
	"loop lruany"							\
	"jmp short lrudone"						\
"lruatest:"									\
	"cmp es:[bx+16],dx"						\
	"ja lruanext"							\
	"jb lrualow"							\
	"cmp es:[bx+14],di"						\
	"jae lruanext"							\
"lrualow:"									\
	"cmp word ptr es:[bx+8],0"				\
	"jne lruanext"							\
	"mov di,es:[bx+14]"						\
	"mov dx,es:[bx+16]"						\
	"mov si,cx"								\
	"jmp short lruanext"					\
"lrudone:"									\
	"mov ax,-1"								\
	"test si,si"							\
	"jz lruend"								\
	"mov ax,ChunksInFile"					\
	"sub ax,si"								\
"lruend:"									\
	parm [ax] value [ax] modify exact [ax bx cx dx si di es];
int
PML_GiveLRUPage(boolean mainonly)
{
	int				lru = LG3LRU (mainonly);

	if (lru == -1)
		Quit("PML_GiveLRUPage: LRU Search failed");
	return(lru);
}

//
//	PML_GiveLRUXMSPage() - Returns the page # of the least recently used
//		(and present) XMS page.
//	This routine won't return the XMS page protected (by XMSProtectPage)
//
int
PML_GiveLRUXMSPage(void)
{
	int				i,lru;
	long			last;
	PageListStruct	far *page;

	for (i = 0,page = PMPages,lru = -1,last = MAXLONG;i < ChunksInFile;i++,page++)
	{
		if
		(
			(page->xmsPage != -1)
		&&	(page->lastHit < last)
		&&	(i != XMSProtectPage)
		)
		{
			last = page->lastHit;
			lru = i;
		}
	}
	return(lru);
}

//
//	PML_PutPageInXMS() - If page isn't in XMS, find LRU XMS page and replace
//		it with the main/EMS page
//
void
PML_PutPageInXMS(int pagenum)
{
	int				usexms;
	PageListStruct	far *page;

	if (!XMSPresent)
		return;

	page = &PMPages[pagenum];
	if (page->xmsPage != -1)
		return;					// Already in XMS

	if (XMSPagesUsed < XMSPagesAvail)
		page->xmsPage = XMSPagesUsed++;
	else
	{
		usexms = PML_GiveLRUXMSPage();
		if (usexms == -1)
			Quit("PML_PutPageInXMS: No XMS LRU");
		page->xmsPage = PMPages[usexms].xmsPage;
		PMPages[usexms].xmsPage = -1;
	}
	PML_CopyToXMS((byte far *)MEMPTR(PM_GetPageAddress(pagenum)),page->xmsPage,page->length);
}

//
//	PML_TransferPageSpace() - A page is being replaced, so give the new page
//		the old one's address space. Returns the address of the new page.
//
memptr
PML_TransferPageSpace(int orig,int new)
{
	memptr			addr;
	PageListStruct	far *origpage,far *newpage;

	if (orig == new)
		Quit("PML_TransferPageSpace: Identity replacement");

	origpage = &PMPages[orig];
	newpage = &PMPages[new];

	if (origpage->locked != pml_Unlocked)
		Quit("PML_TransferPageSpace: Killing locked page");

	if ((origpage->emsPage == -1) && (origpage->mainPage == -1))
		Quit("PML_TransferPageSpace: Reusing non-existent page");

	// Copy page that's about to be purged into XMS
	PML_PutPageInXMS(orig);

	// Get the address, and force EMS into a physical page if necessary
	addr = PM_GetPageAddress(orig);

	// Steal the address
	newpage->emsPage = origpage->emsPage;
	newpage->mainPage = origpage->mainPage;

	// Mark replaced page as purged
	origpage->mainPage = origpage->emsPage = -1;

	if (!addr)
		Quit("PML_TransferPageSpace: Zero replacement");

	return(addr);
}

//
//	PML_GetAPageBuffer() - A page buffer is needed. Either get it from the
//		main/EMS free pool, or use PML_GiveLRUPage() to find which page to
//		steal the buffer from. Returns a far pointer to the page buffer, and
//		sets the fields inside the given page structure appropriately.
//		If mainonly is true, free EMS will be ignored, and only main pages
//		will be looked at by PML_GiveLRUPage().
//
byte far *
PML_GetAPageBuffer(int pagenum,boolean mainonly)
{
	byte			far *addr = nil;
	int				i,n;
	PMBlockAttr		*used;
	PageListStruct	far *page;

	page = &PMPages[pagenum];
	if ((EMSPagesUsed < EMSPagesAvail) && !mainonly)
	{
		// There's remaining EMS - use it
		page->emsPage = EMSPagesUsed++;
		addr = MEMPTR(PML_GetEMSAddress(page->emsPage,page->locked));
	}
	else if (MainPagesUsed < MainPagesAvail)
	{
		// There's remaining main memory - use it
		for (i = 0,n = -1,used = MainMemUsed;i < PMMaxMainMem;i++,used++)
		{
			if ((*used & pmba_Allocated) && !(*used & pmba_Used))
			{
				n = i;
				*used |= pmba_Used;
				break;
			}
		}
		if (n == -1)
			Quit("PML_GetPageBuffer: MainPagesAvail lied");
		addr = MEMPTR(MainMemPages[n]);
		if (!addr)
			Quit("PML_GetPageBuffer: Purged main block");
		page->mainPage = n;
		MainPagesUsed++;
	}
	else
		addr = MEMPTR(PML_TransferPageSpace(PML_GiveLRUPage(mainonly),pagenum));

	if (!addr)
		Quit("PML_GetPageBuffer: Search failed");
	return(addr);
}

//
//	PML_GetPageFromXMS() - If page is in XMS, find LRU main/EMS page and
//		replace it with the page from XMS. If mainonly is true, will only
//		search for LRU main page.
//	XMSProtectPage is set to the page to be retrieved from XMS, so that if
//		the page from which we're stealing the main/EMS from isn't in XMS,
//		it won't copy over the page that we're trying to get from XMS.
//		(pages that are being purged are copied into XMS, if possible)
//
memptr
PML_GetPageFromXMS(int pagenum,boolean mainonly)
{
	byte			far *checkaddr;
	memptr			addr = 0;
	PageListStruct	far *page;

	page = &PMPages[pagenum];
	if (XMSPresent && (page->xmsPage != -1))
	{
		XMSProtectPage = pagenum;
		checkaddr = PML_GetAPageBuffer(pagenum,mainonly);
		if (FP_OFF(checkaddr))
			Quit("PML_GetPageFromXMS: Non segment pointer");
		addr = (memptr)FP_SEG(checkaddr);
		PML_CopyFromXMS((byte far *)MEMPTR(addr),page->xmsPage,page->length);
		XMSProtectPage = -1;
	}

	return(addr);
}

//
//	PML_LoadPage() - A page is not in main/EMS memory, and it's not in XMS.
//		Load it into either main or EMS. If mainonly is true, the page will
//		only be loaded into main.
//
void
PML_LoadPage(int pagenum,boolean mainonly)
{
	byte			far *addr;
	PageListStruct	far *page;

	addr = PML_GetAPageBuffer(pagenum,mainonly);
	page = &PMPages[pagenum];
	PML_ReadFromFile(addr,page->offset,page->length);
}

//
//	PM_GetPage() - Returns the address of the page, loading it if necessary
//		First, check if in Main Memory or EMS
//		Then, check XMS
//		If not in XMS, load into Main Memory or EMS
//
/*
	T41C: a lean PM_GetPage. The original path is three calls deep
	(PM_GetPage -> PM_GetPageAddress -> PML_GetEMSAddress), and PML_GetEMSAddress searches the
	4 physical frames in a loop over 6-byte entries, then stores a long and multiplies: about
	1,800 clocks a call. T41Lookup (assembly) gives the same result with
	the same stores for a page
	- in main memory: MainMemPages[mainPage];
	- in EMS, with its 16 KB EMS page in physical frame i (the first of the 4 that matches, as
	  PML_GetEMSAddress searches; 4 compares against fixed addresses):
	  EMSList[i].lastHit = PMFrameCount, and the address
	  EMSPageFrame + i * EMSPageSizeSeg + (emsPage & 3) * PMPageSizeSeg;
	and, when that is nonzero, PMPages[page].lastHit = PMFrameCount. It returns the segment in
	AX; when AX is 0 (nothing stored but EMSList's lastHit on a hit), DX tells why: 1 for an EMS
	page whose EMS page is in no frame, else 0. T41_GetPageSlow then runs what PM_GetPage runs
	after a failed PM_GetPageAddress, with the address taken as the original takes it: for the
	EMS miss, T41_EMSMiss is PML_GetEMSAddress after its search has found no frame (the LRU
	frame, the map, the stores); otherwise PM_GetPageAddress. A page in main memory (sound
	pages; no wall or sprite page in this configuration) also takes that C path: the lookup
	stays within short jumps and four registers (AX BX DX ES), so PM_GetPage saves only two.
*/
unsigned long T41Lookup (int pagenum);
#pragma aux T41Lookup =				\
	"mov bx,ax"						\
	"shl bx,3"						\
	"add bx,ax"						\
	"shl bx,1"						\
	"les ax,PMPages"				\
	"add bx,ax"						\
	"cmp word ptr es:[bx+12],-1"	\
	"jne none"						\
	"mov ax,es:[bx+10]"				\
	"cmp ax,-1"						\
	"je none"						\
	"mov dx,ax"						\
	"and dl,0xfc"					\
	"cmp dx,word ptr EMSList"		\
	"je f0"							\
	"cmp dx,word ptr EMSList+6"		\
	"je f1"							\
	"cmp dx,word ptr EMSList+12"	\
	"je f2"							\
	"cmp dx,word ptr EMSList+18"	\
	"je f3"							\
	"mov dx,1"						\
	"jmp short miss"				\
"none: xor dx,dx"					\
"miss: xor ax,ax"					\
	"jmp short done"				\
"f0: push bx"						\
	"xor bx,bx"						\
	"xor dx,dx"						\
	"jmp short hit"					\
"f1: push bx"						\
	"mov bx,6"						\
	"mov dx,0x400"					\
	"jmp short hit"					\
"f2: push bx"						\
	"mov bx,12"						\
	"mov dx,0x800"					\
	"jmp short hit"					\
"f3: push bx"						\
	"mov bx,18"						\
	"mov dx,0xc00"					\
"hit: mov ah,al"					\
	"and ax,0x300"					\
	"add ax,dx"						\
	"add ax,EMSPageFrame"			\
	"mov dx,word ptr PMFrameCount"	\
	"mov word ptr EMSList+2[bx],dx"	\
	"mov dx,word ptr PMFrameCount+2"	\
	"mov word ptr EMSList+4[bx],dx"	\
	"pop bx"						\
	"test ax,ax"					\
	"jz none"						\
	"mov dx,word ptr PMFrameCount"	\
	"mov es:[bx+14],dx"				\
	"mov dx,word ptr PMFrameCount+2"	\
	"mov es:[bx+16],dx"				\
"done:"								\
	parm [ax] value [dx ax] modify exact [ax bx dx es];


//	PML_GetEMSAddress for a page whose EMS page is in none of the frames (its search found
//	nothing): the same LRU choice, map and stores
static memptr
T41_EMSMiss(int page)
{
	int		emspage;
	word	emsoff,emsbase,offset;
	longword last = MAXLONG;

	emsoff = page & (PMEMSSubPage - 1);
	emsbase = page - emsoff;

	emspage = -1;
	if (EMSList[0].lastHit < last)
	{
		emspage = 0;
		last = EMSList[0].lastHit;
	}
	if (EMSList[1].lastHit < last)
	{
		emspage = 1;
		last = EMSList[1].lastHit;
	}
	if (EMSList[2].lastHit < last)
	{
		emspage = 2;
		last = EMSList[2].lastHit;
	}
	if (EMSList[3].lastHit < last)
		emspage = 3;

	EMSList[emspage].baseEMSPage = emsbase;
	PML_MapEMS(page / PMEMSSubPage,emspage);

	if (emspage == -1)
		Quit("PML_GetEMSAddress: EMS find failed");

	EMSList[emspage].lastHit = PMFrameCount;
	offset = emspage * EMSPageSizeSeg;
	offset += emsoff * PMPageSizeSeg;
	return((memptr)(EMSPageFrame + offset));
}

//	the rest of PM_GetPage when T41Lookup gave 0 (miss: 1 for an EMS page in no frame)
static memptr
T41_GetPageSlow(int pagenum,int miss)
{
	memptr	result;

	if (miss)
		result = T41_EMSMiss(PMPages[pagenum].emsPage);
	else
		result = PM_GetPageAddress(pagenum);
	if (!result)
	{
		boolean mainonly = (pagenum >= PMSoundStart);
if (!PMPages[pagenum].offset)	// JDC: sparse page
	Quit ("Tried to load a sparse page!");
		if (!(result = PML_GetPageFromXMS(pagenum,mainonly)))
		{
			if (PMPages[pagenum].lastHit == PMFrameCount)
				PMThrashing++;

			PML_LoadPage(pagenum,mainonly);
			result = PM_GetPageAddress(pagenum);
		}
	}
	PMPages[pagenum].lastHit = PMFrameCount;
	return(result);
}

//
//	LGB: PM_GetPage's T60 hit in a lean front end. A page that T60
//	holds in conventional memory costs one test and two loads and no stack frame; anything
//	else goes to the full lookup (LGGetPageSlow: the PM_GetPage below, unchanged), which
//	makes the same T60 test again and goes on as before. Exact: the same test as T60's
//	((unsigned)pagenum < t60limit && t60blk[pagenum] && MainMemPages[t60blk[pagenum] - 1]),
//	the same result, and nothing stored on a hit, as T60's hit stores nothing. The page
//	number check against ChunksInFile comes first in the full path; a T60 hit cannot fail
//	it, as t60limit is at most PMSoundStart (T60_Reset), which is below ChunksInFile.
//	LGT60Hit keeps AX (the page number, for the full path) and returns in BX (0: no hit).
//
//
//	LG2C: LGB's front end as a naked function. A T60 hit saves BX
//	only (no DX, no copies of AX and the result) and returns; anything else jumps (not
//	calls) into the full lookup, LG2GetPageSlow, a far function that returns to
//	PM_GetPage's caller. The full lookup no longer makes the T60 test again: the front end
//	has just made it, it stores nothing and nothing runs in between, so its answer (a miss)
//	is the same. The ChunksInFile check then comes after the T60 test instead of before it:
//	a page that fails it cannot be a T60 hit (t60limit <= PMSoundStart < ChunksInFile), so
//	it still quits, and every other page takes the same path as before.
//
static memptr __far LG2GetPageSlow(int pagenum);

memptr __declspec(naked)
PM_GetPage(int pagenum)
{
	__asm {
		cmp		ax,word ptr t60limit
		jae		lg2miss
		push	bx
		mov		bx,seg t60blk
		mov		es,bx
		mov		bx,ax
		mov		bl,byte ptr es:t60blk[bx]
		xor		bh,bh
		add		bx,bx
		jz		lg2miss1
		mov		bx,word ptr MainMemPages-2[bx]
		test	bx,bx
		jz		lg2miss1
		mov		ax,bx
		pop		bx
		retf
	lg2miss1:
		pop		bx
	lg2miss:
		jmp		LG2GetPageSlow
	}
}

static memptr __far
LG2GetPageSlow(int pagenum)
{
	memptr	result;

	if (pagenum >= ChunksInFile)
		Quit("PM_GetPage: Invalid page request");


#if 0	// for debugging
asm	mov	dx,STATUS_REGISTER_1
asm	in	al,dx
asm	mov	dx,ATR_INDEX
asm	mov	al,ATR_OVERSCAN
asm	out	dx,al
asm	mov	al,10	// bright green
asm	out	dx,al
#endif

	{
		unsigned long	r;

		r = T41Lookup(pagenum);
		if (!(result = (memptr)r))
			result = T41_GetPageSlow(pagenum,(int)(r >> 16));
	}
	if ((unsigned)pagenum < t60limit && ((word)pagenum < PMSpriteStart? t60free : t60sfree))
		result = T60_Promote(pagenum,result);

#if 0	// for debugging
asm	mov	dx,STATUS_REGISTER_1
asm	in	al,dx
asm	mov	dx,ATR_INDEX
asm	mov	al,ATR_OVERSCAN
asm	out	dx,al
asm	mov	al,3	// blue
asm	out	dx,al
asm	mov	al,0x20	// normal
asm	out	dx,al
#endif

	return(result);
}

//
//	PM_SetPageLock() - Sets the lock type on a given page
//		pml_Unlocked: Normal, page can be purged
//		pml_Locked: Cannot be purged
//		pml_EMS?: Same as pml_Locked, but if in EMS, use the physical page
//					specified when returning the address. For sound stuff.
//
void
PM_SetPageLock(int pagenum,PMLockType lock)
{
	if (pagenum < PMSoundStart)
		Quit("PM_SetPageLock: Locking/unlocking non-sound page");

	PMPages[pagenum].locked = lock;
}

//
//	PM_Preload() - Loads as many pages as possible into all types of memory.
//		Calls the update function after each load, indicating the current
//		page, and the total pages that need to be loaded (for thermometer).
//
void
PM_Preload(boolean (*update)(word current,word total))
{
	int				i,j,
					page,oogypage;
	word			current,total,
					totalnonxms,totalxms,
					mainfree,maintotal,
					emsfree,emstotal,
					xmsfree,xmstotal;
	memptr			addr;
	PageListStruct	far *p;

	mainfree = (MainPagesAvail - MainPagesUsed) + (EMSPagesAvail - EMSPagesUsed);
	xmsfree = (XMSPagesAvail - XMSPagesUsed);

	xmstotal = maintotal = 0;

	for (i = 0;i < ChunksInFile;i++)
	{
		if (!PMPages[i].offset)
			continue;			// sparse

		if ( PMPages[i].emsPage != -1 || PMPages[i].mainPage != -1 )
			continue;			// already in main mem

		if ( mainfree )
		{
			maintotal++;
			mainfree--;
		}
		else if ( xmsfree && (PMPages[i].xmsPage == -1) )
		{
			xmstotal++;
			xmsfree--;
		}
	}


	total = maintotal + xmstotal;

	if (!total)
		return;

	page = 0;
	current = 0;

//
// cache main/ems blocks
//
	while (maintotal)
	{
		while ( !PMPages[page].offset || PMPages[page].mainPage != -1
			||	PMPages[page].emsPage != -1 )
			page++;

		if (page >= ChunksInFile)
			Quit ("PM_Preload: Pages>=ChunksInFile");

		PM_GetPage(page);

		page++;
		current++;
		maintotal--;
		update(current,total);
	}

//
// load stuff to XMS
//
	if (xmstotal)
	{
		for (oogypage = 0 ; PMPages[oogypage].mainPage == -1 ; oogypage++)
		;
		addr = PM_GetPage(oogypage);
		if (!addr)
			Quit("PM_Preload: XMS buffer failed");

		while (xmstotal)
		{
			while ( !PMPages[page].offset || PMPages[page].xmsPage != -1 )
				page++;

			if (page >= ChunksInFile)
				Quit ("PM_Preload: Pages>=ChunksInFile");

			p = &PMPages[page];

			p->xmsPage = XMSPagesUsed++;
			if (XMSPagesUsed > XMSPagesAvail)
				Quit("PM_Preload: Exceeded XMS pages");
			if (p->length > PMPageSize)
				Quit("PM_Preload: Page too long");

			PML_ReadFromFile((byte far *)MEMPTR(addr),p->offset,p->length);
			PML_CopyToXMS((byte far *)MEMPTR(addr),p->xmsPage,p->length);

			page++;
			current++;
			xmstotal--;
			update(current,total);
		}

		p = &PMPages[oogypage];
		PML_ReadFromFile((byte far *)MEMPTR(addr),p->offset,p->length);
	}

	update(total,total);
}

/////////////////////////////////////////////////////////////////////////////
//
//	General code
//
/////////////////////////////////////////////////////////////////////////////

//
//	PM_NextFrame() - Increments the frame counter and adjusts the thrash
//		avoidence variables
//
//		If currently in panic mode (to avoid thrashing), check to see if the
//			appropriate number of frames have passed since the last time that
//			we would have thrashed. If so, take us out of panic mode.
//
//
void
PM_NextFrame(void)
{
	int	i;

	// Frame count overrun - kill the LRU hit entries & reset frame count
	if (++PMFrameCount >= MAXLONG - 4)
	{
		for (i = 0;i < PMNumBlocks;i++)
			PMPages[i].lastHit = 0;
		PMFrameCount = 0;
	}

#if 0
	for (i = 0;i < PMSoundStart;i++)
	{
		if (PMPages[i].locked)
		{
			char buf[40];
			sprintf(buf,"PM_NextFrame: Page %d is locked",i);
			Quit(buf);
		}
	}
#endif

	if (PMPanicMode)
	{
		// DEBUG - set border color
		if ((!PMThrashing) && (!--PMPanicMode))
		{
			// DEBUG - reset border color
		}
	}
	if (PMThrashing >= PMThrashThreshold)
		PMPanicMode = PMUnThrashThreshold;
	PMThrashing = false;
}

//
//	PM_Reset() - Sets up caching structures
//
void
PM_Reset(void)
{
	int				i;
	PageListStruct	far *page;

	XMSPagesAvail = XMSAvail / PMPageSizeKB;

	EMSPagesAvail = EMSAvail * (EMSPageSizeKB / PMPageSizeKB);
	EMSPhysicalPage = 0;

	MainPagesUsed = EMSPagesUsed = XMSPagesUsed = 0;

	PMPanicMode = false;

	// Initialize page list
	for (i = 0,page = PMPages;i < PMNumBlocks;i++,page++)
	{
		page->mainPage = -1;
		page->emsPage = -1;
		page->xmsPage = -1;
		page->locked = false;
	}
}

//
//	PM_Startup() - Start up the Page Mgr
//
void
PM_Startup(void)
{
	boolean	nomain,noems,noxms;
	int		i;

	if (PMStarted)
		return;

	nomain = noems = noxms = false;
	for (i = 1;i < _argc;i++)
	{
		switch (US_CheckParm(_argv[i],ParmStrings))
		{
		case 0:
			nomain = true;
			break;
		case 1:
			noems = true;
			break;
		case 2:
			noxms = true;
			break;
		}
	}

	PML_OpenPageFile();

	if (!noems)
		PML_StartupEMS();
	if (!noxms)
		PML_StartupXMS();

	if (nomain && !EMSPresent)
		Quit("PM_Startup: No main or EMS");
	else
		PML_StartupMainMem();

	PM_Reset();

	PMStarted = true;
}

//
//	PM_Shutdown() - Shut down the Page Mgr
//
void
PM_Shutdown(void)
{
	PML_ShutdownXMS();
	PML_ShutdownEMS();

	if (!PMStarted)
		return;

	PML_ClosePageFile();

	PML_ShutdownMainMem();
}
