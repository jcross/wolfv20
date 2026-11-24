// WL_STATE.C

#include "WL_DEF.H"

/*
=============================================================================

						 LOCAL CONSTANTS

=============================================================================
*/


/*
=============================================================================

						 GLOBAL VARIABLES

=============================================================================
*/


dirtype opposite[9] =
	{west,southwest,south,southeast,east,northeast,north,northwest,nodir};

dirtype diagonal[9][9] =
{
/* east */	{nodir,nodir,northeast,nodir,nodir,nodir,southeast,nodir,nodir},
			{nodir,nodir,nodir,nodir,nodir,nodir,nodir,nodir,nodir},
/* north */ {northeast,nodir,nodir,nodir,northwest,nodir,nodir,nodir,nodir},
			{nodir,nodir,nodir,nodir,nodir,nodir,nodir,nodir,nodir},
/* west */  {nodir,nodir,northwest,nodir,nodir,nodir,southwest,nodir,nodir},
			{nodir,nodir,nodir,nodir,nodir,nodir,nodir,nodir,nodir},
/* south */ {southeast,nodir,nodir,nodir,southwest,nodir,nodir,nodir,nodir},
			{nodir,nodir,nodir,nodir,nodir,nodir,nodir,nodir,nodir},
			{nodir,nodir,nodir,nodir,nodir,nodir,nodir,nodir,nodir}
};



void	SpawnNewObj (unsigned tilex, unsigned tiley, statetype *state);
void	NewState (objtype *ob, statetype *state);

boolean TryWalk (objtype *ob);
void	MoveObj (objtype *ob, long move);

void	KillActor (objtype *ob);
void	DamageActor (objtype *ob, unsigned damage);

boolean CheckLine (objtype *ob);
void FirstSighting (objtype *ob);
boolean	CheckSight (objtype *ob);

/*
=============================================================================

						 LOCAL VARIABLES

=============================================================================
*/



//===========================================================================


/*
===================
=
= SpawnNewObj
=
= Spaws a new actor at the given TILE coordinates, with the given state, and
= the given size in GLOBAL units.
=
= new			= a pointer to an initialized new actor
=
===================
*/

void SpawnNewObj (unsigned tilex, unsigned tiley, statetype *state)
{
	GetNewActor ();
	new->state = state;
	if (state->tictime)
		new->ticcount = US_RndT () % state->tictime;
	else
		new->ticcount = 0;

	new->tilex = tilex;
	new->tiley = tiley;
	new->x = ((long)tilex<<TILESHIFT)+TILEGLOBAL/2;
	new->y = ((long)tiley<<TILESHIFT)+TILEGLOBAL/2;
	new->dir = nodir;

	actorat[tilex][tiley] = new;
	new->areanumber =
		*(MAPSEG(0) + farmapylookup[new->tiley]+new->tilex) - AREATILE;
}



/*
===================
=
= NewState
=
= Changes ob to a new state, setting ticcount to the max for that state
=
===================
*/

void NewState (objtype *ob, statetype *state)
{
	ob->state = state;
	ob->ticcount = state->tictime;
}



/*
=============================================================================

				ENEMY TILE WORLD MOVEMENT CODE

=============================================================================
*/


/*
==================================
=
= TryWalk
=
= Attempts to move ob in its current (ob->dir) direction.
=
= If blocked by either a wall or an actor returns FALSE
=
= If move is either clear or blocked only by a door, returns TRUE and sets
=
= ob->tilex			= new destination
= ob->tiley
= ob->areanumber    = the floor tile number (0-(NUMAREAS-1)) of destination
= ob->distance  	= TILEGLOBAl, or -doornumber if a door is blocking the way
=
= If a door is in the way, an OpenDoor call is made to start it opening.
= The actor code should wait until
= 	doorobjlist[-ob->distance].action = dr_open, meaning the door has been
=	fully opened
=
==================================
*/

#define CHECKDIAG(x,y)								\
{                                                   \
	temp=(unsigned)actorat[x][y];                   \
	if (temp)                                       \
	{                                               \
		if (temp<256)                               \
			return false;                           \
		if (((objtype *)temp)->flags&FL_SHOOTABLE)  \
			return false;                           \
	}                                               \
}

#define CHECKSIDE(x,y)								\
{                                                   \
	temp=(unsigned)actorat[x][y];                   \
	if (temp)                                       \
	{                                               \
		if (temp<128)                               \
			return false;                           \
		if (temp<256)                               \
			doornum = temp&63;                      \
		else if (((objtype *)temp)->flags&FL_SHOOTABLE)\
			return false;                           \
	}                                               \
}


