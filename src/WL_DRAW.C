// WL_DRAW.C
#include "WL_DEF.H"
#include <dos.h>

//#define DEBUGWALLS
//#define DEBUGTICS

/*
=============================================================================

						 LOCAL CONSTANTS

=============================================================================
*/

// the door is the last picture before the sprites
#define DOORWALL	(PMSpriteStart-8)

#define ACTORSIZE	0x4000

/*
=============================================================================

						 GLOBAL VARIABLES

=============================================================================
*/


#ifdef DEBUGWALLS
unsigned screenloc[3]= {0,0,0};
#else
unsigned screenloc[3]= {PAGE1START,PAGE2START,PAGE3START};
#endif
unsigned freelatch = FREESTART;

long 	lasttimecount;
long 	frameon;

unsigned	wallheight[MAXVIEWWIDTH];

fixed	tileglobal	= TILEGLOBAL;
fixed	mindist		= MINDIST;


//
// math tables
//
int			pixelangle[MAXVIEWWIDTH];
// finetangent is defined in WL_DR_A.ASM, in a segment of its own: AsmRefresh indexes it from
// offset 0, which Borland's placement of this far array guaranteed

// One more entry than id declared: BuildTables also writes sintable[ANGLES+ANGLES/4] (i =
// ANGLEQUAD), which in Borland's layout fell into the padding after this paragraph-aligned
// array. Here it lands in the array instead of in whatever Watcom puts next.
fixed 		far sintable[ANGLES+ANGLES/4+1],far *costable = sintable+(ANGLES/4);

//
// refresh variables
//
fixed	viewx,viewy;			// the focal point
int		viewangle;
fixed	viewsin,viewcos;



fixed	FixedByFrac (fixed a, fixed b);
void	TransformActor (objtype *ob);
void	BuildTables (void);
void	ClearScreen (void);
int		CalcRotate (objtype *ob);
void	DrawScaleds (void);
void	CalcTics (void);
void	FixOfs (void);
void	ThreeDRefresh (void);



//
// wall optimization variables
//
int		lastside;		// true for vertical
long	lastintercept;
int		lasttilehit;


//
// ray tracing variables
//
int			focaltx,focalty,viewtx,viewty;

int			midangle,angle;
unsigned	xpartial,ypartial;
unsigned	xpartialup,xpartialdown,ypartialup,ypartialdown;
unsigned	xinttile,yinttile;

unsigned	tilehit;
unsigned	pixx;

int		xtile,ytile;
int		xtilestep,ytilestep;
long	xintercept,yintercept;
long	xstep,ystep;

int		horizwall[MAXWALLTILES],vertwall[MAXWALLTILES];


/*
=============================================================================

						 LOCAL VARIABLES

=============================================================================
*/


void AsmRefresh (void);			// in WL_DR_A.ASM

/*
============================================================================

			   3 - D  DEFINITIONS

============================================================================
*/


//==========================================================================


/*
========================
=
= FixedByFrac
=
= multiply a 16/16 bit, 2's complement fixed point number by a 16 bit
= fraction, passed as a signed magnitude 32 bit number
=
========================
*/


fixed FixedByFrac (fixed a, fixed b)
{
	fixed	result;

	_asm {
//
// setup
//
	mov	si,word ptr b+2		// sign of result = sign of fraction

	mov	ax,word ptr a
	mov	cx,word ptr a+2

	or	cx,cx
	jns	aok				// negative?
	neg	cx
	neg	ax
	sbb	cx,0
	xor	si,0x8000			// toggle sign of result
aok:

//
// multiply  cx:ax by bx
//
	mov	bx,word ptr b
	mul	bx					// fraction*fraction
	mov	di,dx				// di is low word of result
	mov	ax,cx				//
	mul	bx					// units*fraction
	add	ax,di
	adc	dx,0

//
// put result dx:ax in 2's complement
//
	test	si,0x8000		// is the result negative?
	jz	ansok
	neg	dx
	neg	ax
	sbb	dx,0

ansok:
	mov	word ptr result,ax
	mov	word ptr result+2,dx
	}
	return result;
}


//==========================================================================

/*
========================
=
= FixedByFracI (T21B)
=
= FixedByFrac's instructions inlined at the call (Watcom #pragma aux): a in
= DX:AX, b in CX:BX, the result in DX:AX. The same arithmetic as the _asm
= body above (sign of a and of b, two MULs, the 2's complement result); gone
= are the call, the frame, the spills of the arguments to the stack and the
= store and reload of the result. Used by the sprite transforms only.
=
========================
*/

fixed FixedByFracI (fixed a, fixed b);
#pragma aux FixedByFracI =	\
	"mov si,cx"				\
	"mov cx,dx"				\
	"or cx,cx"				\
	"jns aok"				\
	"neg cx"				\
	"neg ax"				\
	"sbb cx,0"				\
	"xor si,0x8000"			\
"aok: mul bx"				\
	"mov di,dx"				\
	"mov ax,cx"				\
	"mul bx"				\
	"add ax,di"				\
	"adc dx,0"				\
	"test si,0x8000"		\
	"jz ansok"				\
	"neg dx"				\
	"neg ax"				\
	"sbb dx,0"				\
"ansok:"					\
	parm [dx ax] [cx bx] value [dx ax] modify exact [ax bx cx dx si di];

