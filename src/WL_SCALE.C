// WL_SCALE.C

#include "WL_DEF.H"

#define OP_RETF	0xcb

/*
=============================================================================

	T02 / T03 / T20: compact compiled scalers

	The baseline scaler is "mov al,[si+src]" (8A 44 src) per texel and
	"mov es:[di+row*80],al" (26 88 85 lo hi) per pixel.

	T02    walls: "stosb / add di,cx" per pixel (AA 01 CF, CX = SCREENBWIDE-1),
	       DI starts at the first row in view ("add di,top*80" prologue).
	       The wall scalers are code only, in locked blocks; ScalePost calls
	       them through fullscalefarcall. Sprites keep the original scalers
	       (scaledirectory), so this is two scaler sets.
	T20    one shared set in the T02 encoding: walls (ScalePost) and sprites
	       (ScaleLine). The header gains rowofs[65], the row of the first pixel
	       at codeofs[src], so ScaleLine can set DI before entering mid-way.
	T03=1  walls, other segment layout: DS = screen, ES = texture.
	       "mov al,es:[si+src]" (26 8A 44 src) per texel, "mov [di+row*80],al"
	       (88 85 lo hi) per pixel. DI is not changed. Own wall set, as T02.
	T03=2  walls: the T02 pixel ("stosb / add di,cx") and string texel loads:
	       "lodsb" when SI is on the texel, "inc si / lodsb" or
	       "inc si / inc si / lodsb" for a skip of one or two, else
	       "mov al,[si+d]". Own wall set, as T02.

=============================================================================
*/




/*
=============================================================================

						  GLOBALS

=============================================================================
*/

memptr		scaledirectory[MAXSCALEHEIGHT+1];	// t_compscale _seg *
long			fullscalefarcall[MAXSCALEHEIGHT+1];

int			maxscale,maxscaleshl2;

boolean	insetupscaling;

/*
=============================================================================

						  LOCALS

=============================================================================
*/

memptr		work;			// t_compscale _seg *
unsigned BuildCompScale (int height, memptr *finalspot);

int			stepbytwo;

static unsigned BuildCompactCode (int height, byte far *code, t_compscale far *w);
static unsigned BuildS2SpriteCode (int height, byte far *code, t_compscale far *w);
#define WALLBLOCKS	4
memptr		wallscalers[WALLBLOCKS];	// T02/T03: the wall scalers, code only, locked blocks of up to 64K
static void SetupWallScalers (int maxscaleheight);
#include "SP4SCALE.H"
//===========================================================================

/*
==============
=
= BadScale
=
==============
*/

void far BadScale (void)
{
	Quit ("BadScale called!");
}


/*
==========================
=
= SetupScaling
=
==========================
*/

void SetupScaling (int maxscaleheight)
{
	int		i,x,y;
	byte	far *dest;

	insetupscaling = true;

	maxscaleheight/=2;			// one scaler every two pixels

	maxscale = maxscaleheight-1;
	maxscaleshl2 = maxscale<<2;

//
// free up old scalers
//
	SP4FREE for (i=1;i<MAXSCALEHEIGHT;i++)
	{
		if (scaledirectory[i])
			MM_FreePtr (&scaledirectory[i]);
		if (i>=stepbytwo)
			i += 2;
	}
	memset (scaledirectory,0,sizeof(scaledirectory));

	MM_SortMem ();

//
// build the compiled scalers
//
	stepbytwo = viewheight/2;	// save space by double stepping
	MM_GetPtr (&work,20000);

	SP4BUILD for (i=1;i<=maxscaleheight;i++)
	{
		BuildCompScale (i*2,&scaledirectory[i]);
		if (i>=stepbytwo)
			i+= 2;
	}
	MM_FreePtr (&work);

//
// compact memory and lock down scalers
//
	MM_SortMem ();
	for (i=1;i<=maxscaleheight;i++)
	{
		SP4NOLOCK MM_SetLock (&scaledirectory[i],true);
		fullscalefarcall[i] = (unsigned)scaledirectory[i];
		fullscalefarcall[i] <<=16;
		// walls enter at the prologue (DI to the first row in view), before codeofs[0]
		fullscalefarcall[i] += FP_OFF(&((t_compscale far *)MEMPTR(scaledirectory[i]))->code[0]);
		if (i>=stepbytwo)
		{
			scaledirectory[i+1] = scaledirectory[i];
			fullscalefarcall[i+1] = fullscalefarcall[i];
			scaledirectory[i+2] = scaledirectory[i];
			fullscalefarcall[i+2] = fullscalefarcall[i];
			i+=2;
		}
	}
	scaledirectory[0] = scaledirectory[1];
	fullscalefarcall[0] = fullscalefarcall[1];

	SetupWallScalers (maxscaleheight);	// fullscalefarcall[] -> the wall set

//
// check for oversize wall drawing
//
	for (i=maxscaleheight;i<MAXSCALEHEIGHT;i++)
		fullscalefarcall[i] = (long)(void (far *)(void))BadScale;

	insetupscaling = false;
	}

