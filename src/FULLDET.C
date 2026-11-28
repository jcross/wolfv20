// FULLDET.C
//
// FULLDET (FULLDET.H has the what and why): the full-detail copies of WL_DRAW.C's six Hit*
// functions (FD_DRAW.C) and of FarScalePost, and FD_Startup, the switch. A module of its own, in
// FD_TEXT (-nt: the Makefile), the segment of the full-detail renderer (FD_COPY.INC): its
// AsmRefresh calls the Hit* functions near (T08=2), they call its ScalePost and T06CalcHeight
// near. Its own module, not a part of WL_DRAW.C: Watcom merges identical code tails across the
// functions of a module, and the copies' tails are the 4-pixel functions', so in one module the
// 4-pixel Hit* functions would jump into the copies' code. Here each set is compiled as a
// one-renderer build compiles it. No near data.

#include "WL_DEF.H"
#include <dos.h>

unsigned char __far	fd_full;				// 1: FULLDETAIL, the full-detail renderer runs
unsigned __far		fd_freed;				// paragraphs of the unused renderer given to MM

static const char __far	fd_key[] = "fulldetail";

//
// The far routines the C code calls, in pairs: the default entry and a `jmp far` to its
// full-detail copy (offsets in the segment of the table: WL_DRAW_TEXT, WL_SC_A_TEXT), 0 ends the
// list. The default objects hold them (WL_DR_A.ASM, WL_SC_A.ASM: in their segment, after their
// code). ScalePost and R5EPatch are near: the C code reaches them only from the default Hit*
// functions (not run with FULLDETAIL) and from FarScalePost (the debug ShapeTest), whose entry is
// in the table and whose copy is below.
//
extern unsigned __far		fd_drtab[];		// AsmRefresh, FarScalePost
extern unsigned __far		fd_sctab[];		// ScaleLine, ScaleShapeA, SP4InstallDrv, SP4DrvSize,
											// SP5Scaleds
// where each object's code starts and ends (FULLDET.INC's FDLABEL): p the default (WL_DRAW_TEXT,
// WL_SC_A_TEXT), c the copy (FD_TEXT: FD_DR_A, this module, FD_SC_A, in that order); dv the
// sprite drawers (SP4DRV_TEXT). (__far binds to one declarator, so each has its own.)
extern unsigned char __far	fdp_dr0[], __far fdp_dr1[], __far fdp_sc0[], __far fdp_sc1[];
extern unsigned char __far	fdc_dr0[], __far fdc_sc1[];
extern unsigned char __far	fdp_dv0[], __far fdp_dv1[], __far fdc_dv0[], __far fdc_dv1[];

/*
=============================================================================

	The Hit* functions at full detail: WL_DRAW.C's six Hit* functions (FD_DRAW.C), with the
	full-detail post rules (no cap, one column a ray), the copy's ScalePost and T06CalcHeight,
	and F names: the full-detail AsmRefresh (FD_DR_A.ASM) calls these. What they use of the rest
	of WL_DRAW.C is declared here as WL_DRAW.C has it.

=============================================================================
*/

#define DOORWALL	(PMSpriteStart-8)		// WL_DRAW.C's
extern int		lastside;
extern long		lastintercept;
extern int		lasttilehit;
extern unsigned	tilehit;
extern unsigned	pixx;
extern int		xtile,ytile;
extern int		xtilestep,ytilestep;
extern long		xintercept,yintercept;

#define TEXCOL(x)		(((unsigned)(x)>>4)&0xfc0)
#define TEXCOLD(x,d)	((((unsigned)(x)-(d))>>4)&0xfc0)

#define SAMEPOST(t)		((t) == (unsigned)postsource)
#define WIDENPOST()		{ postwidth++; wallheight[pixx] = wallheight[pixx-1]; }
#define NEWPOSTW		1

void  __near ScalePostF (void);
#pragma aux ScalePostF "_*" parm [] modify exact [ax bx cx dx di es];
int __near __cdecl T06CalcHeightF (void);
#define CalcHeight()	T06CalcHeightF()
void  HITFN HitVertWallF (void);
void  HITFN HitHorizWallF (void);
void  HITFN HitHorizDoorF (void);
void  HITFN HitVertDoorF (void);
void  HITFN HitHorizPWallF (void);
void  HITFN HitVertPWallF (void);

