// SLIM.H
//
// SLIM: a smaller EXE. These go:
//   - the signon screen: the linked-in 320x200 picture (SIGNON.ASM's 64,000 bytes), the
//     detection display drawn on it (IntroScreen) and FinishSignon's "Press a key" wait. The
//     detection itself (EMS, XMS, mouse, joysticks, sound devices) runs as before. In its place
//     the game prints one line in the text mode DOS left ("Wolfenstein 3D (V20) - loading...",
//     with SPEAR "Spear of Destiny (V20) - loading..."), and sets the VGA mode and the palette as
//     SignonScreen did, but as late as it can: just before the first step that needs VGA (the
//     latches; DoJukebox when M is held), and draws the same line there (STARTFONT, centred,
//     white) until it erases it just before DemoLoop. Without the picture there is nothing to
//     hand back to the memory manager: the EXE image is 64,000 bytes smaller, so DOS's free block
//     (the far heap) is that much larger;
//     With SPEAR: Spear's FinishSignon only waited 3 seconds
//     on the picture, so SL_FinishSignon only erases the VGA line (no wait, no window or font
//     state: Spear's FinishSignon set none);
//   - the PC-13 screen (PG13): only its first step stays, the fade-out the title fades in from;
//   - with SPEAR, the copy-protection quiz (CopyProtection, WL_INTER.C, and its strings): the
//     game goes from DemoLoop's entry straight to the title;
//   - the boss key (BossKey: F1 in play, a fake "C>" prompt): with SLIM, F1 in play does nothing
//     (CheckKeys's control-panel keys start at F2);
//   - the C library's printf family (printf, puts, sprintf, fprintf and the stdio streams they
//     pull in): each use writes through SLIM.C's small helpers instead, with the same bytes and
//     the same DOS writes (INT 21h AH=40h) as Watcom's text-mode streams make. As Watcom's, a
//     stream mallocs its buffer at its first character: stdout 134 bytes, line-buffered, stderr
//     64 bytes, written at each '\n', when full and at the end of each message. When that malloc
//     fails (a near heap under 134 bytes: a large DOS environment), the stream writes each
//     character at once, for good. Every stream write comes after ShutdownId (Quit, TimeDemo, a
//     DOS critical error), when the memory manager has given the near heap back.
//
// Included by ID_PORT.H, so every module sees it. Each SL_ name below stands on a line that held
// the original call (or was blank): without SLIM it expands to that call, token for token (or to
// nothing), so every other build is unchanged. The code is SLIM.C, included at
// the end of WL_MAIN.C. The dropped functions (SignonScreen, FinishSignon, IntroScreen, PG13,
// BossKey, VL_MungePic, the unused MM_DumpData and, with SPEAR, CopyProtection) are left out
// with #if lines that took the place of blank lines or of their own #if lines.
//
// No near data: DGROUP is full. The strings and the stream state are __far; the
// buffers come from the C near heap, as Watcom's do.

#ifndef __SLIM_H__
#define __SLIM_H__

void SL_LoadingLine (void);				// the one-line text signon, in the text mode
void SL_VgaMode (int line);				// SignonScreen's VGA set-up, once, without the picture
										// (line: and the loading line in VGA)
void SL_FinishSignon (void);			// FinishSignon's leftovers (window, print position, colours)
void SL_Put (int h, char c);			// a character to stream h (1 stdout, 2 stderr): fputc
void SL_Str (int h, const char __far *s);	// a string to stream h
void SL_Flush (int h);					// write what stream h holds
void SL_TimeDemoLine (unsigned demo, unsigned long frames, unsigned long tics,
	unsigned long whole, unsigned long frac);	// "demo %d: frames %lu, tics %lu, fps %lu.%02lu\n"
void SL_Hex4 (char *buf, unsigned v);	// sprintf (buf,"0x%04x",v)
void SL_TPathMsg (char *buf, unsigned x, unsigned y, unsigned dir);
										// sprintf (buf,"T_Path hit a wall at %u,%u, dir %u",..)

// a string literal of the call site, as far data
#define SL_LIT(fn,lit)		do { static const char __far sl_s_[] = lit; fn; } while (0)

#define SL_SIGNONSCREEN()			SL_LoadingLine ()
#define SL_VGAMODE					SL_VgaMode (1);
#define SL_DOJUKEBOX()				(SL_VgaMode (0), DoJukebox ())
#define SL_INTROSCREEN()			((void)0)
#define SL_FINISHSIGNON()			SL_FinishSignon ()
#define SL_PG13()					VL_FadeOut (0,255,0,0,0,30)
#define SL_COPYPROTECTION()			((void)0)
#define SL_BOSSKEY()				((void)0)
#define SL_FKEY1					sc_F2
#define SL_PRINTF_TD(f,i,fr,ti,w,c)	SL_TimeDemoLine ((i),(fr),(ti),(w),(c))
#define SL_PUTS(s)					(SL_Str (1,(s)), SL_Put (1,'\n'))
#define SL_EXIT(n)					(SL_Flush (1), exit (n))
#define SL_FPRINTF_TE(fp,f,s)		SL_LIT ((SL_Str (2,sl_s_), SL_Str (2,(s)), SL_Put (2,'\n'), \
										SL_Flush (2)),"Terminal Error: ")
#define SL_FPRINTF_TED(fp,lit)		SL_LIT ((SL_Str (2,sl_s_), SL_Flush (2)),lit)
#define SL_SPRINTF_HEX4(b,f,v)		SL_Hex4 ((b),(v))
#define SL_SPRINTF_TPATH(b,f,x,y,d)	SL_TPathMsg ((b),(x),(y),(d))

#endif