//===========================================================================

/*
========================
=
= BuildCompScale
=
= Builds a compiled scaler object that will scale a 64 tall object to
= the given height (centered vertically on the screen)
=
= height should be even
=
= Call with
= ---------
= DS:SI		Source for scale
= ES:DI		Dest for scale
=
= Calling the compiled scaler only destroys AL
=
========================
*/

unsigned BuildCompScale (int height, memptr *finalspot)
{
	byte		far *code;
	t_compscale	far *w = MEMPTR(work);	// until MM_GetPtr below

	int			i;
	long		fix,step;
	unsigned	src,totalscaled,totalsize;
	int			startpix,endpix,toppix;


	code = &w->code[0];
	totalsize = FP_OFF(code) + BuildS2SpriteCode (height,code,w);
	MM_GetPtr (finalspot,totalsize);
	_fmemcpy (MEMPTR(*finalspot),MEMPTR(work),totalsize);	// work may have moved
	return totalsize;
}


/*
========================
=
= BuildCompactCode (T02, T03, T20)
=
= Compiles the scaler for [height] at code (code == NULL: only count the bytes).
= The same pixels as BuildCompScale, in the same order; only the encoding
= differs. Returns the code size.
=
= w != NULL (T20): also fills codeofs[], width[] and rowofs[] of w; the
= offsets are relative to w (code is &w->code[0]).
=
= Call with (T02, T20, T03=2)    (T03=1)
= ---------                      -------
= DS:SI  texels                  ES:SI  texels
= ES:DI  screen column, row 0    DS:DI  screen column, row 0
= CX     SCREENBWIDE-1
=
= The T02/T20/T03=2 code changes AL and DI (T03=2 also SI); T03=1 only AL.
=
========================
*/

#define EMIT(b)		{ if (code) code[pos] = (b); pos++; }
#define EMITW(v)	{ EMIT((v)&0xff); EMIT((unsigned)(v)>>8); }

