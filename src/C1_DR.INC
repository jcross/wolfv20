; C1_DR.INC
;
; C1: T05's ray interpolation on T06's DDA, one AsmRefresh for both, in place of id's AsmRefresh
; (WL_DR_A.ASM includes it). It merges the two:
;
; * The driver is T05's (N = 16): cast the ends of a gap, fill it when both hit the
;   same plain wall face, else subdivide over a stack of cast records; Hit* in column order. The
;   fill (FILLQ) is T05's closed form, unchanged.
; * castray is T06's DDA: the quadrant set up once per run of casts (quadsetup),
;   per-quadrant column code (COLQ), the rotated loops with the yintercept low word in AX and
;   the patched inc/dec steps. It returns at the hit with t05kind set, as T05's castray does.
; * T05's spotvis guards (a ray whose crossings are not consistent with its other axis, or whose
;   next crossing comes before the face, is tainted: never a fill end) are folded into T06's
;   loop: T05 called an out-of-line routine on every tile step and used AX, which T06 keeps the
;   yintercept in. Here the step tests in SI (vertical) or DI (horizontal), both free right after
;   the spotvis mark: "lea si,[bp-ytilestep] / cmp si,dx / jne" (the displacement patched per
;   quadrant). The hit guards stay out of line (once per cast).
; * The fill's CalcHeight is T06CalcHeight (here; the Hit* functions use it through WL_DRAW.C's
;   T06 macro).
; * restrec writes xtilestep/ytilestep back for Hit*; when they are not the quadrant the DDA is
;   patched for, it drops the quadrant (t06qhi = 0), so the next cast sets its own up again.
;   (T06 alone never needs this: its columns come in order.)
; * T08=2: AsmRefresh is in WL_DRAW_TEXT, Hit* and ScalePost are called near; the near
;   ScalePost keeps only SI and BP, so the fill saves DI (its xpartial) around it.
;   T06CalcHeight is near there too (C1_NEARCH; WL_DRAW.C declares it __near).
; * T09: the stamp is patched into the two marks (markv, markh) once a frame.
;
; Data: in the code segment, CS-addressed (DGROUP has no room), as in T05 and T06.

%define C1_TEXT WL_DRAW_TEXT

segment _DATA
extern	_viewsin		;DWORD (signed magnitude fraction)
extern	_viewcos		;DWORD
extern	_mindist		;DWORD
extern	_heightnumerator	;DWORD

segment C1_TEXT

OP_JL		equ	07ch
OP_JG		equ	07fh
OP_INCBX	equ	043h
OP_DECBX	equ	04bh
OP_INCBP	equ	045h
OP_DECBP	equ	04dh

T05N		equ	16			; T05's cast spacing (its default)