#define FBF(a,b)	FixedByFracI(a,b)

/*
========================
=
= TransformActor
=
= Takes paramaters:
=   gx,gy		: globalx/globaly of point
=
= globals:
=   viewx,viewy		: point of view
=   viewcos,viewsin	: sin/cos of viewangle
=   scale		: conversion from global value to screen value
=
= sets:
=   screenx,transx,transy,screenheight: projected edge location and size
=
========================
*/


//
// transform actor
//
void TransformActor (objtype *ob)
{
	int ratio;
	fixed gx,gy,gxt,gyt,nx,ny;
	long	temp;

//
// translate point to view centered coordinates
//
	gx = ob->x-viewx;
	gy = ob->y-viewy;

//
// calculate newx
//
	gxt = FBF(gx,viewcos);
	gyt = FBF(gy,viewsin);
	nx = gxt-gyt-ACTORSIZE;		// fudge the shape forward a bit, because
								// the midpoint could put parts of the shape
								// into an adjacent wall

//
// calculate newy
//
	gxt = FBF(gx,viewsin);
	gyt = FBF(gy,viewcos);
	ny = gyt+gxt;

//
// calculate perspective ratio
//
	ob->transx = nx;
	ob->transy = ny;

	if (nx<mindist)			// too close, don't overflow the divide
	{
	  ob->viewheight = 0;
	  return;
	}

	ob->viewx = centerx + ny*scale/nx;	// DEBUG: use assembly divide

//
// calculate height (heightnumerator/(nx>>8))
//
	_asm {
	mov	ax,word ptr heightnumerator
	mov	dx,word ptr heightnumerator+2
	idiv	word ptr nx+1			// nx>>8
	mov	word ptr temp,ax
	mov	word ptr temp+2,dx
	}

	ob->viewheight = temp;
}

//==========================================================================

/*
========================
=
= TransformTile
=
= Takes paramaters:
=   tx,ty		: tile the object is centered in
=
= globals:
=   viewx,viewy		: point of view
=   viewcos,viewsin	: sin/cos of viewangle
=   scale		: conversion from global value to screen value
=
= sets:
=   screenx,transx,transy,screenheight: projected edge location and size
=
= Returns true if the tile is withing getting distance
=
========================
*/

boolean TransformTile (int tx, int ty, int *dispx, int *dispheight)
{
	int ratio;
	fixed gx,gy,gxt,gyt,nx,ny;
	long	temp;

//
// translate point to view centered coordinates
//
	gx = ((long)tx<<TILESHIFT)+0x8000-viewx;
	gy = ((long)ty<<TILESHIFT)+0x8000-viewy;

//
// calculate newx
//
	gxt = FBF(gx,viewcos);
	gyt = FBF(gy,viewsin);
	nx = gxt-gyt-0x2000;		// 0x2000 is size of object

//
// calculate newy
//
	gxt = FBF(gx,viewsin);
	gyt = FBF(gy,viewcos);
	ny = gyt+gxt;


//
// calculate perspective ratio
//
	if (nx<mindist)			// too close, don't overflow the divide
	{
		*dispheight = 0;
		return false;
	}

	*dispx = centerx + ny*scale/nx;	// DEBUG: use assembly divide

//
// calculate height (heightnumerator/(nx>>8))
//
	_asm {
	mov	ax,word ptr heightnumerator
	mov	dx,word ptr heightnumerator+2
	idiv	word ptr nx+1			// nx>>8
	mov	word ptr temp,ax
	mov	word ptr temp+2,dx
	}

	*dispheight = temp;

//
// see if it should be grabbed
//
	if (nx<TILEGLOBAL && ny>-TILEGLOBAL/2 && ny<TILEGLOBAL/2)
		return true;
	else
		return false;
}

//==========================================================================

/*
====================
=
= CalcHeight
=
= Calculates the height of xintercept,yintercept from viewx,viewy
=
====================
*/


int	CalcHeight (void)
{
	int	transheight;
	int ratio;
	fixed gxt,gyt,nx,ny;
	long	gx,gy;

	gx = xintercept-viewx;
	gxt = FixedByFrac(gx,viewcos);

	gy = yintercept-viewy;
	gyt = FixedByFrac(gy,viewsin);

	nx = gxt-gyt;

  //
  // calculate perspective ratio (heightnumerator/(nx>>8))
  //
	if (nx<mindist)
		nx=mindist;			// don't let divide overflow

	_asm {
	mov	ax,word ptr heightnumerator
	mov	dx,word ptr heightnumerator+2
	idiv	word ptr nx+1			// nx>>8
	mov	transheight,ax
	}
	return transheight;
}

// Tactic T06: the same computation in registers (WL_DR_A.ASM), for the Hit* below
int __near __cdecl T06CalcHeight (void);	// C1 with T08=2: in WL_DRAW_TEXT, near
#define CalcHeight() T06CalcHeight()


//==========================================================================

/*
===================
=
= ScalePost
=
===================
*/

long		postsource;
unsigned	postx;
unsigned	postwidth;

/*
=============================================================================

	T74: reduced horizontal detail

	AsmRefresh traces every ray (spotvis), but calls the Hit* routines only
	for one ray of each group of columns (WL_DR_A.ASM). A post is then
	RAYSTEP columns per ray: a following ray on the same texture column
	widens it by RAYSTEP (at most 8 pixels, the mask tables' limit).

	T74  RAYSTEP 4, a new post is 4 wide (pixels 4k..4k+3)

=============================================================================
*/