boolean TryWalk (objtype *ob)
{
	int			doornum;
	unsigned	temp;

	doornum = -1;

	if (ob->obclass == inertobj)
	{
		switch (ob->dir)
		{
		case north:
			ob->tiley--;
			break;

		case northeast:
			ob->tilex++;
			ob->tiley--;
			break;

		case east:
			ob->tilex++;
			break;

		case southeast:
			ob->tilex++;
			ob->tiley++;
			break;

		case south:
			ob->tiley++;
			break;

		case southwest:
			ob->tilex--;
			ob->tiley++;
			break;

		case west:
			ob->tilex--;
			break;

		case northwest:
			ob->tilex--;
			ob->tiley--;
			break;
		}
	}
	else
		switch (ob->dir)
		{
		case north:
			if (ob->obclass == dogobj || ob->obclass == fakeobj)
			{
				CHECKDIAG(ob->tilex,ob->tiley-1);
			}
			else
			{
				CHECKSIDE(ob->tilex,ob->tiley-1);
			}
			ob->tiley--;
			break;

		case northeast:
			CHECKDIAG(ob->tilex+1,ob->tiley-1);
			CHECKDIAG(ob->tilex+1,ob->tiley);
			CHECKDIAG(ob->tilex,ob->tiley-1);
			ob->tilex++;
			ob->tiley--;
			break;

		case east:
			if (ob->obclass == dogobj || ob->obclass == fakeobj)
			{
				CHECKDIAG(ob->tilex+1,ob->tiley);
			}
			else
			{
				CHECKSIDE(ob->tilex+1,ob->tiley);
			}
			ob->tilex++;
			break;

		case southeast:
			CHECKDIAG(ob->tilex+1,ob->tiley+1);
			CHECKDIAG(ob->tilex+1,ob->tiley);
			CHECKDIAG(ob->tilex,ob->tiley+1);
			ob->tilex++;
			ob->tiley++;
			break;

		case south:
			if (ob->obclass == dogobj || ob->obclass == fakeobj)
			{
				CHECKDIAG(ob->tilex,ob->tiley+1);
			}
			else
			{
				CHECKSIDE(ob->tilex,ob->tiley+1);
			}
			ob->tiley++;
			break;

		case southwest:
			CHECKDIAG(ob->tilex-1,ob->tiley+1);
			CHECKDIAG(ob->tilex-1,ob->tiley);
			CHECKDIAG(ob->tilex,ob->tiley+1);
			ob->tilex--;
			ob->tiley++;
			break;

		case west:
			if (ob->obclass == dogobj || ob->obclass == fakeobj)
			{
				CHECKDIAG(ob->tilex-1,ob->tiley);
			}
			else
			{
				CHECKSIDE(ob->tilex-1,ob->tiley);
			}
			ob->tilex--;
			break;

		case northwest:
			CHECKDIAG(ob->tilex-1,ob->tiley-1);
			CHECKDIAG(ob->tilex-1,ob->tiley);
			CHECKDIAG(ob->tilex,ob->tiley-1);
			ob->tilex--;
			ob->tiley--;
			break;

		case nodir:
			return false;

		default:
			Quit ("Walk: Bad dir");
		}

	if (doornum != -1)
	{
		OpenDoor (doornum);
		ob->distance = -doornum-1;
		return true;
	}


	ob->areanumber =
		*(MAPSEG(0) + farmapylookup[ob->tiley]+ob->tilex) - AREATILE;

	ob->distance = TILEGLOBAL;
	return true;
}



/*
==================================
=
= SelectDodgeDir
=
= Attempts to choose and initiate a movement for ob that sends it towards
= the player while dodging
=
= If there is no possible move (ob is totally surrounded)
=
= ob->dir			=	nodir
=
= Otherwise
=
= ob->dir			= new direction to follow
= ob->distance		= TILEGLOBAL or -doornumber
= ob->tilex			= new destination
= ob->tiley
= ob->areanumber    = the floor tile number (0-(NUMAREAS-1)) of destination
=
==================================
*/

void SelectDodgeDir (objtype *ob)
{
	int 		deltax,deltay,i;
	unsigned	absdx,absdy;
	dirtype 	dirtry[5];
	dirtype 	turnaround,tdir;

	if (ob->flags & FL_FIRSTATTACK)
	{
	//
	// turning around is only ok the very first time after noticing the
	// player
	//
		turnaround = nodir;
		ob->flags &= ~FL_FIRSTATTACK;
	}
	else
		turnaround=opposite[ob->dir];

	deltax = player->tilex - ob->tilex;
	deltay = player->tiley - ob->tiley;

//
// arange 5 direction choices in order of preference
// the four cardinal directions plus the diagonal straight towards
// the player
//

	if (deltax>0)
	{
		dirtry[1]= east;
		dirtry[3]= west;
	}
	else
	{
		dirtry[1]= west;
		dirtry[3]= east;
	}

	if (deltay>0)
	{
		dirtry[2]= south;
		dirtry[4]= north;
	}
	else
	{
		dirtry[2]= north;
		dirtry[4]= south;
	}

//
// randomize a bit for dodging
//
	absdx = abs(deltax);
	absdy = abs(deltay);

	if (absdx > absdy)
	{
		tdir = dirtry[1];
		dirtry[1] = dirtry[2];
		dirtry[2] = tdir;
		tdir = dirtry[3];
		dirtry[3] = dirtry[4];
		dirtry[4] = tdir;
	}

	if (US_RndT() < 128)
	{
		tdir = dirtry[1];
		dirtry[1] = dirtry[2];
		dirtry[2] = tdir;
		tdir = dirtry[3];
		dirtry[3] = dirtry[4];
		dirtry[4] = tdir;
	}

	dirtry[0] = diagonal [ dirtry[1] ] [ dirtry[2] ];

//
// try the directions util one works
//
	for (i=0;i<5;i++)
	{
		if ( dirtry[i] == nodir || dirtry[i] == turnaround)
			continue;

		ob->dir = dirtry[i];
		if (TryWalk(ob))
			return;
	}

//
// turn around only as a last resort
//
	if (turnaround != nodir)
	{
		ob->dir = turnaround;

		if (TryWalk(ob))
			return;
	}

	ob->dir = nodir;
}


/*
============================
=
= SelectChaseDir
=
= As SelectDodgeDir, but doesn't try to dodge
=
============================
*/

