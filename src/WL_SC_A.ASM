; WL_SC_A.ASM
;
; ScaleLine, from WL_SCALE.C, where it was "void near ScaleLine (void)" in Borland inline asm.
; It uses BP as a general register and changes DS, which a Watcom _asm block must not, so it
; moved here. The body is the same instructions as Borland's (it gave the function a push bp /
; mov bp,sp frame and saved SI and DI); it is far and cdecl here (C prototype:
; void __cdecl ScaleLine (void)) and keeps SI DI BP DS.
;
; Draws one scaled sprite column, slinewidth pixels wide at slinex: linecmds (segment:offset)
; points at the shape's segment list for the column, linescale's high word is the segment of the
; compiled scaler. A RETF is patched into the scaler at each segment's end and removed after.

	cpu	186

; FULLDET: both renderers in one EXE (FULLDET.H); this file is the 4-pixel renderer's
%include "FULLDET.INC"

SCREENSEG	equ	0a000h
SC_INDEX	equ	03C4h
OP_RETF		equ	0cbh


segment _DATA public class=DATA align=2
group DGROUP _DATA

extern	_linescale		;DWORD (long; high word = scaler segment, low word = entry offset)
extern	_linecmds		;DWORD (unsigned far *)
extern	_slinex			;WORD
extern	_slinewidth		;WORD
extern	_bufferofs		;WORD
extern	_mapmasks1		;BYTE [4][8]
extern	_mapmasks2		;BYTE [4][8]
extern	_mapmasks3		;BYTE [4][8]
extern	_mask1			;BYTE
extern	_mask2			;BYTE
extern	_mask3			;BYTE

;
; T20: the scalers are the shared compact ones (WL_SCALE.C
; BuildCompactCode): "stosb / add di,cx" per pixel, CX = SCREENBWIDE-1, and DI moves. Before
; each call DI = column + rowofs[start] (the row of the first pixel at codeofs[start]); the
; byte the RETF replaces is kept in AH (the scaler changes only AL, DI). The scaler segment is
; kept in DX on the one-byte path (DX is free after its OUT) and reloaded from linescale+2 on the
; others (CX holds the stride now).
;
SCREENBWIDE	equ	80
ROWOFS		equ	65*4			; t_compscale.rowofs, from codeofs

; S2E: the sprite scalers load texels with lodsb (WL_SCALE.C
; BuildS2SpriteCode), so SI moves: the code at codeofs[src] wants SI on texel src of the
; segment, SI = top + start. In: SI = start*2 (the table offset). The 2- and 3-byte columns call
; the scaler once per byte, so SI is saved with DI around the non-final calls.
%macro S2TOPSI 0
	shr	si,1
	add	si,[ds:bp+2]
%endmacro
%macro S2SAVE 0
	push	di
	push	si
%endmacro
%macro S2REST 0
	pop	si
	pop	di
%endmacro

segment _DATA
global	scbase, scscreen
scbase		dw	0				; screen offset of row 0 of this column
scscreen	dw	SCREENSEG

segment WL_SC_A_TEXT public class=CODE align=1
	FDLABEL	sc0					; FULLDET: this object's code starts (FULLDET.INC; T20's branch)

; (a macro, expanded once below)
%macro T20SCALELINE 0
global	_ScaleLine
_ScaleLine:
	push	bp
	mov	bp,sp
	push	si
	push	di

	mov	es,[_linescale+2]			; segment of scaler

	mov bp,[_linecmds]
	mov	dx,SC_INDEX+1				; to set SC_MAPMASK