; a cast record (castray's result: what Hit* reads, and the column), as T05's
REC_KIND	equ	0		; byte: 0 HitVertWall 1 HitHorizWall 2 HitHorizDoor 3 HitVertDoor
						;       4 HitHorizPWall 5 HitVertPWall
REC_TAINT	equ	1		; byte: 1 = the ray is not a fill end (door/push-wall tile, or a guard)
REC_TILEHIT	equ	2
REC_XTILE	equ	4
REC_YTILE	equ	6
REC_XINT	equ	8
REC_YINT	equ	12
REC_XSTEP	equ	16		; xtilestep
REC_YSTEP	equ	18		; ytilestep
REC_COL		equ	20
RECSIZE		equ	22
STACKRECS	equ	8		; enough for N up to 64 (depth log2(N)+1)

; T06CalcHeight: far (cdecl) until T08=2 puts it in WL_DRAW_TEXT with its callers
%macro CHCALL 0
	call	_T06CalcHeight
%endmacro

; the hit guards (T05's CONSIST_V/H and BEYOND)
%macro CONSIST_V 0
	mov	ax,bp
	sub	ax,[_ytilestep]				; the current row
	cmp	ax,dx
	je	%%ok
	mov	byte [cs:t05taint],1
%%ok:
%endmacro
%macro CONSIST_H 0
	mov	ax,bx
	sub	ax,[_xtilestep]				; the current column
	cmp	ax,cx
	je	%%ok
	mov	byte [cs:t05taint],1
%%ok:
%endmacro
%macro BEYOND 3						; (%1-%2)*[%3] >= 0
	mov	ax,%1
	sub	ax,%2
	cmp	word [%3],1
	je	%%p
	neg	ax
%%p:
	or	ax,ax
	jns	%%ok
	mov	byte [cs:t05taint],1
%%ok:
%endmacro

;============================
;
; AsmRefresh (C1)
;
;============================

global	_AsmRefresh
_AsmRefresh:
	push	si
	push	di
	push	bp

;
; T09: the rays mark spotvis with this frame's stamp: patch the immediate byte of the two marks
; (mov byte [_spotvis+r],imm8 = C6 8x lo hi imm8)
;
	mov	al,[_spotstamp]
	mov	[cs:markv+4],al
	mov	[cs:markh+4],al

	mov	word [cs:t06qhi],0			; no quadrant yet: the first cast sets one up
	mov	word [cs:t05sp],t05stack	; no pending records
	mov	word [_pixx],0
	call	castray
	call	setloface
	call	emitcur						; column 0
	mov	word [cs:t05lo],0

.next:
	mov	ax,[cs:t05lo]
	mov	cx,[_viewwidth]
	dec	cx							; the last column
	cmp	ax,cx
	jl	.more
	jmp	.done
.more:
	add	ax,T05N
	cmp	ax,cx
	jle	.hiok
	mov	ax,cx
.hiok:
	mov	[cs:t05hi],ax
	mov	[_pixx],ax
	call	castray						; the right end of the gap
	mov	ax,[cs:t05hi]
	sub	ax,[cs:t05lo]
	cmp	ax,1
	jbe	.emithi						; no gap
	call	facecur
	jne	.split
;
; the common case: one face from lo to hi
;
	call	savexy						; hi's intercepts (the fill changes them)
	mov	ax,[cs:t05hi]
	call	fillgap
	call	restxy
	mov	ax,[cs:t05hi]
	mov	[_pixx],ax
	call	emitcur						; (lo's face is hi's face)
	mov	ax,[cs:t05hi]
	mov	[cs:t05lo],ax
	jmp	.next
.emithi:
	call	setloface
	call	emitcur
	mov	ax,[cs:t05hi]
	mov	[cs:t05lo],ax
	jmp	.next
;
; the ends differ: subdivide, with the cast records on a stack (the top is the nearest
; pending column right of lo)
;
.split:
	mov	ax,[cs:t05hi]
	call	pushrec
.stack:
	mov	bx,[cs:t05sp]
	cmp	bx,t05stack
	je	.next						; every column up to hi is done
	sub	bx,RECSIZE					; the top record
	mov	ax,[cs:bx+REC_COL]
	mov	dx,ax
	sub	dx,[cs:t05lo]
	cmp	dx,1
	jbe	.emittop
	call	facerec
	jne	.mid
	mov	ax,[cs:bx+REC_COL]
	call	fillgap
	jmp	short .emittop
.mid:
	mov	ax,[cs:bx+REC_COL]			; (facerec used AX)
	add	ax,[cs:t05lo]
	shr	ax,1						; the middle column
	mov	[cs:t05m],ax
	mov	[_pixx],ax
	call	castray
	mov	ax,[cs:t05m]
	call	pushrec
	jmp	.stack
.emittop:
	mov	bx,[cs:t05sp]
	sub	bx,RECSIZE
	mov	[cs:t05sp],bx				; pop
	call	restrec
	mov	ax,[cs:bx+REC_COL]
	mov	[_pixx],ax
	mov	[cs:t05lo],ax
	call	setloface
	call	emitcur
	jmp	.stack

.done:
	pop	bp
	pop	di
	pop	si
	retf

;----------------------------------------------------------------------------
; setloface: lo's face (for the fill test) from the globals castray left
;----------------------------------------------------------------------------

setloface:
	mov	al,[cs:t05kind]
	mov	ah,[cs:t05taint]
	mov	[cs:lf_kt],ax
	mov	ax,[_xtile]
	mov	[cs:lf_x],ax
	mov	ax,[_ytile]
	mov	[cs:lf_y],ax
	mov	ax,[_xtilestep]
	mov	[cs:lf_xs],ax
	mov	ax,[_ytilestep]
	mov	[cs:lf_ys],ax
	ret

;----------------------------------------------------------------------------
; facecur / facerec: ZF=1 when castray's result (the globals) / the record at CS:BX is a plain
; wall (kind 0 or 1, not tainted) on lo's face in lo's quadrant
;----------------------------------------------------------------------------

facecur:
	mov	al,[cs:t05kind]
	mov	ah,[cs:t05taint]
	cmp	ax,1
	ja	.no
	cmp	ax,[cs:lf_kt]
	jne	.no
	mov	ax,[_xtile]
	cmp	ax,[cs:lf_x]
	jne	.no
	mov	ax,[_ytile]
	cmp	ax,[cs:lf_y]
	jne	.no
	mov	ax,[_xtilestep]
	cmp	ax,[cs:lf_xs]
	jne	.no
	mov	ax,[_ytilestep]
	cmp	ax,[cs:lf_ys]
.no:
	ret

facerec:
	mov	ax,[cs:bx+REC_KIND]
	cmp	ax,1
	ja	.no
	cmp	ax,[cs:lf_kt]
	jne	.no
	mov	ax,[cs:bx+REC_XTILE]
	cmp	ax,[cs:lf_x]
	jne	.no
	mov	ax,[cs:bx+REC_YTILE]
	cmp	ax,[cs:lf_y]
	jne	.no
	mov	ax,[cs:bx+REC_XSTEP]
	cmp	ax,[cs:lf_xs]
	jne	.no
	mov	ax,[cs:bx+REC_YSTEP]
	cmp	ax,[cs:lf_ys]
.no:
	ret

;----------------------------------------------------------------------------
; savexy / restxy: the hit's intercepts, around a fill
;----------------------------------------------------------------------------

savexy:
	mov	ax,[_xintercept]
	mov	[cs:hxy],ax
	mov	ax,[_xintercept+2]
	mov	[cs:hxy+2],ax
	mov	ax,[_yintercept]
	mov	[cs:hxy+4],ax
	mov	ax,[_yintercept+2]
	mov	[cs:hxy+6],ax
	ret

restxy:
	mov	ax,[cs:hxy]
	mov	[_xintercept],ax
	mov	ax,[cs:hxy+2]
	mov	[_xintercept+2],ax
	mov	ax,[cs:hxy+4]
	mov	[_yintercept],ax
	mov	ax,[cs:hxy+6]
	mov	[_yintercept+2],ax
	ret

;----------------------------------------------------------------------------
; pushrec: castray's result for column AX onto the record stack
; restrec: the globals from the record at CS:BX (keeps BX)
;----------------------------------------------------------------------------

pushrec:
	mov	bx,[cs:t05sp]
	mov	[cs:bx+REC_COL],ax
	mov	al,[cs:t05kind]
	mov	ah,[cs:t05taint]
	mov	[cs:bx+REC_KIND],ax
	mov	ax,[_tilehit]
	mov	[cs:bx+REC_TILEHIT],ax
	mov	ax,[_xtile]
	mov	[cs:bx+REC_XTILE],ax
	mov	ax,[_ytile]
	mov	[cs:bx+REC_YTILE],ax
	mov	ax,[_xintercept]
	mov	[cs:bx+REC_XINT],ax
	mov	ax,[_xintercept+2]
	mov	[cs:bx+REC_XINT+2],ax
	mov	ax,[_yintercept]
	mov	[cs:bx+REC_YINT],ax
	mov	ax,[_yintercept+2]
	mov	[cs:bx+REC_YINT+2],ax
	mov	ax,[_xtilestep]
	mov	[cs:bx+REC_XSTEP],ax
	mov	ax,[_ytilestep]
	mov	[cs:bx+REC_YSTEP],ax
	add	bx,RECSIZE
	mov	[cs:t05sp],bx
	ret

restrec:
	mov	ax,[cs:bx+REC_KIND]
	mov	[cs:t05kind],al
	mov	[cs:t05taint],ah
	mov	ax,[cs:bx+REC_TILEHIT]
	mov	[_tilehit],ax
	mov	ax,[cs:bx+REC_XTILE]
	mov	[_xtile],ax
	mov	ax,[cs:bx+REC_YTILE]
	mov	[_ytile],ax
	mov	ax,[cs:bx+REC_XINT]
	mov	[_xintercept],ax
	mov	ax,[cs:bx+REC_XINT+2]
	mov	[_xintercept+2],ax
	mov	ax,[cs:bx+REC_YINT]
	mov	[_yintercept],ax
	mov	ax,[cs:bx+REC_YINT+2]
	mov	[_yintercept+2],ax
	mov	ax,[cs:bx+REC_XSTEP]
	mov	[_xtilestep],ax
	mov	dx,[cs:bx+REC_YSTEP]
	mov	[_ytilestep],dx
	cmp	ax,[cs:c1xts]				; the quadrant the DDA is patched for?
	jne	.other
	cmp	dx,[cs:c1yts]
	je	.same
.other:
	mov	word [cs:t06qhi],0			; no: the next cast sets its own quadrant up
.same:
	ret

;----------------------------------------------------------------------------
; emitcur: call the Hit* of t05kind with the globals as they are (pixx set by the caller)
;----------------------------------------------------------------------------

emitcur:
	mov	al,[cs:t05kind]
	or	al,al
	jnz	.k1
	HITCALL	_HitVertWall
	ret
.k1:
	cmp	al,1
	jne	.k2
	HITCALL	_HitHorizWall
	ret
.k2:
	cmp	al,2
	jne	.k3
	HITCALL	_HitHorizDoor
	ret
.k3:
	cmp	al,3
	jne	.k4
	HITCALL	_HitVertDoor
	ret
.k4:
	cmp	al,4
	jne	.k5
	HITCALL	_HitHorizPWall
	ret
.k5:
	HITCALL	_HitVertPWall
	ret

;----------------------------------------------------------------------------
; fillgap: fill columns t05lo+1 .. AX-1 on lo's face (lf_*), without a DDA (T05's)
;----------------------------------------------------------------------------

fillgap:
	shl	ax,1
	mov	[cs:t05end2],ax
	mov	si,[cs:t05lo]
	shl	si,1
	mov	[cs:t05col2],si				; the loop advances it first
;
; the variant: kind*4 + quadrant (q0: xs 1 ys -1, q1: -1 -1, q2: -1 1, q3: 1 1)
;
	mov	ax,[cs:lf_xs]
	mov	dx,[cs:lf_ys]
	xor	bx,bx						; q0
	cmp	dx,-1
	jne	.ys1
	cmp	ax,1
	je	.q
	mov	bl,1						; q1
	jmp	short .q
.ys1:
	mov	bl,3						; q3
	cmp	ax,1
	je	.q
	mov	bl,2						; q2
.q:
	cmp	byte [cs:lf_kt],0
	je	.vert
;
; horizontal face at y = lf_y: k = (Y-focalty)*ys - 1, yp = ypartialup (ys 1) or ypartialdown;
; yintercept as HitHorizWall leaves it: Y<<16, + TILEGLOBAL when ys = -1
;
	add	bl,4
	mov	bp,[cs:lf_y]
	mov	cx,bp						; the yintercept high word
	sub	bp,[_focalty]
	mov	di,[_ypartialup]
	cmp	dx,1
	je	.hk
	neg	bp
	mov	di,[_ypartialdown]
	inc	cx
.hk:
	dec	bp
	mov	word [_yintercept],0
	mov	[_yintercept+2],cx
	jmp	short .k
;
; vertical face at x = lf_x: k = (X-focaltx)*xs - 1, xp = xpartialup (xs 1) or xpartialdown;
; xintercept as HitVertWall leaves it: X<<16, + TILEGLOBAL when xs = -1
;
.vert:
	mov	bp,[cs:lf_x]
	mov	cx,bp
	sub	bp,[_focaltx]
	mov	di,[_xpartialup]
	cmp	ax,1
	je	.vk
	neg	bp
	mov	di,[_xpartialdown]
	inc	cx
.vk:
	dec	bp
	mov	word [_xintercept],0
	mov	[_xintercept+2],cx
;
; K: idx4(x) = S*4*pixelangle[x] + K is 4 * the column's finetangent index, from the angle of
; column lo+1 normalised as pixxloop normalises it (the whole gap is in one quadrant)
;
.k:
	shl	bx,1						; the variant, as a word index
	mov	ax,[_midangle]
	mov	cx,ax
	add	cx,[_pixelangle+si+2]
	jns	.a1
	add	ax,FINEANGLES
	jmp	short .a2
.a1:
	cmp	cx,FINEANGLES
	jl	.a2
	sub	ax,FINEANGLES
.a2:
	test	byte [cs:t05Stab+bx],1
	jz	.spos
	neg	ax
.spos:
	add	ax,[cs:t05Ctab+bx]
	shl	ax,2
	mov	[cs:t05K],ax
	jmp	[cs:t05Etab+bx]

; per variant: S (1 = the index runs against the angle), C, the loop
t05Stab:	dw	0, 1, 0, 1,  1, 0, 1, 0
t05Ctab:	dw	0, DEG180-1, -DEG180, DEG360-1,  DEG90-1, -DEG90, DEG270-1, -DEG270
t05Etab:	dw	fill_v0, fill_v1, fill_v2, fill_v3, fill_h0, fill_h1, fill_h2, fill_h3

;----------------------------------------------------------------------------
; FILLQ: the fill loop of one variant (T05's). DI = xp, BP = k, t05col2/t05end2/t05K set.
;   %1 label, %2 0 vertical / 1 horizontal face, %3 S<0, %4 the step is negative,
;   %5 the texture is flipped (0xfc0-texture)
;----------------------------------------------------------------------------
%macro FILLQ 5
%1:
	mov	si,[cs:t05col2]
	inc	si
	inc	si
	cmp	si,[cs:t05end2]
	jb	%%col
	ret
%%col:
	mov	[cs:t05col2],si
	mov	bx,[_pixelangle+si]
	shl	bx,2
%if %3
	neg	bx
%endif
	add	bx,[cs:t05K]				; 4 * finetangent index
	mov	ax,SEG _finetangent
	mov	es,ax
	mov	si,[es:bx]					; lo
	mov	bx,[es:bx+2]				; hi
;
; t = hi*xp + hw(lo*xp) + k*lo + lo16(k*hi)<<16  -> cx:bx
;
	xor	cx,cx
	or	bx,bx
	jz	%%h0						; |step| < 1: no hi products
	mov	ax,bx
	mul	bp
	mov	cx,ax						; lo16(k*hi)
	mov	ax,bx
	mul	di							; hi*xp
	add	cx,dx
	mov	bx,ax
%%h0:
	mov	ax,si
	mul	di							; hw(lo*xp)
	add	bx,dx
	adc	cx,0
	mov	ax,si
	mul	bp							; k*lo
	add	bx,ax
	adc	cx,dx
%if %4
	neg	cx
	neg	bx
	sbb	cx,0
%endif
%if %2 == 0
	add	bx,[_viewy]
	adc	cx,[_viewy+2]				; cx:bx = yintercept
%else
	add	bx,[_viewx]
	adc	cx,[_viewx+2]				; cx:bx = xintercept
%endif
;
; HitVertWall / HitHorizWall on the same wall as the last column
;
	mov	ax,bx
	shr	ax,4
	and	ax,0fc0h					; texture = (intercept>>4)&0xfc0
%if %5
	neg	ax
	add	ax,0fc0h					; texture = 0xfc0-texture
%endif
	mov	si,[cs:t05col2]
	cmp	ax,[_postsource]
	jne	%%new
	inc	word [_postwidth]			; wide scale
	mov	ax,[_wallheight+si-2]
	mov	[_wallheight+si],ax			; wallheight[pixx] = wallheight[pixx-1]
	jmp	%1
%%new:
%if %2 == 0
	mov	[_yintercept],bx
	mov	[_yintercept+2],cx
%else
	mov	[_xintercept],bx
	mov	[_xintercept+2],cx
%endif
	mov	[cs:t05tex],ax
	CHCALL							; T06CalcHeight: keeps SI DI BP
	mov	[_wallheight+si],ax
	push	di
	call	_ScalePost				; near (T08): keeps SI BP
	pop	di
	mov	ax,[cs:t05tex]
	mov	[_postsource],ax
	mov	word [_postwidth],1
	mov	ax,si
	shr	ax,1
	mov	[_postx],ax
	jmp	%1
%endmacro

	FILLQ	fill_v0, 0, 0, 1, 0
	FILLQ	fill_v1, 0, 1, 1, 1
	FILLQ	fill_v2, 0, 0, 0, 1
	FILLQ	fill_v3, 0, 1, 0, 0
	FILLQ	fill_h0, 1, 1, 0, 0
	FILLQ	fill_h1, 1, 0, 1, 0
	FILLQ	fill_h2, 1, 1, 1, 1
	FILLQ	fill_h3, 1, 0, 0, 1

;----------------------------------------------------------------------------

;----------------------------------------------------------------------------
;
; castray: T06's DDA for column [_pixx]. It leaves the globals as the baseline leaves them for
; Hit*, sets t05kind (which Hit*) and t05taint, and returns instead of calling Hit*.
;
;----------------------------------------------------------------------------

castray:
	mov	byte [cs:t05taint],0
	mov	ax,SEG _finetangent
	mov	es,ax
	mov	bx,[_pixx]
	shl	bx,1
	mov	cx,[_midangle]
	add	cx,[_pixelangle+bx]		; angle of this pixel's ray
	jns	.nn
	add	cx,FINEANGLES				; -90 is the same as 270
	jmp	short .q
.nn:
	cmp	cx,FINEANGLES
	jb	.q
	sub	cx,FINEANGLES				; 360-449 is the same as 0-89
.q:
	cmp	cx,[cs:t06qlo]
	jb	.newq
	cmp	cx,[cs:t06qhi]
	jae	.newq
	jmp	[cs:t06col]
.newq:
	call	quadsetup
	jmp	[cs:t06col]

;---------------------------------------------------------------------------
; quadsetup: CX = an angle (0..3599); set up its quadrant (T06's, plus the step guards'
; displacements and the steps for restrec). Keeps CX.
;---------------------------------------------------------------------------
quadsetup:
	push	cx
	mov	ax,cx
	xor	dx,dx
	mov	bx,DEG90
	div	bx							; AX = quadrant 0..3
	mul	bx
	mov	[cs:t06qlo],ax
	add	ax,DEG90
	mov	[cs:t06qhi],ax
	mov	ax,cx
	cmp	ax,DEG90
	jb	.q0
	cmp	ax,DEG180
	jb	.q1
	cmp	ax,DEG270
	jb	.q2
;
; 270-359: xtilestep 1, ytilestep 1, xpartialup, ypartialup
;
	mov	word [cs:t06col],col_q3
	mov	ax,1
	mov	bx,1
	mov	cx,[_xpartialup]
	mov	dx,[_ypartialup]
	jmp	short .set
;
; 0-89: xtilestep 1, ytilestep -1, xpartialup, ypartialdown
;
.q0:
	mov	word [cs:t06col],col_q0
	mov	ax,1
	mov	bx,-1
	mov	cx,[_xpartialup]
	mov	dx,[_ypartialdown]
	jmp	short .set
;
; 90-179: xtilestep -1, ytilestep -1, xpartialdown, ypartialdown
;
.q1:
	mov	word [cs:t06col],col_q1
	mov	ax,-1
	mov	bx,-1
	mov	cx,[_xpartialdown]
	mov	dx,[_ypartialdown]
	jmp	short .set
;
; 180-269: xtilestep -1, ytilestep 1, xpartialdown, ypartialup
;
.q2:
	mov	word [cs:t06col],col_q2
	mov	ax,-1
	mov	bx,1
	mov	cx,[_xpartialdown]
	mov	dx,[_ypartialup]
;
; AX = xtilestep, BX = ytilestep, CX = xpartial, DX = ypartial
;
.set:
	mov	[_xtilestep],ax
	mov	[_ytilestep],bx
	mov	[cs:c1xts],ax
	mov	[cs:c1yts],bx
	mov	[cs:t06xp],cx
	mov	[cs:t06yp],dx
	mov	dl,al
	neg	dl
	mov	[cs:guardh+2],dl			; lea di,[bx-xtilestep]: the current column
	mov	dl,bl
	neg	dl
	mov	[cs:guardv+2],dl			; lea si,[bp-ytilestep]: the current row
	mov	cx,[_focaltx]
	add	cx,ax
	mov	[cs:t06xtile0],cx			; xtile = focaltx+xtilestep
	shl	cx,6
	mov	[cs:t06xt0shl6],cx
	mov	cx,[_focalty]
	add	cx,bx
	mov	[cs:t06ytile0],cx			; ytile = focalty+ytilestep
	; the patched code: steps and the loop conditions (each the inverse of the baseline's
	; vertop/horizop, because the loops are rotated: they name the branch that continues)
	cmp	ax,1
	jne	.xneg
	mov	byte [cs:xtsop],OP_INCBX
	mov	byte [cs:horizop],OP_JL		; baseline jge vertentry: continue while xinttile < xtile
	jmp	short .y
.xneg:
	mov	byte [cs:xtsop],OP_DECBX
	mov	byte [cs:horizop],OP_JG		; baseline jle vertentry
.y:
	cmp	bx,1
	jne	.yneg
	mov	byte [cs:ytsop],OP_INCBP
	mov	byte [cs:vertop],OP_JL		; baseline jge horizentry: continue while yinttile < ytile
	pop	cx
	ret
.yneg:
	mov	byte [cs:ytsop],OP_DECBP
	mov	byte [cs:vertop],OP_JG		; baseline jle horizentry
	pop	cx
	ret

;---------------------------------------------------------------------------
; COLQ: one quadrant's column setup (T06's), CX = angle, ES = SEG finetangent.
;   %1 label, %2 the angle the ystep index counts from, %3 +1: iy = angle-%2, -1: iy = %2-angle,
;   %4 sign of xstep, %5 sign of ystep.  ix = 899-iy (always).
; Leaves the loop registers set and enters at vertcheck, as initvars does.
;---------------------------------------------------------------------------
%macro COLQ 5
%1:
%if %3 > 0
	mov	bx,cx
%if %2 != 0
	sub	bx,%2
%endif
%else
	mov	bx,%2
	sub	bx,cx
%endif
	shl	bx,2						; iy*4
	mov	di,(DEG90-1)*4
	sub	di,bx						; ix*4
;
; x: xstep = %4 finetangent[ix]; xintercept = viewx + ypartial*xstep (ypartialbyxstep)
;
	mov	si,[es:di]
	mov	di,[es:di+2]				; di:si = |xstep|
	mov	bp,[cs:t06yp]
	mov	ax,si
	mul	bp							; fraction*fraction
	mov	cx,dx
	mov	ax,di
	mul	bp							; units*fraction
	add	ax,cx
	adc	dx,0
%if %4 < 0
	neg	dx
	neg	ax
	sbb	dx,0
	neg	di
	neg	si
	sbb	di,0
%endif
	mov	[_xstep],si
	mov	[_xstep+2],di
	mov	[cs:hstepop+4],si			; the xstep low word of the horizontal step
	add	ax,[_viewx]
	adc	dx,[_viewx+2]
	mov	[_xintercept],ax
	mov	cx,dx						; xinttile
;
; y: ystep = %5 finetangent[iy]; yintercept = viewy + xpartial*ystep (xpartialbyystep)
;
	mov	si,[es:bx]
	mov	di,[es:bx+2]				; di:si = |ystep|
	mov	bp,[cs:t06xp]
	mov	ax,si
	mul	bp
	mov	bx,dx
	mov	ax,di
	mul	bp
	add	ax,bx
	adc	dx,0
%if %5 < 0
	neg	dx
	neg	ax
	sbb	dx,0
	neg	di
	neg	si
	sbb	di,0
%endif
	mov	[_ystep],si
	mov	[_ystep+2],di
	add	ax,[_viewy]
	adc	dx,[_viewy+2]				; AX = yintercept low word, DX = yinttile
;
; the tiles
;
	mov	bx,[cs:t06xtile0]			; xtile
	mov	si,[cs:t06xt0shl6]
	add	si,dx						; xspot = (xtile<<6) + yinttile
	mov	bp,[cs:t06ytile0]			; ytile
	mov	di,cx
	shl	di,6
	add	di,bp						; yspot = (xinttile<<6) + ytile
	jmp	vertcheck
%endmacro

	COLQ	col_q0, 0, 1, 1, -1			; 0-89:    xstep  ft[899-a], ystep -ft[a]
	COLQ	col_q1, DEG180-1, -1, -1, -1	; 90-179:  xstep -ft[a-900], ystep -ft[1799-a]
	COLQ	col_q2, DEG180, 1, -1, 1		; 180-269: xstep -ft[2699-a], ystep  ft[a-1800]
	COLQ	col_q3, DEG360-1, -1, 1, 1		; 270-359: xstep  ft[a-2700], ystep  ft[3599-a]

;---------------------------------------------------------------------------
;
; trace along this angle until we hit a wall (T06's rotated loop, with T05's step guards)
;
;   AX yintercept low word   BX xtile    CX xinttile (xintercept high word)
;   DX yinttile              SI xspot    DI yspot    BP ytile
;
;---------------------------------------------------------------------------

	align	2
vertentry:
	test	byte [_tilemap+si],0ffh		; tilehit = *((byte *)tilemap+xspot);
	jnz	hitvert
passvert:
markv:
	mov	byte [_spotvis+si],1			; *((byte *)spotvis+xspot) = true; (T09: the stamp)
guardv:
	lea	si,[byte bp+1]				; the current row, ytile-ytilestep (disp8 patched per quadrant)
guardv_x:
	cmp	si,dx
	jne	taintv						; the crossing is not in the current row: not a fill end
xtsop:
	inc	bx							; xtile+=xtilestep (patched inc/dec)
	add	ax,[_ystep]					; yintercept += ystep
	adc	dx,[_ystep+2]
	mov	si,bx
	shl	si,6
	add	si,dx						; xspot = (xtile<<6)+yinttile
vertcheck:
	cmp	dx,bp
vertop:								; patched: jg (ytilestep -1) / jl (ytilestep 1)
	jg	vertentry
horizentry:
	test	byte [_tilemap+di],0ffh		; tilehit = *((byte *)tilemap+yspot);
	jnz	hithoriz
passhoriz:
markh:
	mov	byte [_spotvis+di],1			; *((byte *)spotvis+yspot) = true; (T09: the stamp)
guardh:
	lea	di,[byte bx+1]				; the current column, xtile-xtilestep (disp8 patched)
guardh_x:
	cmp	di,cx
	jne	tainth						; the crossing is not in the current column
ytsop:
	inc	bp							; ytile+=ytilestep (patched inc/dec)
hstepop:
	add	word [_xintercept],strict word 0	; xintercept += xstep (low word patched per column)
	adc	cx,[_xstep+2]
	mov	di,cx
	shl	di,6
	add	di,bp						; yspot = (xinttile<<6)+ytile
	cmp	cx,bx
horizop:							; patched: jl (xtilestep 1) / jg (xtilestep -1)
	jl	horizentry
.end:
	jmp	vertentry

; vertop and horizop are patched per quadrant: they must be 2-byte jumps (an out-of-range jcc
; becomes an inverted jcc over a jmp near, which the patch would invert again); the marks are
; the 5-byte form T09 patches at +4, the guards the 3-byte lea with its disp8 at +2
	times	2-(horizentry-vertop) db 0
	times	2-(horizop.end-horizop) db 0
	times	5-(guardv-markv) db 0
	times	5-(guardh-markh) db 0
	times	3-(guardv_x-guardv) db 0
	times	3-(guardh_x-guardh) db 0

taintv:
	mov	byte [cs:t05taint],1
	jmp	xtsop
tainth:
	mov	byte [cs:t05taint],1
	jmp	ytsop

;---------------------------------------------------------------------------
; hits: the globals as the baseline sets them for Hit*; t05kind; return to castray's caller
;---------------------------------------------------------------------------

	align	2
hitvert:
	mov	[_yintercept],ax				; T06: the low word lives in AX
	mov	al,byte [_tilemap+si]		; tilehit = *((byte *)tilemap+xspot);
	mov	[_tilehit],al
	or	al,al						; set flags
	jns	.wall
	jmp	vertdoor
.wall:
	call	guard_hv
	mov	word [_xintercept],0
	mov	[_xintercept+2],bx
	mov	[_xtile],bx
	mov	[_yintercept+2],dx
	mov	[_ytile],dx
	mov	byte [cs:t05kind],0
	ret

	align	2
hithoriz:
	mov	[_yintercept],ax				; T06: the low word lives in AX (the door code reads it)
	mov	al,byte [_tilemap+di]		; tilehit = *((byte *)tilemap+yspot);
	mov	[_tilehit],al
	or	al,al						; set flags
	js	horizdoor
	call	guard_hh
	mov	[_xintercept+2],cx
	mov	[_xtile],cx
	mov	word [_yintercept],0
	mov	[_yintercept+2],bp
	mov	[_ytile],bp
	mov	byte [cs:t05kind],1
	ret

; the hit guards (T05's guard_hv / guard_hh)
guard_hv:
	CONSIST_V
	BEYOND	cx,bx,_xtilestep			; the next row crossing is not before the face
	ret
guard_hh:
	CONSIST_H
	BEYOND	dx,bp,_ytilestep			; the next column crossing is not before the face
	ret

;===========================================================================
; doors and push-walls: T06's (the baseline's, AX reloaded on the way on), with T05's taint and
; kinds
;===========================================================================

horizdoor:
	mov	byte [cs:t05taint],1		; T05: passed through a door/push-wall tile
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
	mov	ax,[_yintercept]				; T06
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
	mov	[_xintercept],ax		; save pixel intercept position
	mov	[_xintercept+2],cx

	mov	word [_yintercept],8000h		; intercept in middle of tile
	mov	[_yintercept+2],bp

	mov	byte [cs:t05kind],2
	ret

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

	mov	[_xintercept],ax		; save pixel intercept position
	mov	[_xintercept+2],dx

	mov	[_yintercept+2],bp
	mov	word [_yintercept],0

	mov	byte [cs:t05kind],4
	ret

vertdoor:
	mov	byte [cs:t05taint],1		; T05: passed through a door/push-wall tile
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
continuevert:
	mov	bx,[_xtile]					; reload register variables
	mov	dx,[_yintercept+2]
	mov	ax,[_yintercept]				; T06
	jmp	passvert					; continue tracing
hitvmid:
	cmp	ax,[_doorposition+bx]		; position of leading edge of door
	jb	continuevert
	mov	[_yintercept],ax		; save pixel intercept position
	mov	word [_xintercept],8000h		; intercept in middle of tile
	mov	ax,[_xtile]
	mov	[_xintercept+2],ax

	mov	byte [cs:t05kind],3
	ret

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

	mov	[_yintercept],ax		; save pixel intercept position
	mov	[_yintercept+2],dx

	mov	bx,[_xtile]
	mov	[_xintercept+2],bx
	mov	word [_xintercept],0

	mov	byte [cs:t05kind],5
	ret

;===========================================================================
;
; T06CalcHeight: WL_DRAW.C's CalcHeight in registers (cdecl, returns AX; keeps SI DI BP), as in
; T06. Far, or near under C1_NEARCH (T08=2: in WL_DRAW_TEXT, the Hit* functions' segment)
;
;===========================================================================

global	_T06CalcHeight
_T06CalcHeight:
	push	si
	push	di
	mov	ax,[_xintercept]
	mov	dx,[_xintercept+2]
	sub	ax,[_viewx]
	sbb	dx,[_viewx+2]
	mov	bx,[_viewcos]
	mov	cx,[_viewcos+2]
	call	fixedbyfrac
	push	dx
	push	ax						; gxt
	mov	ax,[_yintercept]
	mov	dx,[_yintercept+2]
	sub	ax,[_viewy]
	sbb	dx,[_viewy+2]
	mov	bx,[_viewsin]
	mov	cx,[_viewsin+2]
	call	fixedbyfrac				; gyt
	pop	bx
	pop	cx
	sub	bx,ax
	sbb	cx,dx						; cx:bx = nx
	cmp	cx,[_mindist+2]				; if (nx<mindist) (signed 32-bit)
	jg	.ok
	jl	.min
	cmp	bx,[_mindist]
	jae	.ok
.min:
	mov	bx,[_mindist]
	mov	cx,[_mindist+2]
.ok:
	mov	bl,bh
	mov	bh,cl						; bx = the word at nx+1
	mov	ax,[_heightnumerator]
	mov	dx,[_heightnumerator+2]
	idiv	bx
	pop	di
	pop	si
	ret

;
; fixedbyfrac: DX:AX = FixedByFrac(DX:AX, CX:BX) as WL_DRAW.C's: a 16/16 two's complement
; number times a fraction in signed magnitude (BX the fraction, bit 15 of CX the sign).
; Uses SI DI.
;
fixedbyfrac:
	or	dx,dx
	jns	.aok						; negative?
	neg	dx
	neg	ax
	sbb	dx,0
	xor	ch,80h						; toggle sign of result
.aok:
	mov	si,dx
	mul	bx							; fraction*fraction
	mov	di,dx						; di is low word of result
	mov	ax,si
	mul	bx							; units*fraction
	add	ax,di
	adc	dx,0
	test	ch,80h					; is the result negative?
	jz	.ansok
	neg	dx
	neg	ax
	sbb	dx,0
.ansok:
	ret

;----------------------------------------------------------------------------
; variables (code segment, CS-addressed: DGROUP has no room)
;----------------------------------------------------------------------------

	align	2
t06qlo		dw	0			; the current quadrant's angles: [t06qlo, t06qhi)
t06qhi		dw	0
t06col		dw	0			; its column code
t06xp		dw	0			; xpartial (16 bits) for this quadrant
t06yp		dw	0			; ypartial
t06xtile0	dw	0			; focaltx+xtilestep
t06xt0shl6	dw	0			; (focaltx+xtilestep)<<6
t06ytile0	dw	0			; focalty+ytilestep
c1xts		dw	0			; the quadrant's xtilestep, ytilestep (restrec compares)
c1yts		dw	0
t05stack:	times STACKRECS*RECSIZE db 0
t05sp		dw	0			; the next free record
t05lo		dw	0			; the last column emitted
t05hi		dw	0
t05m		dw	0
t05col2		dw	0			; fill: 2 * the column
t05end2		dw	0			; fill: 2 * the end (exclusive)
t05K		dw	0			; fill: idx4 = S*4*pixelangle + t05K
t05tex		dw	0
hxy			dw	0,0,0,0		; savexy
lf_kt		dw	0			; lo's face: kind | taint<<8, tile, quadrant (steps)
lf_x		dw	0
lf_y		dw	0
lf_xs		dw	0
lf_ys		dw	0
t05kind		db	0			; castray's result: REC_KIND
t05taint	db	0			; (t05kind, t05taint are read as one word)
