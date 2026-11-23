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
	call	far %1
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
segment WL_DR_A_TEXT public class=CODE align=2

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




;============================
;
; AsmRefresh
;
;
;============================

global	_AsmRefresh
_AsmRefresh:					; PROC AsmRefresh (no args: no bp frame)

	push	si
	push	di
	push	bp


	mov	word [_pixx],0
;---------------------------------------------------------------------------
;
; Setup to trace a ray through pixx view pixel
;
; CX : angle of the ray through pixx
; ES : points to segment of finetangent array for this block of code
;
; Upon entrance to initialize block
;
; BX : xpartial
; BP : ypartial
;
;---------------------------------------------------------------------------
	align	2
pixxloop:
	mov	ax,SEG _finetangent
	mov	es,ax
	mov	cx,[_midangle]			; center of view area
	mov	bx,[_pixx]
	shl	bx,1
	add	cx,[_pixelangle+bx]		; delta for this pixel
	cmp	cx,0
	jge	not0
;----------
;
; -90 - -1 degree arc
;
;----------
	add	cx,FINEANGLES			; -90 is the same as 270
	jmp	entry360

not0:
	cmp	cx,DEG90
	jge	not90
;----------
;
; 0-89 degree arc
;
;----------
entry90:
	mov	word [_xtilestep],1			; xtilestep = 1
	mov	word [_ytilestep],-1			; ytilestep = -1
	mov	byte [cs:horizop],OP_JGE	; patch a jge in
	mov	byte [cs:vertop],OP_JLE		; patch a jle in
	mov	bx,DEG90-1
	sub	bx,cx
	shl	bx,2
	mov	ax,[es:bx]
	mov	dx,[es:bx+2]
	mov	[_xstep],ax
	mov	[_xstep+2],dx		; xstep = finetangent[DEG90-1-angle]
	mov	bx,cx
	shl	bx,2
	mov	ax,[es:bx]
	mov	dx,[es:bx+2]
	neg	dx
	neg	ax
	sbb	dx,0
	mov	[_ystep],ax
	mov	[_ystep+2],dx		; ystep = -finetangent[_angle]

	mov	bx,[_xpartialup]			; xpartial = xpartialup
	mov	bp,[_ypartialdown]		; ypartial = ypartialdown
	jmp	initvars

not90:
	cmp	cx,DEG180
	jge	not180
;----------
;
; 90-179 degree arc
;
;----------
	mov	ax,-1
	mov	[_xtilestep],ax			; xtilestep = -1
	mov	[_ytilestep],ax			; ytilestep = -1
	mov	byte [cs:horizop],OP_JLE	; patch a jle in
	mov	byte [cs:vertop],OP_JLE		; patch a jle in

	mov	bx,cx
	shl	bx,2
	mov	ax,[es:bx-DEG90*4]
	mov	dx,[es:bx+2-DEG90*4]
	neg	dx
	neg	ax
	sbb	dx,0
	mov	[_xstep],ax
	mov	[_xstep+2],dx		; xstep = -finetangent[angle-DEG90]
	mov	bx,DEG180-1
	sub	bx,cx
	shl	bx,2
	mov	ax,[es:bx]
	mov	dx,[es:bx+2]
	neg	dx
	neg	ax
	sbb	dx,0
	mov	[_ystep],ax
	mov	[_ystep+2],dx		; ystep = -finetangent[DEG180-1-angle]

	mov	bx,[_xpartialdown]		; xpartial = xpartialdown
	mov	bp,[_ypartialdown]		; ypartial = ypartialdown
	jmp	initvars

not180:
	cmp	cx,DEG270
	jge	not270
;----------
;
; 180-269 degree arc
;
;----------
	mov	word [_xtilestep],-1			; xtilestep = -1
	mov	word [_ytilestep],1			; ytilestep = 1
	mov	byte [cs:horizop],OP_JLE	; patch a jle in
	mov	byte [cs:vertop],OP_JGE		; patch a jge in

	mov	bx,DEG270-1
	sub	bx,cx
	shl	bx,2
	mov	ax,[es:bx]
	mov	dx,[es:bx+2]
	neg	dx
	neg	ax
	sbb	dx,0
	mov	[_xstep],ax
	mov	[_xstep+2],dx		; xstep = -finetangent[DEG270-1-angle]
	mov	bx,cx
	shl	bx,2
	mov	ax,[es:bx-DEG180*4]
	mov	dx,[es:bx+2-DEG180*4]
	mov	[_ystep],ax
	mov	[_ystep+2],dx		; ystep = finetangent[angle-DEG180]

	mov	bx,[_xpartialdown]		; xpartial = xpartialdown
	mov	bp,[_ypartialup]			; ypartial = ypartialup
	JMPF	initvars