#define NEWPOSTW	1



#define SAMEPOST(t)	((t) == (unsigned)postsource)
#define WIDENPOST()	{ postwidth++; wallheight[pixx] = wallheight[pixx-1]; }


/*
	T42B: the texture column from the intercept's low word.
	(x>>4)&0xfc0 keeps bits 10-15 of x, and the low 16 bits of a long difference are the
	difference of the low words, so a 16-bit shift gives the same value. Watcom shifts a long
	with a 4-pass sar/rcr/loop (37 bytes fetched); an unsigned takes one 186 "shr r,4".
*/
#define TEXCOL(x)		(((unsigned)(x)>>4)&0xfc0)
#define TEXCOLD(x,d)	((((unsigned)(x)-(d))>>4)&0xfc0)


// ScalePost (VGA version) is in WL_DR_A.ASM: it uses BP as a general register

// R5E: ScalePost's bufferofs and maxscaleshl2 are immediates; R5EPatch
// (WL_DR_A.ASM, near, in this segment) writes them. AsmRefresh calls it once a frame; the debug
// ShapeTest moves bufferofs between its FarScalePost calls, so FarScalePost calls it too.
void __near R5EPatch (void);
#pragma aux R5EPatch "_*" parm [] modify exact [ax];

void  FarScalePost (void)				// just so other files can call
{
	R5EPatch ();
	ScalePost ();
}

/*
====================
=
= HitVertWall
=
= tilehit bit 7 is 0, because it's not a door tile
= if bit 6 is 1 and the adjacent tile is a door tile, use door side pic
=
====================
*/

void HITFN HitVertWall (void)
{
	int			wallpic;
	unsigned	texture;

	texture = TEXCOL(yintercept);
	if (xtilestep == -1)
	{
		texture = 0xfc0-texture;
		xintercept += TILEGLOBAL;
	}
	wallheight[pixx] = CalcHeight();

	if (lastside==1 && lastintercept == xtile && lasttilehit == tilehit)
	{
		// in the same wall type as last time, so check for optimized draw
		if (SAMEPOST(texture))
		{
		// wide scale
			WIDENPOST();
			return;
		}
		else
		{
			ScalePost ();
			FP_OFF_W(postsource) = texture;
			postwidth = NEWPOSTW;
			postx = pixx;
		}
	}
	else
	{
	// new wall
		if (lastside != -1)				// if not the first scaled post
			ScalePost ();

		lastside = true;
		lastintercept = xtile;

		lasttilehit = tilehit;
		postx = pixx;
		postwidth = NEWPOSTW;

		if (tilehit & 0x40)
		{								// check for adjacent doors
			ytile = yintercept>>TILESHIFT;
			if ( tilemap[xtile-xtilestep][ytile]&0x80 )
				wallpic = DOORWALL+3;
			else
				wallpic = vertwall[tilehit & ~0x40];
		}
		else
			wallpic = vertwall[tilehit];

		*( ((unsigned *)&postsource)+1) = (unsigned)PM_GetPage(wallpic);
		FP_OFF_W(postsource) = texture;

	}
}


/*
====================
=
= HitHorizWall
=
= tilehit bit 7 is 0, because it's not a door tile
= if bit 6 is 1 and the adjacent tile is a door tile, use door side pic
=
====================
*/

void HITFN HitHorizWall (void)
{
	int			wallpic;
	unsigned	texture;

	texture = TEXCOL(xintercept);
	if (ytilestep == -1)
		yintercept += TILEGLOBAL;
	else
		texture = 0xfc0-texture;
	wallheight[pixx] = CalcHeight();

	if (lastside==0 && lastintercept == ytile && lasttilehit == tilehit)
	{
		// in the same wall type as last time, so check for optimized draw
		if (SAMEPOST(texture))
		{
		// wide scale
			WIDENPOST();
			return;
		}
		else
		{
			ScalePost ();
			FP_OFF_W(postsource) = texture;
			postwidth = NEWPOSTW;
			postx = pixx;
		}
	}
	else
	{
	// new wall
		if (lastside != -1)				// if not the first scaled post
			ScalePost ();

		lastside = 0;
		lastintercept = ytile;

		lasttilehit = tilehit;
		postx = pixx;
		postwidth = NEWPOSTW;

		if (tilehit & 0x40)
		{								// check for adjacent doors
			xtile = xintercept>>TILESHIFT;
			if ( tilemap[xtile][ytile-ytilestep]&0x80 )
				wallpic = DOORWALL+2;
			else
				wallpic = horizwall[tilehit & ~0x40];
		}
		else
			wallpic = horizwall[tilehit];

		*( ((unsigned *)&postsource)+1) = (unsigned)PM_GetPage(wallpic);
		FP_OFF_W(postsource) = texture;
	}

}

//==========================================================================

/*
====================
=
= HitHorizDoor
=
====================
*/

