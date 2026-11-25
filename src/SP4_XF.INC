; SP4_XF.INC
;
; SP4A: SP2C's TransformActor and TransformTile (round 4's) with their
; intermediate values in registers and on the stack instead of the routine's frame. Included by
; WL_SC_A.ASM in place of round 4's; the entry points, their register
; interfaces and their results are SP2C's (WL_DRAW.C calls them as before):
;
;   void    SP2TransformActor (objtype *ob);                              (AX; keeps the rest)
;   boolean SP2TransformTile (int tx, int ty, int *dispx, int *dispheight); (AX DX BX CX; AX)
;
; The same arithmetic, result for result:
; - gx, gy as the C code forms them (32-bit, wrapping);
; - FixedByFrac's four products: each of |gx| and |gy| times the fraction (low word) of viewcos
;   and of viewsin, the magnitude (|a|_hi*f + (|a|_lo*f >> 16)) mod 2^32, negated when the sign
;   of a differs from bit 31 of the factor (SP2C forms the same four magnitudes and signs);
; - nx = gxt-gyt-size, ny = gyt+gxt, 32-bit wrapping; the mindist test; the height's idiv of
;   heightnumerator by bits 8-23 of nx (the same instruction on the same word: the same result or
;   the same divide fault);
; - ny*scale, the low 32 bits (two MULs, a third when scale's high word is not 0), and its
;   truncating division by nx with SP2C's method: nx <= 0 calls __I4D as the C code does; nx <
;   65536 two DIVs; nx >= 65536 one DIV of the values shifted right by s (the bit length of nx's
;   high word), whose quotient q' is in [q, q+2], then moved down while q'*nx > |P|.
; Checked case by case against the C functions' arithmetic.

extern	_viewx			;DWORD
extern	_viewy			;DWORD
extern	_viewcos		;DWORD
extern	_viewsin		;DWORD
extern	_mindist		;DWORD
extern	_scale			;DWORD
extern	_centerx		;WORD
extern	_heightnumerator	;DWORD
extern	__I4D			; Watcom's signed long division: DX:AX / CX:BX -> DX:AX
%define	XF_I4D	call far __I4D
segment WL_SC_A_TEXT

XO_X		equ	10h				; objtype.x
XO_Y		equ	14h				; objtype.y
XO_VIEWX	equ	1eh				; objtype.viewx
XO_VIEWH	equ	20h				; objtype.viewheight
XO_TRANSX	equ	22h				; objtype.transx
XO_TRANSY	equ	26h				; objtype.transy
ACTORSIZE	equ	4000h

; XF4MAG hi, lo, frac: DX:AX = (hi:lo * frac) >> 16, mod 2^32 (FixedByFrac's magnitude, |a| =
; hi:lo, frac = the factor's low word). Changes BP.
%macro XF4MAG 3
	mov	ax,%2
	mul	word [%3]
	mov	bp,dx
	mov	ax,%1
	mul	word [%3]
	add	ax,bp
	adc	dx,0
%endmacro

; XF4NEG hi, lo: hi:lo = -hi:lo (32-bit)
%macro XF4NEG 2
	neg	%1
	neg	%2
	sbb	%1,0
%endmacro

;
; xf4rot: in  CX:AX = gx, DX:BX = gy, DI = the size the shape is moved forward by;
;         out SI:DI = nx = gxt-gyt-size, DX:AX = ny = gyt+gxt. Changes BX CX BP.
;
xf4rot:
	push	di						; size
	push	dx
	push	bx						; gy
	mov	si,cx
	mov	di,ax
	push	cx						; bit 15: gx < 0
	test	si,si
	jns	.gxp
	XF4NEG	si,di					; SI:DI = |gx|
.gxp:
	XF4MAG	si,di,_viewcos			; |gx| * frac (viewcos)
	mov	bx,ax
	mov	cx,dx
	XF4MAG	si,di,_viewsin			; |gx| * frac (viewsin): DX:AX
	pop	bp						; gx's high word
	mov	si,[_viewcos+2]
	xor	si,bp
	jns	.c1
	XF4NEG	cx,bx					; CX:BX = FixedByFrac (gx,viewcos)
.c1:
	mov	si,[_viewsin+2]
	xor	si,bp
	jns	.c2
	XF4NEG	dx,ax					; DX:AX = FixedByFrac (gx,viewsin)
.c2:
	pop	di
	pop	si						; SI:DI = gy
	push	dx
	push	ax						; FixedByFrac (gx,viewsin), for ny
	push	cx
	push	bx						; FixedByFrac (gx,viewcos), for nx
	push	si						; bit 15: gy < 0
	test	si,si
	jns	.gyp
	XF4NEG	si,di					; SI:DI = |gy|
.gyp:
	XF4MAG	si,di,_viewsin			; |gy| * frac (viewsin)
	mov	bx,ax
	mov	cx,dx
	XF4MAG	si,di,_viewcos			; |gy| * frac (viewcos): DX:AX
	pop	bp						; gy's high word
	mov	si,[_viewsin+2]
	xor	si,bp
	jns	.c3
	XF4NEG	cx,bx					; CX:BX = FixedByFrac (gy,viewsin)
.c3:
	mov	si,[_viewcos+2]
	xor	si,bp
	jns	.c4
	XF4NEG	dx,ax					; DX:AX = FixedByFrac (gy,viewcos)
.c4:
	pop	di
	pop	si						; SI:DI = FixedByFrac (gx,viewcos)
	sub	di,bx
	sbb	si,cx					; gxt-gyt
	pop	bx
	pop	cx						; CX:BX = FixedByFrac (gx,viewsin)
	add	ax,bx
	adc	dx,cx					; DX:AX = ny = gyt+gxt
	pop	bx						; size
	sub	di,bx
	sbb	si,0					; SI:DI = nx = gxt-gyt-size
	ret

;
; xf4div: AX = (int)(ny*scale/nx) for SI:DI = nx, DX:AX = ny. Keeps SI DI; changes BX CX DX BP.
;
xf4div:
	mov	cx,dx					; ny, high word
	push	ax						; ny, low word
	mul	word [_scale]			; ny_lo*scale_lo
	mov	bx,ax
	xchg	cx,dx					; CX = its high word, DX = ny's high word
	mov	ax,dx
	mul	word [_scale]
	add	cx,ax					; + ny_hi*scale_lo (low 16 bits)
	pop	ax
	cmp	word [_scale+2],0
	je	.s0
	mul	word [_scale+2]
	add	cx,ax					; + ny_lo*scale_hi (low 16 bits)
.s0:								; CX:BX = P = ny*scale (the low 32 bits, as __I4M)
	test	si,si
	jg	.pos					; nx >= 65536
	jl	.lib
	test	di,di
	jnz	.pos
.lib:								; nx <= 0: the library's division, as in C
	mov	dx,cx
	mov	ax,bx
	mov	cx,si
	mov	bx,di
	XF_I4D
	ret
.pos:
	mov	ax,bx
	mov	dx,cx					; DX:AX = P
	mov	bp,dx					; bit 15: P < 0
	test	dx,dx
	jns	.u
	XF4NEG	dx,ax					; U = |P| (2^31 for -2^31)
.u:
	test	si,si
	jnz	.big
	mov	bx,ax					; nx < 65536: two DIVs, the first for the remainder
	mov	ax,dx
	xor	dx,dx
	div	di
	mov	ax,bx
	div	di						; AX = the low word of U/nx
	jmp	short .sign
.big:								; nx >= 65536: U/nx < 2^15
	push	bp						; P's sign
	push	dx
	push	ax						; U
	mov	bx,si
	xor	cx,cx
.bits:								; CL = s, the bit length of nx's high word (1..15)
	inc	cx
	shr	bx,1
	jnz	.bits
	mov	bx,di
	shr	bx,cl					; nx_lo >> s
	mov	ch,16
	sub	ch,cl
	xchg	cl,ch					; CL = 16-s, CH = s
	mov	bp,si
	shl	bp,cl					; nx_hi << (16-s)
	or	bx,bp					; BX = nx >> s, in [2^15, 2^16)
	mov	bp,dx
	shl	bp,cl					; U_hi << (16-s)
	xchg	cl,ch
	shr	ax,cl
	or	ax,bp					; (U >> s), low word
	shr	dx,cl					; (U >> s), high word, < 2^14
	div	bx						; AX = q', q <= q' <= q+2
	mov	bp,ax
	mul	di						; q'*nx_lo
	mov	bx,ax
	mov	cx,dx
	mov	ax,bp
	mul	si						; q'*nx_hi
	add	ax,cx
	adc	dx,0					; DX:AX:BX = q'*nx
	pop	cx
	sub	cx,bx
	pop	bx
	sbb	bx,ax
	mov	ax,0
	sbb	ax,dx					; AX:BX:CX = D = U - q'*nx (48-bit, signed)
.cmp:
	test	ax,ax
	jns	.q						; D >= 0: q' is the quotient
	dec	bp						; q'-1: D + nx
	add	cx,di
	adc	bx,si
	adc	ax,0
	jmp	short .cmp
.q:
	mov	ax,bp
	pop	bp						; P's sign
.sign:
	test	bp,bp
	jns	.r
	neg	ax
.r:
	ret

;
; void SP2TransformActor (objtype *ob): AX = ob. Keeps every register but AX.
;
global	_SP2TransformActor
_SP2TransformActor:
	push	bx
	push	cx
	push	dx
	push	si
	push	di
	push	bp
	push	ax						; ob
	mov	si,ax
	mov	ax,[si+XO_X]				; gx = ob->x-viewx
	mov	cx,[si+XO_X+2]
	sub	ax,[_viewx]
	sbb	cx,[_viewx+2]
	mov	bx,[si+XO_Y]				; gy = ob->y-viewy
	mov	dx,[si+XO_Y+2]
	sub	bx,[_viewy]
	sbb	dx,[_viewy+2]
	mov	di,ACTORSIZE
	call	xf4rot					; SI:DI = nx, DX:AX = ny
	pop	bx							; ob
	mov	[bx+XO_TRANSX],di			; ob->transx = nx
	mov	[bx+XO_TRANSX+2],si
	mov	[bx+XO_TRANSY],ax			; ob->transy = ny
	mov	[bx+XO_TRANSY+2],dx
	cmp	si,[_mindist+2]				; if (nx<mindist)
	jl	.close
	jne	.far
	cmp	di,[_mindist]
	jae	.far
.close:
	mov	word [bx+XO_VIEWH],0
	jmp	short .ret
.far:
	push	bx
	call	xf4div					; AX = ny*scale/nx (keeps SI DI)
	pop	bx
	add	ax,[_centerx]
	mov	[bx+XO_VIEWX],ax			; ob->viewx = centerx + ny*scale/nx
	mov	cx,si
	mov	ch,cl
	mov	ax,di
	mov	cl,ah						; CX = nx>>8 (bits 8-23 of nx)
	mov	ax,[_heightnumerator]
	mov	dx,[_heightnumerator+2]
	idiv	cx
	mov	[bx+XO_VIEWH],ax			; ob->viewheight = heightnumerator/(nx>>8)
.ret:
	pop	bp
	pop	di
	pop	si
	pop	dx
	pop	cx
	pop	bx
	retf

;
; boolean SP2TransformTile (int tx, int ty, int *dispx, int *dispheight): AX DX BX CX
;
global	_SP2TransformTile
_SP2TransformTile:
	push	bx
	push	cx
	push	dx
	push	si
	push	di
	push	bp
	push	bx							; dispx
	push	cx							; dispheight
	mov	cx,ax						; gx = ((long)tx<<TILESHIFT)+0x8000-viewx
	mov	ax,8000h
	sub	ax,[_viewx]
	sbb	cx,[_viewx+2]
	mov	bx,8000h					; gy = ((long)ty<<TILESHIFT)+0x8000-viewy
	sub	bx,[_viewy]
	sbb	dx,[_viewy+2]
	mov	di,2000h
	call	xf4rot					; SI:DI = nx, DX:AX = ny
	cmp	si,[_mindist+2]				; if (nx<mindist)
	jl	.close
	jne	.far
	cmp	di,[_mindist]
	jae	.far
.close:
	pop	bx
	mov	word [bx],0					; *dispheight = 0
	pop	bx
	xor	ax,ax						; return false
	jmp	short .ret
.far:
	push	dx
	push	ax							; ny
	call	xf4div					; AX = ny*scale/nx (keeps SI DI)
	add	ax,[_centerx]
	mov	bp,sp
	mov	bx,[bp+6]
	mov	[bx],ax						; *dispx = centerx + ny*scale/nx
	mov	cx,si
	mov	ch,cl
	mov	ax,di
	mov	cl,ah						; CX = nx>>8 (bits 8-23 of nx)
	mov	ax,[_heightnumerator]
	mov	dx,[_heightnumerator+2]
	idiv	cx
	mov	bx,[bp+4]
	mov	[bx],ax						; *dispheight
	pop	cx
	pop	dx							; DX:CX = ny
	add	sp,4
	xor	ax,ax
	cmp	si,1						; nx < TILEGLOBAL
	jge	.ret
	cmp	dx,-1						; ny > -TILEGLOBAL/2
	jg	.gt
	jne	.ret
	cmp	cx,8000h
	jbe	.ret
.gt:
	test	dx,dx						; ny < TILEGLOBAL/2
	jl	.yes
	jne	.ret
	cmp	cx,8000h
	jae	.ret
.yes:
	inc	ax							; return true
.ret:
	pop	bp
	pop	di
	pop	si
	pop	dx
	pop	cx
	pop	bx
	retf