static unsigned BuildCompactCode (int height, byte far *code, t_compscale far *w)
{
	long		fix,step;
	unsigned	src,pos,base,lastadd;
	int			startpix,endpix,toppix,row;
	int			cur,d;		// texel SI points at, relative to the column; -1 before the first

	step = ((long)height<<16) / 64;
	toppix = (viewheight-height)/2;
	fix = 0;
	pos = 0;
	lastadd = 0;
	base = w ? FP_OFF(code) : 0;
	cur = -1;

//
// add di,top*SCREENBWIDE: DI to the first row in view (walls enter here;
// sprites enter at codeofs[src] with DI set from rowofs[src])
//
	if (toppix > 0)
	{
		EMIT(0x81); EMIT(0xc7);
		EMITW(toppix*SCREENBWIDE);
	}

	for (src=0;src<=64;src++)
	{
		startpix = fix>>16;
		fix += step;
		endpix = fix>>16;

		if (w)
		{
			if (endpix>startpix)
				w->width[src] = endpix-startpix;
			else
				w->width[src] = 0;
			w->codeofs[src] = base+pos;
			// rows are contiguous: the next pixel written is this texel's first
			// row in view (or none, past the bottom)
			row = startpix+toppix;
			if (row < 0)
				row = 0;
			if (row > viewheight)
				row = viewheight;
			w->rowofs[src] = row*SCREENBWIDE;
		}

		startpix+=toppix;
		endpix+=toppix;

		if (startpix == endpix || endpix < 0 || startpix >= viewheight || src == 64)
			continue;

	//
	// load the texel
	//
		if (w)
		{
			EMIT(0x8a); EMIT(0x44); EMIT(src);			// C1: the shared set (sprites) is T02's
		}
		else
		if (cur < 0)
		{
			if (src)
			{
				EMIT(0x83); EMIT(0xc6); EMIT(src);		// add si,src (first texel in view)
			}
			EMIT(0xac);								// lodsb
			cur = src+1;
		}
		else
		{
			d = src-cur;
			if (d <= 2)
			{
				for ( ; d>0 ; d--)
					EMIT(0x46);							// inc si
				EMIT(0xac);								// lodsb
				cur = src+1;
			}
			else
			{
				EMIT(0x8a); EMIT(0x44); EMIT(d);		// mov al,[si+d]
			}
		}

		for (;startpix<endpix;startpix++)
		{
			if (startpix >= viewheight)
				break;						// off the bottom of the view area
			if (startpix < 0)
				continue;					// not into the view area

			EMIT(0xaa);									// stosb
			EMIT(0x01); EMIT(0xcf);						// add di,cx
			lastadd = pos;
		}
	}

//
// no add di,cx after the last pixel
//
	if (lastadd && lastadd == pos)
	{
		pos -= 2;
		if (w)
			for (src=0;src<=64;src++)
				if (w->codeofs[src] > base+pos)
					w->codeofs[src] = base+pos;
	}

	EMIT(OP_RETF);								// retf
	return pos;
}

/*
========================
=
= BuildS2SpriteCode (S2E)
=
= The shared (sprite) set with string texel loads and no SI table: the code
= at codeofs[src] wants SI on texel src of the segment (its top + src), so
= every texel up to the last one with a load moves SI by exactly one: lodsb
= when it has a load, inc si when it has none (no pixels at this scale, or
= above the view). Pixels as T20 (stosb / add di,cx; rowofs[] for DI).
= ScaleLine sets SI = top + start. The same pixels as BuildCompScale.
=
========================
*/

static unsigned BuildS2SpriteCode (int height, byte far *code, t_compscale far *w)
{
	long		fix,step;
	unsigned	src,pos,base,lastadd;
	int			startpix,endpix,toppix,row,lastload;

	step = ((long)height<<16) / 64;
	toppix = (viewheight-height)/2;

	lastload = -1;								// the last texel with a load
	fix = 0;
	for (src=0;src<64;src++)
	{
		startpix = (int)(fix>>16)+toppix;
		fix += step;
		endpix = (int)(fix>>16)+toppix;
		if (!(startpix == endpix || endpix < 0 || startpix >= viewheight))
			lastload = src;
	}

	fix = 0;
	pos = 0;
	lastadd = 0;
	base = FP_OFF(code);

	if (toppix > 0)
	{
		EMIT(0x81); EMIT(0xc7);
		EMITW(toppix*SCREENBWIDE);				// add di,top*SCREENBWIDE (wall entry)
	}

	for (src=0;src<=64;src++)
	{
		startpix = fix>>16;
		fix += step;
		endpix = fix>>16;

		if (endpix>startpix)
			w->width[src] = endpix-startpix;
		else
			w->width[src] = 0;
		w->codeofs[src] = base+pos;
		row = startpix+toppix;
		if (row < 0)
			row = 0;
		if (row > viewheight)
			row = viewheight;
		w->rowofs[src] = row*SCREENBWIDE;

		startpix+=toppix;
		endpix+=toppix;

		if ((int)src > lastload)
			continue;							// nothing is drawn after it: no code
		if (startpix == endpix || endpix < 0 || startpix >= viewheight
		)
		{
			EMIT(0x46);							// inc si: no load, SI to the next texel
			continue;
		}

		EMIT(0xac);								// lodsb

		for (;startpix<endpix;startpix++)
		{
			if (startpix >= viewheight)
				break;						// off the bottom of the view area
			if (startpix < 0)
				continue;					// not into the view area
			EMIT(0xaa);								// stosb
			EMIT(0x01); EMIT(0xcf);					// add di,cx
			lastadd = pos;
		}
	}

	if (lastadd && lastadd == pos)
	{
		pos -= 2;								// no add di,cx after the last pixel
		for (src=0;src<=64;src++)
			if (w->codeofs[src] > base+pos)
				w->codeofs[src] = base+pos;
	}

	SP4HEIGHT EMIT(OP_RETF);								// retf
	return pos;
}


