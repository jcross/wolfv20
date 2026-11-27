; SP4_DR.INC
;
; SP4E: the sprite routine with its drawing done in the scalers' own code segment, in place of
; round 4's (WL_SC_A.ASM includes it): on SP2A, SP2D, SP4C, the same walks, the same tests, the
; same columns, segments, scalers and pixels, at full detail or T74's.
;
;   void __cdecl ScaleShapeA (int xcenter, unsigned shapeseg, unsigned height,
;                             unsigned scalerseg, int simple);
;
; SP2A's segment loop reads the scaler's tables through ES, switches ES to the screen and back
; around each segment and enters the scaler with a far call (its RETF patched in). Here the
; scalers live in blocks of up to 64K (WL_SCALE.C, SP4E: each scaler in paragraphs of its own,
; its tables at offset 0 of its segment as before) with a copy of the drawer below at each
; block's end, and the drawer runs with CS = the scaler's segment: the tables are read through
; CS, ES stays on the screen, the scaler is entered with a near `call dx` and leaves through a
; patched near RET (C3) put where the RETF patch went (and taken out again). The drawer finds
; itself (a call/pop) and patches its own copy, as SP2A patches its code.
;
; The walks stay in WL_SC_A_TEXT: SP2D's runs, SP4C's pre-scan and the texel walk (for the
; sprites SP4C leaves to it), which now calls the drawer's span entry once per span (a far call).
; The drawer entries (a far call to the scaler's segment : its rowofs[64] + the entry):
;   SP4D_SP2D   SP2D's column run (full detail: the columns plane by plane, one map mask OUT per
;               plane; T74: the columns 4k+1);
;   SP4D_COLS   SP4C's columns 4k+1 (T74);
;   SP4D_SPAN   one span, as SP2A's drawcol draws it (the texel walk);
;   SP4D_SPANS  SP4C's texel spans over [xa, xb) (full detail).
; The order of the columns within a sprite changes (planes, left half left to right); a sprite's
; columns are disjoint and every column gets the same bytes, so the frame is the same.

%ifndef T76LATER					; (T76.INC: declared by the first copy)
extern	_viewwidth		;WORD
extern	_wallheight		;WORD [MAXVIEWWIDTH]
extern	_stepbytwo		;WORD
%endif

WIDTHOFS	equ	65*2			; t_compscale.width
SA_BWIDE	equ	80				; SCREENBWIDE
SA_ROWOFS	equ	65*4			; t_compscale.rowofs (T20)
SP2STRIDE	equ	SA_BWIDE-1
SP4HOFS		equ	WIDTHOFS+128	; width[64]: the scaler's height (SP4C)
SP4DOFS		equ	SA_ROWOFS+128	; rowofs[64]: the drawer's offset in this scaler's segment (SP4E)
OP_RET		equ	0c3h
%ifdef T74
SP4HMAX		equ	384
%else
SP4HMAX		equ	320
%endif

