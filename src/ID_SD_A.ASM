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