void HITFN HitHorizDoor (void)
{
	unsigned	texture,doorpage,doornum;

	doornum = tilehit&0x7f;
	texture = TEXCOLD(xintercept,doorposition[doornum]);

	wallheight[pixx] = CalcHeight();

	if (lasttilehit == tilehit)
	{
	// in the same door as last time, so check for optimized draw
		if (SAMEPOST(texture))
		{
		// wide scale
			WIDENPOST();
			return;
		}
		else
		{
			ScalePost ();
			FP_OFF_W(postsource) = texture;
			postwidth = NEWPOSTW;
			postx = pixx;
		}
	}
	else
	{
		if (lastside != -1)				// if not the first scaled post
			ScalePost ();			// draw last post
	// first pixel in this door
		lastside = 2;
		lasttilehit = tilehit;
		postx = pixx;
		postwidth = NEWPOSTW;

		switch (doorobjlist[doornum].lock)
		{
		case dr_normal:
			doorpage = DOORWALL;
			break;
		case dr_lock1:
		case dr_lock2:
		case dr_lock3:
		case dr_lock4:
			doorpage = DOORWALL+6;
			break;
		case dr_elevator:
			doorpage = DOORWALL+4;
			break;
		}

		*( ((unsigned *)&postsource)+1) = (unsigned)PM_GetPage(doorpage);
		FP_OFF_W(postsource) = texture;
	}
}

//==========================================================================

/*
====================
=
= HitVertDoor
=
====================
*/

void HITFN HitVertDoor (void)
{
	unsigned	texture,doorpage,doornum;

	doornum = tilehit&0x7f;
	texture = TEXCOLD(yintercept,doorposition[doornum]);

	wallheight[pixx] = CalcHeight();

	if (lasttilehit == tilehit)
	{
	// in the same door as last time, so check for optimized draw
		if (SAMEPOST(texture))
		{
		// wide scale
			WIDENPOST();
			return;
		}
		else
		{
			ScalePost ();
			FP_OFF_W(postsource) = texture;
			postwidth = NEWPOSTW;
			postx = pixx;
		}
	}
	else
	{
		if (lastside != -1)				// if not the first scaled post
			ScalePost ();			// draw last post
	// first pixel in this door
		lastside = 2;
		lasttilehit = tilehit;
		postx = pixx;
		postwidth = NEWPOSTW;

		switch (doorobjlist[doornum].lock)
		{
		case dr_normal:
			doorpage = DOORWALL;
			break;
		case dr_lock1:
		case dr_lock2:
		case dr_lock3:
		case dr_lock4:
			doorpage = DOORWALL+6;
			break;
		case dr_elevator:
			doorpage = DOORWALL+4;
			break;
		}

		*( ((unsigned *)&postsource)+1) = (unsigned)PM_GetPage(doorpage+1);
		FP_OFF_W(postsource) = texture;
	}
}

//==========================================================================


/*
====================
=
= HitHorizPWall
=
= A pushable wall in action has been hit
=
====================
*/

void HITFN HitHorizPWall (void)
{
	int			wallpic;
	unsigned	texture,offset;

	texture = TEXCOL(xintercept);
	offset = pwallpos<<10;
	if (ytilestep == -1)
		yintercept += TILEGLOBAL-offset;
	else
	{
		texture = 0xfc0-texture;
		yintercept += offset;
	}

	wallheight[pixx] = CalcHeight();

	if (lasttilehit == tilehit)
	{
		// in the same wall type as last time, so check for optimized draw
		if (SAMEPOST(texture))
		{
		// wide scale
			WIDENPOST();
			return;
		}
		else
		{
			ScalePost ();
			FP_OFF_W(postsource) = texture;
			postwidth = NEWPOSTW;
			postx = pixx;
		}
	}
	else
	{
	// new wall
		if (lastside != -1)				// if not the first scaled post
			ScalePost ();

		lasttilehit = tilehit;
		postx = pixx;
		postwidth = NEWPOSTW;

		wallpic = horizwall[tilehit&63];

		*( ((unsigned *)&postsource)+1) = (unsigned)PM_GetPage(wallpic);
		FP_OFF_W(postsource) = texture;
	}

}


/*
====================
=
= HitVertPWall
=
= A pushable wall in action has been hit
=
====================
*/

void HITFN HitVertPWall (void)
{
	int			wallpic;
	unsigned	texture,offset;

	texture = TEXCOL(yintercept);
	offset = pwallpos<<10;
	if (xtilestep == -1)
	{
		xintercept += TILEGLOBAL-offset;
		texture = 0xfc0-texture;
	}
	else
		xintercept += offset;

	wallheight[pixx] = CalcHeight();

	if (lasttilehit == tilehit)
	{
		// in the same wall type as last time, so check for optimized draw
		if (SAMEPOST(texture))
		{
		// wide scale
			WIDENPOST();
			return;
		}
		else
		{
			ScalePost ();
			FP_OFF_W(postsource) = texture;
			postwidth = NEWPOSTW;
			postx = pixx;
		}
	}
	else
	{
	// new wall
		if (lastside != -1)				// if not the first scaled post
			ScalePost ();

		lasttilehit = tilehit;
		postx = pixx;
		postwidth = NEWPOSTW;

		wallpic = vertwall[tilehit&63];

		*( ((unsigned *)&postsource)+1) = (unsigned)PM_GetPage(wallpic);
		FP_OFF_W(postsource) = texture;
	}

}
//==========================================================================

//==========================================================================

#if 0
/*
=====================
=
= ClearScreen
=
=====================
*/