not270:
	cmp	cx,DEG360
	jge	not360
;----------
;
; 270-359 degree arc
;
;----------
entry360:
	mov	ax,1
	mov	[_xtilestep],ax			; xtilestep = 1
	mov	[_ytilestep],ax			; ytilestep = 1
	mov	byte [cs:horizop],OP_JGE	; patch a jge in
	mov	byte [cs:vertop],OP_JGE		; patch a jge in

	mov	bx,cx
	shl	bx,2
	mov	ax,[es:bx-DEG270*4]
	mov	dx,[es:bx+2-DEG270*4]
	mov	[_xstep],ax
	mov	[_xstep+2],dx		; xstep = finetangent[angle-DEG270]
	mov	bx,DEG360-1
	sub	bx,cx
	shl	bx,2
	mov	ax,[es:bx]
	mov	dx,[es:bx+2]
	mov	[_ystep],ax
	mov	[_ystep+2],dx		; ystep = finetangent[DEG360-1-angle]

	mov	bx,[_xpartialup]			; xpartial = xpartialup
	mov	bp,[_ypartialup]			; ypartial = ypartialup
	JMPF	initvars


not360:
;----------
;
; 360-449 degree arc
;
;----------
	sub	cx,FINEANGLES			; -449 is the same as 89
	jmp	entry90

;---------------------------------------------------------------------------
;
; initialise variables for intersection testing
;
;---------------------------------------------------------------------------
initvars:
	call	xpartialbyystep	; xpartial is in BX
	add	ax,[_viewy]
	adc	dx,[_viewy+2]
	mov	[_yintercept],ax
	mov	[_yintercept+2],dx

	mov	si,[_focaltx]
	add	si,[_xtilestep]
	mov	[_xtile],si					; xtile = focaltx+xtilestep
	shl	si,6
	add	si,dx						; xspot = (xtile<<6) + yinttile


	call	ypartialbyxstep	; ypartial is in BP
	add	ax,[_viewx]
	adc	dx,[_viewx+2]
	mov	[_xintercept],ax
	mov	cx,dx

	mov	bx,[_focalty]
	add	bx,[_ytilestep]
	mov	bp,bx						; ytile = focalty+ytilestep
	mov	di,dx
	shl	di,6
	add	di,bx						; yspot = (xinttile<<6) + ytile

	mov	bx,[_xtile]
	mov	dx,[_yintercept+2]
	mov	ax,SCREENSEG
	mov	es,ax						; faster than mov es,[screenseg]


;---------------------------------------------------------------------------
;
; trace along this angle until we hit a wall
;
; CORE LOOP!
;
; All variables are killed when a wall is hit
;
; AX : scratch
; BX : xtile
; CX : high word of xintercept
; DX : high word of yintercept
; SI : xspot (yinttile<<6)+xtile (index into tilemap and spotvis)
; DI : yspot (xinttile<<6)+ytile (index into tilemap and spotvis)
; BP : ytile
; ES : screenseg
;
;---------------------------------------------------------------------------

;-----------
;
; check intersections with vertical walls
;
;-----------

	align	2
vertcheck:
	cmp	dx,bp
vertop:								; 0x7e = jle (ytilestep==-1)
	jle	horizentry					; 0x7d = jge (ytilestep==1)
vertentry:
	test byte [_tilemap+si],0ffh		; tilehit = *((byte *)tilemap+xspot);
	jnz	hitvert
passvert:
	mov	byte [_spotvis+si],1			; *((byte *)spotvis+xspot) = true;
	add	bx,[_xtilestep]				; xtile+=xtilestep
	mov	ax,[_ystep]
	add	[_yintercept],ax		; yintercept += ystep
	adc	dx,[_ystep+2]
	mov	si,bx
	shl	si,6
	add	si,dx						; xspot = (xtile<<6)+yinttile
	jmp	vertcheck

	align	2
hitvert:
	mov	al,byte [_tilemap+si]		; tilehit = *((byte *)tilemap+xspot);
	mov	[_tilehit],al
	or	al,al						; set flags
	jns	notvertdoor
	jmp	vertdoor
notvertdoor:
	SKIPUNDRAWN
	mov	word [_xintercept],0
	mov	[_xintercept+2],bx
	mov	[_xtile],bx
	mov	[_yintercept+2],dx
	mov	[_ytile],dx
	HITCALL	_HitVertWall
	JMPF	nextpix


;-----------
;
; check intersections with horizontal walls
;
;-----------
	align	2
