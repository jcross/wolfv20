; SP5_DS.INC
;
; SP5D: DrawScaleds (WL_DRAW.C, SP2B + SP4B + SP2C + SP3C) in assembly.
; Included by WL_SC_A.ASM after SP4_XF.INC when SP5D is defined; WL_DRAW.C's DrawScaleds then
; calls SP5Scaleds and does nothing else.
;
;   void SP5Scaleds (void);		far; keeps BP DS (modify [ax bx cx dx si di es])
;
; The C function's work, step for step, with the same reads and writes in the same order where
; they are observable (vislist, the statics' and actors' fields, the calls):
; - statics: SP2B's sentinel at laststatobj (its visspot -> spotstamp, put back after) and
;   SP4B's scan, eight statics a loop; for each static whose tile holds the stamp: its shapenum
;   into vp->shapenum (-1: removed, next), TransformTile (vp->viewx, vp->viewheight, the grab
;   test), GetBonus for a grabbed bonus (FL_BONUS), else vp++ (up to vmax) when viewheight is
;   not 0. With the list full (laststatobj past the array) T21's bounded scan, as the C code.
; - actors: SP2NextActor (SP3A, SP5A) from the player; for each: vp->shapenum =
;   state->shapenum, active = ac_yes, TransformActor; viewheight 0: next; else vp->viewx,
;   vp->viewheight, the special shape (-1: temp1), CalcRotate for a rotating state, vp++ (up to
;   vmax), flags |= FL_VISABLE.
; - visptr = vp; SP3DrawVis (n) when n = vp - vislist > 0.
; The transforms are SP4A's (xf4rot, xf4div) behind near entries that keep what the loops need
; instead of every register (xf5tile, xf5actor): the same arithmetic, the same writes.