void ClearScreen (void)
{
 unsigned floor=egaFloor[gamestate.episode*10+mapon],
	  ceiling=egaCeiling[gamestate.episode*10+mapon];

  //
  // clear the screen
  //
asm	mov	dx,GC_INDEX
asm	mov	ax,GC_MODE + 256*2		// read mode 0, write mode 2
asm	out	dx,ax
asm	mov	ax,GC_BITMASK + 255*256
asm	out	dx,ax

asm	mov	dx,40
asm	mov	ax,[viewwidth]
asm	shr	ax,3
asm	sub	dx,ax					// dx = 40-viewwidth/8

asm	mov	bx,[viewwidth]
asm	shr	bx,4					// bl = viewwidth/16
asm	mov	bh,BYTE PTR [viewheight]
asm	shr	bh,1					// half height

asm	mov	ax,[ceiling]
asm	mov	es,[screenseg]
asm	mov	di,[bufferofs]

toploop:
asm	mov	cl,bl
asm	rep	stosw
asm	add	di,dx
asm	dec	bh
asm	jnz	toploop

asm	mov	bh,BYTE PTR [viewheight]
asm	shr	bh,1					// half height
asm	mov	ax,[floor]

bottomloop:
asm	mov	cl,bl
asm	rep	stosw
asm	add	di,dx
asm	dec	bh
asm	jnz	bottomloop


asm	mov	dx,GC_INDEX
asm	mov	ax,GC_MODE + 256*10		// read mode 1, write mode 2
asm	out	dx,ax
asm	mov	al,GC_BITMASK
asm	out	dx,al

}
#endif
//==========================================================================

unsigned vgaCeiling[]=
{
#ifndef SPEAR
 0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0xbfbf,
 0x4e4e,0x4e4e,0x4e4e,0x1d1d,0x8d8d,0x4e4e,0x1d1d,0x2d2d,0x1d1d,0x8d8d,
 0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x2d2d,0xdddd,0x1d1d,0x1d1d,0x9898,

 0x1d1d,0x9d9d,0x2d2d,0xdddd,0xdddd,0x9d9d,0x2d2d,0x4d4d,0x1d1d,0xdddd,
 0x7d7d,0x1d1d,0x2d2d,0x2d2d,0xdddd,0xd7d7,0x1d1d,0x1d1d,0x1d1d,0x2d2d,
 0x1d1d,0x1d1d,0x1d1d,0x1d1d,0xdddd,0xdddd,0x7d7d,0xdddd,0xdddd,0xdddd
#else
 0x6f6f,0x4f4f,0x1d1d,0xdede,0xdfdf,0x2e2e,0x7f7f,0x9e9e,0xaeae,0x7f7f,
 0x1d1d,0xdede,0xdfdf,0xdede,0xdfdf,0xdede,0xe1e1,0xdcdc,0x2e2e,0x1d1d,0xdcdc
#endif
};

/*
=====================
=
= VGAClearScreen
=
=====================
*/

void VGAClearScreen (void)
{
 unsigned ceiling=vgaCeiling[gamestate.episode*10+mapon];

  //
  // clear the screen
  //
	_asm {
	mov	dx,SC_INDEX
	mov	ax,SC_MAPMASK+15*256	// write through all planes
	out	dx,ax

	mov	dx,80
	mov	ax,viewwidth
	shr	ax,2
	sub	dx,ax					// dx = 40-viewwidth/2

	mov	bx,viewwidth
	shr	bx,3					// bl = viewwidth/8
	mov	bh,byte ptr viewheight
	shr	bh,1					// half height

	mov	es,screenseg
	mov	di,bufferofs
	mov	ax,ceiling
	xor	ch,ch					// port: Borland's code relied on CH being 0 here

toploop:
	mov	cl,bl
	rep	stosw
	add	di,dx
	dec	bh
	jnz	toploop

	mov	bh,byte ptr viewheight
	shr	bh,1					// half height
	mov	ax,0x1919

bottomloop:
	mov	cl,bl
	rep	stosw
	add	di,dx
	dec	bh
	jnz	bottomloop
	}
}

//==========================================================================

/*
=====================
=
= CalcRotate
=
=====================
*/

int	CalcRotate (objtype *ob)
{
	int	angle,viewangle;

	// this isn't exactly correct, as it should vary by a trig value,
	// but it is close enough with only eight rotations

	viewangle = player->angle + (centerx - ob->viewx)/8;

	if (ob->obclass == rocketobj || ob->obclass == hrocketobj)
		angle =  (viewangle-180)- ob->angle;
	else
		angle =  (viewangle-180)- dirangle[ob->dir];

	angle+=ANGLES/16;
	while (angle>=ANGLES)
		angle-=ANGLES;
	while (angle<0)
		angle+=ANGLES;

	if (ob->state->rotate == 2)             // 2 rotation pain frame
		return 4*(angle/(ANGLES/2));        // seperated by 3 (art layout...)

	return angle/(ANGLES/8);
}


/*
=====================
=
= DrawScaleds
=
= Draws all objects that are visable
=
=====================
*/

#define MAXVISABLE	50

// T09: a spotvis entry is set this frame when it holds this frame's stamp (else: when nonzero)
#define SPOTSET(b)	((b) == stamp)

