// SLIM.C
//
// SLIM (SLIM.H has the what and why): the signon as one line of text (on the text screen, then in
// the VGA picture until DemoLoop) and the VGA set-up without the picture, and the text output
// without the C library's printf family. Included at the end of WL_MAIN.C when SLIM is defined.
// Everything static here is __far (its own segment, not DGROUP), the strings too.

#if !defined(SPEAR) && !defined(GOODTIMES)
#error SLIM: in this version F1 is the help key, not the boss key (SL_FKEY1, SLIM.H)
#endif

// INT 21h AH=40h: write len bytes at buf to handle
void SL_DosWrite (int handle, const char __far *buf, unsigned len);
#pragma aux SL_DosWrite =					\
	"push ds"								\
	"mov ds,dx"								\
	"mov dx,ax"								\
	"mov ah,0x40"							\
	"int 0x21"								\
	"pop ds"								\
	__parm [__bx] [__dx __ax] [__cx] __modify [__ax __bx __cx __dx];

//===========================================================================
// the signon

// the loading line: the text screen's, and the VGA picture's (where its CR LF draws nothing)
static const char __far	sl_line[] =
#ifdef SPEAR
	"Spear of Destiny (V20) - loading...\r\n";
#else
	"Wolfenstein 3D (V20) - loading...\r\n";
#endif

//
// SignonScreen's place: one line on the text screen DOS left. The VGA mode waits for
// SL_VgaMode, so the line stays up through the steps that do not need VGA (the memory manager,
// the detection, the file headers, the config, the font). A direct DOS write to stdout, not the
// stream: its buffer would come from the near heap, which MM_Startup has yet to measure.
//
void SL_LoadingLine (void)
{
	SL_DosWrite (1,sl_line,sizeof (sl_line)-1);
}

//
// The loading line in the VGA picture, in colour c: STARTFONT
// (font 0, cached and locked before the mode set: no memory manager call), centred on the
// 320x200 screen of page 0, the page shown (bufferofs and the CRTC start are 0 until DemoLoop).
// VW_DrawPropString writes only the glyphs' pixels, with write mode 0 and the map mask, reads no
// video memory and marks no update block. The CR LF goes with it: the font's characters below
// 32 are 0 pixels wide in both data sets (1.4 and the older one), so they neither draw nor
// measure (and the erase draws exactly what the draw drew whatever their width). Every global
// it changes (px, the map mask, bufferwidth, bufferheight) or this sets (py, fontnumber,
// fontcolor) is put back; the map mask goes back to 15 with the sequencer index at it, as both
// VL_SetVGAPlaneMode and LoadLatchMem leave them.
//
extern int	bufferwidth,bufferheight;	// ID_VH.C
void VW_DrawPropString (char far *string);

static void SL_VgaLine (byte c)
{
	int		opx,opy,ofont,obw,obh;
	byte	ocolor;
	word	w,h;

	opx = px;
	opy = py;
	ofont = fontnumber;
	ocolor = fontcolor;
	obw = bufferwidth;
	obh = bufferheight;
	fontnumber = 0;
	VW_MeasurePropString ((char far *)sl_line,&w,&h);
	px = (320-w)/2;
	py = (200-h)/2;
	fontcolor = c;
	VW_DrawPropString ((char far *)sl_line);
	VGAMAPMASK(15);
	px = opx;
	py = opy;
	fontnumber = ofont;
	fontcolor = ocolor;
	bufferwidth = obw;
	bufferheight = obh;
}

//
// SignonScreen without the picture: the VGA mode, the palette test and the game palette, once,
// just before the first step that needs VGA: LoadLatchMem's latches (or DoJukebox's menu, when M
// is held). Nothing between SignonScreen's place and here touches the VGA (no port, no video
// memory, no INT 10h but VL_VideoID's AX=1A00h, which does not depend on the mode), so the VGA,
// its memory and the DAC are as they were. The picture's 64,000 bytes are not in the EXE, so
// nothing is reclaimed (MML_UseSpace): the far heap that MM_Startup took from DOS is that much
// larger already.
//
// line (the call before LoadLatchMem): the loading line again, in white on the black screen, up
// until SL_FinishSignon erases it, just before DemoLoop. Not when DoJukebox set the mode (its
// menu is on the screen, faded out) and not with "virtual" (no FinishSignon: nothing would
// erase it).
//
static char __far	sl_vga;				// 1: the mode is set; 2: and the loading line is drawn

void SL_VgaMode (int line)
{
	if (sl_vga)
		return;
	sl_vga = 1;
	VL_SetVGAPlaneMode ();
	VL_TestPaletteSet ();
	VL_SetPalette (&gamepal);
	if (line && !virtualreality)
	{
		sl_vga = 2;
		SL_VgaLine (15);
	}
}

