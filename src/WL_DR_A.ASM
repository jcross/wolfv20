; WL_DR_A.ASM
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
segment FINETANGENT_DATA private class=FAR_DATA align=16
group FINETANGENT_GROUP FINETANGENT_DATA

global	_finetangent
_finetangent:
	times FINEANGLES/4 dd 0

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



%include "C1_DR.INC"	; C1: T05's interpolation on T06's DDA (one AsmRefresh for both)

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

global	_ScalePost
_ScalePost:
	push	bp
	push	si

	mov	bx,[_postx]
	mov	di,bx
	shl	bx,1
	mov	bp,[_wallheight+bx]		; fractional height (low 3 bits frac)
	shr	bp,1
	and	bp,byte 0fffch			; bp = heightscaler*4: (h & ~7) >> 1
	cmp	bp,[_maxscaleshl2]
	jg	.clamp
.heightok:
;
; C1: T08's ScalePost for the compact wall scalers (SC_STOS: "stosb / add di,cx", CX = 79, DI
; moves; SC_LODS: SI moves too), the paths of the far SC_STOS ScalePost above: the second byte's
; mask waits in AH (the scaler keeps AH, BX, CX, DX, BP), DI (and SI) are saved around every
; call but the last. A one-byte post saves nothing.
;
	mov	bx,di
	shr	di,2					; X in bytes
	add	di,[_bufferofs]
	and	bx,byte 3
	shl	bx,3					; bx = pixel*8+pixwidth
	add	bx,[_postwidth]

	mov	ax,SCREENSEG
	mov	es,ax
	mov	al,[_mapmasks1-1+bx]	; -1 because no widths of 0
	mov	dx,SC_INDEX+1
	out	dx,al					; set bit mask register
	mov	ah,[_mapmasks2-1+bx]	; second byte (the scaler keeps AH)
	mov	cx,SCREENBWIDE-1		; stosb adds the 1
	lds	si,[_postsource]
	or	ah,ah
	jnz	.swide
	call	far [bp+_fullscalefarcall]	; one byte: nothing to restore
.snomore:
	mov	ax,ss
	mov	ds,ax
	pop	si
	pop	bp
	ret

.clamp:
	mov	bp,[_maxscaleshl2]
	jmp	short .heightok

.swide:
	push	di
	push	si
	call	far [bp+_fullscalefarcall]	; first byte
	pop	si
	pop	di
	inc	di
	mov	al,ah
	out	dx,al
	mov	ah,[ss:_mapmasks3-1+bx]
	or	ah,ah
	jz	.slast
	push	di
	push	si
	call	far [bp+_fullscalefarcall]	; second byte of three
	pop	si
	pop	di
	inc	di
	mov	al,ah
	out	dx,al
.slast:
	call	far [bp+_fullscalefarcall]	; last byte
	jmp	short .snomore