//
// T09: the actor test below (its tile, or one of the eight around it that is not a wall, seen
// this frame), with the stamp in AL. In C the stamp lives in a stack slot (no byte register is
// free), which costs 3 bus bytes more per test than the original compare with 0; here each test
// is cmp al,[si+d8], one byte shorter than the original cmp byte [si+d8],0. The tests and their
// order are the C expression's (all are reads, so the result is the same).
//
int SpotSeen (byte *visspot, byte *tilespot, byte stamp);
#pragma aux SpotSeen = \
	"cmp al,[si]"				\
	"je short seen"				\
	"cmp al,[si-1]"				\
	"jne short n1"				\
	"cmp byte ptr [di-1],0"		\
	"je short seen"				\
"n1: cmp al,[si+1]"				\
	"jne short n2"				\
	"cmp byte ptr [di+1],0"		\
	"je short seen"				\
"n2: cmp al,[si-65]"			\
	"jne short n3"				\
	"cmp byte ptr [di-65],0"	\
	"je short seen"				\
"n3: cmp al,[si-64]"			\
	"jne short n4"				\
	"cmp byte ptr [di-64],0"	\
	"je short seen"				\
"n4: cmp al,[si-63]"			\
	"jne short n5"				\
	"cmp byte ptr [di-63],0"	\
	"je short seen"				\
"n5: cmp al,[si+65]"			\
	"jne short n6"				\
	"cmp byte ptr [di+65],0"	\
	"je short seen"				\
"n6: cmp al,[si+64]"			\
	"jne short n7"				\
	"cmp byte ptr [di+64],0"	\
	"je short seen"				\
"n7: cmp al,[si+63]"			\
	"jne short notseen"			\
	"cmp byte ptr [di+63],0"	\
	"je short seen"				\
"notseen: xor ax,ax"			\
	"jmp short done"			\
"seen: mov ax,1"				\
"done:"							\
	parm [si] [di] [al] value [ax] modify exact [ax];

typedef struct
{
	int	viewx,
		viewheight,
		shapenum;
} visobj_t;

visobj_t	vislist[MAXVISABLE],*visptr,*visstep,*farthest;

/*
=====================
=
= DrawScaleds (T21)
=
= The same objects, the same game-logic side effects (GetBonus, active,
= FL_VISABLE, TransformActor's fields) and the same drawing order:
=
= - statics: the visspot test first (most statics are not in a visible
=   tile), with the list pointer and its end in registers;
= - actors: one OR of the nine spotvis bytes around the actor; when it is
=   zero none of the nine tiles is visible and the original test is false
=   (each of its terms needs a set spotvis byte). Otherwise the original
=   test, unchanged;
= - the draw order: the original selection sort picks the first object with
=   the least viewheight each time, so it is a stable ascending sort. A
=   stable insertion sort of pointers gives the same order in O(n) to
=   O(n^2/2) cheap steps instead of n^2 heavy ones;
=
= With T09 (spotvis holds a frame stamp): a tile is seen when its entry is
= this frame's stamp. The statics compare with the stamp in AL; the actors
= take T09's SpotSeen test as it is (an OR of stamps says nothing).
=
=====================
*/

// the next static from si on (si itself included) whose tile is visible,
// or last (dx) if none; si != last on entry. 15 code bytes per static
statobj_t *NextVisStatic (statobj_t *si, statobj_t *last, byte stamp);
#pragma aux NextVisStatic =		\
	"next:	mov bx,[si+2]"		\
	"	cmp al,[bx]"			\
	"	je found"				\
	"	add si,8"				\
	"	cmp si,dx"				\
	"	jne next"				\
	"found:"					\
	parm [si] [dx] [al] value [si] modify exact [si bx];

// nonzero when any of the nine spotvis bytes around p is set
byte VisNine (byte *p);
#pragma aux VisNine =			\
	"mov ax,[bx-65]"			\
	"or ax,[bx-1]"				\
	"or ax,[bx+63]"				\
	"or al,[bx-63]"				\
	"or al,[bx+1]"				\
	"or al,[bx+65]"				\
	"or al,ah"					\
	parm [bx] value [al] modify exact [ax];

/*
=====================
=
= SP2B: DrawScaleds' two scans, tighter
=
= - statics: the list end is a sentinel. For the scan, the slot at
=   laststatobj (the first unused one) gets a visspot that points at
=   spotstamp, so the scan stops there without a bound test, two statics
=   per loop; the slot's old pointer is put back after the loop. (With the
=   list full, laststatobj is past the array: T21's bounded scan.)
= - actors: SP2NextActor (WL_SC_A.ASM) walks the list from obj->next on and
=   returns the next actor with a shape whose nine-tile test (T09's
=   SpotSeen, the same reads in the same order) holds, clearing FL_VISABLE
=   on the ones whose test fails, as the C loop does; actors without a
=   shape are passed over untouched. The rest stays in C.
=
=====================
*/

// the next static from si on (si included) whose visspot holds the stamp; the sentinel at the
// list end always does. Two statics per loop
statobj_t *SP2NextStatic (statobj_t *si, byte stamp);
#pragma aux SP2NextStatic =		\
	"next:	mov bx,[si+2]"		\
	"	cmp al,[bx]"			\
	"	je found"				\
	"	mov bx,[si+10]"			\
	"	add si,16"				\
	"	cmp al,[bx]"			\
	"	jne next"				\
	"	sub si,8"				\
	"found:"					\
	parm [si] [al] value [si] modify exact [si bx];

