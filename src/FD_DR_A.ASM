; FD_DR_A.ASM
;
; The full-detail renderer, chosen with FULLDETAIL (FULLDET.H): WL_DR_A.ASM as it assembles without
; 4-pixel columns, the raycaster of round 7, which draws every column as the original does. Its
; globals have an F (FD_COPY.INC) and its code is in FD_TEXT. The rest is WL_DR_A.ASM's comment.
;
; NASM version of id's TASM source (IDEAL, MODEL MEDIUM,C, P286): the same instructions, in the
; same order, laid out as TASM laid them out (JMPF below; EVEN is ALIGN 2 in a word-aligned
; segment). Only 186-level instructions are used (SHL reg,imm), as in the original.
;
; Exports:
;	_AsmRefresh		far, void __cdecl AsmRefresh (void): the raycaster
;	_ScalePost		far, void __cdecl ScalePost (void): WL_DRAW.C's ScalePost (Borland inline
;					asm in a near function), moved here because it uses BP as a register
;	_finetangent	long far finetangent[FINEANGLES/4], at offset 0 of its own segment (the
;					raycaster indexes it from ES:0, as Borland's COMDEF placement allowed)
; Imports: the C globals below (DGROUP), and HitHorizWall, HitVertWall, HitHorizDoor,
; HitVertDoor, HitHorizPWall, HitVertPWall: far void __cdecl (void) functions in WL_DRAW.C.
; AsmRefresh assumes nothing survives those calls (it reloads everything).

	cpu	186

; FULLDET: both renderers in one EXE (FULLDET.H); this file is the full-detail renderer's, its
; globals renamed
%include "FD_COPY.INC"

SCREENSEG	equ	0a000h

FINEANGLES	equ	3600
DEG90		equ	900
DEG180		equ	1800
DEG270		equ	2700
DEG360		equ	3600

OP_JLE		equ	07eh
OP_JGE		equ	07dh

SC_INDEX	equ	03C4h

; A forward jmp that TASM's single pass found short is EB xx 90 (it had reserved 3 bytes).
%macro JMPF 1
	jmp	short %1
	nop
%endmacro


; an undrawn ray: no Hit* call, straight to the next ray
%macro SKIPUNDRAWN 0
%endmacro

; a drawn ray: its Hit* routine, then its wallheight to the other columns of its group (the
; sprites clip against wallheight per column)
%macro HITCALL 1
	call	%1					; T08=2: the Hit* functions are near (WL_DRAW_TEXT)
%endmacro

;============================================================================

; finetangent: zero-filled initialised far data (class FAR_DATA, so it is in the load image,
; before DGROUP), paragraph aligned and a group of its own, so that wlink does not pack it into
; another segment's frame and the array starts at offset 0 of SEG _finetangent
extern	_finetangent			; FULLDET: the full-detail renderer reads WL_DR_A.ASM's table

;============================================================================

segment _DATA public class=DATA align=2
group DGROUP _DATA

extern	_viewwidth		;WORD

extern	_tilemap		;BYTE
extern	_spotvis		;BYTE
extern	_spotstamp		;BYTE: T09, this frame's spotvis value (patched into the two marks)
extern	_pixelangle		;WORD


extern	_midangle		;WORD
extern	_angle			;WORD

extern	_focaltx		;WORD
extern	_focalty		;WORD
extern	_viewtx			;WORD
extern	_viewty			;WORD
extern	_viewx			;DWORD
extern	_viewy			;DWORD

extern	_xpartialup		;WORD
extern	_ypartialup		;WORD
extern	_xpartialdown	;WORD
extern	_ypartialdown	;WORD

extern	_tilehit		;WORD
extern	_pixx			;WORD
extern	_wallheight		;WORD			; array of VIEWWIDTH entries

extern	_xtile			;WORD
extern	_ytile			;WORD
extern	_xtilestep		;WORD
extern	_ytilestep		;WORD
extern	_xintercept		;DWORD
extern	_yintercept		;DWORD
extern	_xstep			;DWORD
extern	_ystep			;DWORD

extern	_doorposition	;WORD		; table of door position values


extern	_pwallpos		;WORD			; amound a pushable wall has been moved

; for ScalePost
extern	_postx			;WORD
extern	_postwidth		;WORD
extern	_postsource		;DWORD
extern	_bufferofs		;WORD
extern	_maxscaleshl2	;WORD
extern	_fullscalefarcall	;DWORD array
extern	_mapmasks1		;BYTE [4][8]
extern	_mapmasks2		;BYTE [4][8]
extern	_mapmasks3		;BYTE [4][8]


;============================================================================


; HITCALL (a call of a Hit* function: far, or near under T08=2; plus T74's column fill) is
; defined once, near the top of this file: a second definition here would replace the first.

; TASM's MODEL MEDIUM code segment is word aligned; EVEN relies on it
segment WL_DRAW_TEXT public class=CODE align=2

extern	_HitHorizWall		;FAR
extern	_HitVertWall		;FAR
extern	_HitHorizDoor		;FAR
extern	_HitVertDoor		;FAR
extern	_HitHorizPWall		;FAR
extern	_HitVertPWall		;FAR

	FDLABEL	dr0					; FULLDET: this object's code starts (FD_COPY.INC)

;-------------------
;
; xpartialbyystep
;
; multiplies long [ystep] (possibly negative), by word [xpartial] (in BX)
;
; returns dx:ax
; trashes bx,cx,di
;
;-------------------

xpartialbyystep:
;
; setup
;
	mov	ax,[_ystep]
	mov	cx,[_ystep+2]
	or	cx,cx               ; is ystep negatice?
	jns	.multpos
;
; multiply negative cx:ax by bx
;
	neg	cx
	neg	ax
	sbb	cx,0

	mul	bx					; fraction*fraction
	mov	di,dx				; di is low word of result
	mov	ax,cx				;
	mul	bx					; units*fraction
	add	ax,di
	adc	dx,0

	neg	dx
	neg	ax
	sbb	dx,0
	ret
;
; multiply positive cx:ax by bx
;
align	2
.multpos:
	mul	bx					; fraction*fraction
	mov	di,dx				; di is low word of result
	mov	ax,cx				;
	mul	bx					; units*fraction
	add	ax,di
	adc	dx,0

	ret




;-------------------
;
; ypartialbyxstep
;
; multiplies long [xstep] (possibly negative), by word [ypartial] (in BP)
;
; returns dx:ax
; trashes cx,di,bp
;
;-------------------

ypartialbyxstep:
;
; setup
;
	mov	ax,[_xstep]
	mov	cx,[_xstep+2]
	or	cx,cx               ; is ystep negatice?
	jns	.multpos
;
; multiply negative cx:ax by bx
;
	neg	cx
	neg	ax
	sbb	cx,0

	mul	bp					; fraction*fraction
	mov	di,dx				; di is low word of result
	mov	ax,cx				;
	mul	bp					; units*fraction
	add	ax,di
	adc	dx,0

	neg	dx
	neg	ax
	sbb	dx,0
	ret
;
; multiply positive cx:ax by bx
;
align	2
.multpos:
	mul	bp					; fraction*fraction
	mov	di,dx				; di is low word of result
	mov	ax,cx				;
	mul	bp					; units*fraction
	add	ax,di
	adc	dx,0
	ret



%include "FD_R2DR.INC"	; R2: the raycaster, round 2

;===========================================================================
;
; ScalePost
;
; From WL_DRAW.C, where it was "void near ScalePost (void)" in Borland inline asm: Borland gave
; it a push bp / mov bp,sp frame and saved SI and DI. The body is the same instructions; it is
; far and cdecl here (C prototype: void __cdecl ScalePost (void)), and keeps SI DI BP DS.
;
; Draws the post postx..postx+postwidth-1 with the compiled scaler for wallheight[postx],
; from postsource (texture segment:offset).
;
;===========================================================================


SCREENBWIDE	equ	80

;===========================================================================
;
; ScalePost, T08: the same draws (the same scaler, map masks and screen offsets, in the same order)
; with less glue per post:
;	- near: it is in WL_DRAW_TEXT, the segment of all its callers (WL_DRAW.C), and its C
;	  declaration (WL_DEF.H) is __near with "modify exact [ax bx cx dx di es]", so it saves
;	  only BP and SI (no frame, no DI save) and returns with a near RET
;	- the height-to-scaler lookup indexes fullscalefarcall in the call itself
;	  (call far [bp+_fullscalefarcall]) instead of adding its address to BP
;	- postx is read once; the 3-byte imm8 forms of AND; the common cases (height in range, a
;	  post within one byte) fall through instead of jumping
; The compiled scalers are called exactly as before: DS:SI source, ES:DI screen, far, and they
; change only AL (BX, DX and BP survive them, as the original ScalePost relies on).
;
;===========================================================================

segment WL_DRAW_TEXT					; (declared above, with AsmRefresh)

;---------------------------------------------------------------------------------------------
; S2A: ScalePost for the wall scalers that put SS on the screen
; (WL_SCALE.C BuildS2WallCode). With SS = A000h, "mov [bp+di],al" is a 2-byte store, so the
; scaler writes its rows in pairs, "stosb / mov [bp+di],al / add di,cx": 5 bytes per 2 pixels
; instead of 6. No stack may be used while SS is the screen, so the scaler is called with
; interrupts off: the far call pushes its return address on the real stack, the scaler's
; "mov ss,ax" moves SS, its "mov ss,dx / retf" moves it back and returns.
; Interrupts are off for one scaler call at most (the tallest: 152 pixels, about 2,900 cycles);
; every caller (the Hit* functions, WallRefresh, C1's fill) runs with them on, and ScalePost
; turns them back on with STI after each call.
; Scaler registers: AX = ES = A000h (its first instruction is mov ss,ax), DS:SI the texture,
; CX = 159 (the pair step), BP = 79 (the odd row), DX = DGROUP; it changes AL, DI and SI and keeps
; AH, BX, CX, DX, BP.
; The draws are C1's (the same scaler for the height, the same map masks and screen offsets, in
; the same order). The scaler index is in BX, so BP is free for the scaler (still saved, as T08).
; A one-byte post saves nothing; wider posts keep mapmasks2/3 on the stack and save DI and SI
; around every call but the last (the first byte's call moved them), as C1's ScalePost.
;---------------------------------------------------------------------------------------------

S2_STEP		equ	2*SCREENBWIDE-1		; add di,cx: DI from row r + 1 (after stosb) to row r + 2
S2_ODD		equ	SCREENBWIDE-1		; mov [bp+di],al: row r + 1

global	_ScalePost
_ScalePost:
	push	bp
	push	si

	mov	si,[_postx]
	mov	bx,si
	and	bx,byte 3
	shl	bx,3					; bx = pixel*8+pixwidth
	add	bx,[_postwidth]
	mov	al,[_mapmasks1-1+bx]	; -1 because no widths of 0
	mov	dx,SC_INDEX+1
	out	dx,al					; set bit mask register
	mov	ah,[_mapmasks2-1+bx]	; second byte (the scaler keeps AH)
	or	ah,ah
	jnz	.wide

	mov	di,si
	shr	di,2					; X in bytes
..@r5ebo0:
	add	di,strict word 0		; R5E: patched (R5EPatch): bufferofs
	shl	si,1
	mov	bx,[_wallheight+si]		; fractional height (low 3 bits frac)
	shr	bx,1
	and	bx,byte 0fffch			; bx = heightscaler*4: (h & ~7) >> 1
..@r5ems0:
	cmp	bx,strict word 0		; R5E: patched: maxscaleshl2
	jg	.clamp
.heightok:
	mov	ax,SCREENSEG			; (AX: the scaler's mov ss,ax)
	mov	es,ax
	mov	cx,S2_STEP
	mov	bp,S2_ODD
	mov	dx,ss					; DGROUP, for the scaler's mov ss,dx
	lds	si,[_postsource]
	cli
	call	far [ss:bx+_fullscalefarcall]	; one byte: nothing to restore
	sti
	mov	ds,dx
	pop	si
	pop	bp
	ret

.clamp:
..@r5ems1:
	mov	bx,strict word 0		; R5E: patched: maxscaleshl2
	jmp	short .heightok

.wide:
	mov	al,[_mapmasks3-1+bx]	; third byte's mask (0: none)
	push	ax					; AH = mask2, AL = mask3
	mov	di,si
	shr	di,2					; X in bytes
..@r5ebo1:
	add	di,strict word 0		; R5E: patched: bufferofs
	shl	si,1
	mov	bx,[_wallheight+si]
	shr	bx,1
	and	bx,byte 0fffch
..@r5ems2:
	cmp	bx,strict word 0		; R5E: patched: maxscaleshl2
	jle	.wheightok
..@r5ems3:
	mov	bx,strict word 0
.wheightok:
	mov	ax,SCREENSEG			; (AX = A000h at every call: the scaler's mov ss,ax)
	mov	es,ax
	mov	cx,S2_STEP
	mov	bp,S2_ODD
	mov	dx,ss
	lds	si,[_postsource]
	push	di
	push	si
	cli
	call	far [ss:bx+_fullscalefarcall]	; first byte
	sti
	pop	si
	pop	di
	inc	di
	pop	ax
	xchg	al,ah					; AL = mask2, AH = mask3
	mov	dx,SC_INDEX+1
	out	dx,al					; set bit mask register
	mov	dx,ss
	or	ah,ah
	jz	.wlast
	mov	al,ah
	push	ax					; AL = mask3
	push	di
	push	si
	mov	ax,es
	cli
	call	far [ss:bx+_fullscalefarcall]	; second byte of three
	sti
	pop	si
	pop	di
	inc	di
	pop	ax
	mov	dx,SC_INDEX+1
	out	dx,al					; set bit mask register
	mov	dx,ss
.wlast:
	mov	ax,es
	cli
	call	far [ss:bx+_fullscalefarcall]	; last byte
	sti
	mov	ds,dx
	pop	si
	pop	bp
	ret

;---------------------------------------------------------------------------------------------
; R5E: bufferofs and maxscaleshl2 are immediates of ScalePost's
; instructions. R5EPatch writes them from the globals: AsmRefresh at the start of every frame
; (every ScalePost of a frame comes after it: the Hit* functions, the fills, WallRefresh's last
; post), and FarScalePost (WL_DRAW.C) before each call (the debug ShapeTest moves bufferofs
; between calls). Near, keeps everything but AX.
;---------------------------------------------------------------------------------------------
global	_R5EPatch
_R5EPatch:
	mov	ax,[_bufferofs]
	mov	[cs:..@r5ebo0+2],ax
	mov	[cs:..@r5ebo1+2],ax
	mov	ax,[_maxscaleshl2]
	mov	[cs:..@r5ems0+2],ax
	mov	[cs:..@r5ems1+1],ax
	mov	[cs:..@r5ems2+2],ax
	mov	[cs:..@r5ems3+1],ax
	ret								; (the sites are strict word: add di / cmp bx,imm16 81 /r with the
									; imm at +2, mov bx,imm16 BB with the imm at +1)

segment WL_DRAW_TEXT
	FDLABEL	dr1					; FULLDET: this object's code ends (FD_COPY.INC)
; FULLDET: the full-detail ScalePost as a far routine, for WL_DR_A.ASM's way to it (_fd_drtab)
global	_ScalePostFF
_ScalePostFF:
	call	_ScalePost					; (FD_COPY.INC: _ScalePostF)
	retf
