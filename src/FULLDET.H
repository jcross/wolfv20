// FULLDET.H
//
// FULLDET: one EXE with both renderers. By default the 4-pixel renderer (4-pixel walls, the
// distant sprites at full detail); `FULLDETAIL` on the command line (any prefix MS_CheckParm
// skips, so also /FULLDETAIL, -fulldetail) switches it to the full-detail renderer of round 7,
// exact to the original.
//
// The full-detail renderer is WL_DR_A.ASM and WL_SC_A.ASM as they assemble without 4-pixel
// columns: FD_DR_A.ASM and FD_SC_A.ASM (with FD_R2DR.INC and FD_SP4DR.INC), their globals renamed
// with an F and their code in a segment of its own, FD_TEXT (FD_COPY.INC). FULLDET.C, a module of
// its own in FD_TEXT, compiles WL_DRAW.C's six C Hit* functions once more (FD_DRAW.C) with full
// detail's post rules. FD_Startup (FULLDET.C, once, after US_Startup):
//   - with FULLDETAIL, writes a `jmp near` over the entry of each far routine the C code calls
//     (the raycaster, FarScalePost, the sprite routines, the sprite drawer's installer and size)
//     to a `jmp far` to its full-detail copy (the tables at the end of WL_DR_A.ASM and
//     WL_SC_A.ASM); the copies call their own routines and their own Hit* functions, so nothing
//     else changes and no frame, column or post pays a test;
//   - gives the renderer the mode does not run to the memory manager (MML_UseSpace, as id's
//     SignonScreen gave back the linked-in signon picture): without FULLDETAIL all of FD_TEXT in
//     one piece, with it the 4-pixel renderer's code but for the entries; mminfo.mainmem counts
//     it (id's memory check, which comes next).
// After PM_Startup (its main pages come from the far heap, as in a one-renderer build, and the
// given memory takes later blocks: the page manager keeps more pages in play than when it is given
// before PM_Startup), and before NewViewSize, which installs the running renderer's sprite drawer
// into the scaler blocks.
//
// No near data: the mode is a __far byte, the parameter's name a __far string (DGROUP is full).
// FD_STARTUP stands on a line of WL_MAIN.C that was blank.

#ifndef __FULLDET_H__
#define __FULLDET_H__

// FD_Startup (FULLDET.C) is declared only where FD_STARTUP stands: a name declared in every module
// would move Watcom's order of each module's uninitialised variables (DGROUP's layout), so the
// other modules see nothing of FULLDET. FULLDET.C's far globals: fd_full (1: FULLDETAIL given),
// fd_freed (the paragraphs of the unused renderer given to the memory manager).
#define FD_STARTUP		{ void FD_Startup (void); FD_Startup (); }

#endif