objtype *SP2NextActor (objtype *obj, unsigned stamp);
#pragma aux SP2NextActor "_*" parm [bx] [ax] value [bx] modify exact [bx si di];

// SP4B: SP2NextStatic eight statics a loop, each a pointer read and a
// scasb (ES = DS); the same statics in the same order, the same stop (the sentinel at the latest)
statobj_t *SP4NextStatic (statobj_t *si, byte stamp);
#pragma aux SP4NextStatic =		\
	"push ds"					\
	"pop es"					\
	"next:	mov di,[si+2]"		\
	"	scasb"					\
	"	je f0"					\
	"	mov di,[si+10]"			\
	"	scasb"					\
	"	je f1"					\
	"	mov di,[si+18]"			\
	"	scasb"					\
	"	je f2"					\
	"	mov di,[si+26]"			\
	"	scasb"					\
	"	je f3"					\
	"	mov di,[si+34]"			\
	"	scasb"					\
	"	je f4"					\
	"	mov di,[si+42]"			\
	"	scasb"					\
	"	je f5"					\
	"	mov di,[si+50]"			\
	"	scasb"					\
	"	je f6"					\
	"	mov di,[si+58]"			\
	"	add si,64"				\
	"	scasb"					\
	"	jne next"				\
	"	sub si,8"				\
	"	jmp f0"					\
	"f1:	add si,8"			\
	"	jmp f0"					\
	"f2:	add si,16"			\
	"	jmp f0"					\
	"f3:	add si,24"			\
	"	jmp f0"					\
	"f4:	add si,32"			\
	"	jmp f0"					\
	"f5:	add si,40"			\
	"	jmp f0"					\
	"f6:	add si,48"			\
	"f0:"						\
	parm [si] [al] value [si] modify exact [si di es];
#define SP2NextStatic(s,st)	SP4NextStatic (s,st)

//
// SP2C: TransformActor and TransformTile in assembly (WL_SC_A.ASM),
// with ny*scale and its division by nx inline. The same results (checked case by
// case against these C functions' arithmetic). They keep every register but
// AX, as the C functions do.
//
void SP2TransformActor (objtype *ob);
#pragma aux SP2TransformActor "_*" parm [ax] modify exact [ax];
boolean SP2TransformTile (int tx, int ty, int *dispx, int *dispheight);
#pragma aux SP2TransformTile "_*" parm [ax] [dx] [bx] [cx] value [ax] modify exact [ax];
#define TransformActor(ob)			SP2TransformActor (ob)
#define TransformTile(x,y,px,ph)	SP2TransformTile (x,y,px,ph)


//
// SP3C: the draw order and the draws in assembly (WL_SC_A.ASM): the same
// stable insertion sort of vislist[0..n-1] by viewheight, then ScaleShape's work for each in
// that order (PM_GetSpritePage, the scale checks, ScaleShapeA; SP3ScaleShapeC for leftpix 0).
//
void SP3DrawVis (int n);
#pragma aux SP3DrawVis "_*" parm [ax] modify [ax bx cx dx si di es];

void DrawScaleds (void)
{
	int 		i,j,numvisable,height;
	byte		*tilespot,*visspot;
	unsigned	spotloc;
	statobj_t	*statptr,*last;
	objtype		*obj;
	visobj_t	*vp,*vmax,*t;
	visobj_t	*order[MAXVISABLE];
	byte		stamp = spotstamp;
	byte		*sentspot;

	vp = &vislist[0];
	vmax = &vislist[MAXVISABLE-1];
	last = laststatobj;				// GetBonus does not change it

//
// place static objects
//
	if (last != &statobjlist[MAXSTATS])
	{
		sentspot = last->visspot;
		last->visspot = &spotstamp;			// the sentinel: its "tile" holds the stamp
	}
	for (statptr = &statobjlist[0] ; statptr != last ; statptr++)
	{
		if (last != &statobjlist[MAXSTATS])
			statptr = SP2NextStatic (statptr,stamp);	// stops at last at the latest
		else
		statptr = NextVisStatic (statptr,last,stamp);	// skip the statics not visable
		if (statptr == last)
			break;

		if ((vp->shapenum = statptr->shapenum) == -1)
			continue;						// object has been deleted

		if (TransformTile (statptr->tilex,statptr->tiley
			,&vp->viewx,&vp->viewheight) && statptr->flags & FL_BONUS)
		{
			GetBonus (statptr);
			continue;
		}

		if (!vp->viewheight)
			continue;						// to close to the object

		if (vp < vmax)						// don't let it overflow
			vp++;
	}
	if (last != &statobjlist[MAXSTATS])
		last->visspot = sentspot;

//
// place active objects
//
	for (obj = player ; (obj = SP2NextActor (obj,stamp)) != NULL ; )
	{
		vp->shapenum = obj->state->shapenum;	// (nonzero, and the tiles are seen)
		{
			obj->active = true;
			TransformActor (obj);
			if (!obj->viewheight)
				continue;						// too close or far away

			vp->viewx = obj->viewx;
			vp->viewheight = obj->viewheight;
			if (vp->shapenum == -1)
				vp->shapenum = obj->temp1;	// special shape

			if (obj->state->rotate)
				vp->shapenum += CalcRotate (obj);

			if (vp < vmax)					// don't let it overflow
				vp++;
			obj->flags |= FL_VISABLE;
		}
	}
	visptr = vp;

//
// draw from back to front: stable sort by viewheight, ascending
//
	numvisable = vp-&vislist[0];

	if (!numvisable)
		return;									// no visable objects

	SP3DrawVis (numvisable);
}