; the drawer's entries (its jump table)
; T76 (T76.INC): up to three copies of this file, one per detail, their drawers one after the
; other in one blob (SP4InstallDrv copies the blob); an entry is this copy's offset in the blob
; (T76DRV0 is the first copy's sp4drv_start) plus its place in the jump table
SP4D_SP2D	equ	sp4drv_start-T76DRV0
SP4D_COLS	equ	SP4D_SP2D+3
SP4D_SPAN	equ	SP4D_SP2D+6
SP4D_SPANS	equ	SP4D_SP2D+9

segment WL_SC_A_TEXT

; arguments (cdecl, far)
%define	XCENTER		bp+6
%define	SHAPESEG	bp+8
%define	HEIGHT		bp+10
%define	SCALER		bp+12
%define	SIMPLE		bp+14
; locals (the drawer reads them through the caller's BP)
%define	S_VW2		bp-2			; 2*viewwidth
%define	S_STOP		bp-4			; width pointer bound of the current side (texel walk)
%define	S_BUF		bp-6			; bufferofs
%define	S_X0		bp-8			; x0 = xcenter - F(32): texel 0's first column (SP4C)
%define	S_XA		bp-10			; 2*xa
%define	S_XB		bp-12			; 2*xb
%define	S_DRV		bp-16			; the drawer: offset at bp-16 ...
%define	S_DRVS		bp-14			; ... and the scaler's segment
%define	S_NEXT		bp-18			; right walker: 2*(slinex + slinewidth) of a multi-pixel column
%define	S_DSPAN		bp-20			; the drawer's span entry (offset; segment S_DRVS)
SP4LOCALS	equ	20

global	_ScaleShapeA
_ScaleShapeA:
	push	bp
	mov	bp,sp
	sub	sp,SP4LOCALS
	push	si
	push	di
	push	ds

	mov	ax,[_viewwidth]				; DS = DGROUP still
	mov	di,[XCENTER]
	cmp	word [SIMPLE],0
	jne	.inrange					; (SimpleScaleShape: the weapon, at the view's centre)
	cmp	di,-512
	jl	.done_j0					; nothing to draw (SP2A: the C loops draw nothing there)
	mov	dx,ax
	add	dx,512
	cmp	di,dx
	jg	.done_j0
.inrange:
	shl	di,1						; DI = 2*slinex
	shl	ax,1
	mov	[S_VW2],ax
	mov	ax,[_bufferofs]
	mov	[S_BUF],ax
	mov	es,[SCALER]
	mov	[S_DRVS],es
	mov	ax,[es:SP4DOFS]				; the drawer's copy, seen from this scaler's segment
	add	ax,SP4D_SPAN
	mov	[S_DSPAN],ax
	mov	ds,[SHAPESEG]
	mov	ax,[0]						; shape->leftpix
	shl	ax,1
	mov	bx,ax						; 2*leftpix
	add	ax,WIDTHOFS
	mov	[S_STOP],ax					; &width[leftpix]
	cmp	word [SIMPLE],0
	je	.left
	jmp	.simple
.done_j0:
	jmp	.done

;
; ScaleShape: SP2D (every texel 0 or 1 pixel wide), SP4C (no column hidden, or all), else the
; texel walk
;
.left:
	mov	cx,[HEIGHT]
	shr	cx,3						; scale (ScaleShape: height>>3)
	cmp	cx,32
	ja	.walk
	cmp	cx,[ss:_stepbytwo]
	jge	.walk						; (a shared scaler: its height is not 2*scale)
	jmp	.pix
.walk:
	cmp	bx,2*31
	jae	.texel_j					; leftpix >= 31
	mov	si,[es:SP4HOFS]				; h
	cmp	si,64
	jb	.texel_j					; zero-wide texels
	cmp	si,SP4HMAX
	jbe	.sp4c
.texel_j:
	jmp	.texel
.sp4c:								; SP4C: [xa, xb) and the pre-scan
	mov	dx,[XCENTER]
	mov	cx,si
	shr	cx,1
	sub	dx,cx						; x0 = xcenter - F(32) (h is even)
	mov	[S_X0],dx
	mov	ax,bx
	shr	ax,1
	mul	si							; leftpix*h
	shr	ax,6						; F(leftpix)
	add	ax,[S_X0]					; the sprite's first column
	jns	.xa
	xor	ax,ax
.xa:
	shl	ax,1
	mov	[S_XA],ax					; 2*xa
	mov	ax,[2]						; rightpix
	inc	ax
	mul	si
	shr	ax,6						; F(rightpix+1)
	add	ax,[S_X0]					; the column after its last
	shl	ax,1
	cmp	ax,[S_VW2]
	jle	.xb
	mov	ax,[S_VW2]
.xb:
	mov	[S_XB],ax					; 2*xb
	mov	cx,ax
	mov	si,[S_XA]
	sub	cx,si
	jle	.none						; no column in the view: nothing to draw
	shr	cx,1						; xb-xa
	add	si,_wallheight
	mov	dx,[HEIGHT]
	push	ds
	push	ss
	pop	ds
	lodsw
	cmp	ax,dx
	jae	.hid1						; the first is hidden
	dec	cx
	jz	.vis
.sv:
	lodsw
	cmp	ax,dx
	jae	.mixed
	loop	.sv
.vis:
	pop	ds
%ifdef T74
	mov	ax,SP4D_COLS
%else
	mov	ax,SP4D_SPANS
%endif
	call	.drv						; the columns, none hidden
	jmp	.done
.hid1:
	dec	cx
	jz	.hidden
.sh:
	lodsw
	cmp	ax,dx
	jb	.mixed
	loop	.sh
.hidden:
	pop	ds
.none:
	jmp	.done						; every column hidden, or none in the view: nothing drawn
.mixed:
	pop	ds
.texel:								; the texel walk (SP2A's), its spans through the drawer
	mov	ax,[S_VW2]
	mov	[cs:sp4_vwl],ax
	mov	[cs:sp4_vwr],ax
	mov	ax,[HEIGHT]
	mov	[cs:sp4_hl],ax
	mov	[cs:sp4_hr],ax
	mov	ax,[0]
	shl	ax,1
	mov	bx,ax
	add	ax,WIDTHOFS
	mov	di,[XCENTER]
	shl	di,1

;
; scale to the left (from pixel 31 to shape->leftpix), while slinex > 0 (SP2A's walker). SI is
; 2*(srcx-leftpix): the loop ends when it goes below 0 (a borrow), width[srcx] is
; [es:si+WIDTHOFS+2*leftpix] (patched) and the column's segment list [ds:si+4].
;
	mov	[cs:sp4_wl],ax				; WIDTHOFS + 2*leftpix
	mov	ax,4
	mov	[cs:sp4_cmd1],ax
	mov	[cs:sp4_cmd2],ax
	mov	si,64
	sub	si,bx						; 2*(32-leftpix)
	jle	short .lend_j				; leftpix >= 32: no column on the left
	test	di,di
	jg	short .lskip
.lend_j:
	jmp	.lend
.lskip:
	sub	si,2						; --srcx
	jb	short .lend_j				; srcx < stopx
	mov	ax,[es:word si+0]			; slinewidth = width[srcx]
sp4_wl	equ	$-2
	test	ax,ax
	jz	short .lskip
	dec	ax
	jnz	short .lmulti
	sub	di,2						; slinex--
%ifdef T74
	mov	ax,di
	and	al,6
	cmp	al,2
	jne	short .lnext				; T74: not column 4k+1, nothing drawn
%endif
	cmp	di,strict word 0			; slinex >= viewwidth
sp4_vwl	equ	$-2
	jge	short .lnext
	cmp	word [ss:_wallheight+di],strict word 0	; height
sp4_hl	equ	$-2
	jae	short .lnext				; obscured by closer wall
	call	sp4w1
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
	call	sp4dc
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
	call	sp4dc					; and the rest of the shape is gone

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
	mov	[cs:sp4_rstop],ax			; &width[rightpix+1]
	mov	ax,[0]						; the segment list of the column at width pointer p (one
	shl	ax,1						; column past: es lodsw) is [ds:p+2-WIDTHOFS-2*leftpix]
	mov	bx,2-WIDTHOFS
	sub	bx,ax
	mov	[cs:sp4_cmd1],bx
	mov	[cs:sp4_cmd2],bx
	cmp	di,[S_VW2]
	jl	short .rskip
.done_j:
	jmp	.done
.rskip:
	cmp	si,strict word 0			; &width[stopx+1]
sp4_rstop	equ	$-2
	jae	short .done_j				; srcx > stopx
	es	lodsw						; slinewidth = width[srcx]; ++srcx
	test	ax,ax
	jz	short .rskip
	dec	ax
	jnz	short .rmulti
%ifdef T74
	mov	ax,di
	and	al,6
	cmp	al,2
	jne	short .rnext				; T74: not column 4k+1, nothing drawn
%endif
	test	di,di
	jl	short .rnext				; slinex < 0
	cmp	word [ss:_wallheight+di],strict word 0	; height
sp4_hr	equ	$-2
	jae	short .rnext
	call	sp4w1
.rnext:
	add	di,2						; slinex += slinewidth (1)
	cmp	di,strict word 0			; < viewwidth
sp4_vwr	equ	$-2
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
	call	sp4dc
	jmp	.done						; the rest of the shape is gone
.rm_draw:
	shr	cx,1
	call	sp4dc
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
	call	sp4dc
.rnext_m:
	mov	di,[S_NEXT]
	cmp	di,[S_VW2]
	jl	short .rskip_j
	jmp	.done
.rskip_j:
	jmp	.rskip

;
; SP2D: scales 1-32: the run of columns [xcenter-sb+F(leftpix), xcenter-sb+F(rightpix+1))
; with the texel of relative pixel x-(xcenter-sb), F(t) = (t*sb) >> 5 (two runs when
; leftpix >= 31: the right loop starts at leftpix there), through the drawer's SP2D entry.
;
.pix:								; CX = sb, BX = 2*leftpix
	shr	bx,1						; leftpix
	cmp	bx,31
	jae	.p2
	mov	ax,bx
	mul	cl
	shr	ax,5						; F(leftpix)
	mov	si,[XCENTER]
	sub	si,cx						; x = xcenter - sb + p
	add	ax,si						; the run's first column
	push	ax
	mov	ax,[2]						; rightpix
	inc	ax
	mul	cl
	shr	ax,5						; F(rightpix+1)
	add	ax,si
	mov	dx,ax						; the column after its last
	pop	ax
	call	.prun
	jmp	.done
.p2:
	ja	.p2r						; leftpix >= 32: no left range
	mov	ax,bx
	mul	cl
	shr	ax,5						; F(leftpix)
	mov	si,[XCENTER]
	sub	si,cx
	add	ax,si						; [xcenter-sb+F(leftpix), xcenter)
	mov	dx,[XCENTER]
	push	cx
	call	.prun
	pop	cx
.p2r:
	mov	ax,[0]						; the right range from leftpix: x = xcenter - F(leftpix) + p
	mul	cl
	shr	ax,5
	mov	si,[XCENTER]
	sub	si,ax
	mov	ax,[2]
	inc	ax
	mul	cl
	shr	ax,5						; F(rightpix+1)
	add	ax,si
	mov	dx,ax
	mov	ax,[XCENTER]
	call	.prun
	jmp	.done

.prun:								; the columns AX..DX-1, clipped to the view; p = x-SI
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
	shl	ax,1
	shl	dx,1
	shl	si,1
	mov	bx,[es:SP4DOFS]
	add	bx,SP4D_SP2D
	mov	[S_DRV],bx
	mov	cx,[HEIGHT]					; SP5B: d_sp2d takes the height in CX
	push	es
	call	far [S_DRV]				; AX = 2*first, DX = 2*end, SI = 2*(the column of p = 0)
	pop	es
.pr_ret:
	ret

;
; .drv: far call to the drawer's entry AX (it reads the frame; ES = the scaler again after it)
;
.drv:
	add	ax,[es:SP4DOFS]
	mov	[S_DRV],ax
	push	es
	call	far [S_DRV]
	pop	es
	ret

;
; SimpleScaleShape: T74: the drawer's columns 4k+1 of the shape's whole span; full detail: its
; spans (SP4C, no clipping, no wallheight test); the texel walk below for leftpix >= 31 or h < 64
;
.simple:
	cmp	bx,2*31
	jae	.simple_w					; leftpix >= 31
	mov	si,[es:SP4HOFS]				; h
	cmp	si,64
	jb	.simple_w
	mov	dx,[XCENTER]
	mov	cx,si
	shr	cx,1
	sub	dx,cx						; x0
	mov	[S_X0],dx
	mov	ax,bx
	shr	ax,1
	mul	si
	shr	ax,6
	add	ax,[S_X0]
	shl	ax,1
	mov	[S_XA],ax					; 2*(the first column)
	mov	ax,[2]
	inc	ax
	mul	si
	shr	ax,6
	add	ax,[S_X0]
	shl	ax,1
	mov	[S_XB],ax					; 2*(the column after the last)
%ifdef T74
	mov	ax,SP4D_COLS
%else
	mov	ax,SP4D_SPANS
%endif
	call	.drv
	jmp	.done
.simple_w:							; SimpleScaleShape's walk (SP2A's): no clipping
	mov	ax,4-WIDTHOFS
	sub	ax,bx						; the segment list of the column at width pointer p:
	mov	[cs:sp4_cmd1],ax			; [ds:p+4-WIDTHOFS-2*leftpix]
	mov	[cs:sp4_cmd2],ax
	mov	si,WIDTHOFS+64				; &width[32]
.sl_skip:
	sub	si,2
	cmp	si,[S_STOP]
	jb	short .sl_end
	mov	cx,[es:si]
	jcxz	.sl_skip
	sub	di,cx						; slinex -= slinewidth
	sub	di,cx
	call	sp4dc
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
	call	sp4dc
	mov	cx,[es:si]
	add	di,cx						; slinex += slinewidth
	add	di,cx
.sr_next:
	add	si,2
	jmp	short .sr_loop

.done:
%ifdef T76MASK0F
	mov	dx,SC_INDEX+1				; T76 (T76.INC): the map mask back to 0Fh for T74's code
	mov	al,0fh
	out	dx,al
%endif
	pop	ds
	pop	di
	pop	si
	mov	sp,bp
	pop	bp
	retf

;
; sp5pix (SP5B): SP2D's run straight from sp3scale (WL_SC_A.ASM, SP3C), for
; the sprites _ScaleShapeA would send to .pix with leftpix < 31: not simple, scale = height>>3
; at most 32 and below stepbytwo. The same range test, the same run [x0+F(leftpix),
; x0+F(rightpix+1)) clipped to [0, viewwidth), x0 = xcenter-sb, F(t) = (t*sb)>>5, and the same
; drawer entry (d_sp2d, its height in CX) with the same arguments: the same columns.
; Near; in: AX = the shape's segment, BX = height, CX = the scaler's segment, DX = xcenter,
; DI = sb (the scale), SI = leftpix (1..30). Keeps BP DS; changes AX BX CX DX SI DI ES.
;
sp5pix:
	push	bp
	mov	es,cx						; ES = the scaler
	mov	cx,di						; CL = sb (CH = 0)
	mov	bp,[_viewwidth]
	cmp	dx,-512
	jl	.out						; nothing to draw (as _ScaleShapeA)
	lea	di,[bp+512]
	cmp	dx,di
	jg	.out
	push	ds
	mov	ds,ax						; DS = the shape
	sub	dx,cx						; DX = x0 = xcenter - sb
	xchg	ax,si						; AL = leftpix
	mul	cl
	shr	ax,5						; F(leftpix)
	add	ax,dx						; the run's first column
	jns	.f
	xor	ax,ax						; clipped to 0
.f:
	xchg	ax,di						; DI = first
	mov	ax,[2]						; rightpix
	inc	ax
	mul	cl
	shr	ax,5						; F(rightpix+1)
	add	ax,dx						; the column after its last
	cmp	ax,bp
	jle	.e
	mov	ax,bp						; clipped to viewwidth
.e:
	cmp	di,ax
	jge	.none						; nothing in the view
	shl	ax,1
	xchg	ax,di						; DI = 2*end, AX = first
	shl	ax,1						; 2*first
	mov	si,dx
	shl	si,1						; 2*x0
	mov	dx,di						; 2*end
	mov	cx,bx						; height
	mov	di,[es:SP4DOFS]
	add	di,SP4D_SP2D				; the drawer's SP2D entry, seen from this scaler
	push	cs
	push	word .back
	push	es
	push	di
	retf							; far call (the return address pushed above)
.back:
%ifdef T76MASK0F
	mov	dx,SC_INDEX+1				; T76: the map mask back to 0Fh, as _ScaleShapeA's .done
	mov	al,0fh
	out	dx,al
%endif
.none:
	pop	ds
.out:
	pop	bp
	ret

;
; sp4w1 / sp4dc: the texel walk's column (SP2A's sp2w1 / sp2dc: the same arguments): DI = 2*slinex,
; SI = the width pointer (the patched offset gives the column's segment list in DS), CX =
; slinewidth (sp4dc). The drawer's span entry draws it. Keep SI DI BP DS ES.
;
sp4w1:
	push	si
	mov	si,[word si+0]				; the column's segment list
sp4_cmd1	equ	$-2
	mov	cx,1
	jmp	short sp4stub
sp4dc:
	push	si
	mov	si,[word si+0]
sp4_cmd2	equ	$-2
sp4stub:
	push	es
	mov	ax,[S_DSPAN]
	mov	[S_DRV],ax
	call	far [S_DRV]				; DI CX SI as above; keeps DI BP DS
	pop	es
	pop	si
	ret

;=============================================================================================
; The drawer. Position-independent: copied by SP4InstallDrv to the end of each scaler block and
; run with CS = a scaler's segment (its codeofs, width and rowofs at CS:0). It finds its own copy
; with a call/pop and patches it; every other address is DGROUP's (SS) or the shape's (DS).
; On entry BP is _ScaleShapeA's frame (read before BP is reused); ES is set to the screen (the
; caller restores it). The scalers keep AH BX CX DX BP and move SI DI.
;=============================================================================================
%ifdef T76LATER
segment SP4DRV_TEXT					; (T76.INC: the first copy declared it; this drawer follows)
%else
segment SP4DRV_TEXT public class=CODE align=16
%endif

sp4drv_start:
	jmp	near d_sp2d					; SP4D_SP2D
	jmp	near d_cols					; SP4D_COLS
	jmp	near d_span					; SP4D_SPAN
	jmp	near d_spans				; SP4D_SPANS

;
; dseg1: one byte's segments. DS:SI = the column's segment list (end*2, top, start*2; 0 ends
; it), BP = the byte (row 0's offset), CX = the stride, ES = the screen. For each segment: the
; exit codeofs[end] gets a near RET (its byte kept in AH), DI = rowofs[start] + BP, SI = top +
; start (S2E), and `call codeofs[start]`; the byte goes back. Changes AX BX DX SI DI.
;
dseg1:
	lodsw							; end*2 (0 ends the list)
	test	ax,ax
	jz	.r
.l:
	xchg	ax,bx
	mov	bx,[cs:bx]					; codeofs[end]: where the RET goes
	lodsw							; top
	xchg	ax,dx
	lodsw							; start*2
	push	si						; the list, for the next segment
	xchg	ax,si
	mov	di,[cs:si+SA_ROWOFS]		; row of the first pixel there
	add	di,bp
	mov	ax,[cs:si]					; codeofs[start]: the entry
	shr	si,1
	add	si,dx						; SI = top + start (S2E)
	xchg	ax,dx
	mov	ah,[cs:bx]					; save old value (the scaler keeps AH)
	mov	byte [cs:bx],OP_RET			; patch a RET in
	call	dx						; scale the segment of pixels
	mov	[cs:bx],ah					; unpatch the RET
	pop	si
	lodsw							; SP5C: the list's end tested at the bottom
	test	ax,ax
	jnz	.l
.r:
	ret

%ifdef T74
;
; dseg2t (T74): two bytes, BP and BP+1, the same segments: two calls per segment (no OUT: T74's
; map mask is 0Fh all frame)
;
dseg2t:
	lodsw
	test	ax,ax
	jz	.r
.l:
	xchg	ax,bx
	mov	bx,[cs:bx]
	lodsw
	xchg	ax,dx
	lodsw
	push	si
	xchg	ax,si
	mov	di,[cs:si+SA_ROWOFS]
	add	di,bp
	mov	ax,[cs:si]
	shr	si,1
	add	si,dx
	xchg	ax,dx
	mov	ah,[cs:bx]
	mov	byte [cs:bx],OP_RET
	push	di
	push	si
	call	dx						; the first byte
	pop	si
	pop	di
	inc	di
	call	dx						; the second byte
	mov	[cs:bx],ah
	pop	si
	lodsw
	test	ax,ax
	jnz	.l
.r:
	ret
%else
;
; dseg2f / dseg3f (full detail): two or three bytes with their map masks, one OUT per byte and
; segment (SP2A's sp2seg2, sp2three). Frame at BP: [bp] the entry (a slot), [bp+2] M1, [bp+4] M2,
; [bp+5] M3, [bp+6] the first byte.
;
dseg2f:
	lodsw
	test	ax,ax
	jz	.r
.l:
	xchg	ax,bx
	mov	bx,[cs:bx]
	lodsw
	xchg	ax,dx
	lodsw
	push	si
	xchg	ax,si
	mov	di,[cs:si+SA_ROWOFS]
	add	di,[bp+6]
	mov	ax,[cs:si]
	mov	[bp],ax						; the entry
	shr	si,1
	add	si,dx
	mov	ah,[cs:bx]
	mov	byte [cs:bx],OP_RET
	mov	dx,SC_INDEX+1
	mov	al,[bp+2]
	out	dx,al						; set map mask register
	push	di
	push	si
	call	[bp]
	pop	si
	pop	di
	inc	di
	mov	al,[bp+4]
	out	dx,al						; set map mask register
	call	[bp]
	mov	[cs:bx],ah
	pop	si
	lodsw
	test	ax,ax
	jnz	.l
.r:
	ret

dseg3f:
	lodsw
	test	ax,ax
	jz	.r
.l:
	xchg	ax,bx
	mov	bx,[cs:bx]
	lodsw
	xchg	ax,dx
	lodsw
	push	si
	xchg	ax,si
	mov	di,[cs:si+SA_ROWOFS]
	add	di,[bp+6]
	mov	ax,[cs:si]
	mov	[bp],ax
	shr	si,1
	add	si,dx
	mov	ah,[cs:bx]
	mov	byte [cs:bx],OP_RET
	mov	dx,SC_INDEX+1
	mov	al,[bp+2]
	out	dx,al
	push	di
	push	si
	call	[bp]
	pop	si
	pop	di
	inc	di
	mov	al,[bp+4]
	out	dx,al
	push	di
	push	si
	call	[bp]
	pop	si
	pop	di
	inc	di
	mov	al,[bp+5]
	out	dx,al
	call	[bp]
	mov	[cs:bx],ah
	pop	si
	lodsw
	test	ax,ax
	jnz	.l
.r:
	ret

;
; dspan (full detail): one span as SP2A's drawcol draws it: DI = 2*slinex, CX = slinewidth
; (1-8), SI = the segment list, DX = bufferofs, ES = the screen. Keeps BP; changes AX BX CX DX
; SI DI.
;
dspan:
	mov	bx,di
	shr	di,3						; X in bytes
	add	di,dx
	and	bx,byte 6
	shl	bx,2
	add	bx,cx						; bx = (pixel*8+pixwidth)
	mov	cx,SP2STRIDE				; stride for the scaler
	mov	al,[ss:_mapmasks2-1+bx]		; (mapmasks2 = 0 implies mapmasks3 = 0)
	or	al,al
	jnz	dspanm
	mov	al,[ss:_mapmasks1-1+bx]
	mov	dx,SC_INDEX+1
	out	dx,al						; set map mask register
	push	bp
	mov	bp,di
	call	dseg1
	pop	bp
	ret
;
; dspanm: a span of two or three bytes: AL = its mapmasks2, BX = its mask index, DI = its first
; byte, CX = the stride. Keeps BP.
;
dspanm:
	mov	ah,[ss:_mapmasks3-1+bx]
	mov	bl,[ss:_mapmasks1-1+bx]
	push	bp
	push	di						; [bp+6] the first byte
	push	ax						; [bp+4] M2, [bp+5] M3
	push	bx						; [bp+2] M1
	push	ax						; [bp] the entry's slot
	mov	bp,sp
	or	ah,ah
	jnz	.three
	call	dseg2f
	jmp	short .mdone
.three:
	call	dseg3f
.mdone:
	add	sp,8
	pop	bp
	ret
%endif

;
; d_sp2d: SP2D's run. In: AX = 2*first, DX = 2*end (clipped to the view, not
; empty), SI = 2*(the column of relative pixel 0). The scaler's texel table (2*t(p) = 2*((32p+31)
; div sb), p < 2*sb; WL_SCALE.C) follows its RETF (codeofs[64]). Each column x with
; wallheight[x] < height shows texel t(x - x0). Full detail: plane by plane (one OUT a plane);
; T74: the columns 4k+1.
;
d_sp2d:
	push	bp
	push	dx						; 2*end
	push	ax						; 2*first
	call	.pic
.pic:
	pop	bx
	mov	[cs:bx+(.p_end-.pic)],dx
	mov	[cs:bx+(.p_h-.pic)],cx		; SP5B: the height in CX (and bufferofs from DGROUP)
	mov	ax,[cs:128]					; codeofs[64]: the RETF; the texel table is after it
	inc	ax
	sub	ax,si
	mov	[cs:bx+(.p_tab-.pic)],ax	; [cs:2x + this] = 2*t(x - x0)
	mov	ax,4
	sub	ax,[0]
	sub	ax,[0]
	mov	[cs:bx+(.p_lp-.pic)],ax		; 4-2*leftpix: texel t's segment list is [ds:2t + this]
	mov	ax,[ss:_bufferofs]
	mov	[cs:bx+(.p_buf-.pic)],ax
	mov	ax,SCREENSEG
	mov	es,ax
	mov	bp,sp						; [bp] 2*first, [bp+2] 2*end
%ifdef T74
	mov	di,[bp]
	mov	ax,2
	sub	ax,di
	and	ax,byte 6
	add	di,ax						; 2*(the first column 4k+1)
	cmp	di,[bp+2]
	jge	.ret
	mov	cx,SP2STRIDE
	call	.cols
.ret:
%else
	;
	; plane by plane: the passes start at the run's first four columns, each pass
	; steps 4 columns with one map mask
	;
	mov	di,[bp]
	lea	ax,[di+8]
	mov	[bp],ax						; the passes' first columns end here
.plane:
	cmp	di,[bp+2]
	jge	.ret						; (the later passes start later still)
	mov	cx,di
	shr	cx,1
	and	cl,3
	mov	al,1
	shl	al,cl
	mov	dx,SC_INDEX+1
	out	dx,al						; this plane's map mask
	push	di
	push	bp
	mov	cx,SP2STRIDE
	call	.cols
	pop	bp
	pop	di
	inc	di
	inc	di
	cmp	di,[bp]
	jb	.plane
.ret:
%endif
	add	sp,4
	pop	bp
	retf
.cols:								; DI = 2*x, then x+4, ..: the drawn columns of this pass
	mov	bp,di						; SP5C: BP = the column's byte, one
	shr	bp,3						; more for each step of 4 columns
	add	bp,strict word 0			; bufferofs
.p_buf	equ	$-2
.colx:
	cmp	word [ss:_wallheight+di],strict word 0	; height
.p_h	equ	$-2
	jae	short .skip					; obscured by closer wall
	push	di
	mov	si,[cs:word di+0]	; 2*t(p)
.p_tab	equ	$-2
	mov	si,[word si+0]		; the column's segment list
.p_lp	equ	$-2
.seg:								; dseg1, inline
	lodsw
	test	ax,ax
	jz	short .segdone
.segl:
	xchg	ax,bx
	mov	bx,[cs:bx]
	lodsw
	xchg	ax,dx
	lodsw
	push	si
	xchg	ax,si
	mov	di,[cs:si+SA_ROWOFS]
	add	di,bp
	mov	ax,[cs:si]
	shr	si,1
	add	si,dx
	xchg	ax,dx
	mov	ah,[cs:bx]
	mov	byte [cs:bx],OP_RET
	call	dx
	mov	[cs:bx],ah
	pop	si
	lodsw							; SP5C: the list's end tested at the bottom
	test	ax,ax
	jnz	short .segl
.segdone:
	pop	di
.skip:
	inc	bp							; the next column's byte (x+4)
	add	di,8
	cmp	di,strict word 0			; 2*end
.p_end	equ	$-2
	jl	short .colx
	ret

%ifdef T74
;
; d_cols (T74): SP4C's columns 4k+1 of [xa, xb) (S_XA, S_XB), none hidden; column x shows texel
; (64(x-x0)+63) div h (S_X0; h = width[64]).
;
d_cols:
	push	bp
	call	.pic
.pic:
	pop	bx
	mov	ax,[S_X0]
	shl	ax,6
	neg	ax
	add	ax,63
	mov	[cs:bx+(.p_c-.pic)],ax		; 32*(2x) + this = 64*(x-x0)+63 (mod 2^16; < 2^15)
	mov	ax,[cs:SP4HOFS]
	mov	[cs:bx+(.p_hh-.pic)],ax
	mov	ax,4
	sub	ax,[0]
	sub	ax,[0]
	mov	[cs:bx+(.p_lp-.pic)],ax
	mov	ax,[S_BUF]
	mov	[cs:bx+(.p_buf-.pic)],ax
	mov	ax,[S_XB]
	mov	[cs:bx+(.p_end-.pic)],ax
	mov	di,[S_XA]
	mov	ax,2
	sub	ax,di
	and	ax,byte 6
	add	di,ax						; 2*(the first column 4k+1)
	cmp	di,[S_XB]
	jge	.ret
	mov	ax,SCREENSEG
	mov	es,ax
	mov	cx,SP2STRIDE
	mov	bp,di						; SP5C: BP = the column's byte, one more each column
	shr	bp,3
	add	bp,strict word 0			; bufferofs
.p_buf	equ	$-2
.col:
	mov	ax,di
	shl	ax,5
	add	ax,strict word 0			; 64*(x-x0)+63
.p_c	equ	$-2
	xor	dx,dx
	mov	bx,strict word 0			; h
.p_hh	equ	$-2
	div	bx							; t
	shl	ax,1
	xchg	ax,si
	push	di
	mov	si,[word si+0]		; texel t's segment list
.p_lp	equ	$-2
.seg:								; dseg1, inline
	lodsw
	test	ax,ax
	jz	short .segdone
.segl:
	xchg	ax,bx
	mov	bx,[cs:bx]
	lodsw
	xchg	ax,dx
	lodsw
	push	si
	xchg	ax,si
	mov	di,[cs:si+SA_ROWOFS]
	add	di,bp
	mov	ax,[cs:si]
	shr	si,1
	add	si,dx
	xchg	ax,dx
	mov	ah,[cs:bx]
	mov	byte [cs:bx],OP_RET
	call	dx
	mov	[cs:bx],ah
	pop	si
	lodsw							; SP5C: the list's end tested at the bottom
	test	ax,ax
	jnz	short .segl
.segdone:
	pop	di
	inc	bp							; the next column's byte (x+4)
	add	di,8
	cmp	di,strict word 0			; 2*xb
.p_end	equ	$-2
	jl	short .col
.ret:
	pop	bp
	retf

d_spans:							; (full detail only)
	retf

;
; d_span (T74): a span of the texel walk, as T74's drawcol: the columns 4k+1 in it, each its
; whole byte (none, one or two). DI = 2*slinex, CX = slinewidth, SI = the segment list.
;
d_span:
	push	bp
	push	di
	mov	ax,2
	sub	ax,di
	and	ax,byte 6
	add	ax,di						; 2*(the first column 4k+1 of the span)
	mov	bx,cx
	shl	bx,1
	add	bx,di						; 2*(the end of the span)
	sub	bx,ax
	jle	.ret						; none: nothing to draw
	shr	ax,3
	add	ax,[S_BUF]
	mov	bp,ax						; its byte
	mov	ax,SCREENSEG
	mov	es,ax
	mov	cx,SP2STRIDE
	cmp	bx,8						; is column 4k+5 in the span too?
	ja	.two
	call	dseg1
	jmp	short .ret
.two:
	call	dseg2t
.ret:
	pop	di
	pop	bp
	retf
%else
d_cols:								; (T74 only)
	retf

;
; d_span (full detail): a span of the texel walk, as drawcol draws it. DI = 2*slinex, CX =
; slinewidth, SI = the segment list.
;
d_span:
	push	bp
	push	di
	mov	dx,[S_BUF]
	mov	ax,SCREENSEG
	mov	es,ax
	call	dspan
	pop	di
	pop	bp
	retf

;
; d_spans (full detail): SP4C's texel spans over [xa, xb) (S_XA, S_XB, S_X0; h = width[64]), none
; hidden: t0 = t(xa) from xa, the texels between whole, t1 = t(xb-1) up to xb, each drawn as
; drawcol draws a span (SimpleScaleShape: the shape's whole span, unclipped).
;
d_spans:
	push	bp
	call	.pic
.pic:
	pop	bx
	mov	ax,4
	sub	ax,[0]
	sub	ax,[0]
	mov	[cs:bx+(.p_lp-.pic)],ax		; texel t's segment list is [ds:2t + this]
	mov	ax,[S_BUF]
	mov	[cs:bx+(.p_buf-.pic)],ax
	mov	ax,[S_XB]
	mov	[cs:bx+(.p_xb-.pic)],ax		; (BP is the drawn byte from the first span on)
	mov	ax,SCREENSEG
	mov	es,ax
	mov	cx,[cs:SP4HOFS]				; h
	mov	ax,[S_XA]
	sar	ax,1
	sub	ax,[S_X0]
	shl	ax,6
	add	ax,63
	xor	dx,dx
	div	cx
	mov	si,ax						; t0
	mov	ax,[S_XB]
	sar	ax,1
	dec	ax
	sub	ax,[S_X0]
	shl	ax,6
	add	ax,63
	xor	dx,dx
	div	cx							; t1
	shl	si,1
	shl	ax,1
	mov	[cs:bx+(.p_t1-.pic)],ax		; 2*t1
	mov	di,[S_XA]
	cmp	si,ax
	jne	.first
	mov	cx,[S_XB]					; one texel: the span [xa, xb)
	sub	cx,di
	sar	cx,1
	call	.one
	jmp	short .ret
.first:								; t0's span from xa: [xa, x0+F(t0+1))
	mov	ax,si
	shr	ax,1
	inc	ax
	mul	word [cs:SP4HOFS]
	shr	ax,6						; F(t0+1)
	add	ax,[S_X0]
	shl	ax,1
	mov	cx,ax
	sub	cx,di
	sar	cx,1
	push	ax
	call	.one
	pop	di							; 2*(x0+F(t0+1))
	inc	si
	inc	si
	jmp	short .mtest
.mid:								; the texels between: their whole spans
	mov	cx,[cs:si+WIDTHOFS]
	call	.one
	add	di,[cs:si+WIDTHOFS]
	add	di,[cs:si+WIDTHOFS]
	inc	si
	inc	si
.mtest:
	cmp	si,strict word 0			; 2*t1
.p_t1	equ	$-2
	jb	.mid
	mov	cx,strict word 0			; t1's span up to xb
.p_xb	equ	$-2
	sub	cx,di
	sar	cx,1
	call	.one
.ret:
	pop	bp
	retf
;
; .one: SI = 2t, DI = 2*slinex, CX = slinewidth: drawcol's span (dspan, its one-byte case
; inline). Keeps SI DI; changes AX BX CX DX BP.
;
.one:
	push	si
	push	di
	mov	si,[word si+0]				; texel t's segment list
.p_lp	equ	$-2
	mov	bx,di
	shr	di,3						; X in bytes
	add	di,strict word 0			; bufferofs
.p_buf	equ	$-2
	and	bx,byte 6
	shl	bx,2
	add	bx,cx						; bx = (pixel*8+pixwidth)
	mov	cx,SP2STRIDE
	mov	al,[ss:_mapmasks2-1+bx]
	or	al,al
	jnz	.multi
	mov	al,[ss:_mapmasks1-1+bx]
	mov	dx,SC_INDEX+1
	out	dx,al						; set map mask register
	mov	bp,di
	call	dseg1
.none:
	pop	di
	pop	si
	ret
.multi:
	call	dspanm
	jmp	short .none
%endif

sp4drv_end:
SP4DRVLEN	equ	sp4drv_end-sp4drv_start

segment WL_SC_A_TEXT