/*
========================
=
= BuildS2WallCode (S2A)
=
= The wall scalers with SS = the screen. ScalePost turns interrupts off
= and calls the scaler far; the scaler's first two bytes (mov ss,ax)
= put SS on the screen, its last three (mov ss,dx / retf) put DGROUP
= back before the return. With SS on the screen, "mov [bp+di],al"
= (88 03) is a 2-byte store, so the rows go in pairs:
=
=	stosb				row r      (ES:DI; DI = row r + 1)
=	mov [bp+di],al		row r + 1  (SS:DI+79)
=	add di,cx			DI = row r + 2
=
= 5 bytes per 2 pixels instead of 6 (stosb / add di,cx per pixel); the
= add before the first pixel of a pair comes only when another pixel
= follows. Texel loads are T03=2's (lodsb, inc si / lodsb, mov al,[si+d],
= add si,first). The same pixels at the same addresses in the same order.
=
= Call with: DS:SI texels, ES:DI screen column (row 0), AX = ES = A000h,
= CX = 2*SCREENBWIDE-1, BP = SCREENBWIDE-1, DX = DGROUP (= SS),
= interrupts off. Changes AL, DI, SI.
=
========================
*/

static unsigned BuildS2WallCode (int height, byte far *code)
{
	long		fix,step;
	unsigned	src,pos;
	int			startpix,endpix,toppix,cur,d,n;

	step = ((long)height<<16) / 64;
	toppix = (viewheight-height)/2;
	fix = 0;
	pos = 0;
	cur = -1;					// texel SI points at; -1 before the first
	n = 0;						// pixels written (the row's parity)

	EMIT(0x8e); EMIT(0xd0);					// mov ss,ax: SS = the screen (AX = A000h)
	if (toppix > 0)
	{
		EMIT(0x81); EMIT(0xc7);
		EMITW(toppix*SCREENBWIDE);			// add di,top*SCREENBWIDE
	}

	for (src=0;src<64;src++)
	{
		startpix = fix>>16;
		fix += step;
		endpix = fix>>16;

		startpix+=toppix;
		endpix+=toppix;

		if (startpix == endpix || endpix < 0 || startpix >= viewheight)
			continue;

	//
	// load the texel (as T03=2)
	//
		if (cur < 0)
		{
			if (src)
			{
				EMIT(0x83); EMIT(0xc6); EMIT(src);	// add si,src (first texel in view)
			}
			EMIT(0xac);								// lodsb
			cur = src+1;
		}
		else
		{
			d = src-cur;
			if (d <= 2)
			{
				for ( ; d>0 ; d--)
					EMIT(0x46);						// inc si
				EMIT(0xac);							// lodsb
				cur = src+1;
			}
			else
			{
				EMIT(0x8a); EMIT(0x44); EMIT(d);	// mov al,[si+d]
			}
		}

		for (;startpix<endpix;startpix++)
		{
			if (startpix >= viewheight)
				break;						// off the bottom of the view area
			if (startpix < 0)
				continue;					// not into the view area

			if (n & 1)
			{
				EMIT(0x88); EMIT(0x03);				// mov [bp+di],al
			}
			else
			{
				if (n)
				{
					EMIT(0x01); EMIT(0xcf);			// add di,cx
				}
				EMIT(0xaa);							// stosb
			}
			n++;
		}
	}

	EMIT(0x8e); EMIT(0xd2);					// mov ss,dx: SS = DGROUP again
	EMIT(OP_RETF);							// retf
	return pos;
}
#define WALLCODE(h,c)	BuildS2WallCode (h,c)


/*
========================
=
= SetupWallScalers (T02, T03)
=
= Compiles the wall scalers (code only, no tables) for the heights
= SetupScaling builds, one after another in locked blocks of up to 64K
= (one block for T02 and T03=2, two for T03=1), and points
= fullscalefarcall[] at them. scaledirectory[] keeps the original scalers
= for the sprites. maxscaleheight is already halved.
=
========================
*/