horizcheck:
	cmp	cx,bx
horizop:							; 0x7e = jle (xtilestep==-1)
	jle	vertentry					; 0x7d = jge (xtilestep==1)
horizentry:
	test byte [_tilemap+di],0ffh		; tilehit = *((byte *)tilemap+yspot);
	jnz	hithoriz
passhoriz:
	mov	byte [_spotvis+di],1			; *((byte *)spotvis+yspot) = true;
	add	bp,[_ytilestep]				; ytile+=ytilestep
	mov	ax,[_xstep]
	add	[_xintercept],ax		; xintercept += xstep
	adc	cx,[_xstep+2]
	mov	di,cx
	shl	di,6
	add	di,bp						; yspot = (xinttile<<6)+ytile
	jmp	horizcheck

	align	2
hithoriz:
	mov	al,byte [_tilemap+di]		; tilehit = *((byte *)tilemap+yspot);
	mov	[_tilehit],al
	or	al,al						; set flags
	js	horizdoor
	SKIPUNDRAWN
	mov	[_xintercept+2],cx
	mov	[_xtile],cx
	mov	word [_yintercept],0
	mov	[_yintercept+2],bp
	mov	[_ytile],bp
	HITCALL	_HitHorizWall
	JMPF	nextpix

;---------------------------------------------------------------------------
;
; next pixel over
;
;---------------------------------------------------------------------------

nextpix:
	mov	ax,[_pixx]
	inc	ax
	mov	[_pixx],ax
	cmp	ax,[_viewwidth]
	jge	done
	jmp	pixxloop
done:
	pop	bp
	pop	di
	pop	si
	retf

;===========================================================================

;=============
;
; hit a special horizontal wall, so find which coordinate a door would be
; intersected at, and check to see if the door is open past that point
;
;=============
horizdoor:
	mov	[_xtile],bx					; save off live register variables
	mov	[_yintercept+2],dx

	test al,040h      				; both high bits set == pushable wall
	jnz	horizpushwall

	mov	bx,ax
	and	bx,7fh						; strip high bit
	shl	bx,1                        ; index into word width door table

	mov	ax,[_xstep]
	mov	dx,[_xstep+2]
	sar	dx,1
	rcr ax,1						; half a step gets to door position

	add	ax,[_xintercept]		; add half step to current intercept pos
	adc	dx,cx						; CX hold high word of xintercept

	cmp	cx,dx						; is it still in the same tile?
	je	hithmid
;
; midpoint is outside tile, so it hit the side of the wall before a door
;
continuehoriz:
	mov	bx,[_xtile]					; reload register variables
	mov	dx,[_yintercept+2]
	jmp	passhoriz					; continue tracing
;
; the trace hit the door plane at pixel position AX, see if the door is
; closed that much
;
hithmid:
	cmp	ax,[_doorposition+bx]		; position of leading edge of door
	jb	continuehoriz
;
; draw the door
;
	SKIPUNDRAWN
	mov	[_xintercept],ax		; save pixel intercept position
	mov	[_xintercept+2],cx

	mov	word [_yintercept],8000h		; intercept in middle of tile
	mov	[_yintercept+2],bp

	HITCALL	_HitHorizDoor
	jmp	nextpix

;============
;
; hit a sliding horizontal wall
;
;============

horizpushwall:
	mov	ax,[_xstep+2]			; multiply xstep by pwallmove (0-63)
	mul	word [_pwallpos]
	mov	bx,ax
	mov	ax,[_xstep]
	mul	word [_pwallpos]
	add	dx,bx

	sar	dx,1						; then divide by 64 to accomplish a
	rcr ax,1						; fixed point multiplication
	sar	dx,1
	rcr ax,1
	sar	dx,1
	rcr ax,1
	sar	dx,1
	rcr ax,1
	sar	dx,1
	rcr ax,1
	sar	dx,1
	rcr ax,1

	add	ax,[_xintercept]		; add partial step to current intercept
	adc	dx,cx						; CX hold high word of xintercept

	cmp	cx,dx						; is it still in the same tile?
	jne	continuehoriz				; no, it hit the side

;
; draw the pushable wall at the new height
;
	SKIPUNDRAWN
	mov	[_xintercept],ax		; save pixel intercept position
	mov	[_xintercept+2],dx

	mov	[_yintercept+2],bp
	mov	word [_yintercept],0

	HITCALL	_HitHorizPWall
	jmp	nextpix



;===========================================================================