//==========================================================================

/*
==============
=
= DrawPlayerWeapon
=
= Draw the player's hands
=
==============
*/

int	weaponscale[NUMWEAPONS] = {SPR_KNIFEREADY,SPR_PISTOLREADY
	,SPR_MACHINEGUNREADY,SPR_CHAINREADY};

void DrawPlayerWeapon (void)
{
	int	shapenum;

#ifndef SPEAR
	if (gamestate.victoryflag)
	{
		if (player->state == &s_deathcam && (TimeCount&32) )
			SimpleScaleShape(viewwidth/2,SPR_DEATHCAM,viewheight+1);
		return;
	}
#endif

	if (gamestate.weapon != -1)
	{
		shapenum = weaponscale[gamestate.weapon]+gamestate.weaponframe;
		SimpleScaleShape(viewwidth/2,shapenum,viewheight+1);
	}

	if (demorecord || demoplayback)
		SimpleScaleShape(viewwidth/2,SPR_DEMO,viewheight+1);
}


//==========================================================================


/*
=====================
=
= CalcTics
=
=====================
*/

void CalcTics (void)
{
	long	newtime,oldtimecount;

//
// calculate tics since last refresh for adaptive timing
//
	if (lasttimecount > TimeCount)
		TimeCount = lasttimecount;		// if the game was paused a LONG time

	do
	{
		newtime = TimeCount;
		tics = newtime-lasttimecount;
	} while (!tics);			// make sure at least one tic passes

	lasttimecount = newtime;

#ifdef FILEPROFILE
		strcpy (scratch,"\tTics:");
		itoa (tics,str,10);
		strcat (scratch,str);
		strcat (scratch,"\n");
		write (profilehandle,scratch,strlen(scratch));
#endif

	if (tics>MAXTICS)
	{
		TimeCount -= (tics-MAXTICS);
		tics = MAXTICS;
	}
}


//==========================================================================


/*
========================
=
= FixOfs
=
========================
*/

void	FixOfs (void)
{
	VW_ScreenToScreen (displayofs,bufferofs,viewwidth/8,viewheight);
}


//==========================================================================



/*
====================
=
= WallRefresh
=
====================
*/

void WallRefresh (void)
{
//
// set up variables for this view
//
	viewangle = player->angle;
	midangle = viewangle*(FINEANGLES/ANGLES);
	viewsin = sintable[viewangle];
	viewcos = costable[viewangle];
	viewx = player->x - FixedByFrac(focallength,viewcos);
	viewy = player->y + FixedByFrac(focallength,viewsin);

	focaltx = viewx>>TILESHIFT;
	focalty = viewy>>TILESHIFT;

	viewtx = player->x >> TILESHIFT;
	viewty = player->y >> TILESHIFT;

	xpartialdown = viewx&(TILEGLOBAL-1);
	xpartialup = TILEGLOBAL-xpartialdown;
	ypartialdown = viewy&(TILEGLOBAL-1);
	ypartialup = TILEGLOBAL-ypartialdown;

	lastside = -1;			// the first pixel is on a new wall
	AsmRefresh ();
	ScalePost ();			// no more optimization on last post
}

//==========================================================================


//==========================================================================


/*
========================
=
= ThreeDRefresh
=
========================
*/

void	ThreeDRefresh (void)
{
	int tracedir;


// this wouldn't need to be done except for my debugger/video wierdness
	outportb (SC_INDEX,SC_MAPMASK);

//
// clear out the traced array
//
	// T09: a new stamp marks this frame's tiles; the old entries no longer match it. The array
	// is cleared only when the stamp wraps, so no entry can hold a stale copy of a reused stamp.
	if (!++spotstamp)
	{
	_asm {
	mov	ax,ds
	mov	es,ax
	mov	di,offset spotvis
	xor	ax,ax
	mov	cx,2048							// 64*64 / 2
	rep stosw
	}
		spotstamp = 1;
	}

	bufferofs += screenofs;


//
// follow the walls from there to the right, drawwing as we go
//
	VGAClearScreen ();

	WallRefresh ();

//
// draw all the scaled images
//
	DrawScaleds();			// draw scaled stuff
	DrawPlayerWeapon ();	// draw player's hands


//
// show screen and time last cycle
//
	if (fizzlein)
	{
		FizzleFade(bufferofs,displayofs+screenofs,viewwidth,viewheight,20,false);
		fizzlein = false;

		TimeCount = 0; lasttimecount = 0;	// don't make a big tic count (not chained: volatile)

	}

	bufferofs -= screenofs;
	displayofs = bufferofs;

	_asm {
	cli
	mov	cx,displayofs
	mov	dx,3d4h		// CRTC address register
	mov	al,0ch		// start address high register
	out	dx,al
	inc	dx
	mov	al,ch
	out	dx,al   	// set the high byte
	sti
	}

	bufferofs += SCREENSIZE;
	if (bufferofs > PAGE3START)
		bufferofs = PAGE1START;

	frameon++;
	PM_NextFrame();
}


//===========================================================================