extern	_statobjlist		;statobj_t [MAXSTATS]
extern	_laststatobj		;statobj_t *
extern	_visptr				;visobj_t *	(_vislist: SP3C's)
extern	_spotstamp			;BYTE
extern	GetBonus_			;far; AX = statptr
extern	CalcRotate_			;far; AX = ob -> AX

SP5MAXSTATS	equ	400				; MAXSTATS (WL_DEF.H)
SP5MAXVIS	equ	50				; MAXVISABLE (WL_DRAW.C)
SP5VMAX		equ	6*(SP5MAXVIS-1)	; vmax = &vislist[MAXVISABLE-1], from vislist
ST_TILEX	equ	0				; statobj_t
ST_TILEY	equ	1
ST_VISSPOT	equ	2
ST_SHAPENUM	equ	4
ST_FLAGS	equ	6
SP5FL_BONUS	equ	2				; FL_BONUS
VO_VIEWX	equ	0				; visobj_t
VO_VIEWH	equ	2
VO_SHAPE	equ	4
OB_ACTIVE	equ	00h				; objtype.active (ac_yes = 1)
OB_TEMP1	equ	32h				; objtype.temp1
STR_ROTATE	equ	00h				; statetype.rotate

segment WL_SC_A_TEXT

;
; xf5tile: TransformTile (near). AX = tx, DX = ty, DI = vp: vp->viewx = *dispx and
; vp->viewheight = *dispheight. Out: AX = its result (1: close enough to grab). Keeps SI DI;
; changes BX CX DX BP. (SP4A's _SP2TransformTile without the register saves and the far frame.)
;
xf5tile:
	push	si
	push	di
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
	pop	di
	mov	word [di+VO_VIEWH],0		; *dispheight = 0
	pop	si
	xor	ax,ax						; return false
	ret
.far:
	push	dx
	push	ax							; ny
	call	xf4div					; AX = ny*scale/nx (keeps SI DI)
	add	ax,[_centerx]
	mov	bp,sp
	mov	bx,[bp+4]					; vp
	mov	[bx+VO_VIEWX],ax			; *dispx = centerx + ny*scale/nx
	mov	cx,si
	mov	ch,cl
	mov	ax,di
	mov	cl,ah						; CX = nx>>8 (bits 8-23 of nx)
	mov	ax,[_heightnumerator]
	mov	dx,[_heightnumerator+2]
	idiv	cx
	mov	[bx+VO_VIEWH],ax			; *dispheight
	pop	cx
	pop	dx							; DX:CX = ny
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
	pop	di
	pop	si
	ret

;
; xf5actor: TransformActor (near). BX = ob (kept). Changes AX CX DX SI DI BP. (SP4A's
; _SP2TransformActor without the register saves and the far frame.)
;
xf5actor:
	mov	ax,[bx+XO_X]				; gx = ob->x-viewx
	mov	cx,[bx+XO_X+2]
	sub	ax,[_viewx]
	sbb	cx,[_viewx+2]
	push	bx
	mov	dx,[bx+XO_Y+2]				; gy = ob->y-viewy
	mov	bx,[bx+XO_Y]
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
	ret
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
	ret

;
; SP5Scaleds: DrawScaleds' body
;
global	_SP5Scaleds
_SP5Scaleds:
	push	bp
	mov	bx,_vislist					; BX = vp
	mov	si,_statobjlist				; SI = statptr
	mov	dx,[_laststatobj]			; last
	cmp	si,dx
	je	.sdone0						; no statics
	cmp	dx,_statobjlist+8*SP5MAXSTATS
	jne	.sent
	jmp	.full
.sent:								; SP2B: the sentinel at last (its "tile" holds the stamp)
	xchg	bx,dx
	push	word [bx+ST_VISSPOT]		; sentspot
	mov	word [bx+ST_VISSPOT],_spotstamp
	xchg	bx,dx
	mov	al,[_spotstamp]
	push	ds
	pop	es							; ES = DGROUP for scasb
;
; SP4B's scan: the next static from SI on whose visspot holds the stamp (the sentinel at last
; at the latest), eight a loop
;
.scan:
	mov	di,[si+ST_VISSPOT]
	scasb
	je	.f0
	mov	di,[si+8+ST_VISSPOT]
	scasb
	je	.f1
	mov	di,[si+16+ST_VISSPOT]
	scasb
	je	.f2
	mov	di,[si+24+ST_VISSPOT]
	scasb
	je	.f3
	mov	di,[si+32+ST_VISSPOT]
	scasb
	je	.f4
	mov	di,[si+40+ST_VISSPOT]
	scasb
	je	.f5
	mov	di,[si+48+ST_VISSPOT]
	scasb
	je	.f6
	mov	di,[si+56+ST_VISSPOT]
	add	si,64
	scasb
	jne	.scan
	sub	si,8
	jmp	short .f0
.f1:
	add	si,8
	jmp	short .f0
.f2:
	add	si,16
	jmp	short .f0
.f3:
	add	si,24
	jmp	short .f0
.f4:
	add	si,32
	jmp	short .f0
.f5:
	add	si,40
	jmp	short .f0
.f6:
	add	si,48
.f0:
	cmp	si,[_laststatobj]
	je	.sdone						; the sentinel: the list's end
	call	.static					; this static (changes AX CX DX DI BP; BX = vp)
	add	si,8						; statptr++ (the sentinel stops the scan at last)
	mov	al,[_spotstamp]
	push	ds
	pop	es
	jmp	.scan
.sdone:
	pop	ax
	mov	si,[_laststatobj]
	mov	[si+ST_VISSPOT],ax			; the sentinel's slot back
.sdone0:
	jmp	.actors

.full:								; the list full: T21's bounded scan (NextVisStatic)
	mov	al,[_spotstamp]
.fnext:
	mov	di,[si+ST_VISSPOT]
	cmp	al,[di]
	je	.ffound
	add	si,8
	cmp	si,_statobjlist+8*SP5MAXSTATS
	jne	.fnext
	jmp	short .actors
.ffound:
	call	.static
	add	si,8
	cmp	si,_statobjlist+8*SP5MAXSTATS
	jne	.full
	jmp	short .actors

;
; .static: one static whose tile is seen. SI = statptr, BX = vp (moved on when kept).
;
.static:
	mov	ax,[si+ST_SHAPENUM]
	mov	[bx+VO_SHAPE],ax			; vp->shapenum = statptr->shapenum
	cmp	ax,-1
	je	.sret						; object has been deleted
	push	bx
	mov	al,[si+ST_TILEX]
	xor	ah,ah
	mov	dl,[si+ST_TILEY]
	xor	dh,dh
	mov	di,bx
	call	xf5tile					; vp->viewx, vp->viewheight; AX = grab
	pop	bx
	test	ax,ax
	jz	.keep
	test	byte [si+ST_FLAGS],SP5FL_BONUS
	jz	.keep
	push	bx
	push	si
	mov	ax,si
	call	far GetBonus_			; GetBonus (statptr)
	pop	si
	pop	bx
	ret
.keep:
	cmp	word [bx+VO_VIEWH],0
	je	.sret						; too close to the object
	cmp	bx,_vislist+SP5VMAX
	jae	.sret						; don't let it overflow
	add	bx,6
.sret:
	ret

;
; actors: SP2NextActor from the player; BP = vp
;
.actors:
	mov	bp,bx
	mov	bx,[_player]
.anext:
	mov	al,[_spotstamp]
	push	cs
	call	_SP2NextActor			; BX = the next seen actor with a shape, or NULL
	test	bx,bx
	jz	.adone
	mov	si,[bx+OB_STATE]
	mov	ax,[si+ST_SHAPE]
	mov	[bp+VO_SHAPE],ax			; vp->shapenum = obj->state->shapenum
	mov	word [bx+OB_ACTIVE],1		; obj->active = true
	push	bp
	call	xf5actor				; TransformActor (obj)
	pop	bp
	mov	ax,[bx+XO_VIEWH]
	test	ax,ax
	jz	.anext						; too close or far away
	mov	cx,[bx+XO_VIEWX]
	mov	[bp+VO_VIEWX],cx			; vp->viewx = obj->viewx
	mov	[bp+VO_VIEWH],ax			; vp->viewheight = obj->viewheight
	cmp	word [bp+VO_SHAPE],-1
	jne	.nspec
	mov	ax,[bx+OB_TEMP1]
	mov	[bp+VO_SHAPE],ax			; special shape
.nspec:
	mov	si,[bx+OB_STATE]
	cmp	word [si+STR_ROTATE],0
	je	.nrot
	push	bx
	push	bp
	mov	ax,bx
	call	far CalcRotate_
	pop	bp
	pop	bx
	add	[bp+VO_SHAPE],ax			; vp->shapenum += CalcRotate (obj)
.nrot:
	cmp	bp,_vislist+SP5VMAX
	jae	.nvp						; don't let it overflow
	add	bp,6
.nvp:
	or	byte [bx+OB_FLAGS],FL_VISABLE
	jmp	.anext
.adone:
	mov	[_visptr],bp
	mov	ax,bp
	sub	ax,_vislist					; 6 * numvisable
	jz	.ret						; no visable objects
	mov	cx,6
	xor	dx,dx
	div	cx
	push	cs
	call	_SP3DrawVis				; draw from back to front
.ret:
	pop	bp
	retf
