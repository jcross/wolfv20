; SP2_XF.INC
;
; SP2C: TransformActor and TransformTile (WL_DRAW.C) in assembly, with the
; long multiply and the long division inline. Included by WL_SC_A.ASM when SP2C is defined;
; WL_DRAW.C calls these in place of its C functions.
;
;   void    SP2TransformActor (objtype *ob);                              (AX; keeps the rest)
;   boolean SP2TransformTile (int tx, int ty, int *dispx, int *dispheight); (AX DX BX CX; AX)
;
; The same arithmetic as the C functions, result for result:
; - gx, gy as the C code forms them (32-bit, wrapping);
; - FixedByFrac's four products (T21B's FixedByFracI, the same instructions), with |gx| and |gy|
;   formed once each: magnitude (|a|_hi * f + (|a|_lo * f >> 16)) mod 2^32, f the low word of
;   viewcos/viewsin, negated when the sign of a differs from bit 15 of the high word;
; - nx = gxt - gyt - size, ny = gyt + gxt, 32-bit wrapping;
; - the mindist test, the idiv for the height (the same instruction on the same word, so the same
;   result, or the same divide fault);
; - ny*scale: the low 32 bits of the product, as __I4M (two MULs, a third when scale's high
;   word is not 0);
; - (ny*scale)/nx, C's truncating division, as __I4D; only its low 16 bits are used (the int it is
;   added to centerx for). For nx > 0 (always, when mindist > 0): |P| / nx unsigned, then the
;   sign. nx < 65536: two DIVs (the first for the remainder of the high word). nx >= 65536 (the
;   quotient is below 2^15, |P| <= 2^31): s = bit length of nx's high word, q' = (|P| >> s) /
;   (nx >> s) with one DIV (nx >> s is in [2^15, 2^16), so it cannot overflow). q' >= q, because
;   |P| >> s >= (q*nx) >> s >= q*(nx >> s); and q' <= q+2, because nx/2^s < (nx >> s) + 1 and
;   nx >> s >= 2^15 make the relative error of the divisor below 2^-15 while q < 2^16. So q'*nx
;   (48 bits) is compared with |P| and q' moved down while it is too big (at most twice; in
;   3,000,000 random cases never more than once). For nx <= 0 the routine calls __I4D itself, as the C code does.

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

