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


segment WL_SC_A_TEXT public class=CODE align=1

global	_ScaleLine
_ScaleLine:
	push	bp
	mov	bp,sp
	push	si
	push	di

	mov	cx,[_linescale+2]
	mov	es,cx						; segment of scaler

	mov bp,[_linecmds]
	mov	dx,SC_INDEX+1				; to set SC_MAPMASK

	mov	bx,[_slinex]
	mov	di,bx
	shr	di,2						; X in bytes
	add	di,[_bufferofs]
	and	bx,strict word 3			; (Borland's imm16 form)
	shl	bx,3
	add	bx,[_slinewidth]			; bx = (pixel*8+pixwidth)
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
	mov	bx,[es:bx]
	mov	dl,[es:bx]					; save old value
	mov	byte [es:bx],OP_RETF		; patch a RETF in
	mov	si,[ds:bp+4]				; table location of entry spot
	mov	ax,[es:si]
	mov	[ss:_linescale],ax			; call here to start scaling
	mov	si,[ds:bp+2]				; corrected top of shape for this segment
	add	bp,6						; next segment list

	mov	ax,SCREENSEG
	mov	es,ax
	call	far [ss:_linescale]		; scale the segment of pixels

	mov	es,cx						; segment of scaler
	mov	[es:bx],dl					; unpatch the RETF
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
	mov	bx,[es:bx]
	mov	cl,[es:bx]					; save old value
	mov	byte [es:bx],OP_RETF		; patch a RETF in
	mov	si,[ds:bp+4]				; table location of entry spot
	mov	ax,[es:si]
	mov	[ss:_linescale],ax			; call here to start scaling
	mov	si,[ds:bp+2]				; corrected top of shape for this segment
	add	bp,6						; next segment list

	mov	ax,SCREENSEG
	mov	es,ax
	mov	al,[ss:_mask1]
	out	dx,al						; set map mask register
	call	far [ss:_linescale]		; scale the segment of pixels
	inc	di
	mov	al,[ss:_mask2]
	out	dx,al						; set map mask register
	call	far [ss:_linescale]		; scale the segment of pixels
	dec	di

	mov	es,[ss:_linescale+2]		; segment of scaler
	mov	[es:bx],cl					; unpatch the RETF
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
	mov	bx,[es:bx]
	mov	cl,[es:bx]					; save old value
	mov	byte [es:bx],OP_RETF		; patch a RETF in
	mov	si,[ds:bp+4]				; table location of entry spot
	mov	ax,[es:si]
	mov	[ss:_linescale],ax			; call here to start scaling
	mov	si,[ds:bp+2]				; corrected top of shape for this segment
	add	bp,6						; next segment list

	mov	ax,SCREENSEG
	mov	es,ax
	mov	al,[ss:_mask1]
	out	dx,al						; set map mask register
	call	far [ss:_linescale]		; scale the segment of pixels
	inc	di
	mov	al,[ss:_mask2]
	out	dx,al						; set map mask register
	call	far [ss:_linescale]		; scale the segment of pixels
	inc	di
	mov	al,[ss:_mask3]
	out	dx,al						; set map mask register
	call	far [ss:_linescale]		; scale the segment of pixels
	dec	di
	dec	di

	mov	es,[ss:_linescale+2]		; segment of scaler
	mov	[es:bx],cl					; unpatch the RETF
	jmp	.scaletriple				; do the next segment

; (Borland's unreachable function epilogue followed here: pop di / pop si / pop bp / ret)
	pop	di
	pop	si
	pop	bp
	retf
