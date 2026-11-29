// NODMA.H
//
// NODMA: the Sound Blaster's digitized sounds without DMA. On some machines a DMA cycle that an
// ISA card requests and that lands during a CPU access to the VGA is answered by the VGA too: on
// the NuXT it spoils latch copies (grey dashes in the status bar) and the card's samples (noise).
// `NODMA` on the command line (any prefix the id parameters skip: /NODMA, -nodma) plays them
// through the DSP's direct DAC mode instead (command 10h and the sample), one sample per timer
// interrupt: no DMA channel, no Sound Blaster IRQ. Without the word nothing changes (DMA, as the
// original).
//
// The timer. Only while a digitized sound plays, PIT counter 0 runs in mode 2 at NDP counts a
// sample (169: 7,060 Hz; the DSP's DMA rate is 7,042 Hz, time constant 114) and INT 08h is NDt0
// (ID_SD_A.ASM), which sends a sample and counts down to the next grid tick. The grid is the timer
// the game runs otherwise (T53's 700 Hz ticks with AdLib music, id's 140 Hz ISR with music off,
// T53S's 70 Hz with every sound off), kept on PIT counter 2 as a free-running clock: at each grid
// tick NDt0 jumps to that timer's ISR (the "host": id's 700 Hz ISR for T53, the others themselves),
// which does the tick's work as it always does (effects, TimeCount, music, the BIOS clock) and
// returns from the interrupt. A sample interrupt lost behind a long interrupts-off stretch (the
// wall scalers' S2A posts, 290 us, are longer than a sample) delays the sound, never the grid.
// Going in and out keeps the grid's phase: the switch-in reads counter 0 and counter 2 together,
// the switch-out (by NDt0 at a grid tick, once the sound is over) programs counter 0 to end its
// first period at the next grid tick. With PC speaker effects (counter 2 is their tone) the grid
// is counted from the sample interrupts instead: exact unless an interrupt is lost.
//
// Included by ID_SD.C (only it uses these names); the code is NODMA.C, included at the end of
// ID_SD.C, and the ISRs in ID_SD_A.ASM (NODMA.INC). Each ND_ name stands on a line of id's ID_SD.C.
// No near data: the state is in the code segment (ID_SD_A.ASM) and in __far variables (DGROUP is
// full).

#ifndef __NODMA_H__
#define __NODMA_H__

extern unsigned char __far	nd_on;			// 1: NODMA was given on the command line

void ND_Parse (void);						// the command line -> nd_on
static int ND_Owns (word rate, isr_t isr);	// NDt0 has the timer: keep it (1) or give it up (0)
static void ND_Start (word rate, isr_t isr);	// a sample waits: NDt0 takes the timer over
static void ND_Play (byte huge *data, longword len);	// a segment of samples for NDt0
static void ND_Stop (void);					// no more samples
static void ND_Shut (void);					// SDL_ShutSB: and counter 2 / port 61h as found
static int ND_SetTimer0 (word speed);		// SDL_SetTimer0 in mode 2 (1), or not NODMA's (0)

// SDL_SetTimer0: mode 2 instead of 3 while NODMA is on (the switch-in reads the count back);
// the shutdown's (speed 0) stays id's mode 3
#define ND_SETTIMER0(s)		if (ND_SetTimer0 (s)) { SDL_Popf(flags); return; }
#define ND_PARSE()			ND_Parse ();
#define ND_OWNS(r,i)		if (ND_Owns ((r),(i))) return;
#define ND_START(r,i)		ND_Start ((r),(i));
#define ND_SBPLAY(d,l)		(nd_on? ND_Play ((d),(l)) : SDL_SBPlaySample ((d),(l)))
#define ND_SBSTOP()			(nd_on? ND_Stop () : SDL_SBStopSample ())
#define ND_SBSHUT()			(ND_Shut (), SDL_SBStopSample ())

#endif