;
; T74's sampling: the byte of each column 4k+1 of the span, drawn
; as pixels 4k..4k+3 (masks 0Fh from the tables: the frame's map mask is 0Fh anyway)
;
	mov	ax,[_slinex]
	mov	si,[_slinewidth]
	add	si,ax						; the end of the span
	mov	bx,1
	sub	bx,ax
	and	bx,strict word 3
	add	bx,ax						; the first column 4k+1 in the span
	sub	si,bx
	jg	.t74some
	jmp	.t70none					; none: nothing to draw
.t74some:
	dec	bx							; 4k
	cmp	si,4
	mov	si,4
	jbe	.t74one
	mov	si,8						; and 4k+4..4k+7
.t74one:
%define SLW si
	mov	di,bx
	shr	di,2						; X in bytes
	add	di,[_bufferofs]
	mov	[scbase],di
	and	bx,strict word 3
	shl	bx,3
	add	bx,SLW						; bx = (pixel*8+pixwidth)
	mov	cx,SCREENBWIDE-1			; stride for the scaler
	mov	al,[_mapmasks3-1+bx]		; -1 because pixwidth of 1 is first
	mov	ds,[_linecmds+2]
	or	al,al
	jz	.notthreebyte				; scale across three bytes
	jmp	near .threebyte
.notthreebyte:
	mov	al,[ss:_mapmasks2-1+bx]		; -1 because pixwidth of 1 is first
	or	al,al
	jnz	.twobyte					; scale across two bytes

;
; one byte scaling
;
	mov	al,[ss:_mapmasks1-1+bx]		; -1 because pixwidth of 1 is first
	out	dx,al						; set map mask register

.scalesingle:

	mov	bx,[ds:bp]					; table location of rtl to patch
	or	bx,bx
	jz	.linedone					; 0 signals end of segment list
	mov	si,[ds:bp+4]				; table location of entry spot
	mov	ax,[es:si]
	mov	[ss:_linescale],ax			; call here to start scaling
	mov	di,[es:si+ROWOFS]			; row of the first pixel there
	add	di,[ss:scbase]
	mov	bx,[es:bx]
	mov	ah,[es:bx]					; save old value (the scaler keeps AH)
	mov	byte [es:bx],OP_RETF		; patch a RETF in
	S2TOPSI							; SI = corrected top of shape for this segment
	add	bp,6						; next segment list

	mov	dx,es						; segment of scaler (DX is free after the OUT)
	mov	es,[ss:scscreen]
	call	far [ss:_linescale]		; scale the segment of pixels

	mov	es,dx						; segment of scaler
	mov	[es:bx],ah					; unpatch the RETF
	jmp	.scalesingle				; do the next segment


;
; done
;
.linedone:
	mov	ax,ss
	mov	ds,ax
.t70none:
	pop	di							; C "return;"
	pop	si
	pop	bp
	retf

;
; two byte scaling
;
.twobyte:
	mov	[ss:_mask2],al
	mov	al,[ss:_mapmasks1-1+bx]		; -1 because pixwidth of 1 is first
	mov	[ss:_mask1],al

.scaledouble:

	mov	bx,[ds:bp]					; table location of rtl to patch
	or	bx,bx
	jz	.linedone					; 0 signals end of segment list
	mov	si,[ds:bp+4]				; table location of entry spot
	mov	ax,[es:si]
	mov	[ss:_linescale],ax			; call here to start scaling
	mov	di,[es:si+ROWOFS]			; row of the first pixel there
	add	di,[ss:scbase]
	mov	bx,[es:bx]
	mov	ah,[es:bx]					; save old value (the scaler keeps AH)
	mov	byte [es:bx],OP_RETF		; patch a RETF in
	S2TOPSI							; SI = corrected top of shape for this segment
	add	bp,6						; next segment list

	mov	es,[ss:scscreen]
	mov	al,[ss:_mask1]
	out	dx,al						; set map mask register
	S2SAVE
	call	far [ss:_linescale]		; scale the segment of pixels
	S2REST
	inc	di
	mov	al,[ss:_mask2]
	out	dx,al						; set map mask register
	call	far [ss:_linescale]		; scale the segment of pixels

	mov	es,[ss:_linescale+2]		; segment of scaler
	mov	[es:bx],ah					; unpatch the RETF
	jmp	.scaledouble				; do the next segment


;
; three byte scaling
;
.threebyte:
	mov	[ss:_mask3],al
	mov	al,[ss:_mapmasks2-1+bx]		; -1 because pixwidth of 1 is first
	mov	[ss:_mask2],al
	mov	al,[ss:_mapmasks1-1+bx]		; -1 because pixwidth of 1 is first
	mov	[ss:_mask1],al

.scaletriple:

	mov	bx,[ds:bp]					; table location of rtl to patch
	or	bx,bx
	jz	.linedone					; 0 signals end of segment list
	mov	si,[ds:bp+4]				; table location of entry spot
	mov	ax,[es:si]
	mov	[ss:_linescale],ax			; call here to start scaling
	mov	di,[es:si+ROWOFS]			; row of the first pixel there
	add	di,[ss:scbase]
	mov	bx,[es:bx]
	mov	ah,[es:bx]					; save old value (the scaler keeps AH)
	mov	byte [es:bx],OP_RETF		; patch a RETF in
	S2TOPSI							; SI = corrected top of shape for this segment
	add	bp,6						; next segment list

	mov	es,[ss:scscreen]
	mov	al,[ss:_mask1]
	out	dx,al						; set map mask register
	S2SAVE
	call	far [ss:_linescale]		; scale the segment of pixels
	S2REST
	inc	di
	mov	al,[ss:_mask2]
	out	dx,al						; set map mask register
	S2SAVE
	call	far [ss:_linescale]		; scale the segment of pixels
	S2REST
	inc	di
	mov	al,[ss:_mask3]
	out	dx,al						; set map mask register
	call	far [ss:_linescale]		; scale the segment of pixels

	mov	es,[ss:_linescale+2]		; segment of scaler
	mov	[es:bx],ah					; unpatch the RETF
	jmp	.scaletriple				; do the next segment
%endmacro
	T20SCALELINE


%include "T76.INC"					; T76 on SP4E (C6): SP4_DR.INC at full and 4-pixel detail


;=============================================================================================
; SP2B: DrawScaleds' actor scan (WL_DRAW.C, T21 + T09).
;
;   objtype *SP2NextActor (objtype *obj, byte stamp);	(BX, AL; returns BX)
;
; From obj->next on, the next actor whose state has a shape and whose tile, or one of the eight
; around it that is not a wall (tilemap 0), was seen this frame (spotvis = stamp): T09's SpotSeen
; test, the same nine reads in the same order. An actor with a shape whose test fails gets
; flags &= ~FL_VISABLE, as in the C loop; one without a shape is passed over untouched. NULL at
; the end of the list. The common case (the test fails) runs the compares without a taken jump.
;=============================================================================================
extern	_spotvis		;BYTE [64][64]
extern	_tilemap		;BYTE [64][64]

OB_STATE	equ	06h				; objtype.state
OB_FLAGS	equ	08h				; objtype.flags
OB_TILEX	equ	18h				; objtype.tilex
OB_TILEY	equ	1ah				; objtype.tiley
OB_NEXT		equ	38h				; objtype.next
ST_SHAPE	equ	02h				; statetype.shapenum
FL_VISABLE	equ	08h

segment WL_SC_A_TEXT


;
; SP3A: the same scan with fewer bus bytes per actor. Most actors fail
; the test, and a failing actor needs all nine reads; here each is a scasb (1 byte, against
; 3 for cmp al,[si+d8]) walking the three rows of the 3x3 block (ES = DGROUP), and the shape
; test moves behind the tile test: it is needed only when the tile test holds (an actor without
; a shape is passed over: the C loop continues before its test) or when FL_VISABLE is set on a
; failing actor (the C loop clears it, for an actor with a shape). A failing actor whose flag
; is already clear needs no write (the C loop's write would store the same byte). The tile
; reads are the C expression's (all reads, in another order: the same result).
;
global	_SP2NextActor
_SP2NextActor:
	push	es
	push	ds
	pop	es							; ES = DGROUP (spotvis) for scasb
	cmp	bx,[_player]
	jne	short .next					; (DrawScaleds' first call starts at the player)
	call	sp5aset					; this frame's half-plane
.next:
	mov	bx,[bx+OB_NEXT]
	test	bx,bx
	jz	short .ret					; the end of the list
	mov	si,[bx+OB_TILEX]			; SP5A: the frame's monotone axis (tilex or tiley)
sp5a_o1	equ	$-1
	cmp	si,byte 0					; its bound
sp5a_b	equ	$-1
	jle	short .fail					; (jle or jge) beyond it: none of the nine tiles is seen
sp5a_j	equ	$-2
	mov	di,[bx+OB_TILEY]			; the other axis
sp5a_o2	equ	$-1
	shl	si,6						; (shl di,6 when SI holds tiley)
sp5a_sh	equ	$-2
	add	si,di						; spotloc = (tilex<<6)+tiley
	lea	di,[si+_spotvis-65]
	scasb							; (tx-1, ty-1)
	je	short .m65
.c65:
	scasb							; (tx-1, ty)
	je	short .m64
.c64:
	scasb							; (tx-1, ty+1)
	je	short .m63
.c63:
	add	di,byte 61
	scasb							; (tx, ty-1)
	je	short .m1
.c1:
	scasb							; (tx, ty): its own tile
	je	short .seen
	scasb							; (tx, ty+1)
	je	short .p1
.cp1:
	add	di,byte 61
	scasb							; (tx+1, ty-1)
	je	short .p63
.cp63:
	scasb							; (tx+1, ty)
	je	short .p64
.cp64:
	scasb							; (tx+1, ty+1)
	je	short .p65
.fail:
	test	byte [bx+OB_FLAGS],FL_VISABLE
	jz	short .next					; not seen, and the flag is already clear
	mov	si,[bx+OB_STATE]
	cmp	word [si+ST_SHAPE],0
	je	short .next					; no shape: untouched
	and	byte [bx+OB_FLAGS],~FL_VISABLE & 0ffh
	jmp	short .next
.seen:
	mov	si,[bx+OB_STATE]
	cmp	word [si+ST_SHAPE],0
	je	short .next					; no shape: passed over
.ret:
	pop	es
	retf
.m65:
	cmp	byte [si+_tilemap-65],0
	je	short .seen
	jmp	short .c65
.m64:
	cmp	byte [si+_tilemap-64],0
	je	short .seen
	jmp	short .c64
.m63:
	cmp	byte [si+_tilemap-63],0
	je	short .seen
	jmp	short .c63
.m1:
	cmp	byte [si+_tilemap-1],0
	je	short .seen
	jmp	short .c1
.p1:
	cmp	byte [si+_tilemap+1],0
	je	short .seen
	jmp	short .cp1
.p63:
	cmp	byte [si+_tilemap+63],0
	je	short .seen
	jmp	short .cp63
.p64:
	cmp	byte [si+_tilemap+64],0
	je	short .seen
	jmp	short .cp64
.p65:
	cmp	byte [si+_tilemap+65],0
	je	short .seen
	jmp	short .fail					; (the last tile: a wall)

;
; SP5A: an actor whose nine tiles all lie beyond a half-plane that this
; frame's rays never enter fails the nine-tile test; the scan rejects it after one compare (and
; treats it as failing: FL_VISABLE as above). A ray of fine angle a (0..3599 as AsmRefresh
; normalizes it) steps its tiles with xtilestep = +1 in quadrants 0 and 3, -1 in 1 and 2, and
; ytilestep = -1 in 0 and 1, +1 in 2 and 3, from the focal tile on: every tile it marks has
; x >= focaltx (xtilestep +1) or x <= focaltx (-1), y <= focalty (-1) or y >= focalty (+1). The
; frame's rays have the angles midangle + pixelangle[x], within midangle -+ pixelangle[0], so
; the quadrants of those two ends bound every ray's (pixelangle[0] < 900: they are the same or
; adjacent, and two adjacent quadrants share one axis's step). With xtilestep +1 for every ray
; no tile left of focaltx is marked this frame, and an actor with tilex <= focaltx-2 has none of
; its nine tiles seen; likewise the three other half-planes. One axis is tested (X when both
; are monotone). Checked on every DrawScaleds call of the four demos.
;
extern	_player			;objtype *
extern	_midangle		;int
extern	_pixelangle		;int [MAXVIEWWIDTH]
extern	_focaltx		;int
extern	_focalty		;int

OP_JLE		equ	7eh
OP_JGE		equ	7dh

sp5aset:							; BX = the player, AL = the stamp: both kept
	push	ax
	push	cx
	push	dx
	mov	si,[_midangle]
	mov	di,si
	mov	cx,[_pixelangle]			; pixelangle[0], the largest
	sub	si,cx						; the first ray's angle
	add	di,cx						; the last ray's angle
	call	sp5quad
	xchg	si,di
	call	sp5quad						; SI = the last ray's quadrant, DI = the first's
	lea	ax,[si+1]
	lea	cx,[di+1]
	xor	cx,ax
	test	cl,2						; (q+1)&2: xtilestep -1 (quadrants 1 and 2)
	jnz	.y							; the rays' x steps differ: Y
	mov	byte [cs:sp5a_o1],OB_TILEX
	mov	byte [cs:sp5a_o2],OB_TILEY
	mov	byte [cs:sp5a_sh],0e6h		; shl si,6
	mov	dx,[_focaltx]
	test	al,2
	jnz	.minus						; xtilestep -1: marks x <= focaltx
	jmp	short .plus					; xtilestep +1: marks x >= focaltx
.y:
	mov	ax,si
	xor	ax,di
	test	al,2						; q&2: ytilestep +1 (quadrants 2 and 3)
	jnz	.none						; (never: adjacent quadrants share an axis)
	mov	byte [cs:sp5a_o1],OB_TILEY
	mov	byte [cs:sp5a_o2],OB_TILEX
	mov	byte [cs:sp5a_sh],0e7h		; shl di,6
	mov	dx,[_focalty]
	test	si,2
	jz	.minus						; ytilestep -1: marks y <= focalty
.plus:								; marks at >= f: reject t <= f-2
	dec	dx
	dec	dx
	mov	al,OP_JLE
	jmp	short .set
.minus:								; marks at <= f: reject t >= f+2
	inc	dx
	inc	dx
	mov	al,OP_JGE
.set:
	cmp	dx,127						; (a bound that does not fit the compare's byte: none)
	jg	.none
	cmp	dx,-128
	jl	.none
	mov	[cs:sp5a_b],dl
	mov	[cs:sp5a_j],al
	jmp	short .ret
.none:								; no rejection: tile <= -128 never holds
	mov	byte [cs:sp5a_o1],OB_TILEX
	mov	byte [cs:sp5a_o2],OB_TILEY
	mov	byte [cs:sp5a_sh],0e6h
	mov	byte [cs:sp5a_b],-128
	mov	byte [cs:sp5a_j],OP_JLE
.ret:
	pop	dx
	pop	cx
	pop	ax
	ret

sp5quad:							; SI = the quadrant (0..3) of the fine angle SI
									; (AsmRefresh: +3600 below 0, -3600 from 3600 on); changes CX
	test	si,si
	jns	.p
	add	si,3600
.p:
	cmp	si,3600
	jb	.n
	sub	si,3600
.n:
	mov	cx,si
	xor	si,si
	cmp	cx,900
	jb	.q
	inc	si
	cmp	cx,1800
	jb	.q
	inc	si
	cmp	cx,2700
	jb	.q
	inc	si
.q:
	ret


;=============================================================================================
; SP3C: DrawScaleds' draw order and draws, and ScaleShape's head.
;
;   void SP3DrawVis (int n);	(AX = n >= 1: vislist[0..n-1]); far
;
; The same stable insertion sort as DrawScaleds' C loop (an object goes before the ones whose
; viewheight is greater, signed), with a sentinel below order[0] (viewheight -32768: never
; greater) in place of the j > 0 test; then, for each object in that order, what ScaleShape
; does: PM_GetSpritePage (PM_GetPage (PMSpriteStart + shapenum)), scale = height >> 3, nothing
; for scale 0 or above maxscale (an unsigned compare, as in C), the scaler
; scaledirectory[scale], and ScaleShapeA (xcenter, shape, height, scaler, 0) for leftpix != 0,
; else ScaleShape's C loops (SP3ScaleShapeC, WL_SCALE.C). order[] is in the frame (SS = DS =
; DGROUP, as for the C code's order[]).
;=============================================================================================
extern	_vislist			;visobj_t [MAXVISABLE]: viewx, viewheight, shapenum
extern	_PMSpriteStart		;WORD
extern	_maxscale			;WORD (int)
extern	_scaledirectory		;WORD [MAXSCALEHEIGHT+1] (segments)
extern	PM_GetPage_			;far; AX -> AX (keeps BX CX DX SI DI)
extern	SP3ScaleShapeC_		;far; AX DX BX CX

SP3MAXVIS	equ	50				; MAXVISABLE (WL_DRAW.C)
%define	V_END	bp-2				; the end of vislist's n entries, then of order[]
%define	V_ORD	bp-4-2*SP3MAXVIS	; order[0]; order[-1] at V_ORD-2, the sentinel at V_ORD-6
SP3VLOCALS	equ	4+2*SP3MAXVIS+6

segment WL_SC_A_TEXT

global	_SP3DrawVis
_SP3DrawVis:
	push	bp
	mov	bp,sp
	sub	sp,SP3VLOCALS
	mov	cx,ax
	shl	ax,1
	add	ax,cx
	shl	ax,1						; 6n
	add	ax,_vislist
	mov	[V_END],ax
	lea	cx,[V_ORD]					; &order[0]
	mov	word [V_ORD-4],8000h		; the sentinel's viewheight
	lea	ax,[V_ORD-6]
	mov	[V_ORD-2],ax				; order[-1] = the sentinel
	mov	ax,cx						; AX = &order[i]
	mov	si,_vislist					; SI = &vislist[i]
.sort:
	mov	dx,[si+2]					; its viewheight
	mov	bx,ax						; BX = &order[j], j = i
	mov	di,[bx-2]					; order[j-1]
	cmp	[di+2],dx
	jle	short .put					; not greater: it stays after it
.shift:
	mov	[bx],di						; order[j] = order[j-1]
	dec	bx
	dec	bx
	mov	di,[bx-2]
	cmp	[di+2],dx
	jg	short .shift
.put:
	mov	[bx],si						; order[j] = &vislist[i]
	inc	ax
	inc	ax
	add	si,byte 6
	cmp	si,[V_END]
	jb	short .sort
	mov	[V_END],ax					; from here: the end of order[]
	mov	di,cx
.draw:								; DI = &order[i]
	mov	si,[di]
	push	di
	mov	ax,[si]						; viewx
	mov	dx,[si+4]					; shapenum
	mov	bx,[si+2]					; viewheight
	call	sp3scale
	pop	di
	inc	di
	inc	di
	cmp	di,[V_END]
	jb	short .draw
	mov	sp,bp
	pop	bp
	retf

;
; sp3scale: ScaleShape (AX = xcenter, DX = shapenum, BX = height). Changes AX BX CX DX SI ES.
;
sp3scale:
	push	ax
	push	bx
	mov	ax,[_PMSpriteStart]
	add	ax,dx
	call	far PM_GetPage_			; AX = the shape's segment
	pop	bx
	pop	dx							; xcenter
	mov	si,bx
	shr	si,3						; scale = height>>3
	jz	short .ret					; too far away
	cmp	si,[_maxscale]
	ja	short .ret					; too close
	mov	di,si						; SP5B: DI = scale
	shl	si,1
	mov	cx,[_scaledirectory+si]		; the scaler
	mov	es,ax
	cmp	word [es:0],0				; shape->leftpix
	je	short .c0
	;
	; SP5B: what _ScaleShapeA sends to SP2D's single run (scale at most 32
	; and below stepbytwo, leftpix < 31; not simple) goes straight to sp5pix (SP4_DR.INC), the
	; copy of this sprite's detail (T76: by the height, as below)
	;
	cmp	di,32
	ja	short .gen
	cmp	di,[_stepbytwo]
	jge	short .gen
	mov	si,[es:0]					; leftpix
	cmp	si,31
	jae	short .gen
	cmp	bx,T76HF
	jae	short .p5n1
	jmp	sp5pixf						; full detail
.p5n1:
	jmp	sp5pixq						; 4-pixel detail
.gen:
	xor	si,si
	push	si						; simple = 0
	push	cx						; scalerseg
	push	bx						; height
	push	ax						; shapeseg
	push	dx						; xcenter
	push	cs
	cmp	bx,T76HF					; T76S: is the box (2*scale pixels) narrower than T76S?
	jae	short .t76n1
	call	T76E1					; full detail
	jmp	short .t76c
.t76n1:
	call	T76E4					; 4-pixel detail
.t76c:
	add	sp,10
.ret:
	ret
.c0:								; leftpix 0 (no WL6 sprite has it): the C loops
	xchg	ax,dx					; AX = xcenter, DX = shape, BX = height, CX = scaler
	call	far SP3ScaleShapeC_
	ret

%include "SP4_XF.INC"				; SP4A: SP2C's transforms in registers

%include "SP5_DS.INC"				; SP5D: DrawScaleds in assembly


segment WL_SC_A_TEXT
	FDLABEL	sc1					; FULLDET: this object's code ends (FULLDET.INC)
segment SP4DRV_TEXT
	FDLABEL	dv1					; FULLDET: the end of this object's sprite drawers
%define FDDV0 T76DRV0			; their start: T76.INC's blob, or SP4_DR.INC's one drawer
global	_fdp_dv0
_fdp_dv0	equ	FDDV0
segment WL_SC_A_TEXT
; FULLDET: the far entries the C code calls here, each with a jmp far to its full-detail copy (in FD_TEXT;
; FULLDET.C's FD_Patch puts a jmp near to it over the entry)
extern	_ScaleLineF, _ScaleShapeAF, _SP4InstallDrvF, _SP4DrvSizeF, _SP5ScaledsF
global	_fd_sctab
_fd_sctab:	dw	_ScaleLine, .t0, _ScaleShapeA, .t1, _SP4InstallDrv, .t2, _SP4DrvSize, .t3, _SP5Scaleds, .t4, 0
.t0:	jmp	far _ScaleLineF
.t1:	jmp	far _ScaleShapeAF
.t2:	jmp	far _SP4InstallDrvF
.t3:	jmp	far _SP4DrvSizeF
.t4:	jmp	far _SP5ScaledsF