void SelectChaseDir (objtype *ob)
{
	int deltax,deltay,i;
	dirtype d[3];
	dirtype tdir, olddir, turnaround;


	olddir=ob->dir;
	turnaround=opposite[olddir];

	deltax=player->tilex - ob->tilex;
	deltay=player->tiley - ob->tiley;

	d[1]=nodir;
	d[2]=nodir;

	if (deltax>0)
		d[1]= east;
	else if (deltax<0)
		d[1]= west;
	if (deltay>0)
		d[2]=south;
	else if (deltay<0)
		d[2]=north;

	if (abs(deltay)>abs(deltax))
	{
		tdir=d[1];
		d[1]=d[2];
		d[2]=tdir;
	}

	if (d[1]==turnaround)
		d[1]=nodir;
	if (d[2]==turnaround)
		d[2]=nodir;


	if (d[1]!=nodir)
	{
		ob->dir=d[1];
		if (TryWalk(ob))
			return;     /*either moved forward or attacked*/
	}

	if (d[2]!=nodir)
	{
		ob->dir=d[2];
		if (TryWalk(ob))
			return;
	}

/* there is no direct path to the player, so pick another direction */

	if (olddir!=nodir)
	{
		ob->dir=olddir;
		if (TryWalk(ob))
			return;
	}

	if (US_RndT()>128) 	/*randomly determine direction of search*/
	{
		for (tdir=north;tdir<=west;tdir++)
		{
			if (tdir!=turnaround)
			{
				ob->dir=tdir;
				if ( TryWalk(ob) )
					return;
			}
		}
	}
	else
	{
		for (tdir=west;tdir>=north;tdir--)
		{
			if (tdir!=turnaround)
			{
			  ob->dir=tdir;
			  if ( TryWalk(ob) )
				return;
			}
		}
	}

	if (turnaround !=  nodir)
	{
		ob->dir=turnaround;
		if (ob->dir != nodir)
		{
			if ( TryWalk(ob) )
				return;
		}
	}

	ob->dir = nodir;		// can't move
}


/*
============================
=
= SelectRunDir
=
= Run Away from player
=
============================
*/

void SelectRunDir (objtype *ob)
{
	int deltax,deltay,i;
	dirtype d[3];
	dirtype tdir, olddir, turnaround;


	deltax=player->tilex - ob->tilex;
	deltay=player->tiley - ob->tiley;

	if (deltax<0)
		d[1]= east;
	else
		d[1]= west;
	if (deltay<0)
		d[2]=south;
	else
		d[2]=north;

	if (abs(deltay)>abs(deltax))
	{
		tdir=d[1];
		d[1]=d[2];
		d[2]=tdir;
	}

	ob->dir=d[1];
	if (TryWalk(ob))
		return;     /*either moved forward or attacked*/

	ob->dir=d[2];
	if (TryWalk(ob))
		return;

/* there is no direct path to the player, so pick another direction */

	if (US_RndT()>128) 	/*randomly determine direction of search*/
	{
		for (tdir=north;tdir<=west;tdir++)
		{
			ob->dir=tdir;
			if ( TryWalk(ob) )
				return;
		}
	}
	else
	{
		for (tdir=west;tdir>=north;tdir--)
		{
			ob->dir=tdir;
			if ( TryWalk(ob) )
			  return;
		}
	}

	ob->dir = nodir;		// can't move
}


/*
=================
=
= MoveObj
=
= Moves ob be move global units in ob->dir direction
= Actors are not allowed to move inside the player
= Does NOT check to see if the move is tile map valid
=
= ob->x			= adjusted for new position
= ob->y
=
=================
*/

void MoveObj (objtype *ob, long move)
{
	long	deltax,deltay;

	switch (ob->dir)
	{
	case north:
		ob->y -= move;
		break;
	case northeast:
		ob->x += move;
		ob->y -= move;
		break;
	case east:
		ob->x += move;
		break;
	case southeast:
		ob->x += move;
		ob->y += move;
		break;
	case south:
		ob->y += move;
		break;
	case southwest:
		ob->x -= move;
		ob->y += move;
		break;
	case west:
		ob->x -= move;
		break;
	case northwest:
		ob->x -= move;
		ob->y -= move;
		break;

	case nodir:
		return;

	default:
		Quit ("MoveObj: bad dir!");
	}

//
// check to make sure it's not on top of player
//
	if (areabyplayer[ob->areanumber])
	{
		deltax = ob->x - player->x;
		if (deltax < -MINACTORDIST || deltax > MINACTORDIST)
			goto moveok;
		deltay = ob->y - player->y;
		if (deltay < -MINACTORDIST || deltay > MINACTORDIST)
			goto moveok;

		if (ob->obclass == ghostobj || ob->obclass == spectreobj)
			TakeDamage (tics*2,ob);

	//
	// back up
	//
		switch (ob->dir)
		{
		case north:
			ob->y += move;
			break;
		case northeast:
			ob->x -= move;
			ob->y += move;
			break;
		case east:
			ob->x -= move;
			break;
		case southeast:
			ob->x -= move;
			ob->y -= move;
			break;
		case south:
			ob->y -= move;
			break;
		case southwest:
			ob->x += move;
			ob->y -= move;
			break;
		case west:
			ob->x += move;
			break;
		case northwest:
			ob->x += move;
			ob->y += move;
			break;

		case nodir:
			return;
		}
		return;
	}
moveok:
	ob->distance -=move;
}

/*
=============================================================================

							STUFF

=============================================================================
*/

/*
===============
=
= DropItem
=
= Tries to drop a bonus item somewhere in the tiles surrounding the
= given tilex/tiley
=
===============
*/

void DropItem (stat_t itemtype, int tilex, int tiley)
{
	int	x,y,xl,xh,yl,yh;

//
// find a free spot to put it in
//
	if (!actorat[tilex][tiley])
	{
		PlaceItemType (itemtype, tilex,tiley);
		return;
	}

	xl = tilex-1;
	xh = tilex+1;
	yl = tiley-1;
	yh = tiley+1;

	for (x=xl ; x<= xh ; x++)
		for (y=yl ; y<= yh ; y++)
			if (!actorat[x][y])
			{
				PlaceItemType (itemtype, x,y);
				return;
			}
}



