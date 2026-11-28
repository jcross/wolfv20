; FULLDET.INC
;
; FULLDET: one EXE with both renderers, the 4-pixel renderer by default and round 7's full
; detail with FULLDETAIL on the command line (FULLDET.H). Included at the top of WL_DR_A.ASM and
; WL_SC_A.ASM, the 4-pixel renderer. The full-detail renderer, FD_DR_A.ASM and FD_SC_A.ASM (the
; same files as they assemble without 4-pixel columns), includes FD_COPY.INC instead, which gives
; each of its globals an F; everything else in it is local to its object (its labels, its
; self-modifying code and its code-segment variables), so each renderer sets up its own code at
; its own entries, as in a one-renderer build. The two share DGROUP's data and _finetangent (the
; full-detail files declare those extern). The full-detail AsmRefresh calls the F copies of the C
; Hit* functions (FULLDET.C, FD_DRAW.C), which call its ScalePost and T06CalcHeight.
;
; FDLABEL marks where each object's code starts and ends in each code segment, for FD_Startup
; (FULLDET.C): it gives the renderer the mode does not run to the memory manager.
;   _fdp_dr0/_fdp_dr1    WL_DR_A's code in WL_DRAW_TEXT
;   _fdp_sc0/_fdp_sc1    WL_SC_A's code in WL_SC_A_TEXT
;   _fdc_dr0 .. _fdc_sc1 the full-detail renderer's FD_TEXT: FD_DR_A, FULLDET.C, FD_SC_A (the
;                        link's order)
;   _fdp_dv0/_fdp_dv1    the sprite drawers in SP4DRV_TEXT (copied into the scaler blocks by
;   _fdc_dv0/_fdc_dv1    SP4InstallDrv at every NewViewSize, so the running mode's stay)
; The 4-pixel objects hold the tables FD_Patch reads: each far entry the C code calls and a
; `jmp far` to its copy (_fd_drtab, _fd_sctab: after their code, so never given away).

; the 4-pixel renderer's objects, WL_DR_A.ASM and WL_SC_A.ASM
%macro FDLABEL 1
global	_fdp_%1
_fdp_%1:
%endmacro