static void SetupWallScalers (int maxscaleheight)
{
	int			i,b;
	unsigned	size,ofs;
	unsigned	blocksize[WALLBLOCKS];

	for (b=0;b<WALLBLOCKS;b++)
	{
		if (wallscalers[b])
			MM_FreePtr (&wallscalers[b]);
		blocksize[b] = 0;
	}

//
// sizes: a new block when the next scaler would not fit in 64K
//
	b = 0;
	for (i=1;i<=maxscaleheight;i++)
	{
		size = WALLCODE (i*2,NULL);
		if ((long)blocksize[b]+size > 0xfff0)
			b++;
		if (b >= WALLBLOCKS)
			Quit ("SetupWallScalers: too many blocks");
		blocksize[b] += size;
		if (i>=stepbytwo)
			i += 2;
	}

	for (b=0;b<WALLBLOCKS && blocksize[b];b++)
	{
		MM_GetPtr (&wallscalers[b],blocksize[b]);
		MM_SetLock (&wallscalers[b],true);
	}

//
// compile them, in the same order
//
	b = 0;
	ofs = 0;
	for (i=1;i<=maxscaleheight;i++)
	{
		size = WALLCODE (i*2,NULL);
		if ((long)ofs+size > blocksize[b])
		{
			b++;
			ofs = 0;
		}
		fullscalefarcall[i] = ((long)wallscalers[b]<<16) + ofs;
		ofs += WALLCODE (i*2,(byte far *)MEMPTR(wallscalers[b])+ofs);
		if (i>=stepbytwo)
		{
			fullscalefarcall[i+1] = fullscalefarcall[i];
			fullscalefarcall[i+2] = fullscalefarcall[i];
			i+=2;
		}
	}
	fullscalefarcall[0] = fullscalefarcall[1];
}


/*
=======================
=
= ScaleLine
=
= linescale should have the high word set to the segment of the scaler
=
=======================
*/

extern	int			slinex,slinewidth;
extern	unsigned	far *linecmds;
extern	long		linescale;
extern	unsigned	maskword;

byte	mask1,mask2,mask3;


// ScaleLine is in WL_SC_A.ASM: it uses BP as a general register


/*
=======================
=
= ScaleShape
=
= Draws a compiled shape at [scale] pixels high
=
= each vertical line of the shape has a pointer to segment data:
= 	end of segment pixel*2 (0 terminates line) used to patch rtl in scaler
= 	top of virtual line with segment in proper place
=	start of segment pixel*2, used to jsl into compiled scaler
=	<repeat>
=
= Setup for call
= --------------
= GC_MODE			read mode 1, write mode 2
= GC_COLORDONTCARE  set to 0, so all reads from video memory return 0xff
= GC_INDEX			pointing at GC_BITMASK
=
=======================
*/

static	long		longtemp;


// WL_SC_A.ASM: the column walk of ScaleShape (simple = 0) or
// SimpleScaleShape (simple = 1) with ScaleLine's drawing, for shapes with leftpix >= 1
void __cdecl ScaleShapeA (int xcenter, unsigned shapeseg, unsigned height,
	unsigned scalerseg, int simple);

