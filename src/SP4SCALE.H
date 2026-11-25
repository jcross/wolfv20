// SP4SCALE.H
//
// SP4: WL_SCALE.C's additions, in a file of their own. Included by WL_SCALE.C (on what was a blank line); the changes inside its
// functions are the macros below, put in front of existing lines.
//
//	SP4HEIGHT	BuildS2SpriteCode, before its RETF: SP4C keeps the scaler's height in width[64]
//	SP4FREE		SetupScaling's free loop: SP4E frees its blocks instead (the loop is skipped)
//	SP4BUILD	SetupScaling's build loop: SP4E builds into its blocks instead
//	SP4NOLOCK	SetupScaling's lock loop: SP4E's blocks are locked already (no MM_SetLock)

#define SP4HEIGHT	w->width[64] = height;		// (no texel 64: unused by everything else)

/*
========================
=
= SP4E: the sprite scalers in locked blocks of up to 64K
=
= Each scaler in paragraphs of its own (scaledirectory[i] is its segment, its
= tables at offset 0 as before), SP2D's texel table (2*((32p+31) div sb),
= p < 2*sb) after the RETF of the scalers SP2D uses (scales 1-32 below
= stepbytwo), a copy of SP4E's drawer (SP4_DR.INC) at each block's end, and in
= each scaler's rowofs[64] (no texel 64: unused) the drawer's offset in that
= scaler's segment. The first scaler of a block owns the block (the memory
= manager's pointer is scaledirectory[first]). SetupWallScalers does the same
= for the wall set.
=
========================
*/

#define SP4BLOCKS	4
static int __far	sp4first[SP4BLOCKS];	// the blocks' owners (0: none); far: DGROUP is full

void SP4InstallDrv (unsigned seg);
#pragma aux SP4InstallDrv "_*" parm [ax] modify exact [ax];
unsigned SP4DrvSize (void);
#pragma aux SP4DrvSize "_*" value [ax] modify exact [ax];

static unsigned SP4Build (int i)		// scaler i (height 2i) into work: its size, with the table
{
	t_compscale	far *w = MEMPTR(work);
	byte		far *code = &w->code[0];
	unsigned	size,p;
	unsigned	far *tab;

	size = FP_OFF(code) + BuildS2SpriteCode (i*2,code,w);
	if (i <= 32 && i < stepbytwo)
	{
		tab = (unsigned far *)((byte far *)w + size);
		for (p=0;p<2*i;p++)
			tab[p] = 2*((32*p+31)/i);
		size += 4*i;
	}
	return size;
}

static void SP4FreeScalers (void)
{
	int		b;

	for (b=0;b<SP4BLOCKS;b++)
		if (sp4first[b])
		{
			MM_FreePtr (&scaledirectory[sp4first[b]]);
			sp4first[b] = 0;
		}
}

static void SP4BuildScalers (int maxscaleheight)
{
	int			i,b,nb;
	unsigned	para,drv,seg,ofs;
	unsigned	blockpara[SP4BLOCKS];
	int			first[SP4BLOCKS];

	drv = (SP4DrvSize ()+15)>>4;
//
// sizes: a new block when the next scaler and the drawer would not fit in 64K
//
	b = 0;
	blockpara[0] = 0;
	first[0] = 1;
	for (i=1;i<=maxscaleheight;i++)
	{
		para = (SP4Build (i)+15)>>4;
		if ((long)blockpara[b]+para+drv > 0xfff && b < SP4BLOCKS-1)
		{
			// (never the last block: at most 256 scale heights, 3 in a row share a scaler above
			// stepbytwo (<= 100), each scaler under 1.3 KB: under 200 KB, three blocks. No message
			// string: DGROUP is full)
			b++;
			blockpara[b] = 0;
			first[b] = i;
		}
		blockpara[b] += para;
		if (i>=stepbytwo)
			i += 2;
	}
	nb = b+1;
	for (b=0;b<nb;b++)
	{
		MM_GetPtr (&scaledirectory[first[b]],((long)blockpara[b]+drv)<<4);
		MM_SetLock (&scaledirectory[first[b]],true);
		sp4first[b] = first[b];
	}
//
// build them into their blocks, in the same order; then the drawers
//
	b = 0;
	ofs = 0;
	for (i=1;i<=maxscaleheight;i++)
	{
		if (b+1 < nb && i == first[b+1])
		{
			b++;
			ofs = 0;
		}
		seg = scaledirectory[first[b]] + ofs;
		para = SP4Build (i);
		_fmemcpy (MEMPTR(seg),MEMPTR(work),para);
		ofs += (para+15)>>4;
		scaledirectory[i] = seg;
		((t_compscale far *)MEMPTR(seg))->rowofs[64] =
			(scaledirectory[first[b]] + blockpara[b] - seg) << 4;
		if (i>=stepbytwo)
			i += 2;
	}
	for (b=0;b<nb;b++)
		SP4InstallDrv (scaledirectory[first[b]] + blockpara[b]);
}

#define SP4FREE		SP4FreeScalers (); if (0)
#define SP4BUILD	SP4BuildScalers (maxscaleheight); if (0)
#define SP4NOLOCK	if (0)