%define L_AXL	bp-2			; |gx|
%define L_AXH	bp-4
%define L_AYL	bp-6			; |gy|
%define L_AYH	bp-8
%define L_SX	bp-10			; 8000h when gx < 0
%define L_SY	bp-12			; 8000h when gy < 0
%define L_TL	bp-16			; a product
%define L_TH	bp-14
%define L_NXL	bp-20			; nx (a dword: the height's idiv reads its bytes 1-2)
%define L_NXH	bp-18
%define L_NYL	bp-24			; ny
%define L_NYH	bp-22
%define L_UL	bp-28			; |ny*scale|
%define L_UH	bp-26
%define L_Q		bp-30			; the quotient's estimate
%define L_SG	bp-32			; nonzero: negate the quotient
%define L_PX	bp-34			; TransformTile: dispx
%define L_PH	bp-36			; TransformTile: dispheight
XFLOCALS	equ	36

; FBF alo, ahi, frac, sign: DX:AX = FixedByFrac (a, frac), |a| in [alo]:[ahi], a < 0 when bit 15
; of [sign] is set. Changes BX.
%macro FBF 4
	mov	ax,[%1]
	mul	word [%3]
	mov	bx,dx
	mov	ax,[%2]
	mul	word [%3]
	add	ax,bx
	adc	dx,0
	mov	bx,[%4]
	xor	bx,[%3+2]					; the sign of the result: bit 15
	jns	%%pos
	neg	dx
	neg	ax
	sbb	dx,0
%%pos:
%endmacro

;
; xfrot: in CX:AX = gx, DX:BX = gy, DI = the size the shape is moved forward by; out [L_NX], [L_NY]
; (the caller's frame). Changes AX BX CX DX SI.
;
xfrot:
	xor	si,si
	test	cx,cx
	jns	.gxp
	neg	cx
	neg	ax
	sbb	cx,0
	mov	si,8000h
.gxp:
	mov	[L_AXL],ax
	mov	[L_AXH],cx
	mov	[L_SX],si
	xor	si,si
	test	dx,dx
	jns	.gyp
	neg	dx
	neg	bx
	sbb	dx,0
	mov	si,8000h
.gyp:
	mov	[L_AYL],bx
	mov	[L_AYH],dx
	mov	[L_SY],si
	FBF	L_AXL, L_AXH, _viewcos, L_SX	; gxt = FixedByFrac (gx,viewcos)
	mov	[L_TL],ax
	mov	[L_TH],dx
	FBF	L_AYL, L_AYH, _viewsin, L_SY	; gyt = FixedByFrac (gy,viewsin)
	mov	cx,[L_TL]
	sub	cx,ax
	mov	si,[L_TH]
	sbb	si,dx
	sub	cx,di
	sbb	si,0
	mov	[L_NXL],cx					; nx = gxt-gyt-size
	mov	[L_NXH],si
	FBF	L_AXL, L_AXH, _viewsin, L_SX	; gxt = FixedByFrac (gx,viewsin)
	mov	[L_TL],ax
	mov	[L_TH],dx
	FBF	L_AYL, L_AYH, _viewcos, L_SY	; gyt = FixedByFrac (gy,viewcos)
	add	ax,[L_TL]
	adc	dx,[L_TH]
	mov	[L_NYL],ax					; ny = gyt+gxt
	mov	[L_NYH],dx
	ret

;
; xfdiv: AX = (int)(ny*scale/nx) for nx >= mindist (the caller tested it). Changes BX CX DX SI DI.
;
xfdiv:
	mov	ax,[L_NYL]					; ny*scale, the low 32 bits (__I4M)
	mul	word [_scale]
	mov	bx,ax
	mov	cx,dx
	mov	ax,[L_NYH]
	mul	word [_scale]
	add	cx,ax
	mov	ax,[_scale+2]
	test	ax,ax
	jz	.s0
	mul	word [L_NYL]
	add	cx,ax
.s0:								; CX:BX = P
	mov	si,[L_NXH]
	test	si,si
	jg	.pos						; nx >= 65536
	jl	.lib
	cmp	word [L_NXL],0
	jne	.pos
.lib:								; nx <= 0: the library's division, as in C
	mov	dx,cx
	mov	ax,bx
	mov	cx,si
	mov	bx,[L_NXL]
	XF_I4D
	ret
.pos:
	mov	ax,bx
	mov	dx,cx
	mov	[L_SG],dx					; bit 15: P < 0
	test	dx,dx
	jns	.u
	neg	dx
	neg	ax
	sbb	dx,0						; U = |P| (2^31 for -2^31)
.u:
	mov	bx,[L_NXL]
	test	si,si
	jnz	.big
	mov	di,ax						; nx < 65536: two DIVs, the first for the remainder
	mov	ax,dx
	xor	dx,dx
	div	bx
	mov	ax,di
	div	bx							; AX = the low word of U/nx
	jmp	.sign
.big:								; nx >= 65536: U/nx < 2^15
	mov	[L_UL],ax
	mov	[L_UH],dx
	mov	di,si
	xor	cx,cx
.bits:								; CL = s, the bit length of nx's high word (1..15)
	inc	cx
	shr	di,1
	jnz	.bits
	mov	di,bx
	shr	di,cl						; nx_lo >> s
	mov	ch,16
	sub	ch,cl
	xchg	cl,ch					; CL = 16-s, CH = s
	shl	si,cl						; nx_hi << (16-s)
	or	di,si						; DI = nx >> s, in [2^15, 2^16)
	mov	bx,dx
	shl	bx,cl						; U_hi << (16-s)
	xchg	cl,ch
	shr	ax,cl
	or	ax,bx						; (U >> s) low word
	shr	dx,cl						; (U >> s) high word, < 2^14
	div	di							; AX = q', q <= q' <= q+2
	mov	[L_Q],ax
	mul	word [L_NXL]
	mov	bx,ax
	mov	cx,dx
	mov	ax,[L_Q]
	mul	word [L_NXH]
	add	ax,cx
	adc	dx,0						; DX:AX:BX = q'*nx
.cmp:
	test	dx,dx
	jnz	.dec
	cmp	ax,[L_UH]
	ja	.dec
	jb	.q
	cmp	bx,[L_UL]
	jbe	.q							; q'*nx <= U: q' is the quotient
.dec:
	dec	word [L_Q]
	sub	bx,[L_NXL]
	sbb	ax,[L_NXH]
	sbb	dx,0
	jmp	short .cmp
.q:
	mov	ax,[L_Q]
.sign:
	test	word [L_SG],8000h
	jz	.r
	neg	ax
.r:
	ret

;
; void SP2TransformActor (objtype *ob): AX = ob
;
global	_SP2TransformActor
_SP2TransformActor:
	push	bp
	mov	bp,sp
	sub	sp,XFLOCALS
	push	bx
	push	cx
	push	dx
	push	si
	push	di
	push	ax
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
	call	xfrot
	pop	si							; ob
	mov	ax,[L_NXL]
	mov	dx,[L_NXH]
	mov	[si+XO_TRANSX],ax			; ob->transx = nx
	mov	[si+XO_TRANSX+2],dx
	mov	cx,[L_NYL]
	mov	[si+XO_TRANSY],cx			; ob->transy = ny
	mov	cx,[L_NYH]
	mov	[si+XO_TRANSY+2],cx
	cmp	dx,[_mindist+2]				; if (nx<mindist)
	jl	.close
	jne	.far
	cmp	ax,[_mindist]
	jae	.far
.close:
	mov	word [si+XO_VIEWH],0
	jmp	short .ret
.far:
	push	si
	call	xfdiv
	pop	si
	add	ax,[_centerx]
	mov	[si+XO_VIEWX],ax			; ob->viewx = centerx + ny*scale/nx
	mov	ax,[_heightnumerator]
	mov	dx,[_heightnumerator+2]
	idiv	word [L_NXL+1]			; nx>>8
	mov	[si+XO_VIEWH],ax
.ret:
	pop	di
	pop	si
	pop	dx
	pop	cx
	pop	bx
	mov	sp,bp
	pop	bp
	retf

;
; boolean SP2TransformTile (int tx, int ty, int *dispx, int *dispheight): AX DX BX CX
;
global	_SP2TransformTile
_SP2TransformTile:
	push	bp
	mov	bp,sp
	sub	sp,XFLOCALS
	push	bx
	push	cx
	push	dx
	push	si
	push	di
	mov	[L_PX],bx
	mov	[L_PH],cx
	mov	cx,ax						; gx = ((long)tx<<TILESHIFT)+0x8000-viewx
	mov	ax,8000h
	sub	ax,[_viewx]
	sbb	cx,[_viewx+2]
	mov	bx,8000h					; gy = ((long)ty<<TILESHIFT)+0x8000-viewy
	sub	bx,[_viewy]
	sbb	dx,[_viewy+2]
	mov	di,2000h
	call	xfrot
	mov	ax,[L_NXL]
	mov	dx,[L_NXH]
	cmp	dx,[_mindist+2]				; if (nx<mindist)
	jl	.close
	jne	.far
	cmp	ax,[_mindist]
	jae	.far
.close:
	mov	bx,[L_PH]
	mov	word [bx],0					; *dispheight = 0
	xor	ax,ax						; return false
	jmp	short .ret
.far:
	call	xfdiv
	add	ax,[_centerx]
	mov	bx,[L_PX]
	mov	[bx],ax						; *dispx = centerx + ny*scale/nx
	mov	ax,[_heightnumerator]
	mov	dx,[_heightnumerator+2]
	idiv	word [L_NXL+1]			; nx>>8
	mov	bx,[L_PH]
	mov	[bx],ax						; *dispheight
	xor	ax,ax
	cmp	word [L_NXH],1				; nx < TILEGLOBAL
	jge	.ret
	mov	dx,[L_NYH]					; ny > -TILEGLOBAL/2
	cmp	dx,-1
	jg	.gt
	jne	.ret
	cmp	word [L_NYL],8000h
	jbe	.ret
.gt:
	test	dx,dx						; ny < TILEGLOBAL/2
	jl	.yes
	jne	.ret
	cmp	word [L_NYL],8000h
	jae	.ret
.yes:
	inc	ax							; return true
.ret:
	pop	di
	pop	si
	pop	dx
	pop	cx
	pop	bx
	mov	sp,bp
	pop	bp
	retf