#define ScalePost		ScalePostF
#define HitVertWall		HitVertWallF
#define HitHorizWall	HitHorizWallF
#define HitHorizDoor	HitHorizDoorF
#define HitVertDoor		HitVertDoorF
#define HitHorizPWall	HitHorizPWallF
#define HitVertPWall	HitVertPWallF
#include "FD_DRAW.C"

// WL_DRAW.C's FarScalePost, for the copy's R5EPatch and ScalePost
void __near R5EPatchF (void);
#pragma aux R5EPatchF "_*" parm [] modify exact [ax];

void  FarScalePostF (void)
{
	R5EPatchF ();
	ScalePost ();
}

#undef ScalePost
#undef HitVertWall
#undef HitHorizWall
#undef HitHorizDoor
#undef HitVertDoor
#undef HitHorizPWall
#undef HitVertPWall

/*
=============================================================================

	FD_Startup: once, after US_Startup (FD_STARTUP, WL_MAIN.C), before id's memory check and
	the first NewViewSize (FULLDET.H: why there)

=============================================================================
*/

//
// FULLDETAIL: a jmp near over each default entry, to the jmp far to its copy (the table's pair)
//
static void FD_Patch (unsigned __far *tab)
{
	unsigned char __far	*p;

	for ( ;tab[0];tab += 2)
	{
		p = MK_FP (FP_SEG (tab),tab[0]);
		p[0] = 0xe9;								// jmp near rel16
		*(unsigned __far *)(p+1) = tab[1] - (tab[0]+3);
	}
}

//
// the paragraphs of [lo,hi) (linear bytes) to the memory manager
//
static void FD_Give (unsigned long lo, unsigned long hi)
{
	unsigned	start,end;

	start = (unsigned)((lo+15) >> 4);
	end = (unsigned)(hi >> 4);
	if (end > start)
	{
		MML_UseSpace (start,end-start);
		fd_freed += end-start;
	}
}

//
// an object's code [a,b) to the memory manager, but for the first 3 bytes of each default entry
// in tab (the jmps FD_Patch wrote; tab may be NULL)
//
static void FD_Free (unsigned char __far *a, unsigned char __far *b, unsigned __far *tab)
{
	unsigned long	lo,hi,k,keep[8];
	int				n,i,j;

	lo =((unsigned long)FP_SEG (a) << 4) + FP_OFF (a);
	hi = ((unsigned long)FP_SEG (b) << 4) + FP_OFF (b);
	n = 0;
	if (tab)
		for ( ;tab[0] && n < 8;tab += 2)
		{
			k = ((unsigned long)FP_SEG (tab) << 4) + tab[0];
			for (i = n;i > 0 && keep[i-1] > k;i--)	// in address order
				keep[i] = keep[i-1];
			keep[i] = k;
			n++;
		}
	for (j = 0;j < n;j++)
		if (keep[j] >= lo && keep[j] < hi)
		{
			FD_Give (lo,keep[j]);
			lo = keep[j]+3;
		}
	FD_Give (lo,hi);
}

void FD_Startup (void)
{
	if (MS_CheckParm ((char __far *)fd_key))
	{
		fd_full = 1;
		FD_Patch (fd_drtab);
		FD_Patch (fd_sctab);
		FD_Free (fdp_dr0,fdp_dr1,fd_drtab);			// the 4-pixel renderer
		FD_Free (fdp_sc0,fdp_sc1,fd_sctab);
		FD_Free (fdp_dv0,fdp_dv1,NULL);
	}
	else
	{
		FD_Free (fdc_dr0,fdc_sc1,NULL);				// the full-detail copy: FD_TEXT, this code too
		FD_Free (fdc_dv0,fdc_dv1,NULL);				// (nothing runs it again once it returns)
	}
	mminfo.mainmem += (long)fd_freed << 4;			// id's memory check counts it
}
