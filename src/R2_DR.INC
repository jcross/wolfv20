; R2_DR.INC
;
; R2: the raycaster, round 2, in place of round 1's (WL_DR_A.ASM includes it). It starts from
; C1's raycaster and changes what C1's profile showed to cost:
;
; R2A  the cast records in place and the wall Hit* in assembly
;      * castray writes its hit into the record the driver hands it (r2recp), not into the
;        globals: no record is copied in or out (C1: pushrec/restrec/setloface/savexy, 22 bytes
;        each way per cast, about 240K clocks a frame with the driver)
;      * the face (tile, quadrant, side, taint) is one word, REC_FACE: a fill test is one compare
;      * the guards read the quadrant's steps from CS (c1xts/c1yts), so the DDA never depends on
;        the globals xtilestep/ytilestep, which only the C Hit* functions read (set per call)
;      * a cast wall column on the same wall as the last post (HitVertWall's / HitHorizWall's
;        "lastside, lastintercept, lasttilehit" test, the same globals) is emitted here: the
;        texture, the post merge, or CalcHeight + ScalePost + a new post. A new wall, a door and a
;        push-wall still go to the C function, with the globals set from the record
; R2B  CalcHeight for wall columns inline-cached: on a vertical face xintercept is X<<16 for the
;      whole face, so FixedByFrac(xintercept-viewx, viewcos) is computed once per face (per X,
;      per frame) and reused; the same for yintercept on a horizontal face. The other half, the
;      clamp and the idiv are T06CalcHeight's, the same bits. A merged cast column needs no
;      height at all (Hit* computed it and then overwrote it with wallheight[x-1])
; R2C  the fill loop in registers: the column in SI, ES = finetangent's segment kept, the
;      finetangent offset, the end and viewx/viewy as patched immediates, the |step| < 1 case
;      with two MUL and no branch around the other two
;
; The driver is T05's (cast every R2N-th column, subdivide where the ends differ, fill between
; ends on one face), as in C1, with C1's spotvis guards and patched jumps.
;
; T74: reduced horizontal detail (4-pixel columns) on this raycaster.
; The casts, the fills' spotvis and the driver are R2's (every ray's marks: exact),
; but only the drawn columns (WL_DR_A.ASM's RAYMASK/RAYPHASE) are emitted:
;   * emitlo keeps lo's bookkeeping for the driver and returns for an undrawn column
;   * the asm wall Hit* (emitv/emith) and the fills use T74's post rules: SAMEPOST (the same
;     texture column and the post at most 8 pixels wide), WIDENPOST (RAYSTEP wider, the height
;     of the drawn column RAYSTEP before), NEWPOSTW; then the height goes to the group's other
;     columns (R2GROUP, as WL_DR_A.ASM's HITCALL does after a C Hit* call)
;   * a fill computes only the drawn columns of its gap (the first one after lo, then every
;     RAYSTEP). Its same-wall shortcut is Hit*'s "same wall as the last post" branch; R2 could
;     take it because lo, the column before the gap, had just been emitted on the same face. With
;     undrawn columns the post may be another face's (or none yet this frame), so fillgap tests
;     Hit*'s own condition (walls: lastside, lastintercept, lasttilehit; doors: lasttilehit) for
;     lo's face, and when it fails the gap's first drawn column calls its C Hit* function through
;     emitc (r2hit), with a record built from lo's face and the fill's intercept. The shortcut then
;     holds for the rest of the gap.
; R5 (round 6): R5A r3pred per wall variant (its
; set-up in registers), R5B no copy of lo's intercept and kind, R5C the cast entry's immediates, R5D
; the fill's product with hi = 1 (R5E is ScalePost's, in WL_DR_A.ASM), R5P plane fills (a fill across
; the tiles of one wall plane, the strip test; FILLP).
; R6 (round 7): R6A the edge walk's reach and the record
; stack, R3N 127 (R4C's search reaches it with its seven steps); R6B r3pred's bound with two DIVs and
; its search without the quadrant test when every column searched is in the quadrant; R6C chdiv in
; place in the wall fills (its immediates patched when mindist or heightnumerator change); R6D
; 4 * pixelangle in CS (made again when viewwidth changes); R6E the edge walk for doors (r6edoor:
; the door face's end, not R2's span lo+R2N); R6F the split at a door tile's edge (r6fdoor: lo and top
; on one face through one door tile, its half step landing on either side of the tile's edge). R6A,
; R6E and R6F change only which columns are cast; R6B, R6C and R6D only how the same values are made.

R2LSTEP		equ	4
R2NEWW		equ	4
R2CSTEP		equ	1			; the cast lattice: every column

segment _DATA
extern	_viewsin		;DWORD (signed magnitude fraction)
extern	_viewcos		;DWORD
extern	_mindist		;DWORD
extern	_heightnumerator	;DWORD
extern	_lastside		;WORD
extern	_lastintercept	;DWORD (only ever xtile or ytile: the high word is 0)
extern	_lasttilehit	;WORD
extern	_vertwall		;WORD array (WL_MAIN.C): the page of a tile's vertical faces
extern	_horizwall		;WORD array
extern	_PMSpriteStart	;WORD (ID_PM.C): DOORWALL = PMSpriteStart-8

segment WL_DRAW_TEXT
extern	PM_GetPage_			;FAR (ID_PM.C, Watcom's register convention: AX in, AX out)

OP_JL		equ	07ch
OP_JG		equ	07fh
OP_INCBX	equ	043h
OP_DECBX	equ	04bh
OP_INCBP	equ	045h
OP_DECBP	equ	04dh

%define R3N 127				; R6A: R4C's binary lifting (64 .. 1) reaches lo+127
%assign R6CF 1				; R6C (the fill macros test it with %if)

; a cast record (castray's result, in place on the record stack)
REC_FACE	equ	0		; word: tile ((x<<6)+y) | quadrant<<12 | FACE_H | FACE_TAINT
REC_KIND	equ	2		; byte: 0 HitVertWall 1 HitHorizWall 2 HitHorizDoor 3 HitVertDoor
						;       4 HitHorizPWall 5 HitVertPWall
REC_TILEHIT	equ	3		; byte
REC_INT		equ	4		; dword: the intercept along the face (yintercept on a vertical face,
						;        xintercept on a horizontal one; doors/push-walls: xintercept)
REC_INT2	equ	8		; dword: doors/push-walls: yintercept
REC_COL		equ	12
REC_DOOR	equ	14		; word (R2D): the door the ray passed (DOOR_*), 0 if none
RECSIZE		equ	16
STACKRECS	equ	R3N+1	; R3A: a gap is at most R3N columns, at most one record per column

FACE_H		equ	4000h	; a horizontal face (kind 1)

; where the door code finds the ray's steps: the globals, or (R2E) the DDA's patched immediates
%define XSTEPLO cs:hstepop+4
%define XSTEPHI cs:xstephi+2
%define YSTEPLO cs:ysteplo+1
%define YSTEPHI cs:ystephi+2
FACE_TAINT	equ	8000h	; not a fill end (door/push-wall tile on the way or hit, or a guard)

; R2D: a door the ray passed, as the DDA saw it: the door tile's spot (bits 0-11), DOOR_V (entered
; across a column boundary: vertdoor), and where the half step landed: in the tile with the door
; open beyond it, or outside the tile below (DOOR_BELOW) or above (DOOR_ABOVE) its coordinate
DOOR_SIG	equ	8000h
DOOR_V		equ	1000h
DOOR_BELOW	equ	2000h
DOOR_ABOVE	equ	4000h

; the hit guards (T05's CONSIST_V/H and BEYOND), with the quadrant's steps from CS
%macro CONSIST_V 0
	mov	ax,bp
	sub	ax,[cs:c1yts]				; the current row
	cmp	ax,dx
	je	%%ok
	mov	word [cs:t05taint],FACE_TAINT
%%ok:
%endmacro
%macro CONSIST_H 0
	mov	ax,bx
	sub	ax,[cs:c1xts]				; the current column
	cmp	ax,cx
	je	%%ok
	mov	word [cs:t05taint],FACE_TAINT
%%ok:
%endmacro
%macro BEYOND 3						; (%1-%2)*[cs:%3] >= 0
	mov	ax,%1
	sub	ax,%2
	cmp	word [cs:%3],1
	je	%%p
	neg	ax
%%p:
	or	ax,ax
	jns	%%ok
	mov	word [cs:t05taint],FACE_TAINT
%%ok:
%endmacro

; FBF frac: DX:AX = FixedByFrac(DX:AX, sign CH bit 7 : fraction frac) as WL_DRAW.C's (two's
; complement times a signed magnitude fraction, the magnitude truncated). Uses BX.
%macro FBF 1
	or	dx,dx
	jns	%%aok						; negative?
	neg	dx
	neg	ax
	sbb	dx,0
	xor	ch,80h						; toggle sign of result
%%aok:
	mov	bx,dx
	mul	word %1						; fraction*fraction
	mov	ax,bx
	mov	bx,dx						; the low word of the result
	mul	word %1						; units*fraction
	add	ax,bx
	adc	dx,0
	test	ch,80h					; is the result negative?
	jz	%%ok
	neg	dx
	neg	ax
	sbb	dx,0
%%ok:
%endmacro

; R2GROUP: AX = the height of the drawn column at 2*col = SI: to the other columns of its group
%macro R2GROUP 0
	mov	[_wallheight+si-2],ax
	mov	[_wallheight+si+2],ax
	mov	[_wallheight+si+4],ax
%endmacro

; R2WIDEN new: the merge of a drawn column (2*col = SI) into the post: SAMEPOST (at most 8 pixels:
; the mask tables' limit; else to "new"), WIDENPOST, the group copy. Uses AX
%macro R2WIDEN 1
	cmp	word [_postwidth],8-R2LSTEP
	ja	%1
	add	word [_postwidth],R2LSTEP
	mov	ax,[_wallheight+si-2*R2LSTEP]
	mov	[_wallheight+si],ax			; wallheight[pixx] = wallheight[pixx-RAYSTEP]
	R2GROUP
%endmacro

;============================
;
; AsmRefresh (R2)
;
;============================

global	_AsmRefresh
_AsmRefresh:
	push	si
	push	di
	push	bp
	call	_R5EPatch					; R5E: this frame's bufferofs and maxscaleshl2 into ScalePost
	call	r6cpatch					; R6C: the in-place chdivs' mindist and heightnumerator
;
; R6D: 4 * pixelangle in CS (r6pa4), for the finetangent indices of the
; fills, the edge walk's search, r3probe and R5P's cap and test. CalcProjection (WL_MAIN.C) is
; pixelangle's only writer and makes it from viewwidth alone (focal = FOCALLENGTH), so the table
; is made again only when viewwidth is not the one it was made for (r6paw; 0: none yet)
;
	mov	cx,[_viewwidth]
	cmp	cx,[cs:r6paw]
	je	.r6dok
	mov	[cs:r6paw],cx
	xor	si,si
.r6dpa:
	mov	ax,[_pixelangle+si]
	shl	ax,2
	mov	[cs:r6pa4+si],ax
	inc	si
	inc	si
	loop	.r6dpa
.r6dok:

;
; T09: the rays mark spotvis with this frame's stamp: patch the immediate byte of the two marks
; (mov byte [_spotvis+r],imm8 = C6 8x lo hi imm8)
;
	mov	al,[_spotstamp]
	mov	[cs:markv+4],al
	mov	[cs:markh+4],al

	mov	word [cs:..@r5cqhi+2],0		; no quadrant yet: the first cast sets one up
	mov	ax,[_midangle]
	mov	[cs:..@r5cma+1],ax			; R5C: castray's midangle
	mov	word [cs:r3pend],0ffffh		; no face end predicted yet
	mov	word [cs:r3sfirst],0ffffh	; no face start found yet
	mov	word [cs:r3fface],0ffffh	; no face set up yet
	mov	word [cs:r5plo],0ffffh		; R5P: no stretch yet
;
; R4C: the edge walk's K per wall variant for this frame (r3face's, without its per-call angle
; normalisation): K = 4 * ((S ? -m : m) + C), m = midangle normalised as the angle of a column in
; the variant's quadrant: q0 midangle-3600 when midangle >= 1800 (the column's angle wrapped past
; 3600), q3 midangle+3600 when midangle < 1800 (wrapped below 0), q1 and q2 midangle (|pixelangle|
; < 900: a column of q1 or q2 never wraps)
;
	mov	ax,[_midangle]
	mov	dx,ax						; q1, q2
	mov	bx,ax						; q0
	mov	cx,ax						; q3
	cmp	ax,DEG180
	jb	.r4mlo
	sub	bx,FINEANGLES
	jmp	short .r4mk
.r4mlo:
	add	cx,FINEANGLES
.r4mk:
%macro R4KV 4						; variant, its quadrant's m, S, C
	mov	ax,%2
%if %3
	neg	ax
%endif
	add	ax,%4
	shl	ax,2
	mov	[cs:r4Ktab+2*%1],ax
	mov	[cs:r5pK%1+1],ax			; R5A: the variant's prediction code
	mov	[cs:r5pKb%1+2],ax			; R5P: and its strip cap
%endmacro
	R4KV	0, bx, 0, 0
	R4KV	1, dx, 1, DEG180-1
	R4KV	2, dx, 0, -DEG180
	R4KV	3, cx, 1, DEG360-1
	R4KV	4, bx, 1, DEG90-1
	R4KV	5, dx, 0, -DEG90
	R4KV	6, dx, 1, DEG270-1
	R4KV	7, cx, 0, -DEG270
	mov	word [cs:gxtag],0ffffh		; no face's half of nx cached yet (a new view)
	mov	word [cs:gytag],0ffffh
	mov	word [cs:gxdtag],0ffffh
	mov	word [cs:gydtag],0ffffh
	mov	ax,[_viewx]					; the fill loops' base intercepts (patched immediates)
	mov	dx,[_viewx+2]
	mov	cx,ax
	not	cx							; R4D: ~B for the flipped variants (h2 h3: lea / mov)
	mov	[cs:fill_h0_b+2],ax
	mov	[cs:fill_h1_b+1],ax
	mov	[cs:fill_h2_b+2],cx
	mov	[cs:fill_h3_b+1],cx
	mov	[cs:fill_ph0_pl+1],ax		; R5P: the plane fills' base (h0 h3 add/adc, h1 h2 mov/mov)
	mov	[cs:fill_ph1_pl+1],ax
	mov	[cs:fill_ph2_pl+1],ax
	mov	[cs:fill_ph3_pl+1],ax
	mov	[cs:fill_ph0_ph+2],dx
	mov	[cs:fill_ph1_ph+1],dx
	mov	[cs:fill_ph2_ph+1],dx
	mov	[cs:fill_ph3_ph+2],dx
%assign q 0
%rep 4
	mov	[cs:fill_hd %+ q %+ _b+2],ax
	mov	[cs:fill_hd %+ q %+ _b+6],dx
%assign q q+1
%endrep
	mov	ax,[_viewy]
	mov	dx,[_viewy+2]
	mov	cx,ax
	not	cx							; R4D: v0 (-, no flip) mov B; v1 (-, flip) lea ~B;
	mov	[cs:fill_v0_b+1],ax			; v2 (+, flip) mov ~B; v3 (+, no flip) lea B
	mov	[cs:fill_v1_b+2],cx
	mov	[cs:fill_v2_b+1],cx
	mov	[cs:fill_v3_b+2],ax
	mov	[cs:fill_pv0_pl+1],ax		; R5P: v0 v1 mov/mov, v2 v3 add/adc
	mov	[cs:fill_pv1_pl+1],ax
	mov	[cs:fill_pv2_pl+1],ax
	mov	[cs:fill_pv3_pl+1],ax
	mov	[cs:fill_pv0_ph+1],dx
	mov	[cs:fill_pv1_ph+1],dx
	mov	[cs:fill_pv2_ph+2],dx
	mov	[cs:fill_pv3_ph+2],dx
%assign q 0
%rep 4
	mov	[cs:fill_vd %+ q %+ _b+2],ax
	mov	[cs:fill_vd %+ q %+ _b+6],dx
%assign q q+1
%endrep
;
; R3B: CalcHeight's frame constants as immediates: the base of the varying intercept and the
; sign word of its fraction (chh/chhd: viewx, viewcos; chv/chvd: viewy, viewsin), mindist, and
; heightnumerator
;
	mov	ax,[_viewx]
	mov	[cs:..@r3bh_b+1],ax
	mov	[cs:..@r3bhd_b+1],ax
	mov	ax,[_viewx+2]
	mov	[cs:..@r3bh_b+5],ax
	mov	[cs:..@r3bhd_b+5],ax
	mov	ax,[_viewcos+2]
	mov	[cs:..@r3bh_s+1],ax
	mov	[cs:..@r3bhd_s+1],ax
	mov	ax,[_viewy]
	mov	[cs:..@r3bv_b+1],ax
	mov	[cs:..@r3bvd_b+1],ax
	mov	ax,[_viewy+2]
	mov	[cs:..@r3bv_b+5],ax
	mov	[cs:..@r3bvd_b+5],ax
	mov	ax,[_viewsin+2]
	mov	[cs:..@r3bv_s+1],ax
	mov	[cs:..@r3bvd_s+1],ax
	mov	ax,[_mindist+2]
	mov	[cs:..@r3bmd2+2],ax
	mov	ax,[_mindist]
	mov	[cs:..@r3bmd0+2],ax
	mov	ax,[_heightnumerator]
	mov	[cs:..@r3bhn0+1],ax
	mov	ax,[_heightnumerator+2]
	mov	[cs:..@r3bhn2+1],ax
;
; R3D: the fused CalcHeights' sign of the product: s * the sign of viewsin (vertical faces) or
; viewcos (horizontal): sub/sbb (29h/19h) when it is +, add/adc (01h/11h) when -
;
%macro R3DOPS 3
	mov	ax,1929h
	mov	dx,1101h
	test	byte [%1],80h
	jz	%%pos
	xchg	ax,dx
%%pos:
	mov	[cs:%2],al					; s = +1
	mov	[cs:%2+2],ah
	mov	[cs:%3],dl					; s = -1
	mov	[cs:%3+2],dh
%endmacro
;
; R4A: the wall fills' CalcHeight in place (FILLR): the fraction and the sign ops per variant (s:
; v2 v3 h0 h3 +1, v0 v1 h1 h2 -1), and no face's half patched yet (r4tag)
;
%macro R4AOPS 5
	R3DOPS	%1, %{2}_s, %{4}_s
	mov	[cs:%{3}_s],al
	mov	[cs:%{3}_s+2],ah
	mov	[cs:%{5}_s],dl
	mov	[cs:%{5}_s+2],dh
%endmacro
	R4AOPS	_viewsin+3, fill_v2, fill_v3, fill_v0, fill_v1
	R4AOPS	_viewcos+3, fill_h0, fill_h3, fill_h1, fill_h2
	R4AOPS	_viewsin+3, fill_pv2, fill_pv3, fill_pv0, fill_pv1
	R4AOPS	_viewcos+3, fill_ph0, fill_ph3, fill_ph1, fill_ph2
	mov	ax,[_viewsin]
	mov	[cs:fill_v0_f+1],ax
	mov	[cs:fill_v1_f+1],ax
	mov	[cs:fill_v2_f+1],ax
	mov	[cs:fill_v3_f+1],ax
	mov	[cs:fill_pv0_f+1],ax
	mov	[cs:fill_pv1_f+1],ax
	mov	[cs:fill_pv2_f+1],ax
	mov	[cs:fill_pv3_f+1],ax
	mov	ax,[_viewcos]
	mov	[cs:fill_h0_f+1],ax
	mov	[cs:fill_h1_f+1],ax
	mov	[cs:fill_h2_f+1],ax
	mov	[cs:fill_h3_f+1],ax
	mov	[cs:fill_ph0_f+1],ax
	mov	[cs:fill_ph1_f+1],ax
	mov	[cs:fill_ph2_f+1],ax
	mov	[cs:fill_ph3_f+1],ax
	mov	ax,0ffffh
%assign q 0
%rep 8
	mov	[cs:r4tag+2*q],ax
%assign q q+1
%endrep
%assign q 16
%rep 8
	mov	[cs:r4tag+2*q],ax			; (the plane variants)
%assign q q+1
%endrep
	mov	bx,r2stack
	mov	[cs:r2recp],bx
	xor	ax,ax
	call	castray						; column 0
	mov	bx,r2stack
	call	emitlo

.next:
	mov	ax,[cs:r2lo]
	mov	cx,[_viewwidth]
	dec	cx							; the last column
	cmp	ax,cx
	jl	.more
	jmp	.done
.more:
	call	r3next						; R3A: the end of lo's face (or lo+1), not lo+R2N
.hiok:
	mov	bx,r2stack					; the stack is empty: hi is its first record
	mov	[cs:r2recp],bx
	add	bx,RECSIZE
	mov	[cs:r2sp],bx
	call	castray						; the right end of the gap
;
; the top record is the nearest pending column right of lo
;
.stack:
	mov	bx,[cs:r2sp]
	cmp	bx,r2stack
	je	.next						; every column up to hi is done
	sub	bx,RECSIZE					; the top record
	mov	ax,[cs:bx+REC_COL]
	mov	dx,ax
	sub	dx,[cs:r2lo]
	cmp	dx,R2CSTEP
	jbe	.emittop					; no gap
	mov	cx,[cs:bx+REC_FACE]
	cmp	cx,[cs:r2loface]
	jne	.r5pt						; R5P: another face: perhaps another tile of lo's plane
	test	ch,FACE_TAINT>>8
	jnz	.mid						; both tainted: not fill ends
	mov	cx,[cs:bx+REC_DOOR]
	cmp	cx,[cs:r2lodoor]
	jne	.mid						; not the same door passed the same way
	call	fillgap						; lo's face up to AX (exclusive)
	mov	bx,[cs:r2sp]
	sub	bx,RECSIZE
.emittop:
	mov	[cs:r2sp],bx				; pop
	call	emitlo
	jmp	.stack
;
; R5P: a plane fill. Top (BX, column AX, face CX) and lo hit one plane (the same side, quadrant and
; X or Y) in two tiles of the solid stretch r3pred found for lo, both untainted walls that passed the
; same door (or none), and |I_top - I_lo| - F_H < 65536, F_H the larger of their steps along the
; plane (top's when S). Then every ray between visits only tiles lo or top visits and hits the
; plane between them (the strip argument): fill lo+1 .. top-1, the tile
; tracked per column (FILLP)
;
.r5pt:
	mov	dx,[cs:r2lo]
	cmp	dx,[cs:r5plo]
	jne	.mid						; no stretch for this lo
	test	ch,FACE_TAINT>>8
	jnz	.mid
	cmp	byte [cs:bx+REC_KIND],1
	ja	.mid						; not a wall
	mov	dx,cx
	xor	dx,[cs:r2loface]
	test	dh,70h
	jnz	.mid						; another side or quadrant
	mov	si,cx
	test	ch,FACE_H>>8
	jnz	.r5ph
	test	dx,0fc0h
	jnz	.mid						; another X
	and	si,63						; top's Y
	jmp	short .r5pr
.r5ph:
	test	dl,3fh
	jnz	.mid						; another Y
	and	si,0fffh
	shr	si,6						; top's X
.r5pr:
	cmp	si,[cs:r5rmin]
	jb	.mid
	cmp	si,[cs:r5rmax]
	ja	.mid						; not in the stretch
	mov	dx,[cs:bx+REC_DOOR]
	cmp	dx,[cs:r2lodoor]
	jne	.mid						; not the same door passed the same way
	mov	si,[cs:bx+REC_INT]
	mov	di,[cs:bx+REC_INT+2]
	sub	si,[cs:r5loint]
	sbb	di,[cs:r5loint+2]
	jns	.r5pa
	neg	di
	neg	si
	sbb	di,0						; |I_top - I_lo|
.r5pa:
	cmp	byte [cs:r5pS],0
	je	.r5pl
	push	bx
	mov	bx,ax
	shl	bx,1
	mov	dx,[cs:r6pa4+bx]		; R6D: 4 * pixelangle
	neg	dx							; (S)
	mov	bx,[cs:r5pvar]
	add	dx,[cs:r4Ktab+bx]
	mov	bx,dx
	mov	dx,SEG _finetangent
	mov	es,dx
	sub	si,[es:bx]
	sbb	di,[es:bx+2]				; - F_top
	pop	bx
	jmp	short .r5pc
.r5pl:
	sub	si,[cs:r5flo]
	sbb	di,[cs:r5flo+2]				; - F_lo
.r5pc:
	js	.r5pok
	jnz	.mid						; >= 65536: a strip between them may have a gap
.r5pok:
	mov	byte [cs:r5pflag],1
	call	fillgap						; lo's plane up to AX (exclusive)
	mov	byte [cs:r5pflag],0
	mov	bx,[cs:r2sp]
	sub	bx,RECSIZE
	jmp	.emittop
.mid:
	call	r3split						; R3A: where top's face starts, or R2F's split
	mov	bx,[cs:r2sp]				; push its record
	mov	[cs:r2recp],bx
	add	bx,RECSIZE
	mov	[cs:r2sp],bx
	call	castray
	jmp	.stack

.done:
	pop	bp
	pop	di
	pop	si
	retf

;----------------------------------------------------------------------------
; planesplit (R2F): the next column to cast between lo and the top record (BX, column AX), whose
; faces differ. When both are untainted wall faces on the same plane (the same side, quadrant and
; plane coordinate: a wall of several tiles), the intercepts along the plane locate the edge of
; lo's tile: e = lo + (the distance to that edge) * (top-lo) / (y_top-y_lo), in lo+1 .. top-1,
; i.e. the last column of lo's tile if the intercepts were linear in the column. Otherwise the
; middle, as T05. Only the choice of the cast changes: every fill is still between two casts that
; hit one face. Returns AX.
;----------------------------------------------------------------------------
planesplit:
	cmp	ax,[cs:r2pslast]
	je	.half						; the last estimate landed off lo's face: halve this time
	mov	cx,[cs:bx+REC_FACE]
	mov	dx,[cs:r2loface]
	test	ch,FACE_TAINT>>8
	jnz	.half
	test	dh,FACE_TAINT>>8
	jnz	.half
	xor	dx,cx
	jz	.half						; the same face (the door passed differs): no plane edge
	test	dh,70h						; the side and the quadrant
	jnz	.half
	test	ch,FACE_H>>8
	jnz	.h
	test	dx,0fc0h					; a vertical face: the same X
	jz	.plane
	jmp	short .half
.h:
	test	dl,3fh						; a horizontal face: the same Y
	jnz	.half
.plane:
	jmp	short .half					; R5B: lo's intercept is not kept (R3A: 0 times a frame on demo 0)
	mov	cx,ax
	sub	cx,[cs:r2lo]				; CX = top-lo
	mov	si,[cs:bx+REC_INT]
	mov	di,[cs:bx+REC_INT+2]
	sub	si,[cs:r2loint]
	sbb	di,[cs:r2loint+2]			; DI:SI = y_top-y_lo
	mov	ax,[cs:r2loint]				; lo's offset in its tile
	jns	.up
	neg	di
	neg	si
	sbb	di,0						; top is below: the distance down to the tile's edge
	jmp	short .scale
.up:
	not	ax							; top is above: the distance up to the tile's last value
.scale:
	or	di,di
	jz	.div
	shr	di,1
	rcr	si,1
	shr	ax,1
	jmp	short .scale
.div:
	mul	cx
	cmp	dx,si
	jae	.half0						; (the quotient would not fit: not two tiles in a row)
	div	si							; <= top-lo: the distance is at most the whole
	or	ax,ax
	jnz	.e
	inc	ax							; at least lo+1
.e:
	cmp	ax,cx
	jb	.in
	mov	ax,cx
	dec	ax							; at most top-1
.in:
	add	ax,[cs:r2lo]
	mov	[cs:r2pslast],ax			; (if its cast is not on lo's face, the next split halves)
	ret
.half0:
	mov	ax,cx
	add	ax,[cs:r2lo]				; top
.half:
	add	ax,[cs:r2lo]
	shr	ax,1						; the middle column
	ret

;----------------------------------------------------------------------------
;----------------------------------------------------------------------------
; R3A: an edge walk. R2 cast every R2N-th column and halved a gap whose ends
; differ; a face (one side of one tile) of 20 columns cost its two ends, a span end or two inside
; it and three or four casts at each boundary. R3A predicts where lo's face ends from the face
; itself: the last column whose ray crosses the face's plane inside the face's tile, by the fill
; formula (the DDA's own sum, R2's fills), and casts that column next; the column after it starts
; the next face. When the cast at the predicted end lands on another face (a nearer face hides the
; end of lo's), the split looks for the first column of that face's tile the same way. Only the
; choice of the cast changes: every fill is still between two casts on one face with the same
; door passed, so R2's exactness argument (T05's, R2D's, R2G's) holds as it is.
;----------------------------------------------------------------------------

;
; r3next: AX = lo (< last), CX = last: AX = the next column to cast: lo's face's predicted end
; when that is past lo; lo+1 when lo is its face's end (or tainted); lo+R2N for a door (R2's span)
;
r3next:
	mov	dx,ax
	add	dx,R3N
	cmp	dx,cx
	jb	.cap
	mov	dx,cx
.cap:
	mov	[cs:r3last],dx				; at most R3N columns ahead (the record stack)
	mov	dx,[cs:r2loface]
	cmp	ax,[cs:r3pend]
	jne	.pred
	cmp	dx,[cs:r3pface]
	je	.one						; lo is the predicted end of its face: the next face starts after it
.pred:
	test	dh,FACE_TAINT>>8
	jnz	.one						; not a fill end: the next column is cast
	cmp	byte [cs:r2stack+REC_KIND],1	; R5B: lo's record is the stack's bottom here
	ja	.span						; a door: R2's span
	call	r3pred						; AX = the last column of lo's face's tile
.pend:
	cmp	ax,[cs:r2lo]
	je	.one
	cmp	ax,[cs:r3last]
	je	.ok							; (the bound: the face may go on)
	mov	[cs:r3pend],ax
	mov	dx,[cs:r2loface]
	mov	[cs:r3pface],dx
	ret
.one:
	inc	ax
	ret
.span:
	call	r6edoor						; R6E: AX = the last column of lo's door face
	jmp	short .pend
.ok:
	ret

;
; r3split: the top record at BX (column AX) and lo differ, with a column between: AX = the next
; column to cast. When top is an untainted wall on another face than lo's: the first column of
; top's tile (r3start), or the one before top when top is that column; else R2F's split
;
r3split:
	mov	cx,[cs:bx+REC_FACE]
	test	ch,FACE_TAINT>>8
	jnz	.r2f
	cmp	byte [cs:bx+REC_KIND],1
	ja	.r2f
	cmp	cx,[cs:r2loface]
	je	.r6f						; the same face, another door passed (R6F: perhaps one door tile)
	cmp	ax,[cs:r3sfirst]
	jne	.find
	cmp	cx,[cs:r3sface]
	je	.before						; top is its face's first column (found before)
.find:
	push	bx
	call	r3start						; AX = the first column of top's tile, lo+1 .. top
	pop	bx
	mov	[cs:r3sfirst],ax
	mov	cx,[cs:bx+REC_FACE]
	mov	[cs:r3sface],cx
	cmp	ax,[cs:bx+REC_COL]
	jb	.in
.before:
	mov	ax,[cs:bx+REC_COL]
	dec	ax							; top starts its face: the column before it
.in:
	mov	dx,[cs:r2lo]
	inc	dx
	cmp	ax,dx
	jae	.ok
	mov	ax,dx						; (at least lo+1)
.ok:
	ret
.r6f:
	push	bx
	push	ax
	call	r6fdoor						; CF = 0: AX = the last column of lo's side of the door tile
	pop	cx							; (top's column)
	pop	bx
	jc	.r2fax
	cmp	ax,[cs:r2lo]
	ja	.ok
	mov	ax,[cs:r2lo]
	inc	ax							; lo is the last on its side: lo+1
	ret
.r2fax:
	mov	ax,cx
.r2f:
	jmp	planesplit

;
; r3face: CX = an untainted wall face (REC_FACE), AX = a column in its quadrant: the face's probe
; parameters, as fillgap sets up its loop: K (finetangent index = S*4*pixelangle + K, the angle
; normalised as that column's), S and the step's sign (masks), k (BP), xp (DI), the base intercept
; (viewy for a vertical face, viewx for a horizontal one) and the tile's coordinate along the face.
; Uses AX BX CX DX BP DI.
;
r3face:
	mov	[cs:r3fface],cx
	mov	bx,cx
	shr	bx,11
	and	bx,0eh						; BX = 2 * the variant (FACE_H*4 + the quadrant)
	mov	[cs:r3var],bx
	mov	ax,[cs:r3stab+bx]
	mov	[cs:r3smask],ax
	mov	dx,[cs:r4Ktab+bx]			; R4C: this frame's K of the variant
	mov	[cs:r3K],dx
	mov	ax,[cs:r3ntab+bx]
	mov	[cs:r3nmask],ax
	and	cx,0fffh					; the tile
	test	bl,8
	jz	.vert
	mov	ax,cx						; a horizontal face at y = Y: along it, X
	shr	ax,6
	mov	[cs:r3Y],ax
	and	cx,63
	mov	bp,cx
	sub	bp,[_focalty]
	mov	di,[_ypartialup]
	cmp	bl,8+2*2
	jae	.hk							; quadrants 2, 3: ys = 1
	neg	bp
	mov	di,[_ypartialdown]
	inc	cx							; (the plane: Y+1 when ys = -1)
.hk:
	dec	bp
	mov	ax,[_viewx]
	mov	dx,[_viewx+2]
	jmp	short .set
.vert:
	mov	ax,cx						; a vertical face at x = X: along it, Y
	and	ax,63
	mov	[cs:r3Y],ax
	shr	cx,6
	mov	bp,cx
	sub	bp,[_focaltx]
	mov	di,[_xpartialup]
	test	byte [cs:r2xneg+bx],1
	jz	.vk
	neg	bp
	mov	di,[_xpartialdown]
	inc	cx							; (the plane: X+1 when xs = -1)
.vk:
	dec	bp
	mov	ax,[_viewy]
	mov	dx,[_viewy+2]
.set:
	mov	[cs:r3plane],cx
	mov	[cs:r3base],ax
	mov	[cs:r3base+2],dx
	mov	[cs:r3k],bp
	mov	[cs:r3xp],di
	ret

; per variant (FILLR's parameters): S (the index runs against the angle), a negative step; masks
r3stab:		dw	0, -1, 0, -1,  -1, 0, -1, 0
r3ntab:		dw	-1, -1, 0, 0,  0, -1, -1, 0

;
; r3probe: AX = a column (kept); BP = k, DI = xp, ES = SEG finetangent, r3face's parameters.
; Where the column's ray crosses the face's plane, by FILLR's sum: CX:BX; CF = 0, ZF = 1 when that
; is inside the face's tile. CF = 1 (ZF = 0) when the column is outside the face's quadrant.
; Uses BX CX DX SI.
;
r3probe:
	push	ax
	mov	si,ax
	shl	si,1
	mov	bx,[cs:r6pa4+si]		; R6D: 4 * pixelangle
	mov	ax,[cs:r3smask]
	xor	bx,ax
	sub	bx,ax
	add	bx,[cs:r3K]
	cmp	bx,4*DEG90
	jae	.out						; outside the quadrant's 900 entries
	mov	cx,[es:bx+2]				; hi
	mov	bx,[es:bx]					; lo
	jcxz	.h0							; |step| < 1: no hi products
	mov	ax,cx
	mul	bp
	push	ax							; lo16(k*hi)
	mov	ax,cx
	mul	di							; hi*xp
	pop	cx
	add	cx,dx
	xchg	ax,bx					; bx = lo16(hi*xp), ax = lo
	push	ax
	mul	di							; hw(lo*xp)
	add	bx,dx
	adc	cx,0
	pop	ax
	mul	bp							; k*lo
	add	bx,ax
	adc	cx,dx
	jmp	short .t
.h0:
	mov	ax,bx
	mul	bp							; k*lo
	mov	cx,dx
	xchg	ax,bx					; bx = lo16(k*lo), ax = lo
	mul	di							; hw(lo*xp)
	add	bx,dx
	adc	cx,0
.t:
	mov	ax,[cs:r3nmask]				; a negative step: negate
	xor	cx,ax
	xor	bx,ax
	sub	bx,ax
	sbb	cx,ax
	add	bx,[cs:r3base]
	adc	cx,[cs:r3base+2]
	pop	ax
	cmp	cx,[cs:r3Y]
	clc
	ret
.out:
	pop	ax
	or	sp,sp						; ZF = 0
	stc
	ret

;
; R3EST: the secant step. DI:SI = the change of the intercept between two columns (signed), CX =
; the columns between them, %1 = the intercept the estimate starts from (a column in the tile):
; AX = the columns from there to the tile's edge in the direction of the change, if the intercept
; were linear in the column (0ffffh when that does not fit). Uses DX SI DI.
;
%macro R3EST 1
	mov	ax,[cs:%1]					; the offset in the tile
	or	di,di
	jns	%%up
	neg	di
	neg	si
	sbb	di,0						; falling: the distance down to the tile's first value
	jmp	short %%scale
%%up:
	not	ax							; rising: the distance up to its last value
%%scale:
	or	di,di
	jz	%%div
	shr	di,1
	rcr	si,1
	shr	ax,1
	jmp	short %%scale
%%div:
	or	si,si
	jz	%%far
	mul	cx
	cmp	dx,si
	jae	%%far						; (the quotient would not fit)
	div	si
	jmp	short %%end
%%far:
	mov	ax,0ffffh
%%end:
%endmacro

; R3SECANT: R3EST from the intercept %1 to the probe's at the second point (CX:BX), the columns
; between them in %2
%macro R3SECANT 2
	mov	si,bx
	mov	di,cx
	sub	si,[cs:%1]
	sbb	di,[cs:%1+2]				; DI:SI = the second intercept - the first
	mov	cx,%2
	R3EST	%1
%endmacro

;
; r3pred: AX = the last column, lo .. r3last, whose ray crosses lo's face's plane inside lo's
; tile (as if nothing were in the way). The crossing is base + s*t with t = floor(F*P/2^16) (F the
; column's finetangent entry, P = k:xp, FILLR's sum), and F runs monotonically with the column
; inside the quadrant: up (t rises) when S, else down. So the tile's bound on the side the walk
; goes is a bound q on F, computed once (X*2^16/P, P normalised to 16 bits: a relative error
; below 2^-15, far below one column's step of F), and the end is found by a binary search over
; the columns with a table lookup each (no MUL). The estimate only chooses the next cast.
;
; R4STEP S, d: one step of R4C's binary lifting: SI = BP + 2d; if SI <= CX and the column is in
; (its finetangent index inside the quadrant, F on q's side: F <= q when S, F >= q otherwise),
; BP = SI. DI = K, DX:AX = q, ES = SEG finetangent. Uses BX SI.
%macro R4STEP 2
	lea	si,[bp+2*%2]
	cmp	si,cx
	ja	%%out
	mov	bx,[cs:r6pa4+si]		; R6D: 4 * pixelangle
%if %1
	neg	bx
%endif
	add	bx,di
	cmp	bx,4*DEG90
	jae	%%out						; outside the quadrant's 900 entries
	cmp	[es:bx+2],dx
	jne	%%c
	cmp	[es:bx],ax
%%c:
%if %1
	ja	%%out						; S: out when F > q
%else
	jb	%%out						; out when F < q
%endif
	mov	bp,si
%%out:
%endmacro
; R6STEP S, d (R6B): R4STEP without the quadrant test, for a search whose columns are all inside
; the quadrant (R5TAIL tests the last one)
%macro R6STEP 2
	lea	si,[bp+2*%2]
	cmp	si,cx
	ja	%%out
	mov	bx,[cs:r6pa4+si]		; R6D: 4 * pixelangle
%if %1
	neg	bx
%endif
	add	bx,di
	cmp	[es:bx+2],dx
	jne	%%c
	cmp	[es:bx],ax
%%c:
%if %1
	ja	%%out						; S: out when F > q
%else
	jb	%%out						; out when F < q
%endif
	mov	bp,si
%%out:
%endmacro

r3pred:
	mov	cx,[cs:r2loface]
	mov	[cs:r3fface],cx				; (R3C)
	mov	bx,cx
	shr	bx,11
	and	bx,0eh						; BX = 2 * the variant (FACE_H*4 + the quadrant)
	mov	[cs:r3var],bx
	and	cx,0fffh					; the tile
	jmp	[cs:r5ptab+bx]

r5ptab:		dw	r5pv0, r5pv1, r5pv2, r5pv3, r5pv4, r5pv5, r5pv6, r5pv7

;----------------------------------------------------------------------------
; R5P: plane fills. The edge walk predicts the end of lo's plane run, not of
; lo's tile: R5PSTRETCH finds the solid stretch of the plane from lo's tile in the walk's direction
; (each next tile a solid wall, not a door or push-wall, with its front tile open; at most R5PMAX
; tiles), and R5PCAP bounds t at the end so that the driver's strip test is likely to pass. Both
; only choose the next cast; the driver's test (.r5pt) decides the fill.
;----------------------------------------------------------------------------
%define R5PMAX 8
; R5PSTRETCH v (in R5PV): CX = the tile (kept); out: SI = the along-coordinate of the stretch's last
; tile; r5plo, r5pvar, r5rmin / r5rmax (the stretch's along-coordinates). Uses AX BX DX
%macro R5PSTRETCH 1
%if R5S != R5N
%assign R5UPD 1						; the walk goes to larger coordinates along the plane
%else
%assign R5UPD -1
%endif
%if R5H
%assign R5STEP 64*R5UPD
%if R5Q < 2
%assign R5FR 1						; the tile in front: y+1 (ys = -1)
%else
%assign R5FR -1
%endif
%else
%assign R5STEP R5UPD
%if R5Q == 1 || R5Q == 2
%assign R5FR 64						; x+1 (xs = -1)
%else
%assign R5FR -64
%endif
%endif
	mov	bx,cx
	mov	dl,R5PMAX
%%s:
	mov	al,[_tilemap+bx+R5STEP]		; the next tile of the plane in the walk's direction:
	or	al,al
	jz	%%e							; a solid wall (not empty,
	js	%%e							; not a door or a push-wall)
	cmp	byte [_tilemap+bx+R5STEP+R5FR],0
	jne	%%e							; whose front tile is open
	add	bx,R5STEP
	dec	dl
	jnz	%%s
%%e:
	mov	ax,[cs:r2lo]
	mov	[cs:r5plo],ax				; the stretch is lo's
	mov	word [cs:r5pvar],2*%1
	mov	si,bx
	mov	ax,cx
%if R5H
	shr	si,6						; along a horizontal face: X
	shr	ax,6
%else
	and	si,63						; along a vertical face: Y
	and	ax,63
%endif
%if R5UPD > 0
	mov	[cs:r5rmin],ax
	mov	[cs:r5rmax],si
%else
	mov	[cs:r5rmin],si
	mov	[cs:r5rmax],ax
%endif
%endmacro

; R5PCAP v (in R5PV): DX:AX = X, the stretch's bound on t; the driver's strip test |I_top - I_lo| -
; F_H < 65536 as a bound on t at the end, with F_H >= F_lo where the end has the larger F (S):
; S: t < 65536 + t_lo + F_lo, else t >= t_lo - F_lo - 65535; X = the nearer bound. Also keeps lo's
; intercept (r5loint, from lo's record: the stack's bottom while r3next runs), F_lo and S for the
; driver. Uses BX CX, sets ES
%macro R5PCAP 1
%if R5H
%define R5BASE _viewx
%else
%define R5BASE _viewy
%endif
	push	dx
	push	ax
	mov	ax,[cs:r2stack+REC_INT]
	mov	dx,[cs:r2stack+REC_INT+2]
	mov	[cs:r5loint],ax
	mov	[cs:r5loint+2],dx
%if R5N == 0
	sub	ax,[R5BASE]
	sbb	dx,[R5BASE+2]				; t_lo = I_lo - base
%else
	neg	dx
	neg	ax
	sbb	dx,0
	add	ax,[R5BASE]
	adc	dx,[R5BASE+2]				; t_lo = base - I_lo
%endif
	mov	bx,[cs:r2lo]
	shl	bx,1
	mov	bx,[cs:r6pa4+bx]		; R6D: 4 * pixelangle
%if R5S
	neg	bx
%endif
r5pKb%1:
	add	bx,strict word 0			; patched per frame (R4KV): K
%%kb:
	mov	cx,SEG _finetangent
	mov	es,cx
	mov	cx,[es:bx]
	mov	bx,[es:bx+2]				; BX:CX = F_lo
	mov	[cs:r5flo],cx
	mov	[cs:r5flo+2],bx
%if R5S
	mov	byte [cs:r5pS],1
	add	ax,cx
	adc	dx,bx
	inc	dx							; 65536 + t_lo + F_lo
	pop	cx
	pop	bx							; BX:CX = X
	cmp	dx,bx
	jl	%%cap						; (signed) the cap is the nearer bound
	jg	%%keep
	cmp	ax,cx
	jb	%%cap
%%keep:
	mov	ax,cx
	mov	dx,bx
%%cap:
%else
	mov	byte [cs:r5pS],0
	sub	ax,cx
	sbb	dx,bx
	add	ax,1
	adc	dx,-1						; t_lo - F_lo - 65535
	pop	cx
	pop	bx
	cmp	dx,bx
	jg	%%cap
	jl	%%keep
	cmp	ax,cx
	ja	%%cap
%%keep:
	mov	ax,cx
	mov	dx,bx
%%cap:
%endif
	times	(%%kb-r5pKb%1)-4 db 0		; add bx,imm16 (81 C3: the imm at +2)
	times	4-(%%kb-r5pKb%1) db 0
%endmacro

; R5PV v: variant v's set-up (r3face's, with its S, step sign, side and partial as code) and the
; walk's bound X (r3pred's), then the tail of its S. CX = the tile. Out: DX:AX = X, BP:DI = P =
; k:xp, SI = K
%macro R5PV 1
%if %1 >= 4
%assign R5H 1						; a horizontal face
%else
%assign R5H 0
%endif
%assign R5Q %1 & 3
%if %1 == 1 || %1 == 3 || %1 == 4 || %1 == 6
%assign R5S 1						; r3stab: the index runs against the angle
%else
%assign R5S 0
%endif
%if %1 == 0 || %1 == 1 || %1 == 5 || %1 == 6
%assign R5N 1						; r3ntab: the step is negative
%else
%assign R5N 0
%endif
r5pv%1:
	R5PSTRETCH %1					; R5P: SI = the along-coordinate of the stretch's last tile (keeps CX)
%if R5H
	and	cx,63
%else
	shr	cx,6
%endif
%if R5H
	mov	bp,cx
	sub	bp,[_focalty]
%if R5Q < 2
	neg	bp							; quadrants 0, 1: ys = -1
	mov	di,[_ypartialdown]
	inc	cx							; (the plane: Y+1)
%else
	mov	di,[_ypartialup]
%endif
	dec	bp
	mov	[cs:r3plane],cx
	mov	[cs:r3k],bp
	mov	[cs:r3xp],di
	mov	ax,[_viewx]
	mov	dx,[_viewx+2]
%else
	mov	bp,cx
	sub	bp,[_focaltx]
%if R5Q == 1 || R5Q == 2
	neg	bp							; quadrants 1, 2: xs = -1
	mov	di,[_xpartialdown]
	inc	cx							; (the plane: X+1)
%else
	mov	di,[_xpartialup]
%endif
	dec	bp
	mov	[cs:r3plane],cx
	mov	[cs:r3k],bp
	mov	[cs:r3xp],di
	mov	ax,[_viewy]
	mov	dx,[_viewy+2]
%endif
	sub	dx,si						; DX:AX = D = base - (Y<<16)
%if R5N == 0
	neg	dx
	neg	ax
	sbb	dx,0						; s = +1: -D
%if R5S
	inc	dx							; S: 2^16 - D
%endif
%elif R5S
	add	ax,1
	adc	dx,0						; s = -1, S: D + 1
%else
	sub	ax,0ffffh
	sbb	dx,0						; s = -1: D - 0FFFFh
%endif
	R5PCAP	%1						; R5P: the strip test's bound on t
r5pK%1:
	mov	si,strict word 0			; patched per frame (R4KV): the variant's K
%%end:
	jmp	r5tail %+ R5S
	times	(%%end-r5pK%1)-3 db 0
	times	3-(%%end-r5pK%1) db 0
%endmacro

; R5TAIL S: r3pred from the bound X on (DX:AX), BP:DI = P, SI = K: q, then R4C's search
%macro R5TAIL 1
r5tail%1:
	or	dx,dx
	js	.xle
	jnz	.xpos
	or	ax,ax
	jnz	.xpos
.xle:
%if %1
	mov	ax,[cs:r2lo]				; X <= 0, S: no column past lo (lo is the end)
	ret
%else
	xor	ax,ax						; X <= 0: t >= X always: every column is in (q = 0)
	xor	bx,bx
	jmp	short .q
%endif
.xpos:
	xor	cx,cx
	or	bp,bp
	jz	.norm
.sh:
	shr	dx,1						; R6B: X first, then P: RCR keeps the ZF of SHR BP
	rcr	ax,1
	rcr	cx,1
	shr	bp,1
	rcr	di,1
	jnz	.sh
.norm:
	cmp	dx,di
	jae	.inf						; R6B: q >= 2^32 (and P = 0) without the first DIV
	div	di
	mov	bx,ax
	mov	ax,cx
	div	di							; BX:AX = q
	jmp	short .q
.inf:
	mov	ax,0ffffh					; (S: every column in; else: none past lo)
	mov	bx,ax
.q:
	mov	dx,bx						; DX:AX = q
	mov	di,si						; DI = K
	mov	bp,[cs:r2lo]
	shl	bp,1						; BP = 2*a
	mov	cx,[cs:r3last]
	shl	cx,1
;
; R6B: the finetangent index is monotone in the column, and lo's is in the quadrant, so when
; r3last's is too every column searched is: the search without R4STEP's quadrant test (R6STEP)
;
	mov	si,cx
	mov	bx,[cs:r6pa4+si]		; R6D: 4 * pixelangle
%if %1
	neg	bx
%endif
	add	bx,di
	cmp	bx,4*DEG90
	jb	.fast
	jmp	.slow
.fast:
%assign d 64
%rep 7
	R6STEP	%1, d
%assign d d/2
%endrep
	mov	ax,bp
	shr	ax,1
	ret
.slow:
%assign d 64
%rep 7
	R4STEP	%1, d
%assign d d/2
%endrep
	mov	ax,bp
	shr	ax,1
	ret
%endmacro

%assign v 0
%rep 8
	R5PV	v
%assign v v+1
%endrep
	R5TAIL	0
	R5TAIL	1

;
; r3start: BX = the top record (an untainted wall), AX = its column: AX = the first column,
; lo+1 .. top, whose ray crosses top's face's plane inside top's tile. As r3pred, backwards: the
; secant through top's intercept and lo+1's.
;
r3start:
	mov	[cs:r3a],ax					; a: the first column known in the tile
	mov	dx,[cs:bx+REC_INT]
	mov	[cs:r3i0],dx
	mov	dx,[cs:bx+REC_INT+2]
	mov	[cs:r3i0+2],dx
	mov	cx,[cs:bx+REC_FACE]
	call	r3face						; (BP = k, DI = xp)
	mov	ax,SEG _finetangent
	mov	es,ax
	mov	ax,[cs:r2lo]
	inc	ax							; lo+1
	call	r3probe
	jne	.c1out
	ret								; lo+1 is in top's tile
.c1out:
	mov	[cs:r3b],ax					; b: the last column known out
	jc	.bis						; (outside the quadrant)
	mov	dx,[cs:r3a]
	sub	dx,ax
	R3SECANT r3i0, dx
	mov	dx,[cs:r3a]
	sub	dx,ax
	jnc	.clamp
	xor	dx,dx
.clamp:
	mov	ax,dx						; s in b+1 .. a
	mov	dx,[cs:r3b]
	inc	dx
	cmp	ax,dx
	jae	.cl1
	mov	ax,dx
.cl1:
	cmp	ax,[cs:r3a]
	jbe	.cl2
	mov	ax,[cs:r3a]
.cl2:
	mov	bp,[cs:r3k]
	mov	di,[cs:r3xp]
	dec	ax							; s-1: out?
	cmp	ax,[cs:r3b]
	jbe	.s							; (b: known out)
	call	r3probe
	jne	.s1out
	mov	[cs:r3a],ax					; in: the start is further left
	jmp	short .bis
.s1out:
	mov	[cs:r3b],ax
.s:
	inc	ax							; s: in?
	cmp	ax,[cs:r3a]
	jae	.bis						; (a: known in)
	call	r3probe
	jne	.sout
	mov	[cs:r3a],ax
	jmp	short .bis
.sout:
	mov	[cs:r3b],ax
.bis:
	mov	ax,[cs:r3a]
	mov	dx,ax
	sub	dx,[cs:r3b]
	cmp	dx,1
	jbe	.done						; a = b+1: a is the start
	shr	dx,1
	sub	ax,dx
	call	r3probe
	jne	.bout
	mov	[cs:r3a],ax
	jmp	short .bis
.bout:
	mov	[cs:r3b],ax
	jmp	short .bis
.done:
	ret

;----------------------------------------------------------------------------
; R6E: r6edoor, the edge walk for a door. R2 cast lo+R2N after an untainted
; door lo (a span); that cast usually lands past the door, on its frame or the wall beside it, and
; the splits then look for the boundary. Here the end of lo's door face is predicted as r3pred
; predicts a wall's: the last column, lo .. r3last, whose ray (as if nothing were in the way)
; crosses the door's plane inside the door: P half a tile beyond the wall's (the DDA's half step,
; to a 2^-16 tile), the bound the tile's far edge, or Y + doorposition when the walk goes to lower
; intercepts (the door covers its tile's fractions doorposition .. FFFFh). Only the next cast
; changes: a door fill is still R2G's, between two casts on one door face.
; Out: AX. Uses AX BX CX DX SI DI BP ES (r3face's stores: none that a door's fill reads)
;----------------------------------------------------------------------------
r6edoor:
	mov	ax,[cs:r2lo]
	mov	cx,[cs:r2loface]
	call	r3face						; BP = k, DI = xp; r3base, r3Y, r3smask, r3nmask, r3K
	add	di,8000h
	adc	bp,0						; P at the door's plane
	mov	bx,[cs:r2loface]
	and	bx,0fffh
	mov	bl,[_tilemap+bx]
	and	bx,7fh						; the door
	shl	bx,1
	mov	cx,[_doorposition+bx]
	mov	ax,[cs:r3base]
	mov	dx,[cs:r3base+2]
	sub	dx,[cs:r3Y]					; DX:AX = D = base - (Y<<16)
	cmp	word [cs:r3nmask],0
	jne	.sneg
	neg	dx
	neg	ax
	sbb	dx,0						; s = +1: -D
	cmp	word [cs:r3smask],0
	je	.dp
	inc	dx							; S: 2^16 - D (the tile's far edge)
	jmp	short .x
.dp:
	add	ax,cx
	adc	dx,0						; down to Y + doorposition: -D + dp
	jmp	short .x
.sneg:
	cmp	word [cs:r3smask],0
	je	.sn0
	add	ax,1
	adc	dx,0
	sub	ax,cx
	sbb	dx,0						; s = -1, S: down to Y + doorposition: D + 1 - dp
	jmp	short .x
.sn0:
	sub	ax,0ffffh
	sbb	dx,0						; s = -1: D - 0FFFFh (the tile's far edge)
.x:
	mov	si,[cs:r3K]
	mov	bx,SEG _finetangent
	mov	es,bx
	cmp	word [cs:r3smask],0
	je	.s0
	jmp	r5tail1						; (returns to r3next)
.s0:
	jmp	r5tail0

r6fdoor:
	mov	dx,[cs:r2lodoor]
	or	dx,dx
	jz	.no
	mov	si,[cs:bx+REC_DOOR]
	or	si,si
	jz	.no
	xor	si,dx
	test	si,0fffh | DOOR_V
	jz	.one						; one door tile entered the same way
.no:
	stc
	ret
.one:
	dec	ax
	mov	[cs:r3last],ax				; the search ends at top-1 (r3last is r3next's, dead here)
	mov	cx,dx
	and	cx,0fffh					; the door tile
	mov	ax,[cs:r2loface]
	and	ax,3000h					; lo's quadrant
	or	cx,ax
	test	dx,DOOR_V
	jnz	.v
	or	cx,FACE_H					; a door across a row boundary: its plane is horizontal
.v:
	call	r3face						; BP = k, DI = xp; r3base, r3Y, r3smask, r3nmask, r3K
	add	di,8000h
	adc	bp,0						; P at the door's plane
	mov	ax,[cs:r3base]
	mov	dx,[cs:r3base+2]
	sub	dx,[cs:r3Y]					; DX:AX = D = base - (Y<<16)
	mov	bx,[cs:r3nmask]
	mov	cx,[cs:r3smask]
	test	byte [cs:r2lodoor+1],DOOR_BELOW>>8
	jnz	.below
	test	byte [cs:r2lodoor+1],DOOR_ABOVE>>8
	jnz	.above
;
; lo's crossing is in the tile: to the tile's far edge (r3pred's X)
;
	or	bx,bx
	jnz	.in1
	neg	dx
	neg	ax
	sbb	dx,0						; s = +1: -D
	jcxz	.go
	inc	dx							; S: 2^16 - D
	jmp	short .go
.in1:
	jcxz	.in10
	add	ax,1
	adc	dx,0						; s = -1, S: D + 1
	jmp	short .go
.in10:
	sub	ax,0ffffh
	sbb	dx,0						; s = -1: D - 0FFFFh
	jmp	short .go
;
; below the tile (lower intercepts): the walk goes up to its first value, Y<<16
;
.no2:
	stc
	ret
.below:
	cmp	bx,cx
	je	.no2						; (s = +1 needs S, s = -1 not S)
	or	bx,bx
	jnz	.b1
	neg	dx
	neg	ax
	sbb	dx,0						; s = +1, S: t < -D
	jmp	short .go
.b1:
	add	ax,1
	adc	dx,0						; s = -1: t >= D + 1
	jmp	short .go
;
; above the tile: the walk goes down to its last value, (Y+1)<<16 - 1
;
.above:
	cmp	bx,cx
	jne	.no2						; (s = +1 needs not S, s = -1 S)
	or	bx,bx
	jnz	.a1
	neg	dx
	neg	ax
	sbb	dx,0
	inc	dx							; s = +1: t >= 2^16 - D
	jmp	short .go
.a1:
	sub	ax,0ffffh
	sbb	dx,0						; s = -1, S: t < D - 0FFFFh
.go:
	mov	si,[cs:r3K]
	mov	bx,SEG _finetangent
	mov	es,bx
	call	.tail
	clc
	ret
.tail:
	cmp	word [cs:r3smask],0
	je	.t0
	jmp	r5tail1
.t0:
	jmp	r5tail0

;----------------------------------------------------------------------------
; emitlo: the record at CS:BX becomes lo (r2lo, r2loface); emit its column: the wall Hit* here
; when the column continues the last post's wall, else the C Hit* function
;----------------------------------------------------------------------------

emitlo:
	mov	ax,[cs:bx+REC_COL]
	mov	[cs:r2lo],ax
	mov	cx,[cs:bx+REC_DOOR]
	mov	[cs:r2lodoor],cx
	mov	cx,[cs:bx+REC_FACE]
	mov	[cs:r2loface],cx
;
; R5B: lo's intercept and kind are not copied. The kind is read where it is needed from a record
; that holds it: r3next runs when the stack is empty, so lo's record is the stack's bottom; a fill
; is between lo and top on one untainted face, so top's kind is lo's (fillgap copies it). Only
; R2F's plane split read lo's intercept (R3A reaches it 0 times a frame on demo 0): it halves.
;
	mov	si,ax
	shl	si,1						; SI = 2 * the column (ScalePost keeps it)
	mov	dl,[cs:bx+REC_KIND]
	sub	ax,RAYPHASE
	test	al,RAYMASK
	jz	.drawn
	ret
.drawn:
	or	dl,dl
	jz	emitv
	dec	dl
	jnz	emitc
	jmp	emith

;
; emitv: HitVertWall for the record at BX (CX = its face, SI = 2 * column)
;
emitv:
	mov	di,cx
	and	di,0fffh
	shr	di,6						; DI = xtile
	cmp	word [_lastside],1
	jne	emitc
	cmp	di,[_lastintercept]
	jne	emitc
	mov	al,[cs:bx+REC_TILEHIT]
	xor	ah,ah
	cmp	ax,[_lasttilehit]
	jne	emitc
;
; in the same wall type as last time
;
	mov	ax,[cs:bx+REC_INT]			; yintercept
	shr	ax,4
	and	ax,0fc0h					; texture = (yintercept>>4)&0xfc0
	mov	dl,ch
	add	dl,10h
	test	dl,20h					; quadrants 1, 2: xtilestep == -1
	jz	.tex
	neg	ax
	add	ax,0fc0h					; texture = 0xfc0-texture
	inc	di							; xintercept += TILEGLOBAL
.tex:
	cmp	ax,[_postsource]
	jne	.new
	R2WIDEN	.new
	ret
.new:
	mov	[cs:t05tex],ax
	mov	cx,di
	mov	ax,[cs:bx+REC_INT]
	mov	dx,[cs:bx+REC_INT+2]
	call	chv
	jmp	emitpost

;
; emith: HitHorizWall for the record at BX (CX = its face, SI = 2 * column)
;
emith:
	mov	di,cx
	and	di,63						; DI = ytile
	cmp	word [_lastside],0
	jne	emitc
	cmp	di,[_lastintercept]
	jne	emitc
	mov	al,[cs:bx+REC_TILEHIT]
	xor	ah,ah
	cmp	ax,[_lasttilehit]
	jne	emitc
;
; in the same wall type as last time
;
	mov	ax,[cs:bx+REC_INT]			; xintercept
	shr	ax,4
	and	ax,0fc0h					; texture = (xintercept>>4)&0xfc0
	test	ch,20h					; quadrants 2, 3: ytilestep == 1
	jnz	.flip
	inc	di							; ytilestep == -1: yintercept += TILEGLOBAL
	jmp	short .tex
.flip:
	neg	ax
	add	ax,0fc0h					; texture = 0xfc0-texture
.tex:
	cmp	ax,[_postsource]
	jne	.new
	R2WIDEN	.new
	ret
.new:
	mov	[cs:t05tex],ax
	mov	cx,di
	mov	ax,[cs:bx+REC_INT]
	mov	dx,[cs:bx+REC_INT+2]
	call	chh
;
; emitpost: AX = the column's height, t05tex its texture, SI = 2 * the column: a new post on the
; same wall (Hit*'s "else" branch)
;
emitpost:
	mov	[_wallheight+si],ax
	R2GROUP							; (ScalePost below reads only the last post's column)
	call	_ScalePost					; near (T08): keeps SI BP
	mov	ax,[cs:t05tex]
	mov	[_postsource],ax
	mov	word [_postwidth],R2NEWW	; (LOWDETAIL: NEWPOSTW)
	mov	ax,si
	shr	ax,1
	mov	[_postx],ax
	ret

;
; emitc: the C Hit* function of the record at BX (CX = its face, SI = 2 * column), with the
; globals it reads set from the record
;
emitc:
	cmp	byte [cs:bx+REC_KIND],1
	jb	r4nwv						; R4B: a wall's new post here, not in C
	je	r4nwh
	mov	ax,si
	shr	ax,1
	mov	[_pixx],ax
	mov	di,cx
	shr	di,10
	and	di,0ch						; the quadrant * 4
	mov	ax,[cs:qsteps+di]
	mov	[_xtilestep],ax
	mov	ax,[cs:qsteps+di+2]
	mov	[_ytilestep],ax
	mov	al,[cs:bx+REC_TILEHIT]
	mov	[_tilehit],al
	mov	al,[cs:bx+REC_KIND]
	cmp	al,1
	ja	.door
	je	.h
	and	cx,0fffh
	shr	cx,6						; xtile
	mov	[_xtile],cx
	mov	word [_xintercept],0
	mov	[_xintercept+2],cx
	mov	ax,[cs:bx+REC_INT]
	mov	[_yintercept],ax
	mov	ax,[cs:bx+REC_INT+2]
	mov	[_yintercept+2],ax
	HITCALL	_HitVertWall
	ret
.h:
	and	cx,63						; ytile
	mov	[_ytile],cx
	mov	word [_yintercept],0
	mov	[_yintercept+2],cx
	mov	ax,[cs:bx+REC_INT]
	mov	[_xintercept],ax
	mov	ax,[cs:bx+REC_INT+2]
	mov	[_xintercept+2],ax
	HITCALL	_HitHorizWall
	ret
.door:
	mov	si,_xintercept				; REC_INT: xintercept for kinds 2 and 4, yintercept for 3 and 5
	mov	di,_yintercept
	test	al,1
	jz	.dh
	xchg	si,di
.dh:
	mov	dx,[cs:bx+REC_INT]
	mov	[si],dx
	mov	dx,[cs:bx+REC_INT+2]
	mov	[si+2],dx
	mov	dx,[cs:bx+REC_INT2]
	mov	[di],dx
	mov	dx,[cs:bx+REC_INT2+2]
	mov	[di+2],dx
	cmp	al,3
	ja	.pw
	je	.vd
	HITCALL	_HitHorizDoor
	ret
.vd:
	HITCALL	_HitVertDoor
	ret
.pw:
	cmp	al,4
	jne	.vpw
	HITCALL	_HitHorizPWall
	ret
.vpw:
	HITCALL	_HitVertPWall
	ret

;----------------------------------------------------------------------------
; R4B: HitVertWall / HitHorizWall's "new wall" branch in assembly. emitc is reached for a wall
; only when Hit*'s own test (lastside, lastintercept, lasttilehit) fails: from emitv / emith, and
; from a fill's first drawn column (r2hit, the same test in fillgap). The record at BX, CX = its
; face, SI = 2 * the column. The same texture, height (chv / chh, R2B's bits), the ScalePost of
; the last post, lastside, lastintercept, lasttilehit, postx, postwidth and postsource (the page
; of vertwall / horizwall[tilehit], or of the door side when bit 6 is set and the tile beyond the
; hit's side is a door) as the C function. The globals only the C functions read (pixx, xtile,
; ytile, the intercepts, the steps, tilehit) are not written.
;----------------------------------------------------------------------------
r4nwv:
	mov	di,cx
	and	di,0fffh
	shr	di,6						; DI = xtile
	mov	ax,[cs:bx+REC_INT]
	shr	ax,4
	and	ax,0fc0h					; texture = (yintercept>>4)&0xfc0
	add	ch,10h
	test	ch,20h					; quadrants 1, 2: xtilestep == -1
	mov	cx,di
	jz	.tex
	neg	ax
	add	ax,0fc0h					; texture = 0xfc0-texture
	inc	cx							; xintercept += TILEGLOBAL
.tex:
	push	ax						; the texture
	push	bx
	mov	ax,[cs:bx+REC_INT]
	mov	dx,[cs:bx+REC_INT+2]
	call	chv						; the height (keeps SI DI BP)
	mov	dx,1						; lastside: vertical
	jmp	short r4nw

r4nwh:
	mov	di,cx
	and	di,63						; DI = ytile
	mov	ax,[cs:bx+REC_INT]
	shr	ax,4
	and	ax,0fc0h					; texture = (xintercept>>4)&0xfc0
	test	ch,20h					; quadrants 2, 3: ytilestep == 1
	mov	cx,di
	jnz	.flip
	inc	cx							; ytilestep == -1: yintercept += TILEGLOBAL
	jmp	short .tex
.flip:
	neg	ax
	add	ax,0fc0h					; texture = 0xfc0-texture
.tex:
	push	ax
	push	bx
	mov	ax,[cs:bx+REC_INT]
	mov	dx,[cs:bx+REC_INT+2]
	call	chh
	xor	dx,dx						; lastside: horizontal
;
; AX = the height, DX = the new lastside, DI = lastintercept (X or Y); the stack: the record, the
; texture
;
r4nw:
	mov	[_wallheight+si],ax
	R2GROUP							; (ScalePost below reads only the last post's column)
	cmp	word [_lastside],-1
	je	.first						; the first post of the view: nothing to draw yet
	push	dx
	push	di
	call	_ScalePost					; near (T08): keeps SI BP
	pop	di
	pop	dx
.first:
	mov	[_lastside],dx
	mov	[_lastintercept],di
	mov	word [_lastintercept+2],0
	pop	bx							; the record
	mov	al,[cs:bx+REC_TILEHIT]
	xor	ah,ah
	mov	[_lasttilehit],ax
	mov	cx,si
	shr	cx,1
	mov	[_postx],cx
	mov	word [_postwidth],R2NEWW	; (LOWDETAIL: NEWPOSTW)
	test	al,40h
	jz	.plain
;
; bit 6: the side of a door frame when the tile beyond the hit's side is a door: tilemap
; [xtile-xtilestep][ytile] (vertical) / [xtile][ytile-ytilestep] (horizontal), from the hit's tile
;
	mov	cx,[cs:bx+REC_FACE]
	mov	bx,cx
	and	bx,0fffh					; the hit's tile (xspot / yspot)
	or	dx,dx
	jz	.sh
	add	ch,10h
	test	ch,20h					; quadrants 1, 2: xtilestep == -1
	jz	.sv
	add	bx,64
	jmp	short .st
.sv:
	sub	bx,64
	jmp	short .st
.sh:
	test	ch,20h					; quadrants 2, 3: ytilestep == 1
	jz	.sh1
	dec	bx
	jmp	short .st
.sh1:
	inc	bx
.st:
	test	byte [_tilemap+bx],80h
	jz	.nodoor
	mov	ax,[_PMSpriteStart]
	sub	ax,6						; DOORWALL+2 (horizontal)
	add	ax,dx						; DOORWALL+3 (vertical)
	jmp	short .page
.nodoor:
	and	al,0bfh						; tilehit & ~0x40
.plain:
	mov	bx,ax
	shl	bx,1
	or	dx,dx
	jz	.hw
	mov	ax,[_vertwall+bx]
	jmp	short .page
.hw:
	mov	ax,[_horizwall+bx]
.page:
	call	far PM_GetPage_				; AX = the page's segment (keeps BX CX DX SI DI BP)
	mov	[_postsource+2],ax
	pop	ax							; the texture
	mov	[_postsource],ax
	ret

	align	2
qsteps:		dw	1,-1, -1,-1, -1,1, 1,1	; per quadrant: xtilestep, ytilestep

;----------------------------------------------------------------------------
; chv / chh (R2B): CalcHeight for a wall column. chv: a vertical face, xintercept = CX<<16 (CX
; the tile edge, with HitVertWall's TILEGLOBAL), yintercept = DX:AX. chh: a horizontal face,
; yintercept = CX<<16, xintercept = DX:AX. The face's half of nx (FixedByFrac of the intercept
; that is constant on the face) is cached by its coordinate for the frame. AX = the height, the
; bits CalcHeight returns. Uses BX CX DX; keeps SI DI BP.
;----------------------------------------------------------------------------

; R3BVAR site, base, frac: DX:AX -= base; CX = frac's high word (the sign). R3B: immediates
; patched once a frame (site_b: sub ax,imm16 at +1, sbb dx,imm16 at +2+3; site_s: mov cx,imm16)
%macro R3BVAR 3
..@%1_b:
	sub	ax,strict word 0
%%b2:
	sbb	dx,strict word 0
..@%1_s:
	mov	cx,strict word 0
%%end:
	times	(%%b2-..@%1_b)-3 db 0
	times	3-(%%b2-..@%1_b) db 0
	times	(..@%1_s-%%b2)-4 db 0
	times	4-(..@%1_s-%%b2) db 0
	times	(%%end-..@%1_s)-3 db 0
	times	3-(%%end-..@%1_s) db 0
%endmacro

; chhd / chvd (R2G): chh / chv for a door: the constant intercept is (CX<<16)+8000h (the door
; plane, mid-tile), cached apart
chhd:
	cmp	cx,[cs:gydtag]
	jne	.newy
.y:
	R3BVAR	r3bhd, _viewx, _viewcos		; gx; CX = viewcos's sign word
	FBF	[_viewcos]					; gxt
	mov	bx,ax
	mov	cx,dx
	sub	bx,[cs:gydt]
	sbb	cx,[cs:gydt+2]				; nx = gxt-gyt
	jmp	chdiv
.newy:
	push	dx
	push	ax
	mov	[cs:gydtag],cx
	mov	dx,cx
	mov	ax,8000h
	sub	ax,[_viewy]
	sbb	dx,[_viewy+2]				; gy
	mov	cx,[_viewsin+2]
	FBF	[_viewsin]					; gyt
	mov	[cs:gydt],ax
	mov	[cs:gydt+2],dx
	pop	ax
	pop	dx
	jmp	.y

chvd:
	cmp	cx,[cs:gxdtag]
	jne	.newx
.x:
	R3BVAR	r3bvd, _viewy, _viewsin		; gy; CX = viewsin's sign word
	FBF	[_viewsin]					; gyt
	mov	bx,[cs:gxdt]
	mov	cx,[cs:gxdt+2]
	sub	bx,ax
	sbb	cx,dx						; nx = gxt-gyt
	jmp	chdiv
.newx:
	push	dx
	push	ax
	mov	[cs:gxdtag],cx
	mov	dx,cx
	mov	ax,8000h
	sub	ax,[_viewx]
	sbb	dx,[_viewx+2]				; gx
	mov	cx,[_viewcos+2]
	FBF	[_viewcos]					; gxt
	mov	[cs:gxdt],ax
	mov	[cs:gxdt+2],dx
	pop	ax
	pop	dx
	jmp	.x

chh:
	cmp	cx,[cs:gytag]
	jne	.newy
.y:
	R3BVAR	r3bh, _viewx, _viewcos		; gx; CX = viewcos's sign word
	FBF	[_viewcos]					; gxt
	mov	bx,ax
	mov	cx,dx
	sub	bx,[cs:gyt]
	sbb	cx,[cs:gyt+2]				; nx = gxt-gyt
	jmp	chdiv
.newy:
	push	dx
	push	ax
	mov	[cs:gytag],cx
	mov	dx,cx
	xor	ax,ax
	sub	ax,[_viewy]
	sbb	dx,[_viewy+2]				; gy
	mov	cx,[_viewsin+2]
	FBF	[_viewsin]					; gyt
	mov	[cs:gyt],ax
	mov	[cs:gyt+2],dx
	pop	ax
	pop	dx
	jmp	.y

chv.newx:
	push	dx
	push	ax
	mov	[cs:gxtag],cx
	mov	dx,cx
	xor	ax,ax
	sub	ax,[_viewx]
	sbb	dx,[_viewx+2]				; gx
	mov	cx,[_viewcos+2]
	FBF	[_viewcos]					; gxt
	mov	[cs:gxt],ax
	mov	[cs:gxt+2],dx
	pop	ax
	pop	dx
	jmp	chv.x

chv:
	cmp	cx,[cs:gxtag]
	jne	.newx
.x:
	R3BVAR	r3bv, _viewy, _viewsin		; gy; CX = viewsin's sign word
	FBF	[_viewsin]					; gyt
	mov	bx,[cs:gxt]
	mov	cx,[cs:gxt+2]
	sub	bx,ax
	sbb	cx,dx						; nx = gxt-gyt (on into chdiv)

; CX:BX = nx: the clamp and the divide (T06CalcHeight's)
chdiv:
..@r3bmd2:
	cmp	cx,strict word 0			; patched: mindist's high word (if (nx<mindist), signed)
	jg	.ok
	jl	.min
..@r3bmd0:
	cmp	bx,strict word 0			; patched: its low word
	jae	.ok
.min:
	mov	bx,[_mindist]
	mov	cx,[_mindist+2]
.ok:
	mov	bl,bh
	mov	bh,cl						; bx = the word at nx+1
..@r3bhn0:
	mov	ax,strict word 0			; patched: heightnumerator
..@r3bhn2:
	mov	dx,strict word 0
..@r3bhnend:
	idiv	bx
	ret
	times	(..@r3bmd0-..@r3bmd2)-8 db 0		; cmp cx,imm16 (imm at +2) + jg + jl
	times	8-(..@r3bmd0-..@r3bmd2) db 0
	times	(..@r3bhn2-..@r3bhn0)-3 db 0		; mov ax,imm16 / mov dx,imm16 (imm at +1)
	times	3-(..@r3bhn2-..@r3bhn0) db 0
	times	(..@r3bhnend-..@r3bhn2)-3 db 0
	times	3-(..@r3bhnend-..@r3bhn2) db 0

%macro R6CHDIV 1
%1 %+ _md2:
	cmp	cx,strict word 0			; patched: mindist's high word (if (nx<mindist), signed)
	jg	%%ok
	jl	%%min
%1 %+ _md0:
	cmp	bx,strict word 0			; patched: its low word
	jae	%%ok
%%min:
	mov	bx,[_mindist]
	mov	cx,[_mindist+2]
%%ok:
	mov	bl,bh
	mov	bh,cl						; bx = the word at nx+1
%1 %+ _hn0:
	mov	ax,strict word 0			; patched: heightnumerator
%1 %+ _hn2:
	mov	dx,strict word 0
%%hnend:
	idiv	bx
	times	(%1 %+ _md0-%1 %+ _md2)-8 db 0		; cmp cx,imm16 (imm at +2) + jg + jl
	times	8-(%1 %+ _md0-%1 %+ _md2) db 0
	times	(%%min-%1 %+ _md0)-6 db 0			; cmp bx,imm16 (imm at +2) + jae
	times	6-(%%min-%1 %+ _md0) db 0
	times	(%1 %+ _hn2-%1 %+ _hn0)-3 db 0		; mov ax,imm16 / mov dx,imm16 (imm at +1)
	times	3-(%1 %+ _hn2-%1 %+ _hn0) db 0
	times	(%%hnend-%1 %+ _hn2)-3 db 0
	times	3-(%%hnend-%1 %+ _hn2) db 0
%endmacro

; r6cpatch (AsmRefresh, once a frame): AX BX CX SI
r6cpatch:
	mov	ax,[_mindist]
	cmp	ax,[cs:r6cval]
	jne	.patch
	mov	ax,[_mindist+2]
	cmp	ax,[cs:r6cval+2]
	jne	.patch
	mov	ax,[_heightnumerator]
	cmp	ax,[cs:r6cval+4]
	jne	.patch
	mov	ax,[_heightnumerator+2]
	cmp	ax,[cs:r6cval+6]
	jne	.patch
	ret
.patch:
	mov	si,r6csites
	mov	cx,R6CN
.site:
	mov	bx,[cs:si]
	mov	ax,[_mindist+2]
	mov	[cs:bx],ax
	mov	bx,[cs:si+2]
	mov	ax,[_mindist]
	mov	[cs:bx],ax
	mov	bx,[cs:si+4]
	mov	ax,[_heightnumerator]
	mov	[cs:bx],ax
	mov	bx,[cs:si+6]
	mov	ax,[_heightnumerator+2]
	mov	[cs:bx],ax
	add	si,8
	loop	.site
	mov	ax,[_mindist]
	mov	[cs:r6cval],ax
	mov	ax,[_mindist+2]
	mov	[cs:r6cval+2],ax
	mov	ax,[_heightnumerator]
	mov	[cs:r6cval+4],ax
	mov	ax,[_heightnumerator+2]
	mov	[cs:r6cval+6],ax
	ret

	align	2
r6cval:		dw	0, 0, 0, 0			; the values the copies hold: mindist, heightnumerator (none yet)
; per copy: mindist's high word, its low word, heightnumerator's low word, its high word
%macro R6CSITE 1
	dw	%1 %+ _md2+2, %1 %+ _md0+2, %1 %+ _hn0+1, %1 %+ _hn2+1
%endmacro
r6csites:
	R6CSITE	fill_v0
	R6CSITE	fill_v1
	R6CSITE	fill_v2
	R6CSITE	fill_v3
	R6CSITE	fill_h0
	R6CSITE	fill_h1
	R6CSITE	fill_h2
	R6CSITE	fill_h3
	R6CSITE	fill_pv0
	R6CSITE	fill_pv1
	R6CSITE	fill_pv2
	R6CSITE	fill_pv3
	R6CSITE	fill_ph0
	R6CSITE	fill_ph1
	R6CSITE	fill_ph2
	R6CSITE	fill_ph3
R6CN		equ	16

;----------------------------------------------------------------------------
; fillgap: fill columns r2lo+1 .. AX-1 on lo's face (r2loface), without a DDA (T05's)
;----------------------------------------------------------------------------

fillgap:
	mov	dl,[cs:bx+REC_KIND]			; R5B: top's kind is lo's (one untainted face)
	mov	[cs:r2lokind],dl
;
; the drawn columns of the gap: the first is f = lo+1 + ((RAYPHASE-lo-1) & RAYMASK), then every
; RAYSTEP; none before AX: nothing to do. The loop advances SI by RAYSTEP first: it starts at f-RAYSTEP
;
	mov	dx,[cs:r2lo]
	mov	cx,RAYPHASE-1
	sub	cx,dx						; RAYPHASE-lo-1
	and	cx,RAYMASK
	add	cx,dx
	inc	cx							; f
	cmp	cx,ax
	jb	.some
	ret								; no drawn column in the gap
.some:
	sub	cx,R2LSTEP
	shl	cx,1
	mov	[cs:r2fcol],cx
;
; r2hit: Hit* would not take its "same wall (door) as the last post" branch for lo's face, so the
; gap's first drawn column calls its Hit* function. The test is Hit*'s: a wall, lastside (1 for
; a vertical face, 0 for a horizontal one), lastintercept (the tile's X or Y) and lasttilehit;
; a door, lasttilehit only. tilehit is the tile's byte, as the DDA leaves it.
;
	mov	byte [cs:r2hit],1
	mov	bx,[cs:r2loface]
	and	bx,0fffh					; the tile
	mov	cl,[_tilemap+bx]
	xor	ch,ch
	cmp	cx,[_lasttilehit]
	jne	.hit
	mov	cl,[cs:r2lokind]
	cmp	cl,1
	ja	.sdoor						; a door: lasttilehit, and (STALEPOST) the post ends at f
	je	.hh
	shr	bx,6						; a vertical face: X
	cmp	word [_lastside],1
	jne	.hit
	jmp	short .hint
.hh:
	and	bx,63						; a horizontal face: Y
	cmp	word [_lastside],0
	jne	.hit
.hint:
	cmp	bx,[_lastintercept]			; (only ever xtile or ytile: the high word is 0)
	jne	.hit
	jmp	short .same
;
; STALEPOST: WL_DRAW.C's SAMEPOST for this shortcut. The door
; test is lasttilehit only, so the frame's first drawn column (column 1 at T74, which is never
; cast first: column 0 is) can meet the last frame's post, ending at viewwidth: widened, it was
; drawn into the right border. The shortcut needs the post to end at f, the gap's first drawn
; column (r2fcol = 2 * (f - RAYSTEP)), as it always does within a frame; else the column calls
; its C Hit* function, whose SAMEPOST has the same test.
;
.sdoor:
	mov	cx,[_postx]
	add	cx,[_postwidth]
	shl	cx,1
	sub	cx,2*R2LSTEP
	cmp	cx,[cs:r2fcol]
	jne	.hit
.same:
	mov	byte [cs:r2hit],0
.hit:
	shl	ax,1
	mov	[cs:r2end],ax
	mov	si,[cs:r2lo]
	shl	si,1
	mov	[cs:t05col2],si				; the loop advances it first
;
; R3C: lo's face is the wall face r3face set up last (the edge walk's prediction or face start):
; its variant, k, xp, plane and K are these
;
	mov	ax,[cs:r2loface]
	cmp	ax,[cs:r3fface]
	jne	.setup
	cmp	byte [cs:r2lokind],1
	ja	.setup
	mov	bx,[cs:r3var]
	mov	bp,[cs:r3k]
	mov	di,[cs:r3xp]
	mov	ax,[cs:r3plane]
	mov	[cs:r2plane],ax
	mov	ax,[cs:r4Ktab+bx]			; (R5A: r3pred does not store r3K; R4C's K of the variant)
	jmp	.patch
.setup:
;
; the variant: kind*4 + quadrant (q0: xs 1 ys -1, q1: -1 -1, q2: -1 1, q3: 1 1), from the face
;
	mov	ax,[cs:r2loface]
	mov	bx,ax
	shr	bx,11
	and	bx,0eh						; BX = 2 * the variant
	and	ax,0fffh					; the tile
	test	bl,8
	jz	.vert
;
; horizontal face at y = Y: k = (Y-focalty)*ys - 1, yp = ypartialup (ys 1) or ypartialdown;
; yintercept as HitHorizWall leaves it: Y<<16, + TILEGLOBAL when ys = -1
;
	and	ax,63
	mov	bp,ax
	mov	cx,bp						; the yintercept high word
	sub	bp,[_focalty]
	mov	di,[_ypartialup]
	cmp	bl,8+2*2
	jae	.hk							; quadrants 2, 3: ys = 1
	neg	bp
	mov	di,[_ypartialdown]
	inc	cx
.hk:
	dec	bp
	mov	[cs:r2plane],cx
	jmp	short .door
;
; vertical face at x = X: k = (X-focaltx)*xs - 1, xp = xpartialup (xs 1) or xpartialdown;
; xintercept as HitVertWall leaves it: X<<16, + TILEGLOBAL when xs = -1
;
.vert:
	shr	ax,6
	mov	bp,ax
	mov	cx,bp
	sub	bp,[_focaltx]
	mov	di,[_xpartialup]
	test	byte [cs:r2xneg+bx],1
	jz	.vk
	neg	bp
	mov	di,[_xpartialdown]
	inc	cx
.vk:
	dec	bp
	mov	[cs:r2plane],cx
.door:
;
; R2G: a door (kinds 2, 3): the same crossing (k, the partial) as a wall in its tile; the door
; plane's constant intercept is the tile's coordinate + 8000h, whichever way the ray goes; the
; texture is offset by its doorposition; the loops are the door variants (8 on)
;
	cmp	byte [cs:r2lokind],2
	jb	.k
	mov	ax,[cs:r2loface]
	and	ax,0fffh
	mov	cx,ax
	shr	cx,6						; X
	test	bl,8
	jz	.dv
	mov	cx,ax
	and	cx,63						; Y
.dv:
	mov	[cs:r2plane],cx
	push	bx
	mov	bx,ax
	mov	bl,[_tilemap+bx]
	and	bx,7fh						; the door number
	shl	bx,1
	mov	ax,[_doorposition+bx]
	mov	[cs:r2dpos],ax
	pop	bx
	add	bx,16						; the door variants
;
; K: idx4(x) = S*4*pixelangle[x] + K is 4 * the column's finetangent index, from the angle of
; column lo+1 normalised as pixxloop normalises it (the whole gap is in one quadrant)
;
.k:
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
.patch:
	cmp	byte [cs:r5pflag],0
	je	.r5np
	call	r5pset						; R5P: a plane fill: the plane variants (16..23)
	add	bx,32
.r5np:
	mov	cx,bx
	mov	bx,[cs:t05Ktab+bx]			; the variant's loop: patch its finetangent offset
	mov	[cs:bx],ax
	mov	bx,cx
	mov	bx,[cs:t05Ntab+bx]			; and its end
	mov	ax,[cs:r2end]
	mov	[cs:bx],ax
	mov	bx,cx
	mov	ax,SEG _finetangent
	mov	es,ax
	mov	si,[cs:r2fcol]				; the loop's first column is f
;
; R4A: a wall variant's CalcHeight takes the face's half of nx (gxt for a vertical face, gyt for a
; horizontal one: R2B's cache, by the plane) as immediates; patch them when the variant's code
; holds another plane's (r4tag, reset every frame). Uses AX CX DX.
;
	cmp	bl,16
	jb	.r4w
	cmp	bl,32
	jb	.r4go						; a door (16..30; the plane variants 32.. are walls)
.r4w:
	mov	cx,[cs:r2plane]
	cmp	cx,[cs:r4tag+bx]
	je	.r4go
	mov	[cs:r4tag+bx],cx
	push	bx
	test	bl,8
	jnz	.r4h
	cmp	cx,[cs:gxtag]
	je	.r4v
	call	r3dgx						; (uses BX CX)
.r4v:
	mov	ax,[cs:gxt]
	mov	dx,[cs:gxt+2]
	jmp	short .r4p
.r4h:
	cmp	cx,[cs:gytag]
	je	.r4hy
	call	r3dgy
.r4hy:
	mov	ax,[cs:gyt]
	mov	dx,[cs:gyt+2]
.r4p:
	pop	bx
	mov	cx,bx
	mov	bx,[cs:r4Gtab+bx]			; the variant's mov bx,imm16 / mov cx,imm16
	mov	[cs:bx+1],ax
	mov	[cs:bx+4],dx
	mov	bx,cx
.r4go:
	jmp	[cs:t05Etab+bx]

; per variant: S (1 = the index runs against the angle), C, the loop; r2xneg: xs = -1
t05Stab:	dw	0, 1, 0, 1,  1, 0, 1, 0
			dw	0, 1, 0, 1,  1, 0, 1, 0		; (doors: the same)
t05Ctab:	dw	0, DEG180-1, -DEG180, DEG360-1,  DEG90-1, -DEG90, DEG270-1, -DEG270
			dw	0, DEG180-1, -DEG180, DEG360-1,  DEG90-1, -DEG90, DEG270-1, -DEG270
t05Etab:	dw	fill_v0, fill_v1, fill_v2, fill_v3, fill_h0, fill_h1, fill_h2, fill_h3
			dw	fill_vd0, fill_vd1, fill_vd2, fill_vd3, fill_hd0, fill_hd1, fill_hd2, fill_hd3
			dw	fill_pv0, fill_pv1, fill_pv2, fill_pv3, fill_ph0, fill_ph1, fill_ph2, fill_ph3
r2xneg:		dw	0, 1, 1, 0
t05Ktab:	dw	fill_v0_k+2, fill_v1_k+2, fill_v2_k+2, fill_v3_k+2, fill_h0_k+2, fill_h1_k+2, fill_h2_k+2, fill_h3_k+2
			dw	fill_vd0_k+2, fill_vd1_k+2, fill_vd2_k+2, fill_vd3_k+2, fill_hd0_k+2, fill_hd1_k+2, fill_hd2_k+2, fill_hd3_k+2
			dw	fill_pv0_k+2, fill_pv1_k+2, fill_pv2_k+2, fill_pv3_k+2, fill_ph0_k+2, fill_ph1_k+2, fill_ph2_k+2, fill_ph3_k+2
t05Ntab:	dw	fill_v0_n+2, fill_v1_n+2, fill_v2_n+2, fill_v3_n+2, fill_h0_n+2, fill_h1_n+2, fill_h2_n+2, fill_h3_n+2
			dw	fill_vd0_n+2, fill_vd1_n+2, fill_vd2_n+2, fill_vd3_n+2, fill_hd0_n+2, fill_hd1_n+2, fill_hd2_n+2, fill_hd3_n+2
			dw	fill_pv0_n+2, fill_pv1_n+2, fill_pv2_n+2, fill_pv3_n+2, fill_ph0_n+2, fill_ph1_n+2, fill_ph2_n+2, fill_ph3_n+2
r4Gtab:		dw	fill_v0_g, fill_v1_g, fill_v2_g, fill_v3_g, fill_h0_g, fill_h1_g, fill_h2_g, fill_h3_g
			dw	0, 0, 0, 0, 0, 0, 0, 0		; (doors)
			dw	fill_pv0_g, fill_pv1_g, fill_pv2_g, fill_pv3_g, fill_ph0_g, fill_ph1_g, fill_ph2_g, fill_ph3_g
r4tag:		dw	0, 0, 0, 0, 0, 0, 0, 0		; per wall variant: the plane whose half its code holds
			dw	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0	; (doors; the plane variants)
r5Rtab:		dw	fill_pv0_r+2, fill_pv1_r+2, fill_pv2_r+2, fill_pv3_r+2, fill_ph0_r+2, fill_ph1_r+2, fill_ph2_r+2, fill_ph3_r+2
;
; r5pset (R5P, fillgap): BX = 2 * lo's variant: the plane fill's tile base (r5pbase: X*64 for a
; vertical face, Y for a horizontal one), the plane's tile coordinate (r5pX, Hit*'s lastintercept),
; and the variant's row 0FFFFh (no tile yet: its first column takes Hit*'s test). Keeps AX BX
;
r5pset:
	push	ax
	push	bx
	mov	ax,[cs:r2loface]
	and	ax,0fffh
	test	bl,8
	jnz	.h
	and	ax,0fc0h
	mov	[cs:r5pbase],ax
	shr	ax,6
	jmp	short .x
.h:
	and	ax,63
	mov	[cs:r5pbase],ax
.x:
	mov	[cs:r5pX],ax
	mov	bx,[cs:r5Rtab+bx]
	mov	word [cs:bx],0ffffh
	pop	bx
	pop	ax
	ret

;----------------------------------------------------------------------------
;----------------------------------------------------------------------------
; R3D: CalcHeight for a wall fill, from t. The fill's intercept is base + s*t (s the variant's
; step sign, base viewy for a vertical face, viewx for a horizontal one), so chv's gy (chh's gx)
; is s*t: FixedByFrac's sign tests and the subtraction of the base go, and the sign of its
; product, s * the sign of viewsin (viewcos), is known per variant and frame: AsmRefresh patches
; the sub/sbb or add/adc that applies it (..@r3dvp etc.). DX:AX = t (>= 0), CX = the plane (as
; chv/chh). The same bits as chv/chh: |gy| = t, the products truncate the magnitude as FBF
; does, and nx is gxt - gyt mod 2^32.
;----------------------------------------------------------------------------
; R3DINT vertical(0)/horizontal(1), negative step: CX:BX = t -> the intercept (base + s*t)
%macro R3DINT 2
%if %2
	neg	cx
	neg	bx
	sbb	cx,0
%endif
%if %1 == 0
	add	bx,[_viewy]
	adc	cx,[_viewy+2]
%else
	add	bx,[_viewx]
	adc	cx,[_viewx+2]
%endif
%endmacro

; R3DCH name, vertical(0)/horizontal(1), the patch site
%macro R3DCH 3
%1:
%if %2 == 0
	cmp	cx,[cs:gxtag]
	je	%%c
	call	r3dgx
%%c:
	mov	bx,dx
	mul	word [_viewsin]				; fraction*fraction
	mov	ax,bx
	mov	bx,dx
	mul	word [_viewsin]				; units*fraction
	add	ax,bx
	adc	dx,0						; |gyt|
	mov	bx,[cs:gxt]
	mov	cx,[cs:gxt+2]
..@%3:
	sub	bx,ax						; patched: sub/sbb or add/adc: nx = gxt - gyt
	sbb	cx,dx
	jmp	chdiv
%else
	cmp	cx,[cs:gytag]
	je	%%c
	call	r3dgy
%%c:
	mov	bx,dx
	mul	word [_viewcos]
	mov	ax,bx
	mov	bx,dx
	mul	word [_viewcos]
	add	ax,bx
	adc	dx,0						; |gxt|
	mov	bx,[cs:gyt]
	mov	cx,[cs:gyt+2]
..@%3:
	sub	bx,ax						; patched: sub/sbb or add/adc: gyt - gxt
	sbb	cx,dx
	neg	cx
	neg	bx
	sbb	cx,0						; nx = gxt - gyt
	jmp	chdiv
%endif
%endmacro

; r3dgx / r3dgy: CX = the plane: its half of nx into the cache (as chv.newx / chh.newy); keep AX DX
r3dgx:
	push	dx
	push	ax
	mov	[cs:gxtag],cx
	mov	dx,cx
	xor	ax,ax
	sub	ax,[_viewx]
	sbb	dx,[_viewx+2]				; gx
	mov	cx,[_viewcos+2]
	FBF	[_viewcos]					; gxt
	mov	[cs:gxt],ax
	mov	[cs:gxt+2],dx
	pop	ax
	pop	dx
	ret
r3dgy:
	push	dx
	push	ax
	mov	[cs:gytag],cx
	mov	dx,cx
	xor	ax,ax
	sub	ax,[_viewy]
	sbb	dx,[_viewy+2]				; gy
	mov	cx,[_viewsin+2]
	FBF	[_viewsin]					; gyt
	mov	[cs:gyt],ax
	mov	[cs:gyt+2],dx
	pop	ax
	pop	dx
	ret

;----------------------------------------------------------------------------
; FILLR (R2C): the fill loop of one variant, in registers. SI = 2 * the column (the loop advances
; it first), DI = xp, BP = k, ES = SEG finetangent; patched immediates: the finetangent offset
; (by fillgap), the base intercept (viewx/viewy, by AsmRefresh), the
; end (by fillgap). %1 label (%1_k, %1_b: the patch sites), %2 0 vertical / 1 horizontal face,
; %3 S<0, %4 the step is negative, %5 the texture is flipped.
;   t = hi*xp + hw(lo*xp) + k*lo + lo16(k*hi)<<16  (T05's closed form, the DDA's own sum)
;----------------------------------------------------------------------------
%macro FILLR 6
%assign R3DF 0
%assign R4AF 0
%assign R4DF 0
%if %6 == 0
%assign R3DF 1						; R3D: a wall variant keeps t for its CalcHeight
%assign R4AF 1						; R4A: and computes it in place
%assign R4DF 1						; R4D: the texture's sign and flip folded into B
%endif
%1:
	add	si,byte 2*R2LSTEP			; the next drawn column
%1 %+ _n:
	cmp	si,strict word 0			; patched: 2 * the end (exclusive)
	jb	%%col
	ret
%%col:
	mov	bx,[cs:r6pa4+si]		; R6D: 4 * pixelangle
%if %3
	neg	bx
%endif
%1 %+ _k:
	add	bx,strict word 0			; patched: idx4 = S*4*pixelangle + K
%%kend:
%if %6
;
; a door (R2G): the half step the DDA adds to reach the door plane ("xstep sar 1"), kept
;
	mov	dx,[es:bx+2]
	mov	ax,[es:bx]
%if %4
	neg	dx
	neg	ax
	sbb	dx,0
%endif
	sar	dx,1
	rcr	ax,1
	push	dx
	push	ax
%endif
	mov	cx,[es:bx+2]				; hi
	mov	bx,[es:bx]					; lo
	jcxz	%%h0						; |step| < 1: no hi products
	dec	cx
	jz	%%h1						; R5D: |step| in [1, 2): two products
	inc	cx
	mov	ax,cx
	mul	bp
	push	ax							; lo16(k*hi)
	mov	ax,cx
	mul	di							; hi*xp
	pop	cx
	add	cx,dx
	xchg	ax,bx					; bx = lo16(hi*xp), ax = lo
	push	ax
	mul	di							; hw(lo*xp)
	add	bx,dx
	adc	cx,0
	pop	ax
	mul	bp							; k*lo
	add	bx,ax
	adc	cx,dx
	jmp	short %%t
;
; R5D: hi = 1: k*hi = k and hi*xp = xp, so t = (k<<16) + xp + hw(lo*xp) + k*lo (mod 2^32), the
; same sum with two MUL
;
%%h1:
	mov	ax,bx
	mul	di							; hw(lo*xp)
	mov	cx,bp						; lo16(k*hi) = k
	add	dx,di						; + hi*xp = xp
	adc	cx,0
	mov	ax,bx
	mov	bx,dx
	mul	bp							; k*lo
	add	bx,ax
	adc	cx,dx
	jmp	short %%t
%%h0:
	mov	ax,bx
	mul	bp							; k*lo
	mov	cx,dx
	xchg	ax,bx					; bx = lo16(k*lo), ax = lo
	mul	di							; hw(lo*xp)
	add	bx,dx
	adc	cx,0
%%t:
%if R3DF
;
; R3D: CX:BX = t stays (CalcHeight takes it: the intercept less its base is +t or -t); the
; texture needs only the intercept's low word
;
;
; R4D: the step's sign and the texture flip in one instruction. With B the base's low word and I
; the intercept's: s = +1 I = B+t; s = -1 I = B-t; a flipped texture is 0fc0h-((I>>4)&0fc0h) =
; ((~I)>>4)&0fc0h, and ~(B+t) = ~B-t, ~(B-t) = t+~B. So AX = t+B (+, no flip), B-t (-, no flip),
; ~B-t (+, flip), t+~B (-, flip): the immediate is B or ~B (AsmRefresh), no neg, no flip after
;
%if %4 == %5
%1 %+ _b:
	lea	ax,[word bx+0]				; patched: B (s = +1) or ~B (s = -1, flipped), at +2
%else
%1 %+ _b:
	mov	ax,strict word 0			; patched: B (s = -1) or ~B (s = +1, flipped), at +1
	sub	ax,bx
%endif
%%bend:
%else
%if %4
	neg	cx
	neg	bx
	sbb	cx,0
%endif
%1 %+ _b:
	add	bx,strict word 0			; patched: viewy (vertical) / viewx (horizontal)
	adc	cx,strict word 0
%%bend:
%if %6
	pop	ax
	add	bx,ax
	pop	ax
	adc	cx,ax						; the door plane's intercept
%endif
;
; HitVertWall / HitHorizWall (HitVertDoor / HitHorizDoor) on the same wall (door) as the last
; column
;
	mov	ax,bx
%if %6
	sub	ax,[cs:r2dpos]				; texture = ((intercept-doorposition)>>4)&0xfc0
%endif
%endif
	shr	ax,4
	and	ax,0fc0h					; texture = (intercept>>4)&0xfc0
%if %5 && R4DF == 0
	neg	ax
	add	ax,0fc0h					; texture = 0xfc0-texture
%endif
	cmp	byte [cs:r2hit],0
%if R4AF && R6CF
	jne	%%hitt						; (R6C: by a jump below, so that this one stays short)
%else
	jne	%%hit						; the post is not lo's face's: this column's Hit*
%endif
	cmp	ax,[_postsource]
	jne	%%new
	R2WIDEN	%%new
	jmp	%1
%if R4AF && R6CF
%%hitt:
	jmp	%%hit
%endif
%%new:
%if R4AF
;
; R4A: CalcHeight here: |gyt| (|gxt|) = |t| times the fraction (a frame immediate), the face's
; other half (gxt / gyt) a fill immediate (fillgap), the sign of the product a frame patch (as
; R3D's chvp .. chhn), then chdiv. The texture waits on the stack.
;
	push	ax							; the texture
	mov	ax,bx
%1 %+ _f:
	mov	bx,strict word 0			; patched per frame: viewsin's (V) / viewcos's (H) fraction
%%fend:
	mul	bx							; fraction*fraction
	mov	ax,cx
	mov	cx,dx
	mul	bx							; units*fraction
	add	ax,cx
	adc	dx,0						; DX:AX = |t * fraction| (FixedByFrac's magnitude)
%1 %+ _g:
	mov	bx,strict word 0			; patched per fill: the face's half of nx (gxt / gyt)
%%g2:
	mov	cx,strict word 0
%1 %+ _s:
	sub	bx,ax						; patched per frame: sub/sbb or add/adc
%%s2:
	sbb	cx,dx
%%send:
%if %2
	neg	cx
	neg	bx
	sbb	cx,0						; nx = gxt - gyt
%endif
	R6CHDIV	%1						; R6C: chdiv in place
%else
	mov	[cs:t05tex],ax
	mov	ax,bx
	mov	dx,cx
	mov	cx,[cs:r2plane]
%if %6
%if %2 == 0
	call	chvd
%else
	call	chhd
%endif
%elif R3DF
%if %2 == 0 && %4 == 0
	call	chvp						; R3D: DX:AX = t
%elif %2 == 0
	call	chvn
%elif %4 == 0
	call	chhp
%else
	call	chhn
%endif
%else
%if %2 == 0
	call	chv
%else
	call	chh
%endif
%endif
%endif	; R4AF
	mov	[_wallheight+si],ax
	R2GROUP							; (ScalePost below reads only the last post's column)
	push	di
	call	_ScalePost					; near (T08): keeps SI BP
	pop	di
%if R4AF
	pop	ax							; the texture
%else
	mov	ax,[cs:t05tex]
%endif
	mov	[_postsource],ax
	mov	word [_postwidth],R2NEWW	; (LOWDETAIL: NEWPOSTW)
	mov	ax,si
	shr	ax,1
	mov	[_postx],ax
	mov	ax,SEG _finetangent			; ScalePost changed ES
	mov	es,ax
	jmp	%1
;
; T74: the gap's first drawn column when the post is not lo's face's: its Hit*
; function through emitc, from a record of lo's face (kind, tilehit) with this column's
; intercept along the face (CX:BX) and, for a door, the door plane's (its tile coordinate
; + 8000h), as the DDA leaves them; HITCALL copies the height to the group
;
%%hit:
%if R3DF
	R3DINT	%2, %4						; R3D: CX:BX = the intercept
%endif
	mov	byte [cs:r2hit],0
	push	si
	push	di
	push	bp
	mov	[cs:r2hrec+REC_INT],bx
	mov	[cs:r2hrec+REC_INT+2],cx
%if %6
	mov	word [cs:r2hrec+REC_INT2],8000h
	mov	ax,[cs:r2plane]
	mov	[cs:r2hrec+REC_INT2+2],ax
%endif
	mov	cx,[cs:r2loface]
	mov	bx,cx
	and	bx,0fffh
	mov	al,[_tilemap+bx]
	mov	[cs:r2hrec+REC_TILEHIT],al
	mov	al,[cs:r2lokind]
	mov	[cs:r2hrec+REC_KIND],al
	mov	[cs:r2hrec+REC_FACE],cx		; (R4B's new wall reads the face of a door frame's side)
	mov	bx,r2hrec
	call	emitc
	pop	bp
	pop	di
	pop	si
	mov	ax,SEG _finetangent			; (the Hit* function and ScalePost change ES)
	mov	es,ax
	jmp	%1
	; the patched immediates: cmp si,imm16 (imm at +2 from %1_n), add bx,imm16 (imm at +2), add bx /
	; adc cx,imm16 (imms at +2, +6)
	times	(%%col-(%1 %+ _n))-7 db 0
	times	7-(%%col-(%1 %+ _n)) db 0
	times	(%%kend-(%1 %+ _k))-4 db 0
	times	4-(%%kend-(%1 %+ _k)) db 0
%if R4DF
%if %4 == %5
	times	(%%bend-(%1 %+ _b))-4 db 0		; (R4D: lea ax,[bx+disp16], the disp at +2)
	times	4-(%%bend-(%1 %+ _b)) db 0
%else
	times	(%%bend-(%1 %+ _b))-5 db 0		; (R4D: mov ax,imm16 (at +1) / sub ax,bx)
	times	5-(%%bend-(%1 %+ _b)) db 0
%endif
%else
	times	(%%bend-(%1 %+ _b))-8 db 0
	times	8-(%%bend-(%1 %+ _b)) db 0
%endif
%if R4AF
	; R4A's sites: mov bx,imm16 (imm at +1); mov bx / mov cx,imm16 (imms at +1, +4); the sub/sbb
	; opcodes at +0 and +2 (2-byte reg,reg forms)
	times	(%%fend-(%1 %+ _f))-3 db 0
	times	3-(%%fend-(%1 %+ _f)) db 0
	times	(%%g2-(%1 %+ _g))-3 db 0
	times	3-(%%g2-(%1 %+ _g)) db 0
	times	((%1 %+ _s)-%%g2)-3 db 0
	times	3-((%1 %+ _s)-%%g2) db 0
	times	(%%s2-(%1 %+ _s))-2 db 0
	times	2-(%%s2-(%1 %+ _s)) db 0
	times	(%%send-%%s2)-2 db 0
	times	2-(%%send-%%s2) db 0
%endif
%endmacro

	FILLR	fill_v0, 0, 0, 1, 0, 0
	FILLR	fill_v1, 0, 1, 1, 1, 0
	FILLR	fill_v2, 0, 0, 0, 1, 0
	FILLR	fill_v3, 0, 1, 0, 0, 0
	FILLR	fill_h0, 1, 1, 0, 0, 0
	FILLR	fill_h1, 1, 0, 1, 0, 0
	FILLR	fill_h2, 1, 1, 1, 1, 0
	FILLR	fill_h3, 1, 0, 0, 1, 0
	; the doors: no texture flip (HitVertDoor / HitHorizDoor)
	FILLR	fill_vd0, 0, 0, 1, 0, 1
	FILLR	fill_vd1, 0, 1, 1, 0, 1
	FILLR	fill_vd2, 0, 0, 0, 0, 1
	FILLR	fill_vd3, 0, 1, 0, 0, 1
	FILLR	fill_hd0, 1, 1, 0, 0, 1
	FILLR	fill_hd1, 1, 0, 1, 0, 1
	FILLR	fill_hd2, 1, 1, 1, 0, 1
	FILLR	fill_hd3, 1, 0, 0, 0, 1

%macro FILLP 5
%1:
	add	si,byte 2*R2LSTEP			; the next drawn column
%1 %+ _n:
	cmp	si,strict word 0			; patched: 2 * the end (exclusive)
	jb	%%col
	ret
%%col:
	mov	bx,[cs:r6pa4+si]		; R6D: 4 * pixelangle
%if %3
	neg	bx
%endif
%1 %+ _k:
	add	bx,strict word 0			; patched: idx4 = S*4*pixelangle + K
%%kend:
	mov	cx,[es:bx+2]				; hi
	mov	bx,[es:bx]					; lo
	jcxz	%%h0						; |step| < 1: no hi products
	dec	cx
	jz	%%h1						; R5D: |step| in [1, 2): two products
	inc	cx
	mov	ax,cx
	mul	bp
	push	ax							; lo16(k*hi)
	mov	ax,cx
	mul	di							; hi*xp
	pop	cx
	add	cx,dx
	xchg	ax,bx					; bx = lo16(hi*xp), ax = lo
	push	ax
	mul	di							; hw(lo*xp)
	add	bx,dx
	adc	cx,0
	pop	ax
	mul	bp							; k*lo
	add	bx,ax
	adc	cx,dx
	jmp	short %%t
%%h1:
	mov	ax,bx
	mul	di							; hw(lo*xp)
	mov	cx,bp						; lo16(k*hi) = k
	add	dx,di						; + hi*xp = xp
	adc	cx,0
	mov	ax,bx
	mov	bx,dx
	mul	bp							; k*lo
	add	bx,ax
	adc	cx,dx
	jmp	short %%t
%%h0:
	mov	ax,bx
	mul	bp							; k*lo
	mov	cx,dx
	xchg	ax,bx					; bx = lo16(k*lo), ax = lo
	mul	di							; hw(lo*xp)
	add	bx,dx
	adc	cx,0
%%t:
;
; the intercept in full, DX:AX = B + s*t; CX:BX = t stays
;
%if %4 == 0
	mov	ax,bx
%1 %+ _pl:
	add	ax,strict word 0			; patched per frame: B's low word
%%pl2:
	mov	dx,cx
%1 %+ _ph:
	adc	dx,strict word 0			; and its high word
%%phend:
%else
%1 %+ _pl:
	mov	ax,strict word 0			; patched per frame: B's low word
%%pl2:
	sub	ax,bx
%1 %+ _ph:
	mov	dx,strict word 0			; and its high word
%%phend:
	sbb	dx,cx
%endif
%1 %+ _r:
	cmp	dx,strict word 0			; patched: the tile (its coordinate along the plane) of the last column
%%rend:
	jne	%%tilet						; (R6C: by a jump below, so that this one stays short)
%%tex:
%if %5
	not	ax							; 0fc0h - ((I>>4)&0fc0h) = ((~I)>>4)&0fc0h
%endif
	shr	ax,4
	and	ax,0fc0h					; texture
	cmp	ax,[_postsource]
	jne	%%new
	R2WIDEN	%%new
	jmp	%1
%%tilet:
	jmp	%%tile
%%new:
	push	ax							; the texture
	mov	ax,bx
%1 %+ _f:
	mov	bx,strict word 0			; patched per frame: viewsin's (V) / viewcos's (H) fraction
%%fend:
	mul	bx							; fraction*fraction
	mov	ax,cx
	mov	cx,dx
	mul	bx							; units*fraction
	add	ax,cx
	adc	dx,0						; DX:AX = |t * fraction|
%1 %+ _g:
	mov	bx,strict word 0			; patched per fill: the face's half of nx (gxt / gyt)
%%g2:
	mov	cx,strict word 0
%1 %+ _s:
	sub	bx,ax						; patched per frame: sub/sbb or add/adc
%%s2:
	sbb	cx,dx
%%send:
%if %2
	neg	cx
	neg	bx
	sbb	cx,0						; nx = gxt - gyt
%endif
	R6CHDIV	%1						; R6C: chdiv in place
	mov	[_wallheight+si],ax
	R2GROUP							; (ScalePost below reads only the last post's column)
	push	di
	call	_ScalePost					; near (T08): keeps SI BP
	pop	di
	pop	ax							; the texture
	mov	[_postsource],ax
	mov	word [_postwidth],R2NEWW	; (LOWDETAIL: NEWPOSTW)
	mov	ax,si
	shr	ax,1
	mov	[_postx],ax
	mov	ax,SEG _finetangent			; ScalePost changed ES
	mov	es,ax
	jmp	%1
;
; another tile than the last column's (DX its coordinate along the plane, AX the intercept's low
; word): its face and tilehit, then Hit*'s test
;
%%tile:
	mov	[cs:(%1 %+ _r)+2],dx		; this column's tile
	push	bx
	mov	bx,dx
%if %2
	shl	bx,6						; a horizontal face: the spot is X*64 + Y
%endif
	add	bx,[cs:r5pbase]
	mov	dx,[cs:r2loface]
	and	dx,0f000h
	or	dx,bx
	mov	[cs:r5pface],dx				; the tile's face
	mov	dl,[_tilemap+bx]
	xor	dh,dh						; its tilehit
	pop	bx
	cmp	dx,[_lasttilehit]
	jne	%%pnew
%if %2
	cmp	word [_lastside],0			; (lastside: 0 horizontal)
%else
	cmp	word [_lastside],1			; (1 vertical)
%endif
	jne	%%pnew
	push	dx
	mov	dx,[cs:r5pX]
	cmp	dx,[_lastintercept]			; (only ever xtile or ytile: the high word is 0)
	pop	dx
	jne	%%pnew
	jmp	%%tex						; the same wall: Hit*'s same-wall branch goes on
%%pnew:
	mov	[cs:r5prec+REC_TILEHIT],dl
	mov	[cs:r5prec+REC_INT],ax
	mov	dx,[cs:(%1 %+ _r)+2]
	mov	[cs:r5prec+REC_INT+2],dx
	mov	cx,[cs:r5pface]
	mov	[cs:r5prec+REC_FACE],cx
	mov	byte [cs:r5prec+REC_KIND],%2
	push	si
	push	di
	push	bp
	mov	bx,r5prec
	call	emitc						; R4B: Hit*'s new-wall branch (CX = the face, SI = 2 * column)
	pop	bp
	pop	di
	pop	si
	mov	ax,SEG _finetangent			; (ScalePost and PM_GetPage change ES)
	mov	es,ax
	jmp	%1
	; the patched sites: cmp si,imm16 (+2), add bx,imm16 (+2), B: add ax / mov ax,imm16 (+1) and adc dx
	; (+2) / mov dx (+1), cmp dx,imm16 (+2), R4A's sites as FILLR's
	times	(%%col-(%1 %+ _n))-7 db 0
	times	7-(%%col-(%1 %+ _n)) db 0
	times	(%%kend-(%1 %+ _k))-4 db 0
	times	4-(%%kend-(%1 %+ _k)) db 0
	times	(%%pl2-(%1 %+ _pl))-3 db 0
	times	3-(%%pl2-(%1 %+ _pl)) db 0
%if %4 == 0
	times	(%%phend-(%1 %+ _ph))-4 db 0
	times	4-(%%phend-(%1 %+ _ph)) db 0
%else
	times	(%%phend-(%1 %+ _ph))-3 db 0
	times	3-(%%phend-(%1 %+ _ph)) db 0
%endif
	times	(%%rend-(%1 %+ _r))-4 db 0
	times	4-(%%rend-(%1 %+ _r)) db 0
	times	(%%fend-(%1 %+ _f))-3 db 0
	times	3-(%%fend-(%1 %+ _f)) db 0
	times	(%%g2-(%1 %+ _g))-3 db 0
	times	3-(%%g2-(%1 %+ _g)) db 0
	times	((%1 %+ _s)-%%g2)-3 db 0
	times	3-((%1 %+ _s)-%%g2) db 0
	times	(%%s2-(%1 %+ _s))-2 db 0
	times	2-(%%s2-(%1 %+ _s)) db 0
	times	(%%send-%%s2)-2 db 0
	times	2-(%%send-%%s2) db 0
%endmacro

	FILLP	fill_pv0, 0, 0, 1, 0
	FILLP	fill_pv1, 0, 1, 1, 1
	FILLP	fill_pv2, 0, 0, 0, 1
	FILLP	fill_pv3, 0, 1, 0, 0
	FILLP	fill_ph0, 1, 1, 0, 0
	FILLP	fill_ph1, 1, 0, 1, 0
	FILLP	fill_ph2, 1, 1, 1, 1
	FILLP	fill_ph3, 1, 0, 0, 1

;----------------------------------------------------------------------------

;----------------------------------------------------------------------------
;
; castray: T06's DDA for column AX, into the record at [cs:r2recp]: its face, kind, tilehit and
; intercepts (REC_*). The guards set t05taint (FACE_TAINT) for a ray that is not a fill end.
;
;----------------------------------------------------------------------------

castray:
;
; R5C: midangle (once a frame), the quadrant's bounds and its column code (by
; quadsetup) are immediates of the instructions below; the taint and the door are zeroed from AX.
; The quadrant state is these four sites
;
	mov	di,[cs:r2recp]
	mov	[cs:di+REC_COL],ax
	mov	bx,ax
	shl	bx,1
	xor	ax,ax
	mov	[cs:t05taint],ax
	mov	[cs:r2door],ax
	mov	ax,SEG _finetangent
	mov	es,ax
..@r5cma:
	mov	cx,strict word 0			; patched per frame: midangle
..@r5cma_end:
	add	cx,[_pixelangle+bx]		; angle of this pixel's ray
	jns	.nn
	add	cx,FINEANGLES				; -90 is the same as 270
	jmp	short .q
.nn:
	cmp	cx,FINEANGLES
	jb	.q
	sub	cx,FINEANGLES				; 360-449 is the same as 0-89
.q:
..@r5cqlo:
	cmp	cx,strict word 0			; patched by quadsetup: the quadrant's first angle
	jb	.newq
..@r5cqhi:
	cmp	cx,strict word 0			; and its end (0: no quadrant set up)
	jae	.newq
..@r5cjmp:
	jmp	strict near col_q0			; patched by quadsetup: the quadrant's COLQ
..@r5cjmp_end:
.newq:
	call	quadsetup
	jmp	short ..@r5cjmp
	times	(..@r5cma_end-..@r5cma)-3 db 0		; mov cx,imm16 (imm at +1)
	times	3-(..@r5cma_end-..@r5cma) db 0
	times	(..@r5cqhi-..@r5cqlo)-6 db 0		; cmp cx,imm16 (imm at +2) + jb rel8
	times	6-(..@r5cqhi-..@r5cqlo) db 0
	times	(..@r5cjmp-..@r5cqhi)-6 db 0
	times	6-(..@r5cjmp-..@r5cqhi) db 0
	times	(..@r5cjmp_end-..@r5cjmp)-3 db 0	; jmp rel16 (at +1)
	times	3-(..@r5cjmp_end-..@r5cjmp) db 0

;---------------------------------------------------------------------------
; quadsetup: CX = an angle (0..3599); set up its quadrant (T06's, plus the step guards'
; displacements, the steps for the hit guards and the face keys). Keeps CX.
;---------------------------------------------------------------------------
quadsetup:
	push	cx
	mov	ax,cx
	xor	dx,dx
	mov	bx,DEG90
	div	bx							; AX = quadrant 0..3
	mov	si,ax
	mul	bx
	mov	[cs:..@r5cqlo+2],ax
	add	ax,DEG90
	mov	[cs:..@r5cqhi+2],ax
	mov	ax,si
	shl	ax,12						; the face keys' quadrant bits
	mov	[cs:r2quad],ax
	mov	[cs:hitvert.face+2],ax
	or	ah,FACE_H>>8
	mov	[cs:hithoriz.face+2],ax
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
	mov	word [cs:..@r5cjmp+1],col_q3-(..@r5cjmp+3)
	mov	ax,1
	mov	bx,1
	mov	cx,[_xpartialup]
	mov	dx,[_ypartialup]
	jmp	short .set
;
; 0-89: xtilestep 1, ytilestep -1, xpartialup, ypartialdown
;
.q0:
	mov	word [cs:..@r5cjmp+1],col_q0-(..@r5cjmp+3)
	mov	ax,1
	mov	bx,-1
	mov	cx,[_xpartialup]
	mov	dx,[_ypartialdown]
	jmp	short .set
;
; 90-179: xtilestep -1, ytilestep -1, xpartialdown, ypartialdown
;
.q1:
	mov	word [cs:..@r5cjmp+1],col_q1-(..@r5cjmp+3)
	mov	ax,-1
	mov	bx,-1
	mov	cx,[_xpartialdown]
	mov	dx,[_ypartialdown]
	jmp	short .set
;
; 180-269: xtilestep -1, ytilestep 1, xpartialdown, ypartialup
;
.q2:
	mov	word [cs:..@r5cjmp+1],col_q2-(..@r5cjmp+3)
	mov	ax,-1
	mov	bx,1
	mov	cx,[_xpartialdown]
	mov	dx,[_ypartialup]
;
; AX = xtilestep, BX = ytilestep, CX = xpartial, DX = ypartial
;
.set:
	mov	[cs:c1xts],ax
	mov	[cs:c1yts],bx
	imul	di,si,10				; the quadrant's COLQ patch sites (r2qtab: xp yp xt xs yt)
	mov	si,[cs:r2qtab+di]
	mov	[cs:si],cx
	mov	si,[cs:r2qtab+di+2]
	mov	[cs:si],dx
	mov	dl,al
	neg	dl
	mov	[cs:guardh+2],dl			; lea di,[bx-xtilestep]: the current column
	mov	dl,bl
	neg	dl
	mov	[cs:guardv+2],dl			; lea si,[bp-ytilestep]: the current row
	mov	cx,[_focaltx]
	add	cx,ax
	mov	si,[cs:r2qtab+di+4]
	mov	[cs:si],cx					; xtile = focaltx+xtilestep
	shl	cx,6
	mov	si,[cs:r2qtab+di+6]
	mov	[cs:si],cx
	mov	cx,[_focalty]
	add	cx,bx
	mov	si,[cs:r2qtab+di+8]
	mov	[cs:si],cx					; ytile = focalty+ytilestep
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
%1 %+ _yp:
	mov	bp,strict word 0			; patched: ypartial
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
	mov	[cs:xstephi+2],di			; xstep: the immediates of the horizontal step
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
%1 %+ _xp:
	mov	bp,strict word 0			; patched: xpartial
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
	mov	[cs:ysteplo+1],si			; ystep: the immediates of the vertical step
	mov	[cs:ystephi+2],di
	add	ax,[_viewy]
	adc	dx,[_viewy+2]				; AX = yintercept low word, DX = yinttile
;
; the tiles
;
%1 %+ _xt:
	mov	bx,strict word 0			; patched: xtile (focaltx+xtilestep)
%1 %+ _xs:
	mov	si,strict word 0			; patched: xtile<<6
	add	si,dx						; xspot = (xtile<<6) + yinttile
%1 %+ _yt:
	mov	bp,strict word 0			; patched: ytile (focalty+ytilestep)
	mov	di,cx
	shl	di,6
	add	di,bp						; yspot = (xinttile<<6) + ytile
	jmp	vertcheck
%endmacro

	COLQ	col_q0, 0, 1, 1, -1			; 0-89:    xstep  ft[899-a], ystep -ft[a]
	COLQ	col_q1, DEG180-1, -1, -1, -1	; 90-179:  xstep -ft[a-900], ystep -ft[1799-a]
	COLQ	col_q2, DEG180, 1, -1, 1		; 180-269: xstep -ft[2699-a], ystep  ft[a-1800]
	COLQ	col_q3, DEG360-1, -1, 1, 1		; 270-359: xstep  ft[a-2700], ystep  ft[3599-a]

; R2E: each COLQ's patched immediates (mov reg,imm16: the imm at +1), per quadrant: xpartial,
; ypartial, xtile, xtile<<6, ytile
r2qtab:
%assign q 0
%rep 4
	dw	col_q %+ q %+ _xp+1, col_q %+ q %+ _yp+1, col_q %+ q %+ _xt+1, col_q %+ q %+ _xs+1, col_q %+ q %+ _yt+1
%assign q q+1
%endrep

;---------------------------------------------------------------------------
;
; trace along this angle until we hit a wall (T06's rotated loop, with T05's step guards; C1's)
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
ysteplo:
	add	ax,strict word 0			; yintercept += ystep (patched per cast)
ystephi:
	adc	dx,strict word 0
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
xstephi:
	adc	cx,strict word 0			; (patched per cast)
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
	times	(ystephi-ysteplo)-3 db 0		; add ax,imm16 (imm at +1), adc dx,imm16 / adc cx,imm16 (at +2)
	times	3-(ystephi-ysteplo) db 0
	times	(xtsop+1+3+4-ystephi)-4 db 0
	times	4-(xtsop+1+3+4-ystephi) db 0

taintv:
	mov	word [cs:t05taint],FACE_TAINT
	jmp	xtsop
tainth:
	mov	word [cs:t05taint],FACE_TAINT
	jmp	ytsop

;---------------------------------------------------------------------------
; hits: the record at [cs:r2recp] (REC_*); return to castray's caller
;---------------------------------------------------------------------------

	align	2
hitvert:							; AX yint low, DX yinttile, BX xtile, SI xspot
	test	byte [_tilemap+si],80h		; a door or push-wall tile? (the DDA may go on: DI is live)
	jnz	.door
	mov	di,[cs:r2recp]				; (a wall: yspot is dead)
	mov	[cs:di+REC_INT],ax
	mov	[cs:di+REC_INT+2],dx
	mov	al,byte [_tilemap+si]		; tilehit = *((byte *)tilemap+xspot);
	mov	[cs:di+REC_TILEHIT],al
	call	guard_hv
.face:
	lea	ax,[word si+0]		; patched: the quadrant's face bits (xspot = the tile)
.face_end:
	or	ax,[cs:t05taint]
	mov	[cs:di+REC_FACE],ax
	mov	byte [cs:di+REC_KIND],0
	mov	ax,[cs:r2door]
	mov	[cs:di+REC_DOOR],ax
	ret
.door:
	mov	[_yintercept],ax			; the door code reads it (T06: the low word lives in AX)
	mov	al,byte [_tilemap+si]
	mov	[_tilehit],al
	jmp	vertdoor

	align	2
hithoriz:							; CX xinttile, BP ytile, DI yspot; AX yint low
	mov	[_yintercept],ax			; the door code reads it
	mov	al,byte [_tilemap+di]		; tilehit = *((byte *)tilemap+yspot);
	or	al,al						; set flags
	js	.door						; (the DDA may go on: SI is live)
	mov	si,[cs:r2recp]				; (a wall: xspot is dead)
	mov	[cs:si+REC_TILEHIT],al
	call	guard_hh
	mov	ax,[_xintercept]
	mov	[cs:si+REC_INT],ax
	mov	[cs:si+REC_INT+2],cx
.face:
	lea	ax,[word di+0]		; patched: the quadrant's face bits | FACE_H (yspot = the tile)
.face_end:
	or	ax,[cs:t05taint]
	mov	[cs:si+REC_FACE],ax
	mov	byte [cs:si+REC_KIND],1
	mov	ax,[cs:r2door]
	mov	[cs:si+REC_DOOR],ax
	ret
.door:
	mov	[_tilehit],al
	jmp	horizdoor

	times	4-(hitvert.face_end-hitvert.face) db 0	; the face bits are a disp16 at +2 (4-byte lea)
	times	(hitvert.face_end-hitvert.face)-4 db 0
	times	4-(hithoriz.face_end-hithoriz.face) db 0
	times	(hithoriz.face_end-hithoriz.face)-4 db 0

; the hit guards (T05's guard_hv / guard_hh)
guard_hv:
	CONSIST_V
	BEYOND	cx,bx,c1xts					; the next row crossing is not before the face
	ret
guard_hh:
	CONSIST_H
	BEYOND	dx,bp,c1yts					; the next column crossing is not before the face
	ret

;===========================================================================
; doors and push-walls: T06's (the baseline's, AX reloaded on the way on), with T05's taint;
; a hit is recorded whole (both intercepts) by doorrec, for the C Hit* function
;===========================================================================

horizdoor:
	mov	[_xtile],bx					; save off live register variables
	mov	[_yintercept+2],dx

	test al,040h      				; both high bits set == pushable wall
	jnz	horizpushwall

	mov	bx,ax
	and	bx,7fh						; strip high bit
	shl	bx,1                        ; index into word width door table

	mov	ax,[XSTEPLO]
	mov	dx,[XSTEPHI]
	sar	dx,1
	rcr ax,1						; half a step gets to door position

	add	ax,[_xintercept]		; add half step to current intercept pos
	adc	dx,cx						; CX hold high word of xintercept

	cmp	cx,dx						; is it still in the same tile?
	je	hithmid
;
; midpoint is outside tile, so it hit the side of the wall before a door
;
	mov	ax,DOOR_SIG|DOOR_BELOW		; the half step landed below the door's column
	jg	hsig
	mov	ax,DOOR_SIG|DOOR_ABOVE
	jmp	hsig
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
	jae	.door
	mov	ax,DOOR_SIG					; in the tile, the door open beyond it
	jmp	hsig
.door:
;
; draw the door
;
	mov	[_xintercept],ax		; save pixel intercept position
	mov	[_xintercept+2],cx
	mov	bx,[_xtile]					; the DDA's registers, for the hit guards
	mov	dx,[_yintercept+2]			; (yinttile, saved by horizdoor)
	call	guard_hh
	mov	dx,di						; the face: the door tile (yspot), quadrant, side
	or	dx,[cs:r2quad]
	or	dh,FACE_H>>8
	or	dx,[cs:t05taint]

	mov	word [_yintercept],8000h		; intercept in middle of tile
	mov	[_yintercept+2],bp

	mov	al,2
	jmp	doorrec

horizpushwall:
	mov	word [cs:t05taint],FACE_TAINT	; a push-wall tile: never a fill end
	mov	ax,[XSTEPHI]			; multiply xstep by pwallmove (0-63)
	mul	word [_pwallpos]
	mov	bx,ax
	mov	ax,[XSTEPLO]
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

	mov	al,4
	jmp	doorrec

vertdoor:
	mov	[_xtile],bx					; save off live register variables
	mov	[_yintercept+2],dx

	test al,040h      				; both high bits set == pushable wall
	jnz	vertpushwall

	mov	bx,ax
	and	bx,7fh						; strip high bit
	shl	bx,1                        ; index into word width doorposition

	mov	ax,[YSTEPLO]
	mov	dx,[YSTEPHI]
	sar	dx,1
	rcr ax,1						; half a step gets to door position

	add	ax,[_yintercept]		; add half step to current intercept pos
	adc	dx,[_yintercept+2]

	cmp	[_yintercept+2],dx		; is it still in the same tile?
	je	hitvmid
	mov	ax,DOOR_SIG|DOOR_V|DOOR_BELOW	; the half step landed below the door's row
	jg	vsig
	mov	ax,DOOR_SIG|DOOR_V|DOOR_ABOVE
	jmp	vsig
continuevert:
	mov	bx,[_xtile]					; reload register variables
	mov	dx,[_yintercept+2]
	mov	ax,[_yintercept]				; T06
	jmp	passvert					; continue tracing
hitvmid:
	cmp	ax,[_doorposition+bx]		; position of leading edge of door
	jae	.door
	mov	ax,DOOR_SIG|DOOR_V			; in the tile, the door open beyond it
	jmp	vsig
.door:
	mov	[_yintercept],ax		; save pixel intercept position
	mov	bx,[_xtile]					; the DDA's registers, for the hit guards
	mov	dx,[_yintercept+2]			; (yinttile: the half step stayed in it)
	call	guard_hv
	mov	dx,si						; the face: the door tile (xspot), quadrant
	or	dx,[cs:r2quad]
	or	dx,[cs:t05taint]
	mov	word [_xintercept],8000h		; intercept in middle of tile
	mov	ax,[_xtile]
	mov	[_xintercept+2],ax

	mov	al,3
	jmp	doorrec

vertpushwall:
	mov	word [cs:t05taint],FACE_TAINT	; a push-wall tile: never a fill end
	mov	ax,[YSTEPHI]			; multiply ystep by pwallmove (0-63)
	mul	word [_pwallpos]
	mov	bx,ax
	mov	ax,[YSTEPLO]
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

	mov	al,5
;
; PWFIX: R2D put hsig and vsig between here and doorrec, so a vertical
; push-wall hit fell into hsig (a door signature, then the horizontal DDA on the vertical one's
; registers: a wild jump). Without R2D the fall-through to doorrec is right and stays.
;
	jmp	doorrec
;
; hsig / vsig (R2D): the ray passes the door tile at yspot DI (hsig: entered across a row
; boundary) or xspot SI (vsig: across a column boundary); AX = how (DOOR_*). Record the door,
; unless it is the ray's second, or the tile's sides are open (a ray between could then enter it
; from the side): those taint the ray, as T05 tainted every door.
;
hsig:
	or	ax,di
	cmp	byte [_tilemap+di-64],0		; the tiles left and right of the door
	je	.t
	cmp	byte [_tilemap+di+64],0
	je	.t
	cmp	word [cs:r2door],0
	jne	.t
	mov	[cs:r2door],ax
	jmp	continuehoriz
.t:
	mov	word [cs:t05taint],FACE_TAINT
	jmp	continuehoriz
vsig:
	or	ax,si
	cmp	byte [_tilemap+si-1],0		; the tiles above and below the door
	je	.t
	cmp	byte [_tilemap+si+1],0
	je	.t
	cmp	word [cs:r2door],0
	jne	.t
	mov	[cs:r2door],ax
	jmp	continuevert
.t:
	mov	word [cs:t05taint],FACE_TAINT
	jmp	continuevert

;
; doorrec: AL = the kind; the door / push-wall hit into the record, from the globals
;
doorrec:
	mov	di,[cs:r2recp]
	mov	[cs:di+REC_KIND],al
;
; R2G: a door's face is DX (from hithmid/hitvmid: the tile, the guards' taint); a push-wall is
; never a fill end. REC_INT is the intercept along the face (xintercept for the horizontal kinds
; 2 and 4, yintercept for 3 and 5), REC_INT2 the other.
;
	cmp	al,4
	jb	.face
	mov	dx,[cs:r2quad]
	or	dh,FACE_TAINT>>8
.face:
	mov	[cs:di+REC_FACE],dx
	mov	dx,[cs:r2door]
	mov	[cs:di+REC_DOOR],dx
	test	al,1
	mov	al,[_tilehit]
	mov	[cs:di+REC_TILEHIT],al
	jnz	.v
	mov	ax,[_xintercept]
	mov	[cs:di+REC_INT],ax
	mov	ax,[_xintercept+2]
	mov	[cs:di+REC_INT+2],ax
	mov	ax,[_yintercept]
	mov	[cs:di+REC_INT2],ax
	mov	ax,[_yintercept+2]
	mov	[cs:di+REC_INT2+2],ax
	ret
.v:
	mov	ax,[_yintercept]
	mov	[cs:di+REC_INT],ax
	mov	ax,[_yintercept+2]
	mov	[cs:di+REC_INT+2],ax
	mov	ax,[_xintercept]
	mov	[cs:di+REC_INT2],ax
	mov	ax,[_xintercept+2]
	mov	[cs:di+REC_INT2+2],ax
	ret

;===========================================================================
;
; T06CalcHeight: WL_DRAW.C's CalcHeight in registers (cdecl, returns AX; keeps SI DI BP), as in
; T06 and C1; near (WL_DRAW_TEXT). The C Hit* functions call it.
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
c1xts		dw	0			; the quadrant's xtilestep, ytilestep (the hit guards)
c1yts		dw	0
r2quad		dw	0			; the quadrant << 12 (doorrec's face)
r6paw		dw	0			; R6D: the viewwidth r6pa4 was made for (0: none yet)
r6pa4:		times 320 dw 0		; R6D: 4 * pixelangle[column] (MAXVIEWWIDTH, WL_DEF.H)
r2stack:	times STACKRECS*RECSIZE db 0
r2sp		dw	0			; the next free record
r2recp		dw	0			; the record castray writes
r2lo		dw	0			; the last column emitted
r2loface	dw	0			; its face
r2loint		dw	0,0			; its intercept along the face
r2pslast	dw	0			; planesplit's last estimate
r2lokind	db	0			; its kind
			db	0
r2dpos		dw	0			; fill (a door): its doorposition
gxdtag		dw	0			; the door-plane caches (xintercept (X<<16)+8000h, yintercept
gxdt		dw	0,0			; (Y<<16)+8000h), as gxtag/gxt, gytag/gyt
gydtag		dw	0
gydt		dw	0,0
r2lodoor	dw	0			; the door its ray passed
r2door		dw	0			; castray: the door this ray passed (DOOR_*), 0 if none
t05col2		dw	0			; fill: 2 * the column
t05end2		dw	0			; fill: 2 * the end (exclusive)
t05K		dw	0			; fill: idx4 = S*4*pixelangle + t05K
t05tex		dw	0
t05taint	dw	0			; castray: 0 or FACE_TAINT
r2plane		dw	0			; fill: the face's constant intercept high word (X' or Y')
gxtag		dw	0			; the X' whose FixedByFrac(X'<<16-viewx, viewcos) is in gxt
gxt			dw	0,0
gytag		dw	0
gyt			dw	0,0
r2end		dw	0			; fill: 2 * the end (exclusive)
r3last		dw	0			; the view's last column
r3pend		dw	0			; the last predicted end of a face (0ffffh: none this frame)
r3pface		dw	0			; its face
r3sfirst	dw	0			; the last first column of a face r3start found (0ffffh: none)
r3sface		dw	0			; its face
r3a			dw	0			; r3start's search: the nearest column known inside the tile
r3b			dw	0			; and outside it
r3i0		dw	0,0			; r3start: top's intercept
r3K			dw	0			; r3face: the face's K (finetangent index = S*4*pixelangle + K)
r3smask		dw	0			; 0ffffh when S (the index runs against the angle)
r3nmask		dw	0			; 0ffffh when the step is negative
r3Y			dw	0			; the tile's coordinate along the face
r3base		dw	0,0			; viewy (a vertical face) or viewx (a horizontal one)
r3k			dw	0			; k
r3xp		dw	0			; xp
r4Ktab		dw	0,0,0,0,0,0,0,0	; R4C: this frame's K per wall variant
r3fface		dw	0			; the face r3face set up last (0ffffh: none this frame)
r3var		dw	0			; its 2 * variant
r3plane		dw	0			; its plane's coordinate (fillgap's r2plane)
r5plo		dw	0			; the lo whose plane stretch r3pred found (0ffffh: none)
r5pvar		dw	0			; its 2 * variant
r5rmin		dw	0			; the stretch's coordinates along the plane, lowest
r5rmax		dw	0			; and highest
r5loint		dw	0,0			; lo's intercept
r5flo		dw	0,0			; lo's step along the plane (its finetangent entry)
r5pbase		dw	0			; plane fill: the spot of the plane's coordinate 0 along it
r5pX		dw	0			; the plane's tile X (Y): Hit*'s lastintercept
r5pface		dw	0			; the face of the tile of the fill's last column
r5pS		db	0			; 1: S (F grows with the column)
r5pflag		db	0			; 1: fillgap fills a plane (the FILLP variants)
r5prec:		times RECSIZE db 0	; a new wall's record (FILLP -> emitc)
r2fcol		dw	0			; fill: 2 * the column before the first drawn one (by RAYSTEP)
r2hit		db	0			; fill: the post is not lo's face's: the first drawn column calls Hit*
			db	0
r2hrec:		times RECSIZE db 0	; its record (lo's face, the column's intercepts)