//
// SP3C: ScaleShape's head (PM_GetSpritePage, the scale checks, the
// scaler, the call of ScaleShapeA) is SP3DrawVis's, in WL_SC_A.ASM. What stays in C is the
// rest, for a shape with leftpix 0 (none in WL6): the same loops, from the shape and the
// scaler that the assembly fetched.
//
void SP3ScaleShapeC (int xcenter, unsigned shapeseg, unsigned height, unsigned compseg)
{
	t_compshape	far *shape;
	t_compscale far *comptable;
	unsigned	scale,srcx,stopx,tempx;
	int			t;
	unsigned	far *cmdptr;
	boolean		leftvis,rightvis;


	shape = MEMPTR(shapeseg);
	scale = height>>3;
	comptable = MEMPTR(compseg);

	if (shape->leftpix)		// (leftpix 0: srcx wraps below; no WL6 sprite has it)
	{
		ScaleShapeA (xcenter,FP_SEG(shape),height,FP_SEG(comptable),0);
		return;
	}

	*(((unsigned *)&linescale)+1)=FP_SEG(comptable);	// seg of far call
	*(((unsigned *)&linecmds)+1)=FP_SEG(shape);		// seg of shape

//
// scale to the left (from pixel 31 to shape->leftpix)
//
	srcx = 32;
	slinex = xcenter;
	stopx = shape->leftpix;
	cmdptr = &shape->dataofs[31-stopx];

	while ( --srcx >=stopx && slinex>0)
	{
		FP_OFF_W(linecmds) = *cmdptr--;
		if ( !(slinewidth = comptable->width[srcx]) )
			continue;

		if (slinewidth == 1)
		{
			slinex--;
			if (slinex<viewwidth)
			{
				if (wallheight[slinex] >= height)
					continue;		// obscured by closer wall
				ScaleLine ();
			}
			continue;
		}

		//
		// handle multi pixel lines
		//
		if (slinex>viewwidth)
		{
			slinex -= slinewidth;
			slinewidth = viewwidth-slinex;
			if (slinewidth<1)
				continue;		// still off the right side
		}
		else
		{
			if (slinewidth>slinex)
				slinewidth = slinex;
			slinex -= slinewidth;
		}


		leftvis = (wallheight[slinex] < height);
		rightvis = (wallheight[slinex+slinewidth-1] < height);

		if (leftvis)
		{
			if (rightvis)
				ScaleLine ();
			else
			{
				while (wallheight[slinex+slinewidth-1] >= height)
					slinewidth--;
				ScaleLine ();
			}
		}
		else
		{
			if (!rightvis)
				continue;		// totally obscured

			while (wallheight[slinex] >= height)
			{
				slinex++;
				slinewidth--;
			}
			ScaleLine ();
			break;			// the rest of the shape is gone
		}
	}


//
// scale to the right
//
	slinex = xcenter;
	stopx = shape->rightpix;
	if (shape->leftpix<31)
	{
		srcx = 31;
		cmdptr = &shape->dataofs[32-shape->leftpix];
	}
	else
	{
		srcx = shape->leftpix-1;
		cmdptr = &shape->dataofs[0];
	}
	slinewidth = 0;

	while ( ++srcx <= stopx && (slinex+=slinewidth)<viewwidth)
	{
		FP_OFF_W(linecmds) = *cmdptr++;
		if ( !(slinewidth = comptable->width[srcx]) )
			continue;

		if (slinewidth == 1)
		{
			if (slinex>=0 && wallheight[slinex] < height)
			{
				ScaleLine ();
			}
			continue;
		}

		//
		// handle multi pixel lines
		//
		if (slinex<0)
		{
			if (slinewidth <= -slinex)
				continue;		// still off the left edge

			slinewidth += slinex;
			slinex = 0;
		}
		else
		{
			if (slinex + slinewidth > viewwidth)
				slinewidth = viewwidth-slinex;
		}


		leftvis = (wallheight[slinex] < height);
		rightvis = (wallheight[slinex+slinewidth-1] < height);

		if (leftvis)
		{
			if (rightvis)
			{
				ScaleLine ();
			}
			else
			{
				while (wallheight[slinex+slinewidth-1] >= height)
					slinewidth--;
				ScaleLine ();
				break;			// the rest of the shape is gone
			}
		}
		else
		{
			if (rightvis)
			{
				while (wallheight[slinex] >= height)
				{
					slinex++;
					slinewidth--;
				}
				ScaleLine ();
			}
			else
				continue;		// totally obscured
		}
	}
}



/*
=======================
=
= SimpleScaleShape
=
= NO CLIPPING, height in pixels
=
= Draws a compiled shape at [scale] pixels high
=
= each vertical line of the shape has a pointer to segment data:
= 	end of segment pixel*2 (0 terminates line) used to patch rtl in scaler
= 	top of virtual line with segment in proper place
=	start of segment pixel*2, used to jsl into compiled scaler
=	<repeat>
=
= Setup for call
= --------------
= GC_MODE			read mode 1, write mode 2
= GC_COLORDONTCARE  set to 0, so all reads from video memory return 0xff
= GC_INDEX			pointing at GC_BITMASK
=
=======================
*/

