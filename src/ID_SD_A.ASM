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

count_time	dw	0
count_fx	dw	0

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
	JCCF	z,%%noal					; nil pointer - no AdLib effect going

	xor	ah,ah
	mov	al,[es:di]
	or	al,al
	JCCF	z,%%aldone

	CALL_alOut alFreqL,ax
	mov	ax,[_alBlock]

%%aldone:
	CALL_alOut alFreqH,ax
	inc	word [_alSound]
	dec	word [_alLengthLeft]
	JCCF	nz,%%noal

	mov	ax,0
	mov	[_alSound],ax				; Zero the pointer
	mov	[_alSound + 2],ax
	mov	[_SoundNumber],ax    		; Indicate no sound
	mov	[_SoundPriority],ax			;  with no priority
	CALL_alOut alFreqH,ax			; Turn off the sound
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

	COMMONSTART

	inc	word [count_fx]					; Time to do PC/AdLib effects & time?
	cmp	word [count_fx],5
	JCCF	ae,.dofull

	mov	ax,[_sqActive]					; Is the sequencer active?
	or	ax,ax
	JCCF	nz,.dofull

	mov	ax,[_ssSample]					; Is there a sample for the Sound Src?
	or	ax,[_ssSample+2]
	JCCFL	z,.nosave

.dofull:
	pusha
	push es

	cmp	word [count_fx],5
	JCCFL	b,.nofx
	mov	word [count_fx],0
	DOFX

	inc	word [count_time]
	TIME
.nofx:

	mov	ax,[_sqActive]
	or	ax,ax
	JCCFL	z,.nosq

	mov	ax,[_sqHackLen]
	or	ax,ax
	JCCF	z,.sqdone

	les	di,[_sqHackPtr]
.sqloop:
	mov	ax,[_sqHackTime+2]
	cmp	ax,[_alTimeCount+2]
	JCCF	a,.sqdone
	mov	ax,[_sqHackTime]
	cmp	ax,[_alTimeCount]
	JCCF	a,.sqdone

	mov	ax,[es:di+2]					; Get time to next event
	add	ax,[_alTimeCount]
	mov	[_sqHackTime],ax
	mov	ax,[_alTimeCount+2]
	adc	ax,0
	mov	[_sqHackTime+2],ax

	mov	ax,[es:di]						; Get register/value pair
	xor	bh,bh
	mov	bl,ah
	xor	ah,ah
	CALL_alOut ax,bx

	add	di,4
	mov	[_sqHackPtr],di

	sub	word [_sqHackLen],4
	jnz	.sqloop

.sqdone:
	add	word [_alTimeCount],1
	adc	word [_alTimeCount+2],0
	mov	ax,[_sqHackLen]
	or	ax,ax
	JCCF	nz,.nosq

	mov	ax,[_sqHack]				; Copy pointer
	mov	[_sqHackPtr],ax
	mov	ax,[_sqHack+2]
	mov	[_sqHackPtr+2],ax

	mov	ax,[_sqHackSeqLen]			; Copy length
	mov	[_sqHackLen],ax

	mov	ax,0
	mov	[_alTimeCount],ax			; Reset time counts
	mov	[_alTimeCount+2],ax
	mov	[_sqHackTime],ax
	mov	[_sqHackTime+2],ax
.nosq:

	les	di,[_ssSample]			; Get pointer to Sound Source sample
	mov	ax,es
	or	ax,di
	JCCF	z,.ssdone				; If nil, skip this

.ssloop:
	mov	dx,[_ssStatus]			; Check to see if FIFO has any empty slots
	in	al,dx
	test al,40h
	JCCF	nz,.ssdone				; Nope - don't push any more data out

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

	COMMONEND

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

	push ds
	push ax

	mov	ds,[cs:MyDS]

	inc	word [count_time]
	TIME

	mov	ax,[_pcSound]			; Is there a PC sound effect going?
	or	ax,[_pcSound+2]
	JCCF	nz,.dofull

	mov	ax,[_alSound]			; Is there an AdLib sound effect going?
	or	ax,[_alSound+2]
	JCCFL	z,.nosave

.dofull:
	pusha
	push es

	DOFX

	COMMONEND
