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


;=============================================================================================
; T21A: ScaleShape's and SimpleScaleShape's column walk and ScaleLine's
; column drawing in one routine.
;
;   void __cdecl ScaleShapeA (int xcenter, unsigned shapeseg, unsigned height,
;                             unsigned scalerseg, int simple);
;
; The C wrappers (WL_SCALE.C) keep PM_GetSpritePage and the scale checks. This routine walks
; the texel columns exactly as the C loops do (the same clipping against the view, the same
; tests against wallheight[], the same trims and early stops), and draws each visible column
; as ScaleLine does (the same map masks and OUTs, the same segments, the same compiled scalers
; with the same RETF patch). What goes: the C loop's globals and far pointers, the far call and
; prologue of ScaleLine per column; a zero-width texel column costs one short loop.
; simple != 0: SimpleScaleShape (no clipping, no wallheight tests).
;
; The walker keeps DS = shape, ES = scaler (its width[] table), SI = &width[srcx],
; DI = slinex, CX = slinewidth; locals in the frame (SS:BP).
; Callers guarantee leftpix >= 1 (with leftpix 0 the C loops' unsigned srcx wraps; the C code
; runs then). No WL6 sprite has leftpix 0.
;=============================================================================================

extern	_viewwidth		;WORD
extern	_wallheight		;WORD [MAXVIEWWIDTH]

WIDTHOFS	equ	65*2			; t_compscale.width
SA_BWIDE	equ	80				; SCREENBWIDE
SA_ROWOFS	equ	65*4			; t_compscale.rowofs (T20)

segment _DATA
saentry		dw	0,0				; far entry into the scaler (offset, segment)
sascreen	dw	SCREENSEG
samask1		db	0
samask2		db	0
samask3		db	0
			db	0
sabase		dw	0				; T20: screen offset of row 0 of this column

segment WL_SC_A_TEXT

%define	XCENTER		bp+6
%define	SHAPESEG	bp+8
%define	HEIGHT		bp+10
%define	SCALER		bp+12
%define	SIMPLE		bp+14
%define	VW			bp-2			; viewwidth
%define	STOP		bp-4			; width pointer bound of the current side
%define	CMDK		bp-6			; the cmd word of the column at width pointer p is [ds:p+CMDK]
%define	BUFOFS		bp-8			; bufferofs

global	_ScaleShapeA
_ScaleShapeA:
	push	bp
	mov	bp,sp
	sub	sp,8
	push	si
	push	di
	push	ds

	mov	ax,[_viewwidth]
	mov	[VW],ax
	mov	ax,[_bufferofs]
	mov	[BUFOFS],ax
	mov	es,[SCALER]
	mov	[saentry+2],es				; DS = DGROUP still
	mov	ds,[SHAPESEG]

	; dataofs[t-leftpix] is at 4+2*(t-leftpix), width[t] at WIDTHOFS+2*t
	mov	ax,[0]						; shape->leftpix
	shl	ax,1
	mov	bx,4-WIDTHOFS
	sub	bx,ax
	mov	[CMDK],bx
	add	ax,WIDTHOFS
	mov	[STOP],ax					; &width[leftpix]
	cmp	word [SIMPLE],0
	je	.left
	jmp	.simple

;
; scale to the left (from pixel 31 to shape->leftpix), while slinex > 0
;
.left:
	mov	di,[XCENTER]				; slinex
	mov	si,WIDTHOFS+64				; &width[32]
	mov	bx,[STOP]
	test	di,di
	jg	.lskip