//
// FinishSignon without the screen. It drew "Press a key", waited, then "Working..." at y 190,
// centred in a 320-wide window, and set the font colours to 0 and 15; text drawn later that
// relies on the window, the print position or the colours (CP_NewGame's episode title uses the
// window width it finds) finds them as FinishSignon left them. Nothing is drawn, but the loading
// line is erased: VL_ClearVideo left page 0 at 0 and nothing else writes it before DemoLoop (the
// latches start at FREESTART), so the line drawn again in colour 0 sets the same pixels back to
// 0 in every plane.
//
// SPEAR: Spear's FinishSignon drew nothing and set nothing; it only waited 3 seconds (210
// VBLs, unless NoWait) for the player to look at the picture. Without the picture there is
// nothing to look at: only the erase is left.
//
void SL_FinishSignon (void)
{
#ifndef SPEAR
	static char __far	working[] = "Working...";
	word				w,h;
#endif

	if (sl_vga == 2)
	{
		sl_vga = 1;
		SL_VgaLine (0);
	}
#ifndef SPEAR
	WindowX = 0;
	WindowW = 320;
	VW_MeasurePropString (working,&w,&h);	// US_CPrintLine, then VWB_DrawPropString's px
	px = WindowX + ((WindowW - w) / 2) + w;
	py = 190;
	PrintY = 190 + h;
	SETFONTCOLOR(0,15);
#endif
}

//===========================================================================
// text output: Watcom's text-mode streams without the stdio library

// The two streams: [0] stdout (handle 1), [1] stderr (handle 2). As Watcom's __ioalloc, a stream
// gets its buffer from malloc at its first character: stdout 134 bytes (a console: line-buffered),
// stderr 64 (Watcom's fprintf writes it at each '\n', when full and at the end of the call:
// SL_Flush (2) after each message). Every write comes after ShutdownId (Quit, TimeDemo, a DOS
// critical error), when the memory manager has freed the near heap; while it holds it (in play)
// nothing writes (the boss key, the one writer there, is gone). When malloc fails all the same
// (a near heap under 134 bytes: a large DOS environment), the stream is unbuffered for good, as
// Watcom's: a one-byte buffer, one DOS write per character.
typedef struct
{
	char __far	*buf;
	unsigned	cnt,size;				// size 0: no buffer yet
	char		one;					// an unbuffered stream's buffer
} slstream;

static slstream __far	sl[2];

void SL_Flush (int h)
{
	slstream __far	*st = &sl[h-1];

	if (st->cnt)
		SL_DosWrite (h,st->buf,st->cnt);
	st->cnt = 0;
}

// one byte into stream h; a full buffer is written
static void SL_Byte (int h, char c)
{
	slstream __far	*st = &sl[h-1];
	char			*p;

	if (!st->size)
	{
		st->size = h == 1 ? 134 : 64;
		p = malloc (st->size);
		if (p)
			st->buf = p;
		else
		{
			st->buf = &st->one;
			st->size = 1;
		}
	}
	st->buf[st->cnt++] = c;
	if (st->cnt >= st->size)
		SL_Flush (h);
}

// fputc to a text stream: '\n' goes out as CR LF; a '\n' or a full buffer writes it
void SL_Put (int h, char c)
{
	if (c == '\n')
		SL_Byte (h,'\r');
	SL_Byte (h,c);
	if (c == '\n')
		SL_Flush (h);
}

void SL_Str (int h, const char __far *s)
{
	while (*s)
		SL_Put (h,*s++);
}

// a far string, then v in decimal, to stdout
static void SL_OutUL (const char __far *s, unsigned long v)
{
	char	num[12];

	SL_Str (1,s);
	SL_Str (1,ultoa (v,num,10));
}

//
// TimeDemo's line: "demo %d: frames %lu, tics %lu, fps %lu.%02lu\n" (demo is 0..3)
//
void SL_TimeDemoLine (unsigned demo, unsigned long frames, unsigned long tics,
	unsigned long whole, unsigned long frac)
{
	SL_LIT (SL_OutUL (sl_s_,demo),"demo ");
	SL_LIT (SL_OutUL (sl_s_,frames),": frames ");
	SL_LIT (SL_OutUL (sl_s_,tics),", tics ");
	SL_LIT (SL_OutUL (sl_s_,whole),", fps ");
	SL_Put (1,'.');
	if (frac < 10)
		SL_Put (1,'0');
	SL_LIT (SL_OutUL (sl_s_,frac),"");
	SL_Put (1,'\n');
}

//===========================================================================
// sprintf's two uses

static char *SL_Cat (char *p, const char __far *s)
{
	while ((*p = *s++) != 0)
		p++;
	return p;
}

static char *SL_CatU (char *p, unsigned v)
{
	utoa (v,p,10);
	return p + strlen (p);
}

//
// WL_DEBUG.C's page address: "0x%04x"
//
void SL_Hex4 (char *buf, unsigned v)
{
	int		i,d;

	buf[0] = '0';
	buf[1] = 'x';
	for (i=5;i>=2;i--)
	{
		d = v & 15;
		buf[i] = d < 10 ? '0'+d : 'a'+d-10;
		v >>= 4;
	}
	buf[6] = 0;
}

//
// WL_ACT2.C's T_Path error: "T_Path hit a wall at %u,%u, dir %u"
//
void SL_TPathMsg (char *buf, unsigned x, unsigned y, unsigned dir)
{
	char	*p;

	SL_LIT (p = SL_Cat (buf,sl_s_),"T_Path hit a wall at ");
	p = SL_CatU (p,x);
	SL_LIT (p = SL_Cat (p,sl_s_),",");
	p = SL_CatU (p,y);
	SL_LIT (p = SL_Cat (p,sl_s_),", dir ");
	SL_CatU (p,dir);
}
