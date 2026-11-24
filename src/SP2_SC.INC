; SP2_SC.INC
;
; SP2A: T21A's _ScaleShapeA again, with the same results and less work
; per texel column, per drawn column and per segment. Included by WL_SC_A.ASM in place of T21A's
; routine when SP2A is defined. Built for C3's sprite path: T20's compact scalers with S2E's
; lodsb texels (SI = top + start), at full detail or with T74's sampling.
;
;   void __cdecl ScaleShapeA (int xcenter, unsigned shapeseg, unsigned height,
;                             unsigned scalerseg, int simple);
;
; The walk, the clipping, the wallheight[] tests, the trims and the early stops are the C loops'
; (WL_SCALE.C ScaleShape / SimpleScaleShape), as in T21A; each visible column is drawn with the
; same map masks and OUTs, the same segments in the same order, the same RETF patch and the same
; compiled scalers. What changes is how:
;
; - The walker keeps 2*slinex in DI, so a width-1 column tests wallheight[slinex] as
;   [ss:_wallheight+di] without an index computation. Doubling is exact: an xcenter outside
;   [-512, viewwidth+512] draws nothing in the C loops (a shape is at most 2*256 = 512 pixels
;   wide, so the left loop never gets below viewwidth and the right loop never above 0), and the
;   routine returns for it at once; inside that range 2*slinex fits in 16 bits.
; - Per call constants are patched into the instructions that use them (self-modifying code, as
;   the RETF patch in the scalers and R2's loop ends): 2*viewwidth and the height in the
;   width-1 tests of both walkers, the offset from width[srcx] to the column's segment list (one
;   value for the left walker, 2 less for the right one, which has advanced SI with lodsw) in
;   drawcol's two entries. Each patch is written at least one jump before its instruction runs.
; - drawcol keeps its variables in the walker's stack frame ([bp-n]: SS without a prefix, a byte
;   displacement) instead of DGROUP: no near data. It saves SI and DI only (the walker needs no
;   CX after a width-1 column, and the multi-width paths reload what they need).
; - The segment list is read with lodsw (DS:SI), and the list pointer waits on the stack while
;   the scaler runs (its lodsb moves SI).
; - T74: a width-1 column is drawn only when it is column 4k+1 of its byte (T74's sampling of a
;   1-pixel span); the walker tests that before the viewwidth and wallheight tests and does not
;   call drawcol for the other three (they draw nothing, as before, and have no side effect).
;
; Needs leftpix >= 1, as T21A (the C wrappers call it only then).


extern	_viewwidth		;WORD
extern	_wallheight		;WORD [MAXVIEWWIDTH]
extern	_stepbytwo		;WORD (WL_SCALE.C: scalers from this index on are shared by three)

WIDTHOFS	equ	65*2			; t_compscale.width
SA_BWIDE	equ	80				; SCREENBWIDE
SA_ROWOFS	equ	65*4			; t_compscale.rowofs (T20)
SP2STRIDE	equ	SA_BWIDE-1

segment WL_SC_A_TEXT

; arguments (cdecl, far)
%define	XCENTER		bp+6
%define	SHAPESEG	bp+8
%define	HEIGHT		bp+10
%define	SCALER		bp+12
%define	SIMPLE		bp+14
; locals
%define	S_VW2		bp-2			; 2*viewwidth
%define	S_STOP		bp-4			; width pointer bound of the current side
%define	S_BUF		bp-6			; bufferofs
%define	S_BASE		bp-8			; screen offset of row 0 of the column being drawn
%define	S_SCR		bp-10			; SCREENSEG
%define	S_ENT		bp-14			; far entry into the scaler: offset at bp-14 ...
%define	S_SEG		bp-12			; ... and the scaler segment
%define	S_M1		bp-16			; map masks of a 2- or 3-byte column
%define	S_M2		bp-15
%define	S_M3		bp-18
%define	S_NEXT		bp-20			; right walker: 2*(slinex + slinewidth) of a multi-pixel column
%define	S_TB		bp-22			; SP2D: the texel table of this scale
%define	S_SB		bp-24			; SP2D: the scale
SP2LOCALS	equ	24