.lend_j:							; (keeps the loop's exits short jumps)
	jmp	.lend
.lskip:								; BX = &width[stopx]
	sub	si,2						; --srcx
	cmp	si,bx
	jb	.lend_j						; srcx < stopx
	mov	ax,[es:si]					; slinewidth = width[srcx]
	test	ax,ax
	jz	.lskip
	mov	cx,ax
	cmp	ax,1
	jne	.lmulti
	dec	di							; slinex--
	cmp	di,[VW]
	jge	.lnext						; slinex >= viewwidth
	mov	bx,di
	shl	bx,1
	mov	dx,[HEIGHT]
	cmp	[ss:_wallheight+bx],dx
	jae	.lnext						; obscured by closer wall
	call	drawcol.w1
.lnext:
	mov	bx,[STOP]
	test	di,di
	jg	.lskip						; slinex > 0
	jmp	.lend

.lmulti:							; multi pixel lines
	cmp	di,[VW]
	jle	.lm_in
	sub	di,cx						; slinex -= slinewidth
	mov	cx,[VW]
	sub	cx,di						; slinewidth = viewwidth-slinex
	cmp	cx,1
	jl	.lnext						; still off the right side
	jmp	.lm_vis
.lm_in:
	cmp	cx,di
	jle	.lm_le
	mov	cx,di						; slinewidth = slinex
.lm_le:
	sub	di,cx						; slinex -= slinewidth
.lm_vis:
	mov	bx,di
	shl	bx,1						; 2*slinex
	mov	ax,cx
	shl	ax,1
	add	ax,bx						; 2*(slinex+slinewidth)
	mov	dx,[HEIGHT]
	cmp	[ss:_wallheight+bx],dx
	jae	.lm_leftocc
	xchg	ax,bx					; leftvis
	cmp	[ss:_wallheight-2+bx],dx
	jb	.lm_draw					; rightvis
.lm_trimr:							; while (wallheight[slinex+slinewidth-1] >= height)
	dec	cx							;	slinewidth--;
	sub	bx,2
	cmp	[ss:_wallheight-2+bx],dx
	jae	.lm_trimr
.lm_draw:
	call	drawcol
	jmp	.lnext
.lm_leftocc:
	xchg	ax,bx
	cmp	[ss:_wallheight-2+bx],dx
	jae	.lnext						; totally obscured
	xchg	ax,bx
.lm_triml:							; while (wallheight[slinex] >= height)
	inc	di							;	{slinex++; slinewidth--;}
	dec	cx
	add	bx,2
	cmp	[ss:_wallheight+bx],dx
	jae	.lm_triml
	call	drawcol					; and the rest of the shape is gone

;
; scale to the right, while slinex < viewwidth
;
.lend:
	mov	di,[XCENTER]				; slinex
	mov	si,[STOP]					; &width[leftpix]
	cmp	si,WIDTHOFS+62
	jae	.r_first					; leftpix >= 31: from leftpix
	mov	si,WIDTHOFS+64				; else from 32
.r_first:
	mov	ax,[2]						; shape->rightpix
	shl	ax,1
	add	ax,WIDTHOFS+2
	mov	[STOP],ax					; &width[rightpix+1]
	sub	word [CMDK],2				; SI is one column past below (es lodsw)
	mov	bx,ax
	cmp	di,[VW]
	jl	.rskip
.done_j:							; (keeps the loop's exits short jumps)
	jmp	.done
.rskip:								; BX = &width[stopx+1]
	cmp	si,bx
	jae	.done_j						; srcx > stopx
	es	lodsw						; slinewidth = width[srcx]; ++srcx
	test	ax,ax
	jz	.rskip
	mov	cx,ax
	cmp	cx,1
	jne	.rmulti
	test	di,di
	jl	.rnext
	mov	bx,di
	shl	bx,1
	mov	dx,[HEIGHT]
	cmp	[ss:_wallheight+bx],dx
	jae	.rnext
	call	drawcol.w1
.rnext:
	mov	bx,[STOP]
	add	di,cx						; slinex += slinewidth
	cmp	di,[VW]
	jl	.rskip
	jmp	.done

.rmulti:							; multi pixel lines
	test	di,di
	jge	.rm_pos
	mov	ax,di
	neg	ax
	cmp	cx,ax
	jle	.rnext						; still off the left edge
	add	cx,di						; slinewidth += slinex
	xor	di,di						; slinex = 0
	jmp	.rm_vis
.rm_pos:
	mov	ax,di
	add	ax,cx
	cmp	ax,[VW]
	jle	.rm_vis
	mov	cx,[VW]
	sub	cx,di						; slinewidth = viewwidth-slinex
.rm_vis:
	mov	bx,di
	shl	bx,1
	mov	ax,cx
	shl	ax,1
	add	ax,bx
	mov	dx,[HEIGHT]
	cmp	[ss:_wallheight+bx],dx
	jae	.rm_leftocc
	xchg	ax,bx					; leftvis
	cmp	[ss:_wallheight-2+bx],dx
	jb	.rm_draw					; rightvis
.rm_trimr:
	dec	cx
	sub	bx,2
	cmp	[ss:_wallheight-2+bx],dx
	jae	.rm_trimr
	call	drawcol
	jmp	.done						; the rest of the shape is gone
.rm_draw:
	call	drawcol
	jmp	.rnext
.rm_leftocc:
	xchg	ax,bx
	cmp	[ss:_wallheight-2+bx],dx
	jae	.rnext						; totally obscured
	xchg	ax,bx
.rm_triml:
	inc	di
	dec	cx
	add	bx,2
	cmp	[ss:_wallheight+bx],dx
	jae	.rm_triml
	call	drawcol
	jmp	.rnext

;
; SimpleScaleShape: no clipping
;
.simple:
	mov	di,[XCENTER]
	mov	si,WIDTHOFS+64				; &width[32]
.sl_skip:
	sub	si,2
	cmp	si,[STOP]
	jb	.sl_end
	mov	cx,[es:si]
	jcxz	.sl_skip
	sub	di,cx						; slinex -= slinewidth
	call	drawcol
	jmp	.sl_skip
.sl_end:
	mov	di,[XCENTER]
	mov	si,[STOP]
	cmp	si,WIDTHOFS+62
	jae	.s_first
	mov	si,WIDTHOFS+64
.s_first:
	mov	ax,[2]						; shape->rightpix
	shl	ax,1
	add	ax,WIDTHOFS+2
	mov	[STOP],ax
.sr_loop:
	cmp	si,[STOP]
	jae	.done
	mov	cx,[es:si]
	jcxz	.sr_next
	call	drawcol
	add	di,cx						; slinex += slinewidth
.sr_next:
	add	si,2
	jmp	.sr_loop

.done:
	pop	ds
	pop	di
	pop	si
	mov	sp,bp
	pop	bp
	retf


;---------------------------------------------------------------------------------------------
; drawcol: ScaleLine's body for one column.
; In:  DI = slinex, CX = slinewidth (1-8), SI = &width[srcx] (the column's cmd word is at
;      [ds:si+CMDK]), DS = shape, ES = scaler, BP = the frame.
; Keeps BP SI DI CX DS ES; changes AX BX DX.
; (a macro, expanded once below)
;---------------------------------------------------------------------------------------------
%macro T21ADRAWCOL 0
drawcol:
	mov	bx,[CMDK]
	mov	bx,[bx+si]					; linecmds
	push	bp
	push	si
	push	di
	push	cx
	mov	ax,di
	shr	di,2						; X in bytes
	add	di,[BUFOFS]
	mov	bp,bx
	mov	bx,ax
	and	bx,byte 3
	shl	bx,3
	add	bx,cx						; bx = (pixel*8+pixwidth)
	mov	dx,SC_INDEX+1
	mov	[ss:sabase],di
	mov	cx,SA_BWIDE-1				; stride for the scaler
	mov	al,[ss:_mapmasks2-1+bx]		; (mapmasks2 = 0 implies mapmasks3 = 0)
	or	al,al
	jnz	.dc_multi
	mov	al,[ss:_mapmasks1-1+bx]
	jmp	.dc_one
.dc_multi:
	mov	al,[ss:_mapmasks3-1+bx]
	or	al,al
	jz	.dc_not3
	jmp	.dc_three
.dc_not3:
	mov	al,[ss:_mapmasks2-1+bx]
	jmp	.dc_two

;
; drawcol.w1: the same for slinewidth 1 (CX = 1): one byte, map mask 1 << (slinex & 3)
; (mapmasks1[p][0])
;
.w1:
	mov	bx,[CMDK]
	mov	bx,[bx+si]					; linecmds
	push	bp
	push	si
	push	di
	push	cx
	mov	cx,di
	shr	di,2						; X in bytes
	add	di,[BUFOFS]
	mov	bp,bx
	and	cl,3
	mov	al,1
	shl	al,cl
	mov	dx,SC_INDEX+1
	mov	[ss:sabase],di
	mov	cx,SA_BWIDE-1				; stride for the scaler
.dc_one:
	out	dx,al						; set map mask register
	mov	dx,es						; segment of scaler (DX is free after the OUT)
.dc_seg1:
	mov	bx,[ds:bp]					; table location of rtl to patch
	or	bx,bx
	jz	.dc_done					; 0 signals end of segment list
	mov	si,[ds:bp+4]				; table location of entry spot
	mov	bx,[es:bx]
	mov	ax,[es:si]
	cmp	ax,bx
	je	.dc_empty
	mov	[ss:saentry],ax
	mov	di,[es:si+SA_ROWOFS]		; row of the first pixel there
	add	di,[ss:sabase]
	mov	ah,[es:bx]					; save old value (the scaler keeps AH)
	mov	byte [es:bx],OP_RETF		; patch a RETF in
	S2TOPSI							; S2E: SI = top + start
	add	bp,6						; next segment list
	mov	es,[ss:sascreen]
	call	far [ss:saentry]
	mov	es,dx						; segment of scaler
	mov	[es:bx],ah					; unpatch the RETF
	jmp	.dc_seg1
.dc_empty:							; a segment with no pixel at this scale (entry = exit:
	add	bp,6						; the scaler would return at once)
	jmp	.dc_seg1

.dc_done:
	pop	cx
	pop	di
	pop	si
	pop	bp
	ret

.dc_two:
	mov	[ss:samask2],al
	mov	al,[ss:_mapmasks1-1+bx]
	mov	[ss:samask1],al
.dc_seg2:
	mov	bx,[ds:bp]
	or	bx,bx
	jz	.dc_done
	mov	si,[ds:bp+4]
	mov	ax,[es:si]
	mov	[ss:saentry],ax
	mov	di,[es:si+SA_ROWOFS]
	add	di,[ss:sabase]
	mov	bx,[es:bx]
	mov	ah,[es:bx]
	mov	byte [es:bx],OP_RETF
	S2TOPSI							; S2E: SI = top + start
	add	bp,6
	mov	es,[ss:sascreen]
	mov	al,[ss:samask1]
	out	dx,al
	S2SAVE
	call	far [ss:saentry]
	S2REST
	inc	di
	mov	al,[ss:samask2]
	out	dx,al
	call	far [ss:saentry]
	mov	es,[ss:saentry+2]			; segment of scaler
	mov	[es:bx],ah
	jmp	.dc_seg2

.dc_done3:
	jmp	.dc_done					; (a short jump for the loop below)
.dc_three:
	mov	[ss:samask3],al
	mov	al,[ss:_mapmasks2-1+bx]
	mov	[ss:samask2],al
	mov	al,[ss:_mapmasks1-1+bx]
	mov	[ss:samask1],al
.dc_seg3:
	mov	bx,[ds:bp]
	or	bx,bx
	jz	.dc_done3
	mov	si,[ds:bp+4]
	mov	ax,[es:si]
	mov	[ss:saentry],ax
	mov	di,[es:si+SA_ROWOFS]
	add	di,[ss:sabase]
	mov	bx,[es:bx]
	mov	ah,[es:bx]
	mov	byte [es:bx],OP_RETF
	S2TOPSI							; S2E: SI = top + start
	add	bp,6
	mov	es,[ss:sascreen]
	mov	al,[ss:samask1]
	out	dx,al
	S2SAVE
	call	far [ss:saentry]
	S2REST
	inc	di
	mov	al,[ss:samask2]
	out	dx,al
	S2SAVE
	call	far [ss:saentry]
	S2REST
	inc	di
	mov	al,[ss:samask3]
	out	dx,al
	call	far [ss:saentry]
	mov	es,[ss:saentry+2]
	mov	[es:bx],ah
	jmp	.dc_seg3
%endmacro
	T21ADRAWCOL