/*
===============
=
= KillActor
=
===============
*/

void KillActor (objtype *ob)
{
	int	tilex,tiley;

	tilex = ob->tilex = ob->x >> TILESHIFT;		// drop item on center
	tiley = ob->tiley = ob->y >> TILESHIFT;

	switch (ob->obclass)
	{
	case guardobj:
		GivePoints (100);
		NewState (ob,&s_grddie1);
		PlaceItemType (bo_clip2,tilex,tiley);
		break;

	case officerobj:
		GivePoints (400);
		NewState (ob,&s_ofcdie1);
		PlaceItemType (bo_clip2,tilex,tiley);
		break;

	case mutantobj:
		GivePoints (700);
		NewState (ob,&s_mutdie1);
		PlaceItemType (bo_clip2,tilex,tiley);
		break;

	case ssobj:
		GivePoints (500);
		NewState (ob,&s_ssdie1);
		if (gamestate.bestweapon < wp_machinegun)
			PlaceItemType (bo_machinegun,tilex,tiley);
		else
			PlaceItemType (bo_clip2,tilex,tiley);
		break;

	case dogobj:
		GivePoints (200);
		NewState (ob,&s_dogdie1);
		break;

#ifndef SPEAR
	case bossobj:
		GivePoints (5000);
		NewState (ob,&s_bossdie1);
		PlaceItemType (bo_key1,tilex,tiley);
		break;

	case gretelobj:
		GivePoints (5000);
		NewState (ob,&s_greteldie1);
		PlaceItemType (bo_key1,tilex,tiley);
		break;

	case giftobj:
		GivePoints (5000);
		gamestate.killx = player->x;
		gamestate.killy = player->y;
		NewState (ob,&s_giftdie1);
		break;

	case fatobj:
		GivePoints (5000);
		gamestate.killx = player->x;
		gamestate.killy = player->y;
		NewState (ob,&s_fatdie1);
		break;

	case schabbobj:
		GivePoints (5000);
		gamestate.killx = player->x;
		gamestate.killy = player->y;
		NewState (ob,&s_schabbdie1);
		A_DeathScream(ob);
		break;
	case fakeobj:
		GivePoints (2000);
		NewState (ob,&s_fakedie1);
		break;

	case mechahitlerobj:
		GivePoints (5000);
		NewState (ob,&s_mechadie1);
		break;
	case realhitlerobj:
		GivePoints (5000);
		gamestate.killx = player->x;
		gamestate.killy = player->y;
		NewState (ob,&s_hitlerdie1);
		A_DeathScream(ob);
		break;
#else
	case spectreobj:
		GivePoints (200);
		NewState (ob,&s_spectredie1);
		break;

	case angelobj:
		GivePoints (5000);
		NewState (ob,&s_angeldie1);
		break;

	case transobj:
		GivePoints (5000);
		NewState (ob,&s_transdie0);
		PlaceItemType (bo_key1,tilex,tiley);
		break;

	case uberobj:
		GivePoints (5000);
		NewState (ob,&s_uberdie0);
		PlaceItemType (bo_key1,tilex,tiley);
		break;

	case willobj:
		GivePoints (5000);
		NewState (ob,&s_willdie1);
		PlaceItemType (bo_key1,tilex,tiley);
		break;

	case deathobj:
		GivePoints (5000);
		NewState (ob,&s_deathdie1);
		PlaceItemType (bo_key1,tilex,tiley);
		break;
#endif
	}

	gamestate.killcount++;
	ob->flags &= ~FL_SHOOTABLE;
	actorat[ob->tilex][ob->tiley] = NULL;
	ob->flags |= FL_NONMARK;
}



/*
===================
=
= DamageActor
=
= Called when the player succesfully hits an enemy.
=
= Does damage points to enemy ob, either putting it into a stun frame or
= killing it.
=
===================
*/

void DamageActor (objtype *ob, unsigned damage)
{
	madenoise = true;

//
// do double damage if shooting a non attack mode actor
//
	if ( !(ob->flags & FL_ATTACKMODE) )
		damage <<= 1;

	ob->hitpoints -= damage;

	if (ob->hitpoints<=0)
		KillActor (ob);
	else
	{
		if (! (ob->flags & FL_ATTACKMODE) )
			FirstSighting (ob);		// put into combat mode

		switch (ob->obclass)		// dogs only have one hit point
		{
		case guardobj:
			if (ob->hitpoints&1)
				NewState (ob,&s_grdpain);
			else
				NewState (ob,&s_grdpain1);
			break;

		case officerobj:
			if (ob->hitpoints&1)
				NewState (ob,&s_ofcpain);
			else
				NewState (ob,&s_ofcpain1);
			break;

		case mutantobj:
			if (ob->hitpoints&1)
				NewState (ob,&s_mutpain);
			else
				NewState (ob,&s_mutpain1);
			break;

		case ssobj:
			if (ob->hitpoints&1)
				NewState (ob,&s_sspain);
			else
				NewState (ob,&s_sspain1);

			break;

		}
	}
}

/*
=============================================================================

							CHECKSIGHT

=============================================================================
*/


/*
=====================
=
= CheckLine
=
= Returns true if a straight line between the player and ob is unobstructed
=
=====================
*/