;=============
;
; hit a special vertical wall, so find which coordinate a door would be
; intersected at, and check to see if the door is open past that point
;
;=============
vertdoor:
	mov	[_xtile],bx					; save off live register variables
	mov	[_yintercept+2],dx

	test al,040h      				; both high bits set == pushable wall
	jnz	vertpushwall

	mov	bx,ax
	and	bx,7fh						; strip high bit
	shl	bx,1                        ; index into word width doorposition

	mov	ax,[_ystep]
	mov	dx,[_ystep+2]
	sar	dx,1
	rcr ax,1						; half a step gets to door position

	add	ax,[_yintercept]		; add half step to current intercept pos
	adc	dx,[_yintercept+2]

	cmp	[_yintercept+2],dx		; is it still in the same tile?
	je	hitvmid
;
; midpoint is outside tile, so it hit the side of the wall before a door
;
continuevert:
	mov	bx,[_xtile]					; reload register variables
	mov	dx,[_yintercept+2]
	jmp	passvert					; continue tracing
;
; the trace hit the door plane at pixel position AX, see if the door is
; closed that much
;
hitvmid:
	cmp	ax,[_doorposition+bx]		; position of leading edge of door
	jb	continuevert
;
; draw the door
;
	SKIPUNDRAWN
	mov	[_yintercept],ax		; save pixel intercept position
	mov	word [_xintercept],8000h		; intercept in middle of tile
	mov	ax,[_xtile]
	mov	[_xintercept+2],ax

	HITCALL	_HitVertDoor
	jmp	nextpix

;============
;
; hit a sliding vertical wall
;
;============

vertpushwall:
	mov	ax,[_ystep+2]			; multiply ystep by pwallmove (0-63)
	mul	word [_pwallpos]
	mov	bx,ax
	mov	ax,[_ystep]
	mul	word [_pwallpos]
	add	dx,bx

	sar	dx,1						; then divide by 64 to accomplish a
	rcr ax,1						; fixed point multiplication
	sar	dx,1
	rcr ax,1
	sar	dx,1
	rcr ax,1
	sar	dx,1
	rcr ax,1
	sar	dx,1
	rcr ax,1
	sar	dx,1
	rcr ax,1

	add	ax,[_yintercept]		; add partial step to current intercept
	adc	dx,[_yintercept+2]

	cmp	[_yintercept+2],dx		; is it still in the same tile?
	jne	continuevert				; no, it hit the side

;
; draw the pushable wall at the new height
;
	SKIPUNDRAWN
	mov	[_yintercept],ax		; save pixel intercept position
	mov	[_yintercept+2],dx

	mov	bx,[_xtile]
	mov	[_xintercept+2],bx
	mov	word [_xintercept],0

	HITCALL	_HitVertPWall
	jmp	nextpix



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

global	_ScalePost
_ScalePost:
	push	bp
	mov	bp,sp
	push	si
	push	di


	mov	ax,SCREENSEG
	mov	es,ax

	mov	bx,[_postx]
	shl	bx,1
	mov	bp,[_wallheight+bx]		; fractional height (low 3 bits frac)
	and	bp,strict word 0xfff8	; bp = heightscaler*4 (Borland's imm16 form)
	shr	bp,1
	cmp	bp,[_maxscaleshl2]
	jle	.heightok
	mov	bp,[_maxscaleshl2]
.heightok:
	add	bp,_fullscalefarcall
	;
	; scale a byte wide strip of wall
	;
	mov	bx,[_postx]
	mov	di,bx
	shr	di,2						; X in bytes
	add	di,[_bufferofs]

	and	bx,strict word 3			; (Borland's imm16 form)
	shl	bx,3						; bx = pixel*8+pixwidth
	add	bx,[_postwidth]

	mov	al,[_mapmasks1-1+bx]		; -1 because no widths of 0
	mov	dx,SC_INDEX+1
	out	dx,al						; set bit mask register
	lds	si,[_postsource]
	call	far [bp]				; scale the line of pixels

	mov	al,[ss:_mapmasks2-1+bx]		; -1 because no widths of 0
	or	al,al
	jz	.nomore

	;
	; draw a second byte for vertical strips that cross two bytes
	;
	inc	di
	out	dx,al						; set bit mask register
	call	far [bp]				; scale the line of pixels

	mov	al,[ss:_mapmasks3-1+bx]		; -1 because no widths of 0
	or	al,al
	jz	.nomore
	;
	; draw a third byte for vertical strips that cross three bytes
	;
	inc	di
	out	dx,al						; set bit mask register
	call	far [bp]				; scale the line of pixels


.nomore:
	mov	ax,ss
	mov	ds,ax

	pop	di
	pop	si
	pop	bp
	retf
