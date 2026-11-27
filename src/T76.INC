; T76.INC
;
; T76: mixed detail on 4-pixel walls (T74). The walls stay in 4-pixel columns; the sprites that
; are small on the screen are drawn at full detail. The sprite routine (SP4_DR.INC, SP4E's) is
; assembled once per detail under names of its own, at full detail and at 4-pixel detail; sp3scale
; (SP3C, WL_SC_A.ASM) picks the routine per sprite. The weapon and the Demo sign (SimpleScaleShape,
; from C) call _ScaleShapeA, the copy of the weapon's detail. Included by WL_SC_A.ASM.
;
;   T76S=N    a sprite whose box (the 64-texel shape, 2*scale pixels wide on the screen,
;             scale = height>>3) is narrower than N pixels is drawn at full detail, a wider one
;             at 4-pixel detail
;   T76W=4    the weapon (and the Demo sign) at 4-pixel detail
;
; The map mask. T74's walls and T74's sprite routine write whole bytes with the map mask 0Fh that
; VGAClearScreen sets; nothing else changes it before the page flip. The full-detail copy sets a
; mask per column and puts 0Fh back before it returns: outside it the mask is 0Fh.
;
; Occlusion. Every copy tests wallheight[x] for each screen column x it draws. With T74 all four
; columns of a group hold the height of the group's drawn ray 4k+1 (R2GROUP in R2_DR.INC, HITCALL
; in WL_DR_A.ASM), which is the height the group's 4-pixel post is drawn with: a sprite column is
; hidden exactly where the blocky wall shown at that column is closer. No fill is needed.

%define T76S	38		; a sprite whose box is narrower than this (pixels) is drawn at full detail
T76HF	equ	8*((T76S+1)/2)		; height below which 2*(height>>3) < T76S (T76S=0: no full band)

; which copies, and their entries (the weapon's copy keeps the name _ScaleShapeA)
%define T76E1 t76ssaf
%define T76E2 t76ssah
%define T76E4 _ScaleShapeA

; T76 on SP4E (C6): SP4_DR.INC (SP4E's routine: the walks in WL_SC_A_TEXT,
; the drawer copied into the scaler blocks) is assembled once per detail instead, under names of
; its own. The drawers of the copies follow each other in SP4DRV_TEXT and are copied to each
; scaler block as one blob (SP4InstallDrv below, SP4DrvSize its length; rowofs[64] = the blob's
; offset); each copy's walk enters its own drawer at its offset in the blob (SP4_DR.INC:
; SP4D_SP2D = sp4drv_start - T76DRV0). The drawers are position-independent, so a blob of them
; is too.
;
; T76NAMES k, w: the names of SP4_DR.INC's labels and constants for copy k (f, h, q); w = 1
; keeps _ScaleShapeA (the weapon's copy)
%macro T76NAMES 2
%ifndef T76DRV0
%xdefine T76DRV0		sp4drv_start%1	; the blob's start: the first copy's drawer
%endif
%xdefine T76DRVEND		sp4drv_end%1	; the blob's end: the last copy's
%if %2 == 0
%xdefine _ScaleShapeA	t76ssa%1
%endif
%xdefine sp4_wl			sp4_wl%1
%xdefine sp4_vwl		sp4_vwl%1
%xdefine sp4_hl			sp4_hl%1
%xdefine sp4_rstop		sp4_rstop%1
%xdefine sp4_vwr		sp4_vwr%1
%xdefine sp4_hr			sp4_hr%1
%xdefine sp4w1			sp4w1%1
%xdefine sp4dc			sp4dc%1
%xdefine sp4stub		sp4stub%1
%xdefine sp5pix			sp5pix%1		; SP5B
%xdefine sp4_cmd1		sp4_cmd1%1
%xdefine sp4_cmd2		sp4_cmd2%1
%xdefine sp4drv_start	sp4drv_start%1
%xdefine sp4drv_end		sp4drv_end%1
%xdefine SP4DRVLEN		SP4DRVLEN%1
%xdefine dseg1			dseg1%1
%xdefine dseg2t			dseg2t%1
%xdefine dseg2f			dseg2f%1
%xdefine dseg3f			dseg3f%1
%xdefine dspan70		dspan70%1
%xdefine dspan			dspan%1
%xdefine dspanm			dspanm%1
%xdefine d_sp2d			d_sp2d%1
%xdefine d_cols			d_cols%1
%xdefine d_span			d_span%1
%xdefine d_spans		d_spans%1
%xdefine WIDTHOFS		WIDTHOFS%1
%xdefine SA_BWIDE		SA_BWIDE%1
%xdefine SA_ROWOFS		SA_ROWOFS%1
%xdefine SP2STRIDE		SP2STRIDE%1
%xdefine SP4HOFS		SP4HOFS%1
%xdefine SP4DOFS		SP4DOFS%1
%xdefine OP_RET			OP_RET%1
%xdefine SP4HMAX		SP4HMAX%1
%xdefine SP4D_SP2D		SP4D_SP2D%1
%xdefine SP4D_COLS		SP4D_COLS%1
%xdefine SP4D_SPAN		SP4D_SPAN%1
%xdefine SP4D_SPANS		SP4D_SPANS%1
%xdefine SP4LOCALS		SP4LOCALS%1
%endmacro

%macro T76UNNAMES 0
%undef _ScaleShapeA
%undef sp4_wl
%undef sp4_vwl
%undef sp4_hl
%undef sp4_rstop
%undef sp4_vwr
%undef sp4_hr
%undef sp4w1
%undef sp4dc
%undef sp4stub
%undef sp5pix
%undef sp4_cmd1
%undef sp4_cmd2
%undef sp4drv_start
%undef sp4drv_end
%undef SP4DRVLEN
%undef dseg1
%undef dseg2t
%undef dseg2f
%undef dseg3f
%undef dspan70
%undef dspan
%undef dspanm
%undef d_sp2d
%undef d_cols
%undef d_span
%undef d_spans
%undef WIDTHOFS
%undef SA_BWIDE
%undef SA_ROWOFS
%undef SP2STRIDE
%undef SP4HOFS
%undef SP4DOFS
%undef OP_RET
%undef SP4HMAX
%undef SP4D_SP2D
%undef SP4D_COLS
%undef SP4D_SPAN
%undef SP4D_SPANS
%undef SP4LOCALS
%define T76LATER				; the later copies: the externs and the segment are declared
%endmacro

; full detail
%undef T74
%define T76MASK0F
	T76NAMES f, 0
%include "SP4_DR.INC"
	T76UNNAMES
%undef T76MASK0F
%define T74

; 4-pixel detail (T74)
	T76NAMES q, 1
%include "SP4_DR.INC"
	T76UNNAMES

;
; void SP4InstallDrv (unsigned seg): copy the blob of drawers to seg:0 (WL_SCALE.C, SP4E). AX = seg.
; unsigned SP4DrvSize (void): its size in bytes. (SP4_DR.INC's, for the copies together.)
;
T76DRVLEN	equ	T76DRVEND-T76DRV0

global	_SP4InstallDrv
_SP4InstallDrv:
	push	si
	push	di
	push	ds
	push	es
	push	cx
	mov	es,ax
	xor	di,di
	mov	ax,seg T76DRV0
	mov	ds,ax
	mov	si,T76DRV0
	mov	cx,T76DRVLEN
	cld
	rep	movsb
	pop	cx
	pop	es
	pop	ds
	pop	di
	pop	si
	retf

global	_SP4DrvSize
_SP4DrvSize:
	mov	ax,T76DRVLEN
	retf