/*
	T41A: CheckLine without Watcom's long arithmetic. Exact:
	- ob->x >> UNSIGNEDSHIFT, truncated to 16 bits, is bits 8-23 of x: the word at byte 1 of
	  the long (Watcom: an 8-pass sar/rcr loop).
	- ((long)delta<<8)/deltafrac, clamped to +-0x7fff (Watcom: an 8-pass shl/rcl loop and
	  __I4D): for deltafrac > 0 the quotient's magnitude is |delta|*256 / deltafrac, and
	  |delta|*256 < 2^24. When its high word is below deltafrac, one DIV gives the quotient
	  (< 65536); otherwise the quotient is >= 65536 and clamps to 0x7fff. C division truncates
	  toward zero, so the sign goes back on after the clamp. deltafrac <= 0 (it cannot happen:
	  the tiles differ) runs the original expression.
	- ((long)step*partial)>>8, truncated to int (Watcom: __I4M and an 8-pass loop): the product
	  fits in 32 bits, so IMUL gives it, and bits 8-23 of DX:AX are the result.
	- abs() inline (the same two's complement result, -32768 included) instead of a far call.
*/
#define T41HI8(l)	(*(int *)((byte *)&(l) + 1))
#define T41ABS(v)	((v) < 0 ? -(v) : (v))

int T41Step (int delta, int deltafrac);
#pragma aux T41Step =	\
	"cwd"				\
	"xor ax,dx"			\
	"sub ax,dx"			\
	"mov cx,dx"			\
	"mov dl,ah"			\
	"xor dh,dh"			\
	"mov ah,al"			\
	"xor al,al"			\
	"cmp dx,bx"			\
	"jae clamp"			\
	"div bx"			\
	"cmp ax,0x7fff"		\
	"jbe sgn"			\
"clamp: mov ax,0x7fff"	\
"sgn: xor ax,cx"		\
	"sub ax,cx"			\
	parm [ax] [bx] value [ax] modify exact [ax cx dx];

int T41MulShr8 (int a, int b);
#pragma aux T41MulShr8 =	\
	"imul dx"			\
	"mov al,ah"			\
	"mov ah,dl"			\
	parm [ax] [dx] value [ax] modify exact [ax dx];

static int T41StepC (int delta, int deltafrac)
{
	long	ltemp;

	ltemp = ((long)delta<<8)/deltafrac;
	if (ltemp > 0x7fffl)
		return 0x7fff;
	else if (ltemp < -0x7fffl)
		return -0x7fff;
	return ltemp;
}

#define T41STEP(d,f)	((f) > 0 ? T41Step(d,f) : T41StepC(d,f))

/*
	T41D (with T41A): CheckLine's two tile walks in assembly. Watcom
	keeps the walk's variables in stack slots (about 36 code bytes and 11 data bytes a tile);
	here they live in registers. The same tiles are read in the same order, with the same
	tests: 0 goes on, 1-127 (a wall) blocks, 128-255 (a door) blocks when the intercept,
	frac - step/2 (C division: truncated toward zero), is above doorposition[tile & 0x7f].
	The walk ends when the major coordinate reaches its end, as the do-while does.
	T41LineX: x is the major coordinate, kept as x*64 in SI (CX = xstep*64); the minor one is
	y = frac>>8 (arithmetic), the sign-extended high byte of DX. Comparing x*64 instead of x
	(mod 2^16) ends the walk at the same tile while the walk is at most 1024 tiles long, so
	CheckLine uses it only then (a map is 64 tiles: always). T41LineY: y in SI (CX = ystep),
	x = frac>>8, times 64. Both return 1 when the walk ends unblocked, 0 when blocked.
*/
int T41LineX (int frac, int step, int start, int end, int inc);
#pragma aux T41LineX =			\
	"push bp"					\
	"mov bp,ax"					\
"lxl: mov al,dh"				\
	"cbw"						\
	"mov bx,ax"					\
	"add dx,bp"					\
	"mov al,tilemap[bx+si]"		\
	"add si,cx"					\
	"test al,al"				\
	"jnz lxd"					\
"lxn: cmp si,di"				\
	"jne lxl"					\
	"mov ax,1"					\
	"jmp short lxo"				\
"lxd: jns lxb"					\
	"and ax,0x7f"				\
	"mov bx,ax"					\
	"shl bx,1"					\
	"mov ax,bp"					\
	"or ax,ax"					\
	"jns lxh"					\
	"inc ax"					\
"lxh: sar ax,1"					\
	"sub ax,dx"					\
	"neg ax"					\
	"cmp ax,doorposition[bx]"	\
	"jbe lxn"					\
"lxb: xor ax,ax"				\
"lxo: pop bp"					\
	parm [dx] [ax] [si] [di] [cx] value [ax] modify exact [ax bx dx si];

int T41LineY (int frac, int step, int start, int end, int inc);
#pragma aux T41LineY =			\
	"push bp"					\
	"mov bp,ax"					\
"lyl: mov al,dh"				\
	"cbw"						\
	"shl ax,6"					\
	"mov bx,ax"					\
	"add dx,bp"					\
	"mov al,tilemap[bx+si]"		\
	"add si,cx"					\
	"test al,al"				\
	"jnz lyd"					\
"lyn: cmp si,di"				\
	"jne lyl"					\
	"mov ax,1"					\
	"jmp short lyo"				\
"lyd: jns lyb"					\
	"and ax,0x7f"				\
	"mov bx,ax"					\
	"shl bx,1"					\
	"mov ax,bp"					\
	"or ax,ax"					\
	"jns lyh"					\
	"inc ax"					\
"lyh: sar ax,1"					\
	"sub ax,dx"					\
	"neg ax"					\
	"cmp ax,doorposition[bx]"	\
	"jbe lyn"					\
"lyb: xor ax,ax"				\
"lyo: pop bp"					\
	parm [dx] [ax] [si] [di] [cx] value [ax] modify exact [ax bx dx si];