global	_ScaleShapeA
_ScaleShapeA:
	push	bp
	mov	bp,sp
	sub	sp,SP2LOCALS
	push	si
	push	di
	push	ds

	mov	ax,[_viewwidth]				; DS = DGROUP still
	mov	di,[XCENTER]
	cmp	word [SIMPLE],0
	jne	.inrange					; (SimpleScaleShape: the weapon, at the view's centre)
	cmp	di,-512
	jl	.done_j0					; nothing to draw (see above)
	mov	dx,ax
	add	dx,512
	cmp	di,dx
	jg	.done_j0
.inrange:
	shl	di,1						; DI = 2*slinex
	shl	ax,1
	mov	[S_VW2],ax
	mov	[cs:sp2_vwl],ax
	mov	[cs:sp2_vwr],ax
	mov	ax,[HEIGHT]
	mov	[cs:sp2_hl],ax
	mov	[cs:sp2_hr],ax
	mov	ax,[_bufferofs]
	mov	[S_BUF],ax
	mov	word [S_SCR],SCREENSEG
	mov	es,[SCALER]
	mov	[S_SEG],es
	mov	ds,[SHAPESEG]

	; dataofs[t-leftpix] is at 4+2*(t-leftpix), width[t] at WIDTHOFS+2*t
	mov	ax,[0]						; shape->leftpix
	shl	ax,1
	mov	bx,ax
	add	ax,WIDTHOFS
	mov	[S_STOP],ax					; &width[leftpix]
	cmp	word [SIMPLE],0
	je	.left
	jmp	.simple
.done_j0:
	jmp	.done

;
; scale to the left (from pixel 31 to shape->leftpix), while slinex > 0. Here SI is
; 2*(srcx-leftpix): the loop ends when it goes below 0 (a borrow), width[srcx] is
; [es:si+WIDTHOFS+2*leftpix] (patched) and the column's segment list [ds:si+4].
;
.left:
	mov	cx,[HEIGHT]
	shr	cx,3						; scale (ScaleShape: height>>3)
	cmp	cx,32
	ja	.walk
	cmp	cx,[ss:_stepbytwo]
	jge	.walk						; (a shared scaler: its height is not 2*scale)
	jmp	.pix						; every texel 0 or 1 pixel wide: SP2D
.walk:
	mov	[cs:sp2_wl],ax				; WIDTHOFS + 2*leftpix
	mov	ax,4
	mov	[cs:sp2_cmd1],ax
	mov	[cs:sp2_cmd2],ax
	mov	si,64
	sub	si,bx						; 2*(32-leftpix)
	jle	short .lend_j				; leftpix >= 32: no column on the left
	test	di,di
	jg	short .lskip
.lend_j:							; (keeps the loop's exits short jumps)
	jmp	.lend
.lskip:
	sub	si,2						; --srcx
	jb	short .lend_j				; srcx < stopx
	mov	ax,[es:word si+0]			; slinewidth = width[srcx]
sp2_wl	equ	$-2
	test	ax,ax
	jz	short .lskip
	dec	ax
	jnz	short .lmulti
	sub	di,2						; slinex--
	cmp	di,strict word 0			; slinex >= viewwidth
sp2_vwl	equ	$-2
	jge	short .lnext
	cmp	word [ss:_wallheight+di],strict word 0	; height
sp2_hl	equ	$-2
	jae	short .lnext				; obscured by closer wall
	call	sp2w1
.lnext:
	test	di,di
	jg	short .lskip				; slinex > 0
	jmp	.lend

.lmulti:							; multi pixel lines (AX = slinewidth-1)
	inc	ax
	shl	ax,1						; 2*slinewidth
	cmp	di,[S_VW2]
	jle	short .lm_in
	sub	di,ax						; slinex -= slinewidth
	mov	cx,[S_VW2]
	sub	cx,di						; slinewidth = viewwidth-slinex
	cmp	cx,2
	jl	short .lnext				; still off the right side
	jmp	short .lm_vis
.lm_in:
	mov	cx,ax
	cmp	cx,di
	jle	short .lm_le
	mov	cx,di						; slinewidth = slinex
.lm_le:
	sub	di,cx						; slinex -= slinewidth
.lm_vis:							; DI = 2*slinex, CX = 2*slinewidth
	mov	dx,[HEIGHT]
	mov	bx,di
	add	bx,cx						; 2*(slinex+slinewidth)
	cmp	[ss:_wallheight+di],dx
	jae	short .lm_leftocc
	cmp	[ss:_wallheight-2+bx],dx
	jb	short .lm_draw				; rightvis
.lm_trimr:							; while (wallheight[slinex+slinewidth-1] >= height)
	sub	cx,2						;	slinewidth--;
	sub	bx,2
	cmp	[ss:_wallheight-2+bx],dx
	jae	short .lm_trimr
.lm_draw:
	shr	cx,1
	call	sp2dc
	jmp	short .lnext
.lm_leftocc:
	cmp	[ss:_wallheight-2+bx],dx
	jae	short .lnext				; totally obscured
.lm_triml:							; while (wallheight[slinex] >= height)
	add	di,2						;	{slinex++; slinewidth--;}
	sub	cx,2
	cmp	[ss:_wallheight+di],dx
	jae	short .lm_triml
	shr	cx,1
	call	sp2dc					; and the rest of the shape is gone

;
; scale to the right, while slinex < viewwidth
;
.lend:
	mov	di,[XCENTER]
	shl	di,1						; 2*slinex
	mov	si,[S_STOP]					; &width[leftpix]
	cmp	si,WIDTHOFS+62
	jae	short .r_first				; leftpix >= 31: from leftpix
	mov	si,WIDTHOFS+64				; else from 32
.r_first:
	mov	ax,[2]						; shape->rightpix
	shl	ax,1
	add	ax,WIDTHOFS+2
	mov	[cs:sp2_rstop],ax			; &width[rightpix+1]
	mov	ax,[0]						; the segment list of the column at width pointer p (one
	shl	ax,1						; column past: es lodsw) is [ds:p+2-WIDTHOFS-2*leftpix]
	mov	bx,2-WIDTHOFS
	sub	bx,ax
	mov	[cs:sp2_cmd1],bx
	mov	[cs:sp2_cmd2],bx
	cmp	di,[S_VW2]
	jl	short .rskip
.done_j:							; (keeps the loop's exits short jumps)
	jmp	.done
.rskip:
	cmp	si,strict word 0			; &width[stopx+1]
sp2_rstop	equ	$-2
	jae	short .done_j				; srcx > stopx
	es	lodsw						; slinewidth = width[srcx]; ++srcx
	test	ax,ax
	jz	short .rskip
	dec	ax
	jnz	short .rmulti
	test	di,di
	jl	short .rnext				; slinex < 0
	cmp	word [ss:_wallheight+di],strict word 0	; height
sp2_hr	equ	$-2
	jae	short .rnext
	call	sp2w1
.rnext:
	add	di,2						; slinex += slinewidth (1)
	cmp	di,strict word 0			; < viewwidth
sp2_vwr	equ	$-2
	jl	short .rskip
	jmp	.done

.rmulti:							; multi pixel lines (AX = slinewidth-1)
	inc	ax
	shl	ax,1						; 2*slinewidth
	mov	cx,ax
	add	ax,di
	mov	[S_NEXT],ax					; the next slinex (exits the loop if clipped below)
	test	di,di
	jge	short .rm_pos
	mov	ax,di
	neg	ax
	cmp	cx,ax
	jle	short .rnext_m				; still off the left edge
	add	cx,di						; slinewidth += slinex
	xor	di,di						; slinex = 0
	jmp	short .rm_vis
.rm_pos:
	mov	ax,di
	add	ax,cx
	cmp	ax,[S_VW2]
	jle	short .rm_vis
	mov	cx,[S_VW2]
	sub	cx,di						; slinewidth = viewwidth-slinex
.rm_vis:							; DI = 2*slinex, CX = 2*slinewidth
	mov	dx,[HEIGHT]
	mov	bx,di
	add	bx,cx
	cmp	[ss:_wallheight+di],dx
	jae	short .rm_leftocc
	cmp	[ss:_wallheight-2+bx],dx
	jb	short .rm_draw				; rightvis
.rm_trimr:
	sub	cx,2
	sub	bx,2
	cmp	[ss:_wallheight-2+bx],dx
	jae	short .rm_trimr
	shr	cx,1
	call	sp2dc
	jmp	.done						; the rest of the shape is gone
.rm_draw:
	shr	cx,1
	call	sp2dc
	jmp	short .rnext_m
.rm_leftocc:
	cmp	[ss:_wallheight-2+bx],dx
	jae	short .rnext_m				; totally obscured
.rm_triml:
	add	di,2
	sub	cx,2
	cmp	[ss:_wallheight+di],dx
	jae	short .rm_triml
	shr	cx,1
	call	sp2dc
.rnext_m:
	mov	di,[S_NEXT]
	cmp	di,[S_VW2]
	jl	short .rskip_j
	jmp	.done
.rskip_j:
	jmp	.rskip

SP2PSTEP	equ	2
.pix:								; CX = sb, BX = 2*leftpix, DI = 2*xcenter
	mov	ax,[HEIGHT]
	mov	[cs:sp2_ph],ax
	mov	ax,4
	sub	ax,bx
	mov	[cs:sp2_plp],ax				; the column's segment list is [ds:2t + 4-2*leftpix]
	mov	[S_SB],cx
	mov	ax,cx
	dec	ax
	mul	cl
	shl	ax,1
	add	ax,sp2ptab					; sp2ptab + 2*sb*(sb-1): the table of scale sb
	mov	[S_TB],ax
	shr	bx,1						; leftpix
	cmp	bx,31
	ja	.pright						; no left range
	mov	ax,bx
	mul	cl
	shr	ax,5						; F(leftpix)
	mov	si,[XCENTER]
	sub	si,cx						; x = xcenter - sb + p
	add	ax,si						; the range's first column
	mov	dx,[XCENTER]				; the column after its last
	call	.prun
.pright:
	mov	ax,[0]						; leftpix
	cmp	ax,31
	jae	.pstart
	mov	ax,32
.pstart:
	mov	cx,[S_SB]
	mul	cl
	shr	ax,5						; F(start)
	mov	si,[XCENTER]
	sub	si,ax						; x = xcenter - F(start) + p
	mov	ax,[2]						; rightpix
	inc	ax
	mul	cl
	shr	ax,5						; F(rightpix+1)
	add	ax,si
	mov	dx,ax						; the column after the range's last
	mov	ax,[XCENTER]				; its first
	call	.prun
	jmp	.done

;
; .prun: draw the columns AX..DX-1 (clipped to the view; T74: the columns 4k+1), column x
; showing the texel of relative pixel x-SI.
;
.prun:
	test	ax,ax
	jge	.pr_lo
	xor	ax,ax
.pr_lo:
	mov	bx,[S_VW2]
	shr	bx,1
	cmp	dx,bx
	jle	.pr_hi
	mov	dx,bx
.pr_hi:
	cmp	ax,dx
	jge	.pr_ret
	shl	dx,1
	mov	[cs:sp2_pend],dx
	shl	si,1
	mov	bx,[S_TB]
	sub	bx,si
	mov	[cs:sp2_ptab],bx			; [cs:2x + this] = 2*t(x - xoff)
	shl	ax,1
	mov	di,ax						; DI = 2x
;
; SP3B: the column's drawing in the loop itself (sp2w1 and its segment
; loop, sp2seg1, copied: the same masks, OUTs, segments, RETF patches and scaler calls). No
; call and return per column, no SI to keep, and the texel's segment list is read through a
; patched displacement (4-2*leftpix) instead of an add.
;
.ploop:
	cmp	word [ss:_wallheight+di],strict word 0	; height
sp2_ph	equ	$-2
	jae	short .pskip				; obscured by closer wall
	push	di
	mov	si,[cs:word di+0]			; 2*t(p)
sp2_ptab	equ	$-2
	mov	si,[word si+0]				; the column's segment list, [ds:2t + 4-2*leftpix]
sp2_plp	equ	$-2
	mov	cx,di
	shr	cx,1
	and	cl,3
	mov	al,1
	shl	al,cl
	mov	dx,SC_INDEX+1
	out	dx,al						; set map mask register
	shr	di,3						; X in bytes
	add	di,[S_BUF]
	mov	[S_BASE],di
	mov	cx,SP2STRIDE				; stride for the scaler
	mov	dx,es						; segment of scaler
.pseg:								; sp2seg1
	lodsw							; end*2 (0 ends the list)
	test	ax,ax
	jz	short .pend
	xchg	ax,bx
	mov	bx,[es:bx]					; codeofs[end]: where the RETF goes
	lodsw							; top
	xchg	ax,di
	lodsw							; start*2
	push	si						; the list, for the next segment
	xchg	ax,si
	mov	ax,[es:si]					; codeofs[start]: the entry
	cmp	ax,bx
	je	short .pempty				; no pixel at this scale (the scaler would return at once)
	mov	[S_ENT],ax
	mov	ax,[es:si+SA_ROWOFS]		; row of the first pixel there
	shr	si,1
	add	si,di						; SI = top + start (S2E)
	add	ax,[S_BASE]
	xchg	ax,di
	mov	ah,[es:bx]					; save old value (the scaler keeps AH)
	mov	byte [es:bx],OP_RETF		; patch a RETF in
	mov	es,[S_SCR]
	call	far [S_ENT]				; scale the segment of pixels
	mov	es,dx						; segment of scaler
	mov	[es:bx],ah					; unpatch the RETF
.pempty:
	pop	si
	jmp	short .pseg
.pend:
	pop	di
.pskip:
	add	di,SP2PSTEP
	cmp	di,strict word 0			; 2*(the column after the last)
sp2_pend	equ	$-2
	jl	short .ploop
.pr_ret:
	ret


;
; SimpleScaleShape: no clipping (SI is on width[srcx] at every call)
;
.simple:
	mov	ax,4-WIDTHOFS
	sub	ax,bx						; the segment list of the column at width pointer p:
	mov	[cs:sp2_cmd1],ax			; [ds:p+4-WIDTHOFS-2*leftpix]
	mov	[cs:sp2_cmd2],ax
	mov	si,WIDTHOFS+64				; &width[32]
.sl_skip:
	sub	si,2
	cmp	si,[S_STOP]
	jb	short .sl_end
	mov	cx,[es:si]
	jcxz	.sl_skip
	sub	di,cx						; slinex -= slinewidth
	sub	di,cx
	call	sp2dc
	jmp	short .sl_skip
.sl_end:
	mov	di,[XCENTER]
	shl	di,1
	mov	si,[S_STOP]
	cmp	si,WIDTHOFS+62
	jae	short .s_first
	mov	si,WIDTHOFS+64
.s_first:
	mov	ax,[2]						; shape->rightpix
	shl	ax,1
	add	ax,WIDTHOFS+2
	mov	[S_STOP],ax
.sr_loop:
	cmp	si,[S_STOP]
	jae	short .done
	mov	cx,[es:si]
	jcxz	.sr_next
	call	sp2dc
	mov	cx,[es:si]
	add	di,cx						; slinex += slinewidth
	add	di,cx
.sr_next:
	add	si,2
	jmp	short .sr_loop

.done:
	pop	ds
	pop	di
	pop	si
	mov	sp,bp
	pop	bp
	retf


;---------------------------------------------------------------------------------------------
; sp2w1 / sp2dc: one column (T21A's drawcol.w1 / drawcol).
; In:  DI = 2*slinex, SI = &width[srcx] (+2 on the right side; the patched offset gives its
;      segment list in DS), CX = slinewidth (1-8, sp2dc only), DS = shape, ES = scaler,
;      BP = the walker's frame.
; Keeps SI DI BP DS ES; changes AX BX CX DX.
;---------------------------------------------------------------------------------------------
;
; Full detail: T21A's drawcol, the same map masks and OUTs (one per 1-byte column, one per byte
; and segment for 2- and 3-byte columns).
;
sp2w1:								; slinewidth 1: one byte, map mask 1 << (slinex & 3)
	push	si
	push	di
	mov	si,[word si+0]				; the column's segment list
sp2_cmd1	equ	$-2
	mov	cx,di
	shr	cx,1
	and	cl,3
	mov	al,1
	shl	al,cl
	mov	dx,SC_INDEX+1
	out	dx,al						; set map mask register
	shr	di,3						; X in bytes
	add	di,[S_BUF]
	mov	[S_BASE],di
	mov	cx,SP2STRIDE				; stride for the scaler
	mov	dx,es						; segment of scaler (DX is free after the OUT)

sp2seg1:							; one byte: DS:SI = the list, ES = DX = scaler, CX = stride
	lodsw							; end*2 (0 ends the list)
	test	ax,ax
	jz	short .done
	xchg	ax,bx
	mov	bx,[es:bx]					; codeofs[end]: where the RETF goes
	lodsw							; top
	xchg	ax,di
	lodsw							; start*2
	push	si						; the list, for the next segment
	xchg	ax,si
	mov	ax,[es:si]					; codeofs[start]: the entry
	cmp	ax,bx
	je	short .empty				; no pixel at this scale (the scaler would return at once)
	mov	[S_ENT],ax
	mov	ax,[es:si+SA_ROWOFS]		; row of the first pixel there
	shr	si,1
	add	si,di						; SI = top + start (S2E)
	add	ax,[S_BASE]
	xchg	ax,di
	mov	ah,[es:bx]					; save old value (the scaler keeps AH)
	mov	byte [es:bx],OP_RETF		; patch a RETF in
	mov	es,[S_SCR]
	call	far [S_ENT]				; scale the segment of pixels
	mov	es,dx						; segment of scaler
	mov	[es:bx],ah					; unpatch the RETF
.empty:
	pop	si
	jmp	short sp2seg1
.done:
	pop	di
	pop	si
	ret


%macro SP3PAR 1
%endmacro
sp2dc:
	push	si
	push	di
	mov	si,[word si+0]				; the column's segment list
sp2_cmd2	equ	$-2
	mov	bx,di
	shr	di,3						; X in bytes
	add	di,[S_BUF]
	mov	[S_BASE],di
	and	bx,byte 6
	shl	bx,2
	add	bx,cx						; bx = (pixel*8+pixwidth)
	mov	dx,SC_INDEX+1
	mov	cx,SP2STRIDE				; stride for the scaler
	mov	al,[ss:_mapmasks2-1+bx]		; (mapmasks2 = 0 implies mapmasks3 = 0)
	or	al,al
	jnz	short .multi
	mov	al,[ss:_mapmasks1-1+bx]
	SP3PAR	al
	out	dx,al						; set map mask register
	mov	dx,es						; segment of scaler
	jmp	short sp2seg1
.multi:
	mov	ah,[ss:_mapmasks3-1+bx]
	or	ah,ah
	jz	short .two
	jmp	sp2three
.two:
	SP3PAR	al
	mov	[S_M2],al
	mov	al,[ss:_mapmasks1-1+bx]
	SP3PAR	al
	mov	[S_M1],al
sp2seg2:							; two bytes: OUT, call, OUT, call per segment
	lodsw							; end*2 (0 ends the list)
	test	ax,ax
	jz	short sp2seg1.done
	xchg	ax,bx
	mov	bx,[es:bx]					; codeofs[end]: where the RETF goes
	lodsw							; top
	xchg	ax,di
	lodsw							; start*2
	push	si						; the list, for the next segment
	xchg	ax,si
	mov	ax,[es:si]					; codeofs[start]: the entry
	mov	[S_ENT],ax
	mov	ax,[es:si+SA_ROWOFS]		; row of the first pixel there
	shr	si,1
	add	si,di						; SI = top + start (S2E)
	add	ax,[S_BASE]
	xchg	ax,di
	mov	ah,[es:bx]					; save old value (the scaler keeps AH)
	mov	byte [es:bx],OP_RETF		; patch a RETF in
	mov	es,[S_SCR]
	mov	al,[S_M1]
	out	dx,al						; set map mask register
	push	di
	push	si
	call	far [S_ENT]
	pop	si
	pop	di
	inc	di
	mov	al,[S_M2]
	out	dx,al						; set map mask register
	call	far [S_ENT]
	mov	es,[S_SEG]
	mov	[es:bx],ah					; unpatch the RETF
	pop	si
	jmp	short sp2seg2
sp2three:							; three bytes (AL = mapmasks2, AH = mapmasks3)
	SP3PAR	ah
	mov	[S_M3],ah
	SP3PAR	al
	mov	[S_M2],al
	mov	al,[ss:_mapmasks1-1+bx]
	SP3PAR	al
	mov	[S_M1],al
.seg:
	lodsw
	test	ax,ax
	jnz	short .go
	jmp	sp2seg1.done
.go:
	xchg	ax,bx
	mov	bx,[es:bx]
	lodsw
	xchg	ax,di
	lodsw
	push	si
	xchg	ax,si
	mov	ax,[es:si]
	mov	[S_ENT],ax
	mov	ax,[es:si+SA_ROWOFS]
	shr	si,1
	add	si,di
	add	ax,[S_BASE]
	xchg	ax,di
	mov	ah,[es:bx]
	mov	byte [es:bx],OP_RETF
	mov	es,[S_SCR]
	mov	al,[S_M1]
	out	dx,al
	push	di
	push	si
	call	far [S_ENT]
	pop	si
	pop	di
	inc	di
	mov	al,[S_M2]
	out	dx,al
	push	di
	push	si
	call	far [S_ENT]
	pop	si
	pop	di
	inc	di
	mov	al,[S_M3]
	out	dx,al
	call	far [S_ENT]
	mov	es,[S_SEG]
	mov	[es:bx],ah
	pop	si
	jmp	short .seg


sp2ptab:							; 2*((32p+31) div sb) for sb = 1..32, p = 0..2*sb-1
%assign sp2sb 1
%rep 32
%assign sp2p 0
%rep 2*sp2sb
	dw	2*((32*sp2p+31)/sp2sb)
%assign sp2p sp2p+1
%endrep
%assign sp2sb sp2sb+1
%endrep
