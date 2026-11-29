// NODMA.C
//
// NODMA (NODMA.H has the what and why): the C side. Included at the end of ID_SD.C, so it sees
// ID_SD.C's statics (t53ISR, TimerRate, sbLocation). The ISRs, the switch-in and the stop are in
// ID_SD_A.ASM (NODMA.INC), their state in its code segment. No near data.

unsigned char __far		nd_on;				// 1: NODMA on the command line
static unsigned char __far	nd_61;			// port 61h bit 0 (counter 2's gate) as found
static unsigned char __far	nd_61set;		// 1: counter 2 and its gate were changed (ND_Shut puts them back)

static const char __far	nd_key[] = "nodma";

// ID_SD_A.ASM (NODMA.INC): NDt0 and NDi0, the ISRs (a segment playing, none); NDSwitchIn, the
// switch-in; NDStop, a stop (interrupts off inside); the state, in its code segment
extern	void __interrupt __far	NDt0(void);
extern	void __interrupt __far	NDi0(void);
#pragma aux NDt0 "_*";
#pragma aux NDi0 "_*";
extern	void __cdecl	NDSwitchIn(word grid);
extern	void __cdecl	NDStop(int off);
extern	void __cdecl	NDQuiet(void);
extern	volatile byte __far * volatile __far	nd_rptr;	// the segment ND_Play gives
extern	volatile word __far	nd_rend;		// and the offset where it ends
extern	volatile byte __far	nd_ready;		// 1: nd_rptr / nd_rend wait to be played
extern	word __far			nd_port;		// the DSP's command/data port
extern	volatile word __far	nd_div;			// the clock's counts a grid tick
extern	isr_t __far			nd_host;		// the ISR that does a grid tick's work
extern	isr_t __far			nd_final;		// the ISR the switch-out puts back
extern	volatile byte __far	nd_leave;		// 1: no more samples: switch out at the next grid tick
extern	volatile byte __far	nd_inst;		// 1: NDt0 / NDi0 have the timer
extern	byte __far			nd_c2;			// 1: counter 2 is the clock
extern	volatile byte __far	nd_first;		// 1: the switch-out's first period runs (NDfirst)

//
// SD_Startup calls this before it programs the timer. NODMA is one word, read as id's parameters
// are (US_CheckParm: the characters before the first letter skipped, the letters compared without
// case), but whole: /NODMA, -nodma, NODMA.
//
void ND_Parse (void)
{
	int		i;
	char	*parm;

	for (i = 1;i < _argc;i++)
	{
		parm = _argv[i];
		while (*parm && !isalpha(*parm))
			parm++;
		if (!_fstrnicmp (parm,nd_key,5) && !parm[5])
			nd_on = 1;
	}
}

//
// The ISR that does a grid tick's work for the timer SDL_SetTimerSpeed chose (0: none, NDt0 does
// not take the timer over), and that tick's PIT counts
//
static isr_t ND_Host (isr_t isr,word *grid)
{
	if (isr == T53t0 || isr == LGt0FastNoSS)
	{
		*grid = 1192030 / (TickBase * 10);			// 1702: T53's grid, id's 700 Hz
		return(LGt0FastNoSS);
	}
	if (isr == SDL_t0SlowAsmService)
	{
		*grid = 1192030 / (TickBase * 2);			// 8514: id's 140 Hz
		return(isr);
	}
	if (isr == T53St0)
	{
		*grid = (1192030 / (TickBase * 2)) * 2;		// 17028: T53S's 70 Hz
		return(isr);
	}
	return(0);
}