/*
	LGE: the whole of T41's CheckLine in one assembly sequence
	(LGCheckLine): the set-up of both walks in registers (Watcom kept the sixteen ints in stack
	slots: about 1,300 clocks a call before the first tile), then T41D's two walks, the same
	instructions. The same arithmetic as the C below, step by step: x1/y1 the words at byte 1
	of ob->x/ob->y, xt1/yt1 = x1>>8, y1>>8 (arithmetic), x2/y2 = plux/pluy, xt2/yt2 = the
	player's tiles; xdist = abs(xt2-xt1) (two's complement, -32768 stays negative), the walk
	when xdist > 0; xstep from the signed compare xt2 > xt1; partial; deltafrac = abs(x2-x1);
	T41Step's division; T41MulShr8; T41LineX's arguments; then the same for y with T41LineY.
	It returns 0 (blocked), 1 (clear) or 2: the cases the C below handles another way
	(xdist > 1024: the C walk; deltafrac <= 0: T41StepC). Then CheckLine runs the C, which
	gives the original result: CheckLine reads memory and writes nothing, so running it again
	is the same as running it once.
*/
static boolean CheckLineT41 (objtype *ob);

int LGCheckLine (objtype *ob);
#pragma aux LGCheckLine =				\
	"push bp"							\
	"mov si,word ptr [bx+11h]"			\
	"mov di,word ptr [bx+15h]"			\
	"mov bx,word ptr player"			\
	"push word ptr [bx+1ah]"			\
	"mov bx,word ptr [bx+18h]"			\
	"push si"							\
	"push di"							\
	"mov cx,si"							\
	"sar cx,8"							\
	"mov ax,bx"							\
	"sub ax,cx"							\
	"cwd"								\
	"xor ax,dx"							\
	"sub ax,dx"							\
	"test ax,ax"						\
	"jle lgkyj"							\
	"cmp ax,1024"						\
	"jg lgkfb"							\
	"mov ax,si"							\
	"xor ah,ah"							\
	"cmp bx,cx"							\
	"jle lgkxn"							\
	"neg ax"							\
	"add ax,256"						\
	"mov bp,64"							\
	"jmp short lgkxs"					\
"lgkyj: jmp lgky"						\
"lgkfb6: add sp,6"						\
"lgkfb: add sp,6"						\
	"mov ax,2"							\
	"jmp lgkout"						\
"lgkxn: mov bp,-64"						\
"lgkxs: shl cx,6"						\
	"add cx,bp"							\
	"shl bx,6"							\
	"add bx,bp"							\
	"push cx"							\
	"push bx"							\
	"push ax"							\
	"mov ax,word ptr plux"				\
	"sub ax,si"							\
	"cwd"								\
	"xor ax,dx"							\
	"sub ax,dx"							\
	"test ax,ax"						\
	"jle lgkfb6"						\
	"mov bx,ax"							\
	"mov ax,word ptr pluy"				\
	"sub ax,di"							\
	"cwd"								\
	"xor ax,dx"							\
	"sub ax,dx"							\
	"mov cx,dx"							\
	"mov dl,ah"							\
	"xor dh,dh"							\
	"mov ah,al"							\
	"xor al,al"							\
	"cmp dx,bx"							\
	"jae lgkc1"							\
	"div bx"							\
	"cmp ax,0x7fff"						\
	"jbe lgks1"							\
"lgkc1: mov ax,0x7fff"					\
"lgks1: xor ax,cx"						\
	"sub ax,cx"							\
	"mov cx,ax"							\
	"pop dx"							\
	"imul dx"							\
	"mov al,ah"							\
	"mov ah,dl"							\
	"add ax,di"							\
	"mov dx,ax"							\
	"mov ax,cx"							\
	"mov cx,bp"							\
	"pop di"							\
	"pop si"							\
	"mov bp,ax"							\
"lgkxl: mov al,dh"						\
	"cbw"								\
	"mov bx,ax"							\
	"add dx,bp"							\
	"mov al,tilemap[bx+si]"				\
	"add si,cx"							\
	"test al,al"						\
	"jnz lgkxd"							\
"lgkxc: cmp si,di"						\
	"jne lgkxl"							\
	"jmp short lgky"					\
"lgkxd: jns lgk0"						\
	"and ax,0x7f"						\
	"mov bx,ax"							\
	"shl bx,1"							\
	"mov ax,bp"							\
	"or ax,ax"							\
	"jns lgkxh"							\
	"inc ax"							\
"lgkxh: sar ax,1"						\
	"sub ax,dx"							\
	"neg ax"							\
	"cmp ax,doorposition[bx]"			\
	"jbe lgkxc"							\
"lgk0: add sp,6"						\
	"xor ax,ax"							\
	"jmp lgkout"						\
"lgky: pop di"							\
	"pop si"							\
	"pop bx"							\
	"mov cx,di"							\
	"sar cx,8"							\
	"mov ax,bx"							\
	"sub ax,cx"							\
	"cwd"								\
	"xor ax,dx"							\
	"sub ax,dx"							\
	"test ax,ax"						\
	"jle lgk1j"							\
	"mov ax,di"							\
	"xor ah,ah"							\
	"cmp bx,cx"							\
	"jle lgkyn"							\
	"neg ax"							\
	"add ax,256"						\
	"mov bp,1"							\
	"jmp short lgkys"					\
"lgk1j: jmp lgk1"						\
"lgkfb3: add sp,6"						\
	"mov ax,2"							\
	"jmp lgkout"						\
"lgkyn: mov bp,-1"						\
"lgkys: add cx,bp"						\
	"add bx,bp"							\
	"push cx"							\
	"push bx"							\
	"push ax"							\
	"mov ax,word ptr pluy"				\
	"sub ax,di"							\
	"cwd"								\
	"xor ax,dx"							\
	"sub ax,dx"							\
	"test ax,ax"						\
	"jle lgkfb3"						\
	"mov bx,ax"							\
	"mov ax,word ptr plux"				\
	"sub ax,si"							\
	"cwd"								\
	"xor ax,dx"							\
	"sub ax,dx"							\
	"mov cx,dx"							\
	"mov dl,ah"							\
	"xor dh,dh"							\
	"mov ah,al"							\
	"xor al,al"							\
	"cmp dx,bx"							\
	"jae lgkc2"							\
	"div bx"							\
	"cmp ax,0x7fff"						\
	"jbe lgks2"							\
