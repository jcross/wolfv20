; FD_COPY.INC
;
; FULLDET: the full-detail renderer's names, at the top of FD_DR_A.ASM and FD_SC_A.ASM: every
; global of theirs gets an F, and all of their code goes into FD_TEXT (FULLDET.INC tells how the
; two renderers share one EXE). FDLABEL marks where each object's code starts and ends.

; all of the copy's code in one segment of its own, FD_TEXT, with FULLDET.C's (the F Hit* functions call
; ScalePost and T06CalcHeight near, AsmRefresh calls them near: T08=2), so that the default mode gives it to
; the memory manager in one piece; the sprite drawer stays in SP4DRV_TEXT (copied into the scaler blocks)
%define WL_DRAW_TEXT		FD_TEXT
%define WL_SC_A_TEXT		FD_TEXT
; FD_DR_A.ASM (FD_R2DR.INC)
%define _AsmRefresh			_AsmRefreshF
%define _ScalePost			_ScalePostF
%define _R5EPatch			_R5EPatchF
%define _T06CalcHeight		_T06CalcHeightF
%define _HitVertWall		_HitVertWallF
%define _HitHorizWall		_HitHorizWallF
%define _HitHorizDoor		_HitHorizDoorF
%define _HitVertDoor		_HitVertDoorF
%define _HitHorizPWall		_HitHorizPWallF
%define _HitVertPWall		_HitVertPWallF
; FD_SC_A.ASM (FD_SP4DR.INC, SP4_XF.INC, SP5_DS.INC)
%define _ScaleLine			_ScaleLineF
%define _ScaleShapeA		_ScaleShapeAF
%define _SP4InstallDrv		_SP4InstallDrvF
%define _SP4DrvSize			_SP4DrvSizeF
%define _SP2NextActor		_SP2NextActorF
%define _SP3DrawVis			_SP3DrawVisF
%define _SP2TransformActor	_SP2TransformActorF
%define _SP2TransformTile	_SP2TransformTileF
%define _SP5Scaleds			_SP5ScaledsF
%macro FDLABEL 1
global	_fdc_%1
_fdc_%1:
%endmacro