//
// SDL_SetTimerSpeed, before it changes the timer: while NDt0 has it, NDt0 keeps it (1). A new
// timer choice during a sound (the menu's music setting) becomes NDt0's host and the switch-out's
// timer, its first tick at the old timer's next one. A choice NDt0 cannot host gives the timer
// up at once (0), and SDL_SetTimerSpeed then installs it as for any change of timer.
//
static int ND_Owns (word rate,isr_t isr)
{
	unsigned	flags;
	isr_t		host;
	word		grid;
	int			own = 0;

	if (!nd_inst)
	{
		if ((isr != t53ISR) || (rate != TimerRate))
			nd_first = 0;			// SDL_SetTimerSpeed reprograms the timer (and NDfirst's vector)
		return(0);
	}
	host = ND_Host(isr,&grid);
	flags = SDL_PushfCli();
	if (nd_inst)
	{
		own = 1;
		if ((isr != t53ISR) || (rate != TimerRate))
		{
			if (host && (DigiMode == sds_SoundBlaster))
			{
				nd_host = host;
				nd_final = isr;
				nd_div = grid;
				TimerDivisor = grid;
				t53ISR = isr;
				TimerRate = rate;
			}
			else
			{
				NDStop(1);					// (the vector and the PIT: SDL_SetTimerSpeed, now)
				t53ISR = 0;
				TimerRate = 0;
				own = 0;
			}
		}
	}
	SDL_Popf(flags);
	return(own);
}

//
// SDL_SetTimerSpeed, after it set the timer: a segment waits for NDt0 (ND_Play) and the timer is
// one NDt0 can host: NDi0 takes it over, on that timer's grid, and starts the segment
//
static void ND_Start (word rate,isr_t isr)
{
	isr_t	host;
	word	grid;

	(void)rate;
	if (!nd_on || nd_inst || !nd_ready || (DigiMode != sds_SoundBlaster) || (isr != t53ISR))
		return;
	host = ND_Host(isr,&grid);
	if (!host)
		return;
	nd_host = host;
	nd_final = isr;
	nd_port = sbLocation + sbWriteCmd;
	nd_c2 = (SoundMode != sdm_PC);			// PC speaker effects play their tones on counter 2
	if (nd_c2 && !nd_61set)
	{
		nd_61 = inportb(0x61) & 1;
		nd_61set = 1;
	}
	NDSwitchIn(grid);
}

//
// SDL_SetTimer0 while NODMA is on: the same count and TimerDivisor, in mode 2 (34h) instead of 3, so a
// switch-in can read the count left (in mode 3 it counts down by 2, twice a period). The shutdown's
// SDL_SetTimer0(0) stays id's (mode 3, 65,536).
//
static int ND_SetTimer0 (word speed)
{
	if (!nd_on || !speed)
		return(0);
	outportb(0x43,0x34);
	outportb(0x40,speed);
	outportb(0x40,speed >> 8);
	if (TimerDivisor == (1192030 / (TickBase * 100)))	// (id's kludge for digitized PC sounds)
		TimerDivisor = (1192030 / (TickBase * 10));
	else
		TimerDivisor = speed;
	return(1);
}

//
// SDL_PlayDigiSegment: a segment for NDt0 (from the main line, or from NDt0 itself through
// SDL_DigitizedDone at a segment's end, which then plays it next). From the main line,
// SD_PlayDigitized's SD_Poll then lets NDi0 take the timer over (or NDi0 has it), and NDi0 starts
// the segment at its next interrupt.
//
static void ND_Play (byte huge *data,longword len)
{
	unsigned	flags = SDL_PushfCli();

	nd_rptr = (volatile byte far *)SDL_HugeNorm(data);
	nd_rend = FP_OFF(nd_rptr) + (word)len;
	nd_ready = 1;
	nd_leave = 0;
	SDL_Popf(flags);
}

//
// SD_StopDigitized: no more samples (the DSP's pending 10h gets its byte); NDt0 gives the timer
// back at the next grid tick
//
static void ND_Stop (void)
{
	NDStop(0);
}

//
// SDL_ShutSB (SD_Shutdown, which puts id's PIT mode and INT 08h back next): no more samples,
// NDt0 off, and counter 2 and its gate as the game found them (counter 2 in mode 3 with the
// BIOS beep's count, 1193: an 8253 cannot be read back, and every user of counter 2 programs it
// before it sounds)
//
static void ND_Shut (void)
{
	unsigned	flags;

	if (!nd_on)
		return;
	flags = SDL_PushfCli();
	NDQuiet();						// (INT 08h acknowledges only, until SD_Shutdown's reset)
	NDStop(1);
	nd_c2 = 0;
	if (nd_61set)
	{
		outportb(0x43,0xb6);
		outportb(0x42,1193 & 0xff);
		outportb(0x42,1193 >> 8);
		outportb(0x61,(inportb(0x61) & ~1) | nd_61);
		nd_61set = 0;
	}
	SDL_Popf(flags);
}