"lgkc2: mov ax,0x7fff"					\
"lgks2: xor ax,cx"						\
	"sub ax,cx"							\
	"mov cx,ax"							\
	"pop dx"							\
	"imul dx"							\
	"mov al,ah"							\
	"mov ah,dl"							\
	"add ax,si"							\
	"mov dx,ax"							\
	"mov ax,cx"							\
	"mov cx,bp"							\
	"pop di"							\
	"pop si"							\
	"mov bp,ax"							\
"lgkyl: mov al,dh"						\
	"cbw"								\
	"shl ax,6"							\
	"mov bx,ax"							\
	"add dx,bp"							\
	"mov al,tilemap[bx+si]"				\
	"add si,cx"							\
	"test al,al"						\
	"jnz lgkyd"							\
"lgkyc: cmp si,di"						\
	"jne lgkyl"							\
"lgk1: mov ax,1"						\
	"jmp lgkout"						\
"lgkyd: jns lgkb"						\
	"and ax,0x7f"						\
	"mov bx,ax"							\
	"shl bx,1"							\
	"mov ax,bp"							\
	"or ax,ax"							\
	"jns lgkyh"							\
	"inc ax"							\
"lgkyh: sar ax,1"						\
	"sub ax,dx"							\
	"neg ax"							\
	"cmp ax,doorposition[bx]"			\
	"jbe lgkyc"							\
"lgkb: xor ax,ax"						\
"lgkout: pop bp"						\
	parm [bx] value [ax] modify exact [ax bx cx dx si di];

boolean CheckLine (objtype *ob)
{
	int	r;

	r = LGCheckLine (ob);
	if (r != 2)
		return r;
	return CheckLineT41 (ob);
}

static boolean CheckLineT41 (objtype *ob)
{
	int	x1,y1,xt1,yt1,x2,y2,xt2,yt2;
	int	x,y;
	int	xdist,ydist,xstep,ystep;
	int	partial,delta;
	int	xfrac,yfrac,deltafrac;
	unsigned	value,intercept;

	x1 = T41HI8(ob->x);			// ob->x >> UNSIGNEDSHIFT
	y1 = T41HI8(ob->y);
	xt1 = x1 >> 8;
	yt1 = y1 >> 8;

	x2 = plux;
	y2 = pluy;
	xt2 = player->tilex;
	yt2 = player->tiley;


	xdist = T41ABS(xt2-xt1);

	if (xdist > 0)
	{
		if (xt2 > xt1)
		{
			partial = 256-(x1&0xff);
			xstep = 1;
		}
		else
		{
			partial = x1&0xff;
			xstep = -1;
		}

		deltafrac = T41ABS(x2-x1);
		delta = y2-y1;
		ystep = T41STEP(delta,deltafrac);
		yfrac = y1 + T41MulShr8(ystep,partial);

		if (xdist <= 1024)
		{
			if (!T41LineX (yfrac,ystep,(xt1+xstep)<<6,(xt2+xstep)<<6,xstep<<6))
				return false;
		}
		else
		{
		x = xt1+xstep;
		xt2 += xstep;
		do
		{
			y = yfrac>>8;
			yfrac += ystep;

			value = (unsigned)tilemap[x][y];
			x += xstep;

			if (!value)
				continue;

			if (value<128 || value>256)
				return false;

			//
			// see if the door is open enough
			//
			value &= ~0x80;
			intercept = yfrac-ystep/2;

			if (intercept>doorposition[value])
				return false;

		} while (x != xt2);
		}
	}

	ydist = T41ABS(yt2-yt1);

	if (ydist > 0)
	{
		if (yt2 > yt1)
		{
			partial = 256-(y1&0xff);
			ystep = 1;
		}
		else
		{
			partial = y1&0xff;
			ystep = -1;
		}

		deltafrac = T41ABS(y2-y1);
		delta = x2-x1;
		xstep = T41STEP(delta,deltafrac);
		xfrac = x1 + T41MulShr8(xstep,partial);

		if (!T41LineY (xfrac,xstep,yt1+ystep,yt2+ystep,ystep))
			return false;
	}

	return true;
}



/*
================
=
= CheckSight
=
= Checks a straight line between player and current object
=
= If the sight is ok, check alertness and angle to see if they notice
=
= returns true if the player has been spoted
=
================
*/

#define MINSIGHT	0x18000l

boolean CheckSight (objtype *ob)
{
	long		deltax,deltay;

//
// don't bother tracing a line if the area isn't connected to the player's
//
	if (!areabyplayer[ob->areanumber])
		return false;

//
// if the player is real close, sight is automatic
//
	deltax = player->x - ob->x;
	deltay = player->y - ob->y;

	if (deltax > -MINSIGHT && deltax < MINSIGHT
	&& deltay > -MINSIGHT && deltay < MINSIGHT)
		return true;

//
// see if they are looking in the right direction
//
	switch (ob->dir)
	{
	case north:
		if (deltay > 0)
			return false;
		break;

	case east:
		if (deltax < 0)
			return false;
		break;

	case south:
		if (deltay < 0)
			return false;
		break;

	case west:
		if (deltax > 0)
			return false;
		break;
	}

//
// trace a line to check for blocking tiles (corners)
//
	return CheckLine (ob);

}



/*
===============
=
= FirstSighting
=
= Puts an actor into attack mode and possibly reverses the direction
= if the player is behind it
=
===============
*/

