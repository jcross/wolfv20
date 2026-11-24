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
scbase		dw	0				; screen offset of row 0 of this column
scscreen	dw	SCREENSEG

segment WL_SC_A_TEXT public class=CODE align=1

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

	mov	bx,[_slinex]
%define SLW [_slinewidth]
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


%include "SP2_SC.INC"				; SP2A: T21A's routine, reworked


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


global	_SP2NextActor
_SP2NextActor:
.next:
	mov	bx,[bx+OB_NEXT]
	test	bx,bx
	jz	short .ret					; the end of the list
	mov	si,[bx+OB_STATE]
	cmp	word [si+ST_SHAPE],0
	je	short .next					; no shape
	mov	si,[bx+OB_TILEX]
	shl	si,6
	add	si,[bx+OB_TILEY]			; spotloc = (tilex<<6)+tiley
	mov	di,si
	add	si,_spotvis
	cmp	al,[si]
	je	short .ret					; its own tile
	cmp	al,[si-1]
	je	short .t1
.c1:
	cmp	al,[si+1]
	je	short .t2
.c2:
	cmp	al,[si-65]
	je	short .t3
.c3:
	cmp	al,[si-64]
	je	short .t4
.c4:
	cmp	al,[si-63]
	je	short .t5
.c5:
	cmp	al,[si+65]
	je	short .t6
.c6:
	cmp	al,[si+64]
	je	short .t7
.c7:
	cmp	al,[si+63]
	je	short .t8
.c8:
	and	byte [bx+OB_FLAGS],~FL_VISABLE & 0ffh
	jmp	short .next
.ret:
	retf
.t1:
	cmp	byte [di+_tilemap-1],0
	je	short .ret
	jmp	short .c1
.t2:
	cmp	byte [di+_tilemap+1],0
	je	short .ret
	jmp	short .c2
.t3:
	cmp	byte [di+_tilemap-65],0
	je	short .ret
	jmp	short .c3
.t4:
	cmp	byte [di+_tilemap-64],0
	je	short .ret
	jmp	short .c4
.t5:
	cmp	byte [di+_tilemap-63],0
	je	short .ret
	jmp	short .c5
.t6:
	cmp	byte [di+_tilemap+65],0
	je	short .ret
	jmp	short .c6
.t7:
	cmp	byte [di+_tilemap+64],0
	je	short .ret
	jmp	short .c7
.t8:
	cmp	byte [di+_tilemap+63],0
	je	short .ret
	jmp	short .c8


%include "SP2_XF.INC"				; SP2C: the sprite transforms
