;
;	ID_SD_A.ASM
;	Id Sound Manager assembly stuff
;
; NASM version of id's TASM source (.286C, IDEAL, MODEL MEDIUM,C, JUMPS): the same instructions,
; in the same order, laid out as TASM laid them out (see JCCF/JCCFL/JMPF below). Only 186-level
; instructions are used (PUSHA/POPA, PUSH imm, ENTER/LEAVE), as in the original.
;
; Exports: _SDL_SetDS, _SDL_IndicatePC (far, cdecl), and the timer 0 ISRs
; _SDL_t0ExtremeAsmService, _SDL_t0FastAsmService, _SDL_t0SlowAsmService (entered through the
; interrupt vector, end in IRET; C: void __interrupt __far X(void) with #pragma aux X "_*").
; Imports: _SDL_DigitizedDone (far void __cdecl (void)), _alOut (far void __cdecl (byte,byte)),
; and the ID_SD.C globals below.

	cpu	186


	%include "ID_SD.EQU"

%define DEBUG	0

; TASM's JUMPS: it assembled a forward conditional jump as a short jcc followed by three NOPs
; (executed when the jump is not taken), or, when the target turned out to be out of range, as
; the inverse jcc over a near jmp. A forward unconditional jmp that came out short is EB xx 90.
; These macros reproduce those bytes, so the ISRs run the same instruction stream.
%macro JCCF 2
	j%1	short %2
	nop
	nop
	nop
%endmacro
%macro JCCFL 2
	j%-1	short %%skip
	jmp	near %2
%%skip:
%endmacro
%macro JMPF 1
	jmp	short %1
	nop
%endmacro

;============================================================================

segment _DATA public class=DATA align=2
group DGROUP _DATA

	extern	_sqActive		;WORD
	extern	_ssSample		;DWORD
	extern	_ssLengthLeft	;WORD
	extern	_ssControl		;WORD
	extern	_ssStatus		;WORD
	extern	_ssData			;WORD
	extern	_ssOn			;BYTE
	extern	_ssOff			;BYTE

	extern	_pcSound		;DWORD
	extern	_pcLengthLeft	;WORD
	extern	_pcLastSample	;BYTE
	extern	_pcSoundLookup	;WORD

	extern	_alSound		;DWORD
	extern	_alBlock		;WORD
	extern	_alLengthLeft	;WORD
	extern	_alTimeCount	;DWORD

	extern	_sqHack			;DWORD
	extern	_sqHackPtr		;DWORD
	extern	_sqHackLen		;WORD
	extern	_sqHackSeqLen	;WORD
	extern	_sqHackTime		;DWORD

	extern	_HackCount		;WORD
	extern	_TimeCount		;WORD
	extern	_LocalTime		;WORD

	extern	_TimerCount		;WORD
	extern	_TimerDivisor	;WORD
	extern	_t0OldService	;DWORD

	extern	_SoundMode		;WORD
	extern	_DigiMode		;WORD

	extern	_SoundNumber	;WORD
	extern	_SoundPriority	;WORD
	extern	_sqWait			;WORD: 700 Hz ticks until the next music event (ID_SD.C)

count_time	dw	0
count_fx	dw	0
fxdown		db	5			; T50: count_fx as a down counter (effects every 5th 700 Hz tick)

pcdtab	db	00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b
		db	00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b
		db	00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b
		db	00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b
		db	00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b
		db	00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b
		db	00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b
		db	00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b,00b
		db	10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b
		db	10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b
		db	10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b
		db	10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b
		db	10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b
		db	10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b
		db	10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b
		db	10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b,10b


;============================================================================

segment ID_SD_A_TEXT public class=CODE align=1

	extern	_SDL_DigitizedDone	;FAR
	extern	_alOut				;FAR

MyDS	dw	0

pcindicate	dw	0
extreme		dw	0

global	_SDL_SetDS
_SDL_SetDS:						; PROC SDL_SetDS

	mov	ax,ds
	mov	[cs:MyDS],ds
	retf

;
;	COMMONSTART
;	Macro used for common prefix code
;
%macro	COMMONSTART 0
%if DEBUG
	push dx
	push ax
	mov	dx,STATUS_REGISTER_1
	in	al,dx
	mov	dx,ATR_INDEX
	mov	al,ATR_OVERSCAN
	out	dx,al
	mov	al,4	; red
	out	dx,al
%endif

	push ds
	push ax

	mov	ds,[cs:MyDS]
	inc	word [_HackCount]
%endmacro

;
;	CALL alOut C,reg,val (TASM's extended CALL: push right to left, call, pop the arguments)
;
%macro	CALL_alOut 2
	push	%2
	push	%1
	call	far _alOut
	add	sp,4
%endmacro

;
;	OPLOUT (T50)
;	Write AH to OPL register AL, inline, with the waits the YM3812 asks for and no more.
;	Yamaha YM3812 Application Manual, section 2-4 "Bus Control", table 2-2: 12 master clock
;	cycles after an address write, 84 after a data write (3.58 MHz: 3.35 us and 23.47 us).
;	On the NuXT one IN costs 14 clocks at 9.5455 MHz (1.467 us, V20BENCH OPL_IN_388), so
;	3 INs = 42 clocks >= 32 and 16 INs = 224 clocks = 84 x 8/3 exactly; the instructions
;	around them are extra margin. (id's alOut: 6 and 35 INs, J. S. Lee's 1992 figures.)
;	Interrupts must be off (it runs inside the timer ISR). Clobbers AL and DX.
;
%macro	OPLOUT 0
	mov	dx,388h
	out	dx,al
	in	al,dx
	in	al,dx
	in	al,dx
	inc	dx
	mov	al,ah
	out	dx,al
	dec	dx
%rep 16
	in	al,dx
%endrep
%endmacro

;
;	DOFX
;	Macro used to do the sound effects code
;
%macro	DOFX 0
	les	di,[_pcSound]				; PC sound effects
	mov	ax,es
	or	ax,di
	JCCF	z,%%nopc					; nil pointer - no PC sound effect going

	mov	bl,[es:di]					; Get the byte
	inc	word [_pcSound]				; Increment pointer
	cmp	[_pcLastSample],bl			; Is this sample the same as last?
	JCCF	z,%%pcsame					; Yep - don't do anything
	mov	[_pcLastSample],bl			; No, save it for next time

	or	bl,bl
	JCCF	z,%%pcoff					; If 0, turn sounds off
	xor	bh,bh
	shl	bx,1
	mov	bx,[_pcSoundLookup+bx]		; Use byte as index into frequency table

	mov	al,0b6h						; Write to channel 2 (speaker) timer
	out	pcTAccess,al
	mov	al,bl
	out	pcTimer,al					; Low byte
	mov	al,bh
	out	pcTimer,al					; High byte

	in	al,pcSpeaker				; Turn the speaker & gate on
	or	al,3
	out	pcSpeaker,al

	JMPF	%%pcsame

%%pcoff:
	in	al,pcSpeaker  				; Turn the speaker & gate off
	and	al,0fch						; ~3
	out	pcSpeaker,al

%%pcsame:
	dec	word [_pcLengthLeft]		; Decrement length
	JCCF	nz,%%nopc					; If not 0, we're not done with the sound

	mov	ax,0
	mov	[_pcSound],ax				; Zero the pointer
	mov	[_pcSound + 2],ax
	mov	[_SoundNumber],ax    		; Indicate no sound
	mov	[_SoundPriority],ax			;  with no priority

	in	al,pcSpeaker  				; Turn the speaker off
	and	al,0fdh						; ~2
	out	pcSpeaker,al
%%nopc:

	les	di,[_alSound]				; AdLib sound effects
	mov	ax,es
	or	ax,di
	jz	%%noal						; nil pointer - no AdLib effect going

	mov	ah,[es:di]					; the same writes as below, through OPLOUT
	or	ah,ah
	jz	%%aldone
	mov	al,alFreqL
	OPLOUT
	mov	ah,[_alBlock]
%%aldone:
	mov	al,alFreqH
	OPLOUT
	inc	word [_alSound]
	dec	word [_alLengthLeft]
	jnz	%%noal

	xor	ax,ax
	mov	[_alSound],ax				; Zero the pointer
	mov	[_alSound + 2],ax
	mov	[_SoundNumber],ax    		; Indicate no sound
	mov	[_SoundPriority],ax			;  with no priority
	mov	al,alFreqH					; Turn off the sound (AH = 0)
	OPLOUT
%%noal:

%endmacro

;
;
;
%macro	TIME 0
	cmp	word [count_time],2
	JCCF	b,%%notime
	add	word [_LocalTime],1
	adc	word [_LocalTime+2],0
	add	word [_TimeCount],1
	adc	word [_TimeCount+2],0
	mov	word [count_time],0
%%notime:
%endmacro

;
;	LGTIME (LGC): TIME without TASM's NOP padding: the same compare and
;	the same stores
;
%macro	LGTIME 0
	cmp	word [count_time],2
	jb	%%notime
	add	word [_LocalTime],1
	adc	word [_LocalTime+2],0
	add	word [_TimeCount],1
	adc	word [_TimeCount+2],0
	mov	word [count_time],0
%%notime:
%endmacro

;
;	LGFXTIME (LGC): the effects-and-time step of the 700 Hz ISRs (T50's .fx): DOFX, then the
;	time. DOFX does nothing when no PC and no AdLib effect is going (both far pointers nil),
;	so that case only reads the two pointers (no PUSHA/POPA, no ES) and goes on to the time.
;	AX is free (the ISR saved it). %1: where to go on.
;
%macro	LGFXTIME 1
	mov	byte [fxdown],5
	mov	ax,[_pcSound]
	or	ax,[_pcSound+2]
	or	ax,[_alSound]
	or	ax,[_alSound+2]
	jnz	%%full
	inc	word [count_time]
	LGTIME
	jmp	%1
%%full:
	pusha
	push	es
	DOFX
	inc	word [count_time]
	LGTIME
	pop	es
	popa
	jmp	%1
%endmacro

;
;	COMMONEND
;	Macro used for common suffix code
;	(.fullexit and .nosave are labels of the enclosing ISR: the ISR body jumps to .nosave)
;
%macro	COMMONEND 0
.fullexit:
	pop	es
	popa

.nosave:
	mov	ax,[_TimerDivisor]
	add	[_TimerCount],ax
	JCCF	nc,.myack

	pushf
	call	far [_t0OldService]
	JMPF	.out

.myack:
	mov	al,20h
	out	20h,al

.out:
	pop	ax
	pop	ds

%if DEBUG
	mov	dx,STATUS_REGISTER_1
	in	al,dx
	mov	dx,ATR_INDEX
	mov	al,ATR_OVERSCAN
	out	dx,al
	mov	al,3	; blue
	out	dx,al
	mov	al,20h	; normal
	out	dx,al
	pop	ax
	pop	dx
%endif

	iret
%endmacro

;
;	SDL_IndicatePC
;
global	_SDL_IndicatePC
_SDL_IndicatePC:				; PROC SDL_IndicatePC on:WORD (.286: TASM's frame is ENTER/LEAVE)
	enter	0,0
%define on	bp+6

	mov	ax,[on]
	mov	[cs:pcindicate],ax
	leave
	retf
%undef on

;
;	SDL_t0ExtremeAsmService
;	Timer 0 ISR 7000Hz interrupts
;
global	_SDL_t0ExtremeAsmService
_SDL_t0ExtremeAsmService:

	push ax
	mov	al,[cs:pcindicate]
	or	al,al
	JCCF	z,.done

	push ds
	push es
	pusha

	mov	ds,[cs:MyDS]

	les	di,[_pcSound]
	mov	ax,es
	or	ax,di
	JCCF	z,.donereg					; nil pointer

	mov	bl,[es:di]					; Get the byte
	inc	word [_pcSound]				; Increment pointer

	and	bl,11100000b				; Nuke some of the precision (DEBUG - do this in the table)

	xor	bh,bh
	mov	ah,[pcdtab+bx]				; Translate the byte

	in	al,pcSpeaker
	and	al,11111100b
	or	al,ah
	out	pcSpeaker,al

	dec	word [_pcLengthLeft]
	JCCF	nz,.donereg

	mov	word [_pcSound],0			; We're done with this sample
	mov	word [_pcSound+2],0

	in	al,pcSpeaker
	and	al,11111100b
	out	pcSpeaker,al

	call	far _SDL_DigitizedDone

.donereg:
	popa
	pop	es
	pop	ds

.done:
	inc	word [cs:extreme]
	cmp	word [cs:extreme],10
	JCCF	ae,.tofast

	mov	al,20h
	out	20h,al
	pop	ax
	iret

.tofast:
	mov	word [cs:extreme],0
	pop	ax

;	jmp	SDL_t0FastAsmService			; Drops through to SDL_t0FastAsmService

;
;	SDL_t0FastAsmService
;	Timer 0 ISR for 700Hz interrupts
;
global	_SDL_t0FastAsmService
_SDL_t0FastAsmService:

;	T50: the same work in the same order (effects and time every 5th tick, then the music
;	events due, then the Sound Source FIFO), but a tick with nothing to do saves only AX and
;	DS: no PUSHA, no 32-bit alTimeCount/sqHackTime compare (a down counter of ticks to the
;	next event instead), and the OPL writes are inline (OPLOUT). HackCount, which nothing
;	reads, is no longer counted.
	push	ds
	push	ax
	mov	ds,[cs:MyDS]

	dec	byte [fxdown]					; Time to do PC/AdLib effects & time?
	jz	.fx
.music:
	cmp	byte [_sqActive],0				; Is the sequencer active?
	je	.ss
	sub	word [_sqWait],1				; One tick nearer the next event; CF: due now
	jc	.due0							; (short jumps to near-jump stubs: a 186 has no
.ss:									;  jcc near, and NASM's jnc/jmp pair would make
	mov	ax,[_ssSample]					;  the common path take a jump)
	or	ax,[_ssSample+2]				; Is there a sample for the Sound Source?
	jnz	.ss0
.exit:
	mov	ax,[_TimerDivisor]
	add	[_TimerCount],ax
	jc	.chain
	mov	al,20h
	out	20h,al
	pop	ax
	pop	ds
	iret
.chain:
	pushf
	call	far [_t0OldService]
	pop	ax
	pop	ds
	iret
.due0:
	jmp	.due
.ss0:
	jmp	.sspump

.fx:
	LGFXTIME .music

.due:
	push	dx
	push	di
	push	es
	cmp	word [_sqHackLen],0				; (an empty song: restart, as the original does)
	je	.restart
	les	di,[_sqHackPtr]
.event:
	mov	ax,[es:di+2]					; Ticks from this event to the next
	mov	[_sqWait],ax
	mov	ax,[es:di]						; Register in AL, value in AH
	OPLOUT
	add	di,4
	sub	word [_sqHackLen],4
	jz	.restart
	cmp	word [_sqWait],0				; The next event is due this tick too
	je	.event
	dec	word [_sqWait]					; This tick is over (the original's alTimeCount++)
	mov	[_sqHackPtr],di
	jmp	short .evdone
.restart:
	mov	ax,[_sqHack]					; Copy pointer
	mov	[_sqHackPtr],ax
	mov	ax,[_sqHack+2]
	mov	[_sqHackPtr+2],ax
	mov	ax,[_sqHackSeqLen]				; Copy length
	mov	[_sqHackLen],ax
	mov	word [_sqWait],0				; The first event plays next tick
.evdone:
	pop	es
	pop	di
	pop	dx
	jmp	.ss

.sspump:
	pusha
	push	es
	les	di,[_ssSample]
.ssloop:
	mov	dx,[_ssStatus]			; Check to see if FIFO has any empty slots
	in	al,dx
	test al,40h
	jnz	.ssdone					; Nope - don't push any more data out

	mov	dx,[_ssData]
	mov	al,[es:di]				; al = *ssSample
	out	dx,al					; Pump the value out

	mov	dx,[_ssControl]			; Pulse printer select
	mov	al,[_ssOff]
	out	dx,al
	push ax
	pop	ax
	mov	al,[_ssOn]
	out	dx,al

	push ax						; Delay a short while
	pop	ax

	inc	di
	mov	[_ssSample],di			; ssSample++

	dec	word [_ssLengthLeft]
	jnz .ssloop

	mov	word [_ssSample],0		; We're done with this sample
	mov	word [_ssSample+2],0

	call	far _SDL_DigitizedDone
.ssdone:
	pop	es
	popa
	jmp	.exit

;
;	LGt0FastNoSS (LGC): the 700 Hz ISR above without the Sound Source
;	test, for SDL_SetTimerSpeed to install while DigiMode is not sds_SoundSource. ssSample is
;	set only by SDL_SSPlaySample (DigiMode sds_SoundSource) and cleared by SD_StopDigitized
;	before DigiMode changes, so in the other modes it is nil and the test never passes: the
;	same work in the same order. Music events due go to the shared path above (it ends at
;	the Sound Source test, which then finds nil and exits).
;
global	_LGt0FastNoSS
_LGt0FastNoSS:
	push	ds
	push	ax
	mov	ds,[cs:MyDS]

	dec	byte [fxdown]					; Time to do PC/AdLib effects & time?
	jz	.fx
.music:
	cmp	byte [_sqActive],0				; Is the sequencer active?
	je	.exit
	sub	word [_sqWait],1				; One tick nearer the next event; CF: due now
	jc	.due0
.exit:
	mov	ax,[_TimerDivisor]
	add	[_TimerCount],ax
	jc	.chain
	mov	al,20h
	out	20h,al
	pop	ax
	pop	ds
	iret
.chain:
	pushf
	call	far [_t0OldService]
	pop	ax
	pop	ds
	iret
.due0:
	jmp	_SDL_t0FastAsmService.due

.fx:
	LGFXTIME .music


;
;	SDL_t0SlowAsmService
;	Timer 0 ISR for 140Hz interrupts
;
global	_SDL_t0SlowAsmService
_SDL_t0SlowAsmService:

%if DEBUG
	push dx
	push ax
	mov	dx,STATUS_REGISTER_1
	in	al,dx
	mov	dx,ATR_INDEX
	mov	al,ATR_OVERSCAN
	out	dx,al
	mov	al,4	; red
	out	dx,al
%endif

;	LGC: the same work in the same order without TASM's NOP padding,
;	with one test for "no PC and no AdLib effect" (the four pointer words ORed: zero exactly
;	when both far pointers are nil) and no taken jump on the path with nothing to do.
	push	ds
	push	ax
	mov	ds,[cs:MyDS]

	inc	word [count_time]
	LGTIME

	mov	ax,[_pcSound]			; A PC or an AdLib sound effect going?
	or	ax,[_pcSound+2]
	or	ax,[_alSound]
	or	ax,[_alSound+2]
	jnz	.dofull
.nosave:
	mov	ax,[_TimerDivisor]
	add	[_TimerCount],ax
	jc	.chain
	mov	al,20h
	out	20h,al
	pop	ax
	pop	ds
	iret
.chain:
	pushf
	call	far [_t0OldService]
	pop	ax
	pop	ds
	iret
.dofull:
	pusha
	push	es
	DOFX
	pop	es
	popa
	jmp	.nosave

;============================================================================
;
;	T53: the music timer per event (a one-shot PIT schedule).
;
;	With AdLib music the PIT no longer interrupts at every 700 Hz tick. It runs in mode 2 (rate
;	generator) on the same grid (T53TICK counts a tick, id's 700 Hz divisor), and an interrupt
;	writes the count register with the length of the period AFTER the one now running: a mode 2
;	counter loads a count written while it counts when its current period ends, so the periods
;	follow each other with no gap and the grid never slips. An interrupt comes at every tick
;	where something is due:
;	- each effects-and-time tick (every 5th tick: PC and AdLib effects, TimeCount every 2nd);
;	- each tick with a music event, and each tick where TimerCount carries (the BIOS clock):
;	  these two are the "extra" needs, counted down together in t53x; their own counters
;	  (sqWait, t53bios, and TimerCount) are brought up to date only at an extra need (lazily:
;	  the ticks since the last update are t53x0 - t53x).
;	Each interrupt does its tick's work as T50's (LGC's) 700 Hz ISR does, in the same order
;	(effects and time, music, BIOS clock), then picks the next period (1..5 ticks): the ticks
;	it skips have nothing to do. The common interrupt (an effects tick, the next one 5 ticks
;	on, no extra need in between) costs about what LGC's effects tick did.
;
;	Late interrupts. If the period after this interrupt has begun before the count register
;	is written (this ISR, or a CLI section, ran past the next PIT edge: IRQ 0 is pending in
;	the 8259's IRR), the PIT has reloaded the count register's old value, t53cur: the write is
;	skipped and the bookkeeping keeps t53cur. Whatever falls due inside that period is done at
;	its end, late, on the same grid (fxdown += 5, sqWait += delay, t53bios += t53bj). An edge
;	lost while IRQ 0 was already pending is lost time, as at 700 Hz.
;
;	State in the code segment (DGROUP has no room).
;
T53TICK	equ	1702			; PIT counts a 700 Hz tick (id's 1192030 / (TickBase * 10))
T53SAFE	equ	64				; PIT counts: writing the count register takes about 15 of them
T53WCAP	equ	128				; IRR reads at most in the wait for an edge due within T53SAFE
							; counts (LG2: about 52 clocks a read on the V20, so 128 reads are
							; about 6.7K clocks, 0.7 ms, 13x the 512 of 64 counts at 9.55 MHz;
							; an ISA read of port 20h takes 0.5 us or more, so they outlast 64
							; counts, 53.6 us, on any machine)

global	_t53cur, _t53x, _t53el, _t53x0, _t53bios, _t53bj
_t53cur		db	1			; C: ticks from this interrupt to the next (the count register)
_t53x		db	0			; X: ticks from this interrupt to the next extra need (signed;
							;    must follow _t53cur: read together as a word)
_t53el		db	1			; L: ticks from the interrupt before to this one
_t53x0		db	0			; X when sqWait and t53bios were last brought up to date
_t53bios	db	39			; ticks from then to the BIOS clock tick (TimerCount's carry)
_t53bj		db	39			; ticks from the BIOS clock tick before to that one
global	_t53off
_t53off		db	0			; 1 once the 8259's IRR read proved unusable here (LG2: it read FFh,
							;    or it never showed IRQ 0 in T53GEN's wait): SDL_SetTimerSpeed
							;    then leaves T53 for id's 700 Hz ISR for good
t53cnt		dw	0, T53TICK, 2*T53TICK, 3*T53TICK, 4*T53TICK, 5*T53TICK

;
;	T53Start: void far cdecl T53Start(word ticks to TimerCount's carry), interrupts off.
;	The PIT in mode 2 at one tick (the first two interrupts come one tick apart, as at 700 Hz;
;	the first brings the counters up to date and picks the period after the second).
;
global	_T53Start
_T53Start:
	push	bp
	mov	bp,sp
	mov	al,34h					; counter 0, LSB then MSB, mode 2 (rate generator), binary
	out	43h,al
	mov	ax,T53TICK
	out	40h,al
	mov	al,ah
	out	40h,al
	mov	byte [cs:_t53el],1
	mov	byte [cs:_t53cur],1
	mov	byte [cs:_t53x],0
	mov	byte [cs:_t53x0],0
	mov	ax,[bp+6]
	mov	[cs:_t53bios],al
	mov	[cs:_t53bj],al
	pop	bp
	retf

;
;	T53Sync: void far cdecl T53Sync(int again): sqWait and t53bios up to date as of the last
;	interrupt (SD_MusicOff calls it before the sequencer stops counting); again: the next
;	interrupt brings them up to date again and picks its schedule knowing sqActive (SD_MusicOn).
;	Outside T53's mode it changes nothing (T53Stop left t53x0 = t53x).
;
global	_T53Sync
_T53Sync:
	push	bp
	mov	bp,sp
	pushf
	cli
	mov	al,[cs:_t53x0]
	sub	al,[cs:_t53x]			; ticks since they were last brought up to date
	cbw
	cmp	byte [_sqActive],1
	jne	.nomus
	sub	[_sqWait],ax
.nomus:
	sub	[cs:_t53bios],al
	mov	al,[cs:_t53x]
	cmp	word [bp+6],0
	je	.done
	xor	al,al
	mov	[cs:_t53x],al
.done:
	mov	[cs:_t53x0],al
	popf
	pop	bp
	retf

;
;	T53Stop: void far cdecl T53Stop(void), interrupts off, before SDL_SetTimerSpeed leaves T53's
;	mode: sqWait, t53bios and TimerCount as id's ISRs would have them at the last interrupt.
;
global	_T53Stop
_T53Stop:
	mov	al,[cs:_t53x0]
	sub	al,[cs:_t53x]
	cbw
	cmp	byte [_sqActive],1
	jne	.nomus
	sub	[_sqWait],ax
.nomus:
	sub	[cs:_t53bios],al
	mov	al,[cs:_t53x]
	mov	[cs:_t53x0],al
	mov	al,[cs:_t53bj]
	sub	al,[cs:_t53bios]		; ticks since the BIOS clock tick before
	xor	ah,ah
	mov	dx,T53TICK
	mul	dx
	add	[_TimerCount],ax
	retf

;
;	T53GEN p: the schedule, general case, and its paths (p = e: exit by EOI at .ekeep; c: exit
;	by chaining to the BIOS at .ckeep, AL = C). C: this interrupt -> the next (t53cur);
;	N: the next interrupt -> the one after it, the smallest of: the effects tick after the
;	next interrupt (fxdown - C, or that + 5), the next extra need (X - C; when that is 0, the
;	one after it: the BIOS tick from t53bios, the music event from sqWait, or from the song
;	when it is the next interrupt's), 5. N = C: the count register already holds it.
;
%macro	T53GEN 1
.%{1}gen:
	push	bx
	mov	ax,[cs:_t53cur]			; AL = C, AH = X
	mov	bl,al
	mov	al,[fxdown]				; ticks from this interrupt to the next effects tick
	sub	al,bl
	jg	.%{1}g1
	add	al,5					; it is the next interrupt (or before it): the one after
.%{1}g1:						; AL = N (effects)
	mov	bh,ah
	sub	bh,bl					; X - C
	jle	.%{1}near
	cmp	bh,al
	jae	.%{1}cmp
	mov	al,bh
.%{1}cmp:						; AL = N, BL = C
	cmp	al,bl
	jne	.%{1}load
	pop	bx
	jmp	.%{1}keep

.%{1}load:						; AL = N, BL = C: write N to the count register
	push	cx
	mov	cl,bl
	mov	ch,al
	mov	bl,al
	xor	bh,bh
	shl	bx,1
	mov	bx,[cs:t53cnt+bx]		; N ticks in PIT counts
	xor	al,al
	out	43h,al					; latch counter 0
	mov	al,0ah
	out	20h,al					; OCW3: the next read of port 20h gives the IRR
	in	al,20h
	test	al,1
	jnz	.%{1}late				; IRQ 0 pending: the next period began, with C
	in	al,40h					; the latched count
	mov	ah,al
	in	al,40h
	or	al,al
	jnz	.%{1}write
	cmp	ah,T53SAFE
	jbe	.%{1}wait				; it ends within T53SAFE counts: let it begin, with C
.%{1}write:
	mov	al,bl
	out	40h,al
	mov	al,bh
	out	40h,al					; loaded when the period now running ends
	mov	[cs:_t53cur],ch
.%{1}lend:
	mov	al,cl					; C: the next interrupt's elapsed ticks
	pop	cx
	pop	bx
	jmp	.%{1}keep
.%{1}late:
	inc	al						; FFh: port 20h does not give the IRR (an open bus):
	jnz	.%{1}late1				; T53 off at the next SDL_SetTimerSpeed (LG2)
	mov	byte [cs:_t53off],1
.%{1}late1:
	in	al,40h					; read the latch out
	in	al,40h
	jmp	short .%{1}lend
.%{1}wait:						; wait for the edge (IRQ 0 in the IRR), at most T53WCAP reads
	mov	bx,T53WCAP				; (LG2; BX is free: .lend pops it). Edge or not, the count
.%{1}w1:						; register still holds C, so the period after the next
	in	al,20h					; interrupt is C either way: skipping the write is exact
	test	al,1
	jnz	.%{1}lend
	dec	bx
	jnz	.%{1}w1
	mov	byte [cs:_t53off],1		; the IRR never showed IRQ 0: T53 off at the next
	jmp	short .%{1}lend			; SDL_SetTimerSpeed (LG2)

.%{1}near:						; the extra need is at the next interrupt (X = C), or late
	jl	.%{1}one
	push	cx
	push	dx
	mov	cl,[cs:_t53x0]
	sub	cl,[cs:_t53x]			; ticks from the last update to this interrupt
	add	cl,bl					; to the next one
	xor	ch,ch
	mov	ah,[cs:_t53bios]
	sub	ah,cl					; the BIOS tick, from the next interrupt
	jle	.%{1}nm					; (at it: the next one is 38 ticks on or more)
	cmp	ah,al
	jae	.%{1}nm
	mov	al,ah
.%{1}nm:
	cmp	byte [_sqActive],1
	jne	.%{1}nd
	mov	dx,[_sqWait]			; the next music event: sqWait + 1 ticks from the update
	inc	dx
	sub	dx,cx					; from the next interrupt
	jz	.%{1}walk				; at it: the event after it, from the song
	jl	.%{1}nd					; (late: it is done at the next interrupt)
	or	dh,dh
	jnz	.%{1}nd
	cmp	dl,al
	jae	.%{1}nd
	mov	al,dl
.%{1}nd:
	pop	dx
	pop	cx
	jmp	.%{1}cmp
.%{1}one:						; late: one tick after the next interrupt
	mov	al,1
	jmp	.%{1}cmp
.%{1}walk:						; the ticks from the next interrupt's music events to the
	push	di					; event after them (the first delay that is not 0)
	push	es
	les	di,[_sqHackPtr]
	mov	cx,[_sqHackLen]
	mov	dx,0001h				; at most 256 events (else one tick); DL: the song's end:
.%{1}wk:						; the next loop's first event is one tick on
	cmp	cx,4
	jbe	.%{1}we
	cmp	word [es:di+2],0
	jne	.%{1}wf
	add	di,4
	sub	cx,4
	dec	dh
	jnz	.%{1}wk
	jmp	short .%{1}we
.%{1}wf:
	mov	dl,[es:di+2]
	cmp	byte [es:di+3],0
	je	.%{1}we
	mov	dl,0ffh
.%{1}we:
	pop	es
	pop	di
	cmp	dl,al
	jae	.%{1}nd
	mov	al,dl
	jmp	.%{1}nd
%endmacro

;
;	T53SYNC p: bring the extra need's counter up to date: the earlier of the BIOS clock tick
;	and the next music event, from this interrupt (BX pushed: popped here); on to .pgen
;
%macro	T53SYNC 1
	mov	al,[cs:_t53bios]
	cmp	byte [_sqActive],1
	jne	%%x
	cmp	byte [_sqWait+1],0
	jne	%%x
	mov	ah,[_sqWait]
	cmp	ah,al
	jae	%%x
	inc	ah
	mov	al,ah
%%x:
	mov	[cs:_t53x],al
	mov	[cs:_t53x0],al
	pop	bx
	jmp	.%{1}gen
%endmacro

;
;	T53t0: the timer 0 ISR in T53's mode
;
t53fxfull0:						; (here, so the jump to it from the entry stays short)
	jmp	_T53t0.fxfull
global	_T53t0
_T53t0:
	push	ds
	push	ax
	mov	ds,[cs:MyDS]
	mov	al,[cs:_t53el]			; L: 700 Hz ticks since the interrupt before
	sub	[cs:_t53x],al			; an extra need here (music, the BIOS clock)?
	jle	.extra0
	sub	[fxdown],al				; Time to do PC/AdLib effects & time?
	ja	.sched
	add	byte [fxdown],5			; the next one
	mov	ax,[_pcSound]			; as LGFXTIME: no PC and no AdLib effect going, no DOFX
	or	ax,[_pcSound+2]
	or	ax,[_alSound]
	or	ax,[_alSound+2]
	jnz	t53fxfull0
.fxtime:
	inc	word [count_time]
	LGTIME
.sched:							; the next interrupt an effects tick, no extra need in the
	mov	ax,[cs:_t53cur]			; 5 ticks after it: N = 5 (AL = C, AH = X)
	cmp	al,[fxdown]
	jne	.gen0
	sub	ah,al
	cmp	ah,5
	jl	.gen0
	cmp	al,5
	jne	.five0
.ekeep:
	mov	[cs:_t53el],al			; AL = C: the next interrupt's elapsed ticks
	mov	al,20h
	out	20h,al
	pop	ax
	pop	ds
	iret
.extra0:
	jmp	.extra
.gen0:
	jmp	.egen
.five0:
	push	bx
	mov	bl,al
	mov	al,5
	jmp	.eload

	T53GEN e

.fxfull:
	pusha
	push	es
	DOFX
	pop	es
	popa
	jmp	.fxtime

.xfull:
	pusha
	push	es
	DOFX
	pop	es
	popa
	jmp	.xtime

.extra:							; an extra need at this interrupt (AL = L)
	sub	[fxdown],al				; effects and time first, as ever
	ja	.x1
	add	byte [fxdown],5
	mov	ax,[_pcSound]
	or	ax,[_pcSound+2]
	or	ax,[_alSound]
	or	ax,[_alSound+2]
	jnz	.xfull0
.xtime:
	inc	word [count_time]
	LGTIME
.x1:
	push	bx
	mov	bl,[cs:_t53x0]
	sub	bl,[cs:_t53x]			; E: ticks since sqWait and t53bios were last up to date
	xor	bh,bh
	cmp	byte [_sqActive],1		; Is the sequencer active? (2: SD_MusicOn, just started)
	jb	.xb
	ja	.xfresh
	sub	[_sqWait],bx			; CF: the next event is due at this tick (or was: late)
	jc	.due0
.xb:
	sub	[cs:_t53bios],bl		; the BIOS clock tick here? (0, or below: late)
	jle	.xtick
	T53SYNC e
.due0:
	jmp	.due
.xfull0:
	jmp	.xfull

.xfresh:						; the song starts (or resumes) at the next interrupt: its next
	mov	byte [_sqActive],1		; event sqWait ticks after that one, whose period after it
	mov	al,[cs:_t53cur]			; is picked below, knowing the song
	xor	ah,ah
	dec	ax
	add	[_sqWait],ax
	jmp	.xb

.xtick:							; TimerCount gets the ticks since the BIOS tick before, as at
	push	dx					; 700 Hz (TimerDivisor a tick), and carries: the BIOS clock
	mov	al,[cs:_t53bj]			; ticks at this interrupt (chained below)
	sub	al,[cs:_t53bios]
	xor	ah,ah
	mov	dx,T53TICK
	mul	dx
	add	[_TimerCount],ax
	mov	ax,T53TICK-1
	sub	ax,[_TimerCount]
	mov	dx,1
	sbb	dx,0					; 65536 + T53TICK - 1 - TimerCount
	push	cx
	mov	cx,T53TICK
	div	cx						; ticks to the next carry
	pop	cx
	pop	dx
	mov	[cs:_t53bj],al
	mov	[cs:_t53bios],al
	T53SYNC c

.due:							; [sqWait] = (the next event's tick) - (this tick) - 1:
	push	dx
	push	di
	push	es
	cmp	word [_sqHackLen],0		; (an empty song: restart, as the original does)
	je	.empty
	les	di,[_sqHackPtr]
.event:
	mov	ax,[es:di]				; Register in AL, value in AH
	OPLOUT
	mov	ax,[es:di+2]			; Ticks from this event to the next
	add	di,4
	sub	word [_sqHackLen],4
	jz	.restart
	add	[_sqWait],ax			; CF: the next event comes after this tick
	jnc	.event					; (a delay of 0, or a late interrupt catching up)
	mov	[_sqHackPtr],di
.evdone:
	pop	es
	pop	di
	pop	dx
	jmp	.xb
.restart:						; the song's last event: the next loop starts one tick on
	mov	ax,[_sqHack]
	mov	[_sqHackPtr],ax
	mov	ax,[_sqHack+2]
	mov	[_sqHackPtr+2],ax
	mov	ax,[_sqHackSeqLen]
	mov	[_sqHackLen],ax
	add	word [_sqWait],1
	jc	.evdone
	les	di,[_sqHackPtr]			; late: the next loop's first events are due too
	or	ax,ax
	jnz	.event
	mov	word [_sqWait],0
	jmp	.evdone
.empty:
	mov	ax,[_sqHack]
	mov	[_sqHackPtr],ax
	mov	ax,[_sqHack+2]
	mov	[_sqHackPtr+2],ax
	mov	ax,[_sqHackSeqLen]
	mov	[_sqHackLen],ax
	mov	word [_sqWait],0		; The first event plays next tick
	jmp	.evdone

	T53GEN c
.ckeep:
	mov	[cs:_t53el],al
	pushf
	call	far [_t0OldService]		; (the BIOS's handler acknowledges the interrupt)
	pop	ax
	pop	ds
	iret

;============================================================================
;
;	T53St0 (T53S): with every sound off (no effects, no music, no PC or
;	Sound Source digitized sound) id's 140 Hz ISR only counts time: TimeCount every 2nd tick.
;	This one runs at 70 Hz (the PIT divisor is 2 x id's 140 Hz one, so TimeCount keeps its
;	rate): every interrupt is a TimeCount tick. TimerCount gets 2 x 8514 an interrupt, so the
;	BIOS clock tick comes on this 70 Hz grid (up to one 140 Hz tick later than id's).
;
global	_T53St0
_T53St0:
	push	ds
	push	ax
	mov	ds,[cs:MyDS]
	add	word [_LocalTime],1
	adc	word [_LocalTime+2],0
	add	word [_TimeCount],1
	adc	word [_TimeCount+2],0
	mov	word [count_time],0
	mov	ax,[_TimerDivisor]
	add	[_TimerCount],ax
	jc	.chain
	mov	al,20h
	out	20h,al
	pop	ax
	pop	ds
	iret
.chain:
	pushf
	call	far [_t0OldService]
	pop	ax
	pop	ds
	iret

;============================================================================
;
;	LG3C: SDL_AlSetFXInst's eleven alOut calls as one routine.
;	void far cdecl LG3SetFXInst(Instrument far *inst, byte m, byte c): the same registers
;	and values in the same order (m + alChar = mChar, m + alScale = mScale, m + alAttack =
;	mAttack, m + alSus = mSus, m + alWave = mWave, the same five for c, alFeedCon = 0; m and
;	c are modifiers[0] and carriers[0], passed by the C caller; a table gives each write's
;	register and field), each one written as T50's alOut writes it (the address, 3 INs, the
;	data, 16 INs: OPLOUT, the same port accesses) inside a PUSHF/CLI .. POPF of its own: called
;	with interrupts off (LG3C's SDL_ALPlaySound) the eleven run in the caller's CLI, as before,
;	only without the far call, frame and stack arguments of every write; called with interrupts
;	on (LG3D) each write is one short window.
;	Instrument (ID_SD.H): mChar 0, cChar 1, mScale 2, cScale 3, mAttack 4, cAttack 5, mSus 6,
;	cSus 7, mWave 8, cWave 9.
;
%macro	LG3W 0						; AL = register, AH = value
	pushf
	cli
	OPLOUT
	popf
%endmacro

global	_LG3SetFXInst
_LG3SetFXInst:
	push	bp
	mov	bp,sp
	push	bx
	push	cx
	push	si
	push	di
	push	es
	les	bx,[bp+6]				; inst
	mov	si,lg3fxtab
	mov	cx,10
.w:
	mov	al,[bp+10]				; m for the first five writes
	cmp	cl,5
	ja	.op
	mov	al,[bp+12]				; c for the next five
.op:
	add	al,[cs:si]				; + the register
	mov	dl,[cs:si+1]			; the field
	xor	dh,dh
	mov	di,dx
	mov	ah,[es:bx+di]
	LG3W
	add	si,2
	loop	.w
	mov	ax,00c0h				; alFeedCon, 0
	LG3W
	pop	es
	pop	di
	pop	si
	pop	cx
	pop	bx
	pop	bp
	retf
lg3fxtab	db	20h,0, 40h,2, 60h,4, 80h,6, 0e0h,8		; m + 20h 40h 60h 80h E0h: mChar mScale mAttack mSus mWave
			db	20h,1, 40h,3, 60h,5, 80h,7, 0e0h,9		; c + the same: cChar cScale cAttack cSus cWave

;============================================================================
;
;	LG3D: an AdLib effect start with interrupts on between its writes.
;	LG3FxCount: word far cdecl LG3FxCount(void) = 2 x TimeCount + count_time (low words).
;	Every effects step of every timer ISR (T53t0, LGt0FastNoSS / SDL_t0FastAsmService's
;	LGFXTIME, SDL_t0SlowAsmService) does count_time + 1 and then LGTIME/TIME (count_time 2:
;	TimeCount + 1, count_time 0), so this grows by exactly one an effects step: two readings
;	with interrupts off tell whether an effects step ran between them (no two can run in an
;	effect's set-up: they are 7.1 ms apart).
;	LG3FxStep: void far cdecl LG3FxStep(void), interrupts off: the AdLib part of DOFX (T50's:
;	the same instructions and writes), which the effects step that ran during the set-up (it
;	found alSound nil) would have done had it come at the set-up's end, as with the set-up
;	under one CLI the deferred interrupt does.
;
;	LG3MusicNear: word far cdecl LG3MusicNear(void), interrupts off: 1 when the music might
;	write one of channel 0's registers (the effect's: operators 0 and 3 at 20h 23h 40h 43h 60h
;	63h 80h 83h E0h E3h, and A0h B0h C0h) within LG3HORIZON ticks from its next event, else 0.
;	sqActive 0: no music, 0; 2 (it starts at the next interrupt): 1. Else the song's events
;	from sqHackPtr (the first not yet written, in every ISR) are read in order, their delays
;	added (the song's end: the next loop's first event one tick on, as the ISRs restart it),
;	until LG3HORIZON ticks: 1 at the first channel-0 register, 1 after LG3MAXEV events (a
;	conservative answer), else 0. The ISR that runs during an effect's set-up (less than one
;	700 Hz tick: 22 writes) serves at most the next PIT edge, at most 6 ticks after the next
;	event's tick (the interrupt before the set-up wrote every event due by its tick; the next
;	one comes at most 5 ticks after it), so with 0 no music write in it touches channel 0.
;	(id's songs write channel 0 only in their set-up block, the first 16 events of a loop.)
;
LG3HORIZON	equ	8
LG3MAXEV	equ	64
global	_LG3MusicNear
_LG3MusicNear:
	cmp	byte [_sqActive],1
	jb	.no						; no music
	jne	.yes					; it starts at the next interrupt
	push	bx
	push	cx
	push	dx
	push	di
	push	es
	les	di,[_sqHackPtr]
	mov	cx,[_sqHackLen]
	xor	dx,dx					; ticks from the next event
	mov	bx,LG3MAXEV
	jcxz	.near				; (an empty song: the ISR restarts it)
.scan:
	mov	al,[es:di]				; the register
	cmp	al,20h
	jb	.ok						; 00h-1Fh: not a channel register
	cmp	al,0a0h
	jb	.op
	cmp	al,0d0h
	jb	.chn
	cmp	al,0e0h
	jb	.ok						; D0h-DFh
.op:							; 20h-9Fh, E0h-FFh: operator registers (operator = low 5 bits)
	and	al,1fh
	jz	.near					; operator 0: channel 0's modulator
	cmp	al,3
	je	.near					; operator 3: its carrier
	jmp	short .ok
.chn:							; A0h-CFh: channel registers (channel = low 4 bits)
	test	al,0fh
	jz	.near
.ok:
	dec	bx
	jz	.near
	sub	cx,4
	jz	.wrap
	add	dx,[es:di+2]			; ticks to the event after this one
	jc	.far
	add	di,4
	cmp	dx,LG3HORIZON
	jb	.scan
	jmp	short .far
.wrap:							; the song's last event: the next loop's first is one tick on
	les	di,[_sqHack]
	mov	cx,[_sqHackSeqLen]
	inc	dx
	jcxz	.near
	cmp	dx,LG3HORIZON
	jb	.scan
.far:
	xor	ax,ax
	jmp	short .done
.near:
	mov	ax,1
.done:
	pop	es
	pop	di
	pop	dx
	pop	cx
	pop	bx
	retf
.no:
	xor	ax,ax
	retf
.yes:
	mov	ax,1
	retf

global	_LG3FxCount
_LG3FxCount:
	mov	ax,[_TimeCount]
	add	ax,ax
	add	ax,[count_time]
	retf

global	_LG3FxStep
_LG3FxStep:
	push	di
	push	es
	les	di,[_alSound]				; AdLib sound effects (DOFX, T50)
	mov	ax,es
	or	ax,di
	jz	.noal
	mov	ah,[es:di]
	or	ah,ah
	jz	.aldone
	mov	al,alFreqL
	call	.out
	mov	ah,[_alBlock]
.aldone:
	mov	al,alFreqH
	call	.out
	inc	word [_alSound]
	dec	word [_alLengthLeft]
	jnz	.noal
	xor	ax,ax
	mov	[_alSound],ax				; Zero the pointer
	mov	[_alSound + 2],ax
	mov	[_SoundNumber],ax			; Indicate no sound
	mov	[_SoundPriority],ax			;  with no priority
	mov	al,alFreqH					; Turn off the sound (AH = 0)
	call	.out
.noal:
	pop	es
	pop	di
	retf
.out:							; (one OPLOUT for the three writes)
	OPLOUT
	ret

; NODMA: digitized sound through the DSP's direct DAC; NDt0, NDSwitchIn
%include "NODMA.INC"