void FirstSighting (objtype *ob)
{
//
// react to the player
//
	switch (ob->obclass)
	{
	case guardobj:
		PlaySoundLocActor(HALTSND,ob);
		NewState (ob,&s_grdchase1);
		ob->speed *= 3;			// go faster when chasing player
		break;

	case officerobj:
		PlaySoundLocActor(SPIONSND,ob);
		NewState (ob,&s_ofcchase1);
		ob->speed *= 5;			// go faster when chasing player
		break;

	case mutantobj:
		NewState (ob,&s_mutchase1);
		ob->speed *= 3;			// go faster when chasing player
		break;

	case ssobj:
		PlaySoundLocActor(SCHUTZADSND,ob);
		NewState (ob,&s_sschase1);
		ob->speed *= 4;			// go faster when chasing player
		break;

	case dogobj:
		PlaySoundLocActor(DOGBARKSND,ob);
		NewState (ob,&s_dogchase1);
		ob->speed *= 2;			// go faster when chasing player
		break;

#ifndef SPEAR
	case bossobj:
		SD_PlaySound(GUTENTAGSND);
		NewState (ob,&s_bosschase1);
		ob->speed = SPDPATROL*3;	// go faster when chasing player
		break;

	case gretelobj:
		SD_PlaySound(KEINSND);
		NewState (ob,&s_gretelchase1);
		ob->speed *= 3;			// go faster when chasing player
		break;

	case giftobj:
		SD_PlaySound(EINESND);
		NewState (ob,&s_giftchase1);
		ob->speed *= 3;			// go faster when chasing player
		break;

	case fatobj:
		SD_PlaySound(ERLAUBENSND);
		NewState (ob,&s_fatchase1);
		ob->speed *= 3;			// go faster when chasing player
		break;

	case schabbobj:
		SD_PlaySound(SCHABBSHASND);
		NewState (ob,&s_schabbchase1);
		ob->speed *= 3;			// go faster when chasing player
		break;

	case fakeobj:
		SD_PlaySound(TOT_HUNDSND);
		NewState (ob,&s_fakechase1);
		ob->speed *= 3;			// go faster when chasing player
		break;

	case mechahitlerobj:
		SD_PlaySound(DIESND);
		NewState (ob,&s_mechachase1);
		ob->speed *= 3;			// go faster when chasing player
		break;

	case realhitlerobj:
		SD_PlaySound(DIESND);
		NewState (ob,&s_hitlerchase1);
		ob->speed *= 5;			// go faster when chasing player
		break;

	case ghostobj:
		NewState (ob,&s_blinkychase1);
		ob->speed *= 2;			// go faster when chasing player
		break;
#else

	case spectreobj:
		SD_PlaySound(GHOSTSIGHTSND);
		NewState (ob,&s_spectrechase1);
		ob->speed = 800;			// go faster when chasing player
		break;

	case angelobj:
		SD_PlaySound(ANGELSIGHTSND);
		NewState (ob,&s_angelchase1);
		ob->speed = 1536;			// go faster when chasing player
		break;

	case transobj:
		SD_PlaySound(TRANSSIGHTSND);
		NewState (ob,&s_transchase1);
		ob->speed = 1536;			// go faster when chasing player
		break;

	case uberobj:
		NewState (ob,&s_uberchase1);
		ob->speed = 3000;			// go faster when chasing player
		break;

	case willobj:
		SD_PlaySound(WILHELMSIGHTSND);
		NewState (ob,&s_willchase1);
		ob->speed = 2048;			// go faster when chasing player
		break;

	case deathobj:
		SD_PlaySound(KNIGHTSIGHTSND);
		NewState (ob,&s_deathchase1);
		ob->speed = 2048;			// go faster when chasing player
		break;

#endif
	}

	if (ob->distance < 0)
		ob->distance = 0;	// ignore the door opening command

	ob->flags |= FL_ATTACKMODE|FL_FIRSTATTACK;
}



/*
===============
=
= SightPlayer
=
= Called by actors that ARE NOT chasing the player.  If the player
= is detected (by sight, noise, or proximity), the actor is put into
= it's combat frame and true is returned.
=
= Incorporates a random reaction delay
=
===============
*/

boolean SightPlayer (objtype *ob)
{
	if (ob->flags & FL_ATTACKMODE)
		Quit ("An actor in ATTACKMODE called SightPlayer!");

	if (ob->temp2)
	{
	//
	// count down reaction time
	//
		ob->temp2 -= tics;
		if (ob->temp2 > 0)
			return false;
		ob->temp2 = 0;					// time to react
	}
	else
	{
		if (!areabyplayer[ob->areanumber])
			return false;

		if (ob->flags & FL_AMBUSH)
		{
			if (!CheckSight (ob))
				return false;
			ob->flags &= ~FL_AMBUSH;
		}
		else
		{
			if (!madenoise && !CheckSight (ob))
				return false;
		}


		switch (ob->obclass)
		{
		case guardobj:
			ob->temp2 = 1+US_RndT()/4;
			break;
		case officerobj:
			ob->temp2 = 2;
			break;
		case mutantobj:
			ob->temp2 = 1+US_RndT()/6;
			break;
		case ssobj:
			ob->temp2 = 1+US_RndT()/6;
			break;
		case dogobj:
			ob->temp2 = 1+US_RndT()/8;
			break;

		case bossobj:
		case schabbobj:
		case fakeobj:
		case mechahitlerobj:
		case realhitlerobj:
		case gretelobj:
		case giftobj:
		case fatobj:
		case spectreobj:
		case angelobj:
		case transobj:
		case uberobj:
		case willobj:
		case deathobj:
			ob->temp2 = 1;
			break;
		}
		return false;
	}

	FirstSighting (ob);

	return true;
}