void SimpleScaleShape (int xcenter, int shapenum, unsigned height)
{
	t_compshape	far *shape;
	t_compscale far *comptable;
	unsigned	scale,srcx,stopx,tempx;
	int			t;
	unsigned	far *cmdptr;
	boolean		leftvis,rightvis;


	shape = MEMPTR(PM_GetSpritePage (shapenum));

	scale = height>>1;
	comptable = MEMPTR(scaledirectory[scale]);

	if (shape->leftpix)
	{
		ScaleShapeA (xcenter,FP_SEG(shape),height,FP_SEG(comptable),1);
		return;
	}

	*(((unsigned *)&linescale)+1)=FP_SEG(comptable);	// seg of far call
	*(((unsigned *)&linecmds)+1)=FP_SEG(shape);		// seg of shape

//
// scale to the left (from pixel 31 to shape->leftpix)
//
	srcx = 32;
	slinex = xcenter;
	stopx = shape->leftpix;
	cmdptr = &shape->dataofs[31-stopx];

	while ( --srcx >=stopx )
	{
		FP_OFF_W(linecmds) = *cmdptr--;
		if ( !(slinewidth = comptable->width[srcx]) )
			continue;

		slinex -= slinewidth;
		ScaleLine ();
	}


//
// scale to the right
//
	slinex = xcenter;
	stopx = shape->rightpix;
	if (shape->leftpix<31)
	{
		srcx = 31;
		cmdptr = &shape->dataofs[32-shape->leftpix];
	}
	else
	{
		srcx = shape->leftpix-1;
		cmdptr = &shape->dataofs[0];
	}
	slinewidth = 0;

	while ( ++srcx <= stopx )
	{
		FP_OFF_W(linecmds) = *cmdptr++;
		if ( !(slinewidth = comptable->width[srcx]) )
			continue;

		ScaleLine ();
		slinex+=slinewidth;
	}
}




//
// bit mask tables for drawing scaled strips up to eight pixels wide
//
// down here so the STUPID inline assembler doesn't get confused!
//


byte	mapmasks1[4][8] = {
{1 ,3 ,7 ,15,15,15,15,15},
{2 ,6 ,14,14,14,14,14,14},
{4 ,12,12,12,12,12,12,12},
{8 ,8 ,8 ,8 ,8 ,8 ,8 ,8} };

byte	mapmasks2[4][8] = {
{0 ,0 ,0 ,0 ,1 ,3 ,7 ,15},
{0 ,0 ,0 ,1 ,3 ,7 ,15,15},
{0 ,0 ,1 ,3 ,7 ,15,15,15},
{0 ,1 ,3 ,7 ,15,15,15,15} };

byte	mapmasks3[4][8] = {
{0 ,0 ,0 ,0 ,0 ,0 ,0 ,0},
{0 ,0 ,0 ,0 ,0 ,0 ,0 ,1},
{0 ,0 ,0 ,0 ,0 ,0 ,1 ,3},
{0 ,0 ,0 ,0 ,0 ,1 ,3 ,7} };


unsigned	wordmasks[8][8] = {
{0x0080,0x00c0,0x00e0,0x00f0,0x00f8,0x00fc,0x00fe,0x00ff},
{0x0040,0x0060,0x0070,0x0078,0x007c,0x007e,0x007f,0x807f},
{0x0020,0x0030,0x0038,0x003c,0x003e,0x003f,0x803f,0xc03f},
{0x0010,0x0018,0x001c,0x001e,0x001f,0x801f,0xc01f,0xe01f},
{0x0008,0x000c,0x000e,0x000f,0x800f,0xc00f,0xe00f,0xf00f},
{0x0004,0x0006,0x0007,0x8007,0xc007,0xe007,0xf007,0xf807},
{0x0002,0x0003,0x8003,0xc003,0xe003,0xf003,0xf803,0xfc03},
{0x0001,0x8001,0xc001,0xe001,0xf001,0xf801,0xfc01,0xfe01} };

int			slinex,slinewidth;
unsigned	far *linecmds;
long		linescale;
unsigned	maskword;

