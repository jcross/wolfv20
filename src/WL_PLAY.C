// WL_PLAY.C

#include "WL_DEF.H"
// LG3A: set by every change of the actor list (InitActorList, GetNewActor,
// RemoveObj) and of areabyplayer (WL_ACT1.C); PlayLoop's walk then builds its cache again
byte	__far	lg3dirty = 1;
#define	LG3DIRTY()	(lg3dirty = 1)


/*
=============================================================================

						 LOCAL CONSTANTS

=============================================================================
*/

#define sc_Question	0x35

/*
=============================================================================

						 GLOBAL VARIABLES

=============================================================================
*/

boolean		madenoise;					// true when shooting or screaming

exit_t		playstate;

int			DebugOk;

objtype 	objlist[MAXACTORS],*new,*obj,*player,*lastobj,
			*objfreelist,*killerobj;

unsigned	farmapylookup[MAPSIZE];
byte		*nearmapylookup[MAPSIZE];

boolean		singlestep,godmode,noclip;
int			extravbls;

byte		tilemap[MAPSIZE][MAPSIZE];	// wall values only
byte		spotvis[MAPSIZE][MAPSIZE];
byte		spotstamp;					// T09: the current frame's spotvis value (WL_DEF.H)
objtype		*actorat[MAPSIZE][MAPSIZE];

//
// replacing refresh manager
//
unsigned	mapwidth,mapheight,tics;
boolean		compatability;
byte		*updateptr;
unsigned	mapwidthtable[64];
unsigned	uwidthtable[UPDATEHIGH];
unsigned	blockstarts[UPDATEWIDE*UPDATEHIGH];
byte		update[UPDATESIZE];

//
// control info
//
boolean		mouseenabled,joystickenabled,joypadenabled,joystickprogressive;
int			joystickport;
int			dirscan[4] = {sc_UpArrow,sc_RightArrow,sc_DownArrow,sc_LeftArrow};
int			buttonscan[NUMBUTTONS] =
			{sc_Control,sc_Alt,sc_RShift,sc_Space,sc_1,sc_2,sc_3,sc_4};
int			buttonmouse[4]={bt_attack,bt_strafe,bt_use,bt_nobutton};
int			buttonjoy[4]={bt_attack,bt_strafe,bt_use,bt_run};

int			viewsize;

boolean		buttonheld[NUMBUTTONS];

boolean		demorecord,demoplayback;
char		far *demoptr, far *lastdemoptr;
memptr		demobuffer;

//
// curent user input
//
int			controlx,controly;		// range from -100 to 100 per tic
boolean		buttonstate[NUMBUTTONS];



//===========================================================================


void	CenterWindow(word w,word h);
void 	InitObjList (void);
void 	RemoveObj (objtype *gone);
void 	PollControls (void);
void 	StopMusic(void);
void 	StartMusic(void);
void	PlayLoop (void);

/*
=============================================================================

						 LOCAL VARIABLES

=============================================================================
*/


objtype dummyobj;

//
// LIST OF SONGS FOR EACH VERSION
//
int songs[]=
{
#ifndef SPEAR
 //
 // Episode One
 //
 GETTHEM_MUS,
 SEARCHN_MUS,
 POW_MUS,
 SUSPENSE_MUS,
 GETTHEM_MUS,
 SEARCHN_MUS,
 POW_MUS,
 SUSPENSE_MUS,

 WARMARCH_MUS,	// Boss level
 CORNER_MUS,	// Secret level

 //
 // Episode Two
 //
 NAZI_OMI_MUS,
 PREGNANT_MUS,
 GOINGAFT_MUS,
 HEADACHE_MUS,
 NAZI_OMI_MUS,
 PREGNANT_MUS,
 HEADACHE_MUS,
 GOINGAFT_MUS,

 WARMARCH_MUS,	// Boss level
 DUNGEON_MUS,	// Secret level

 //
 // Episode Three
 //
 INTROCW3_MUS,
 NAZI_RAP_MUS,
 TWELFTH_MUS,
 ZEROHOUR_MUS,
 INTROCW3_MUS,
 NAZI_RAP_MUS,
 TWELFTH_MUS,
 ZEROHOUR_MUS,

 ULTIMATE_MUS,	// Boss level
 PACMAN_MUS,	// Secret level

 //
 // Episode Four
 //
 GETTHEM_MUS,
 SEARCHN_MUS,
 POW_MUS,
 SUSPENSE_MUS,
 GETTHEM_MUS,
 SEARCHN_MUS,
 POW_MUS,
 SUSPENSE_MUS,

 WARMARCH_MUS,	// Boss level
 CORNER_MUS,	// Secret level

 //
 // Episode Five
 //
 NAZI_OMI_MUS,
 PREGNANT_MUS,
 GOINGAFT_MUS,
 HEADACHE_MUS,
 NAZI_OMI_MUS,
 PREGNANT_MUS,
 HEADACHE_MUS,
 GOINGAFT_MUS,

 WARMARCH_MUS,	// Boss level
 DUNGEON_MUS,	// Secret level

 //
 // Episode Six
 //
 INTROCW3_MUS,
 NAZI_RAP_MUS,
 TWELFTH_MUS,
 ZEROHOUR_MUS,
 INTROCW3_MUS,
 NAZI_RAP_MUS,
 TWELFTH_MUS,
 ZEROHOUR_MUS,

 ULTIMATE_MUS,	// Boss level
 FUNKYOU_MUS		// Secret level
#else

 //////////////////////////////////////////////////////////////
 //
 // SPEAR OF DESTINY TRACKS
 //
 //////////////////////////////////////////////////////////////
 XTIPTOE_MUS,
 XFUNKIE_MUS,
 XDEATH_MUS,
 XGETYOU_MUS,		// DON'T KNOW
 ULTIMATE_MUS,	// Trans Gr”sse

 DUNGEON_MUS,
 GOINGAFT_MUS,
 POW_MUS,
 TWELFTH_MUS,
 ULTIMATE_MUS,	// Barnacle Wilhelm BOSS

 NAZI_OMI_MUS,
 GETTHEM_MUS,
 SUSPENSE_MUS,
 SEARCHN_MUS,
 ZEROHOUR_MUS,
 ULTIMATE_MUS,	// Super Mutant BOSS

 XPUTIT_MUS,
 ULTIMATE_MUS,	// Death Knight BOSS

 XJAZNAZI_MUS,	// Secret level
 XFUNKIE_MUS,	// Secret level (DON'T KNOW)

 XEVIL_MUS		// Angel of Death BOSS

#endif
};


/*
=============================================================================

						  USER CONTROL

=============================================================================
*/


#define BASEMOVE		35
#define RUNMOVE			70
#define BASETURN		35
#define RUNTURN			70

#define JOYSCALE		2

/*
===================
=
= PollKeyboardButtons
=
===================
*/

void PollKeyboardButtons (void)
{
	int		i;

	for (i=0;i<NUMBUTTONS;i++)
		if (Keyboard[buttonscan[i]])
			buttonstate[i] = true;
}


/*
===================
=
= PollMouseButtons
=
===================
*/

void PollMouseButtons (void)
{
	int	buttons;

	buttons = IN_MouseButtons ();

	if (buttons&1)
		buttonstate[buttonmouse[0]] = true;
	if (buttons&2)
		buttonstate[buttonmouse[1]] = true;
	if (buttons&4)
		buttonstate[buttonmouse[2]] = true;
}



/*
===================
=
= PollJoystickButtons
=
===================
*/

void PollJoystickButtons (void)
{
	int	buttons;

	buttons = IN_JoyButtons ();

	if (joystickport && !joypadenabled)
	{
		if (buttons&4)
			buttonstate[buttonjoy[0]] = true;
		if (buttons&8)
			buttonstate[buttonjoy[1]] = true;
	}
	else
	{
		if (buttons&1)
			buttonstate[buttonjoy[0]] = true;
		if (buttons&2)
			buttonstate[buttonjoy[1]] = true;
		if (joypadenabled)
		{
			if (buttons&4)
				buttonstate[buttonjoy[2]] = true;
			if (buttons&8)
				buttonstate[buttonjoy[3]] = true;
		}
	}
}


/*
===================
=
= PollKeyboardMove
=
===================
*/

void PollKeyboardMove (void)
{
	if (buttonstate[bt_run])
	{
		if (Keyboard[dirscan[di_north]])
			controly -= RUNMOVE*tics;
		if (Keyboard[dirscan[di_south]])
			controly += RUNMOVE*tics;
		if (Keyboard[dirscan[di_west]])
			controlx -= RUNMOVE*tics;
		if (Keyboard[dirscan[di_east]])
			controlx += RUNMOVE*tics;
	}
	else
	{
		if (Keyboard[dirscan[di_north]])
			controly -= BASEMOVE*tics;
		if (Keyboard[dirscan[di_south]])
			controly += BASEMOVE*tics;
		if (Keyboard[dirscan[di_west]])
			controlx -= BASEMOVE*tics;
		if (Keyboard[dirscan[di_east]])
			controlx += BASEMOVE*tics;
	}
}


/*
===================
=
= PollMouseMove
=
===================
*/

union REGS	MouseRegs;

//
// timedemo (WL_MAIN.C): frames drawn and tics taken by the demo being played
//
boolean			timedemo;
unsigned long	timedemoframes,timedemotics;

void WL_Mouse (int fn, int cx, int dx)
{
	MouseRegs.x.ax = fn;
	MouseRegs.x.cx = cx;
	MouseRegs.x.dx = dx;
	int86 (MouseInt,&MouseRegs,&MouseRegs);
}

void PollMouseMove (void)
{
	int	mousexmove,mouseymove;

	WL_Mouse(MDelta,0,0);
	mousexmove =MouseRegs.x.cx;
	mouseymove =MouseRegs.x.dx;

	controlx += mousexmove*10/(13-mouseadjustment);
	controly += mouseymove*20/(13-mouseadjustment);
}



/*
===================
=
= PollJoystickMove
=
===================
*/

void PollJoystickMove (void)
{
	int	joyx,joyy;

	INL_GetJoyDelta(joystickport,&joyx,&joyy);

	if (joystickprogressive)
	{
		if (joyx > 64)
			controlx += (joyx-64)*JOYSCALE*tics;
		else if (joyx < -64)
			controlx -= (-joyx-64)*JOYSCALE*tics;
		if (joyy > 64)
			controlx += (joyy-64)*JOYSCALE*tics;
		else if (joyy < -64)
			controly -= (-joyy-64)*JOYSCALE*tics;
	}
	else if (buttonstate[bt_run])
	{
		if (joyx > 64)
			controlx += RUNMOVE*tics;
		else if (joyx < -64)
			controlx -= RUNMOVE*tics;
		if (joyy > 64)
			controly += RUNMOVE*tics;
		else if (joyy < -64)
			controly -= RUNMOVE*tics;
	}
	else
	{
		if (joyx > 64)
			controlx += BASEMOVE*tics;
		else if (joyx < -64)
			controlx -= BASEMOVE*tics;
		if (joyy > 64)
			controly += BASEMOVE*tics;
		else if (joyy < -64)
			controly -= BASEMOVE*tics;
	}
}


/*
===================
=
= PollControls
=
= Gets user or demo input, call once each frame
=
= controlx		set between -100 and 100 per tic
= controly
= buttonheld[]	the state of the buttons LAST frame
= buttonstate[]	the state of the buttons THIS frame
=
===================
*/

/*
	LG2D: PollControls' memcpy of buttonstate to buttonheld and memset
	of buttonstate (16 bytes each, every frame: far calls to the runtime's memcpy_ and
	memset_, about 340 and 270 clocks) as REP MOVSW and REP STOSW of 8 words: the same bytes.
	DS is DGROUP and the direction flag is clear (Watcom's convention), as the runtime assumes.
*/
typedef char LG2Btn[(sizeof(buttonstate) == 16 && sizeof(buttonheld) == 16) ? 1 : -1];

void LG2Buttons (void);
#pragma aux LG2Buttons =					\
	"push ds"								\
	"pop es"								\
	"mov si,offset buttonstate"				\
	"mov di,offset buttonheld"				\
	"mov cx,8"								\
	"rep movsw"								\
	"mov di,offset buttonstate"				\
	"mov cx,8"								\
	"xor ax,ax"								\
	"rep stosw"								\
	modify exact [ax cx si di es];

void PollControls (void)
{
	int		max,min,i;
	byte	buttonbits;

//
// get timing info for last frame
//
	if (demoplayback)
	{
		if (timedemo)
		{
		//
		// timedemo: don't wait for the next DEMOTICS; the game logic still advances
		// DEMOTICS per frame, and the tics the last frame really took are counted
		//
			timedemotics -= lasttimecount; lasttimecount = TimeCount;	// TimeCount read once
			timedemotics += lasttimecount;
		}
		else
		{
			while (TimeCount<lasttimecount+DEMOTICS)
			;
			TimeCount = lasttimecount + DEMOTICS;
			lasttimecount += DEMOTICS;
		}
		tics = DEMOTICS;
	}
	else if (demorecord)			// demo recording and playback needs
	{								// to be constant
//
// take DEMOTICS or more tics, and modify Timecount to reflect time taken
//
		while (TimeCount<lasttimecount+DEMOTICS)
		;
		TimeCount = lasttimecount + DEMOTICS;
		lasttimecount += DEMOTICS;
		tics = DEMOTICS;
	}
	else
		CalcTics ();

	controlx = 0;
	controly = 0;
	LG2Buttons ();			// LG2D: the same 16 bytes copied, then cleared (above)

	if (demoplayback)
	{
	//
	// read commands from demo buffer
	//
		buttonbits = *demoptr++;
		for (i=0;i<NUMBUTTONS;i++)
		{
			buttonstate[i] = buttonbits&1;
			buttonbits >>= 1;
		}

		controlx = *demoptr++;
		controly = *demoptr++;

		if (demoptr == lastdemoptr)
			playstate = ex_completed;		// demo is done

		controlx *= (int)tics;
		controly *= (int)tics;

		return;
	}


//
// get button states
//
	PollKeyboardButtons ();

	if (mouseenabled)
		PollMouseButtons ();

	if (joystickenabled)
		PollJoystickButtons ();

//
// get movements
//
	PollKeyboardMove ();

	if (mouseenabled)
		PollMouseMove ();

	if (joystickenabled)
		PollJoystickMove ();

//
// bound movement to a maximum
//
	max = 100*tics;
	min = -max;
	if (controlx > max)
		controlx = max;
	else if (controlx < min)
		controlx = min;

	if (controly > max)
		controly = max;
	else if (controly < min)
		controly = min;

	if (demorecord)
	{
	//
	// save info out to demo buffer
	//
		controlx /= (int)tics;
		controly /= (int)tics;

		buttonbits = 0;

		for (i=NUMBUTTONS-1;i>=0;i--)
		{
			buttonbits <<= 1;
			if (buttonstate[i])
				buttonbits |= 1;
		}

		*demoptr++ = buttonbits;
		*demoptr++ = controlx;
		*demoptr++ = controly;

		if (demoptr >= lastdemoptr)
			Quit ("Demo buffer overflowed!");

		controlx *= (int)tics;
		controly *= (int)tics;
	}
}



//==========================================================================



///////////////////////////////////////////////////////////////////////////
//
//	CenterWindow() - Generates a window of a given width & height in the
//		middle of the screen
//
///////////////////////////////////////////////////////////////////////////

#define MAXX	320
#define MAXY	160

void	CenterWindow(word w,word h)
{
	FixOfs ();
	US_DrawWindow(((MAXX / 8) - w) / 2,((MAXY / 8) - h) / 2,w,h);
}

//===========================================================================


/*
=====================
=
= CheckKeys
=
=====================
*/

void CheckKeys (void)
{
	int		i;
	byte	scan;
	unsigned	temp;


	if (screenfaded || demoplayback)	// don't do anything with a faded screen
		return;

	scan = LastScan;


	#ifdef SPEAR
	//
	// SECRET CHEAT CODE: TAB-G-F10
	//
	if (Keyboard[sc_Tab] &&
		Keyboard[sc_G] &&
		Keyboard[sc_F10])
	{
		WindowH = 160;
		if (godmode)
		{
			Message ("God mode OFF");
			SD_PlaySound (NOBONUSSND);
		}
		else
		{
			Message ("God mode ON");
			SD_PlaySound (ENDBONUS2SND);
		}

		IN_Ack();
		godmode ^= 1;
		DrawAllPlayBorderSides ();
		IN_ClearKeysDown();
		return;
	}
	#endif


	//
	// SECRET CHEAT CODE: 'MLI'
	//
	if (Keyboard[sc_M] &&
		Keyboard[sc_L] &&
		Keyboard[sc_I])
	{
		gamestate.health = 100;
		gamestate.ammo = 99;
		gamestate.keys = 3;
		gamestate.score = 0;
		gamestate.TimeCount += 42000L;
		GiveWeapon (wp_chaingun);

		DrawWeapon();
		DrawHealth();
		DrawKeys();
		DrawAmmo();
		DrawScore();

		ClearMemory ();
		CA_CacheGrChunk (STARTFONT+1);
		ClearSplitVWB ();
		VW_ScreenToScreen (displayofs,bufferofs,80,160);

		Message(STR_CHEATER1"\n"
				STR_CHEATER2"\n\n"
				STR_CHEATER3"\n"
				STR_CHEATER4"\n"
				STR_CHEATER5);

		UNCACHEGRCHUNK(STARTFONT+1);
		PM_CheckMainMem ();
		IN_ClearKeysDown();
		IN_Ack();

		DrawAllPlayBorder ();
	}

	//
	// OPEN UP DEBUG KEYS
	//
#ifndef SPEAR
	if (Keyboard[sc_BackSpace] &&
		Keyboard[sc_LShift] &&
		Keyboard[sc_Alt] &&
		MS_CheckParm("goobers"))
#else
	if (Keyboard[sc_BackSpace] &&
		Keyboard[sc_LShift] &&
		Keyboard[sc_Alt] &&
		MS_CheckParm("debugmode"))
#endif
	{
	 ClearMemory ();
	 CA_CacheGrChunk (STARTFONT+1);
	 ClearSplitVWB ();
	 VW_ScreenToScreen (displayofs,bufferofs,80,160);

	 Message("Debugging keys are\nnow available!");
	 UNCACHEGRCHUNK(STARTFONT+1);
	 PM_CheckMainMem ();
	 IN_ClearKeysDown();
	 IN_Ack();

	 DrawAllPlayBorderSides ();
	 DebugOk=1;
	}

	//
	// TRYING THE KEEN CHEAT CODE!
	//
	if (Keyboard[sc_B] &&
		Keyboard[sc_A] &&
		Keyboard[sc_T])
	{
	 ClearMemory ();
	 CA_CacheGrChunk (STARTFONT+1);
	 ClearSplitVWB ();
	 VW_ScreenToScreen (displayofs,bufferofs,80,160);

	 Message("Commander Keen is also\n"
			 "available from Apogee, but\n"
			 "then, you already know\n"
			 "that - right, Cheatmeister?!");

	 UNCACHEGRCHUNK(STARTFONT+1);
	 PM_CheckMainMem ();
	 IN_ClearKeysDown();
	 IN_Ack();

	 DrawAllPlayBorder ();
	}

//
// pause key weirdness can't be checked as a scan code
//
	if (Paused)
	{
		bufferofs = displayofs;
		LatchDrawPic (20-4,80-2*8,PAUSEDPIC);
		SD_MusicOff();
		IN_Ack();
		IN_ClearKeysDown ();
		SD_MusicOn();
		Paused = false;
		if (MousePresent)
			WL_Mouse(MDelta,0,0);	// Clear accumulated mouse movement
		return;
	}


//
// F1-F7/ESC to enter control panel
//
	if (
#ifndef DEBCHECK
		scan == sc_F10 ||
#endif
		scan == sc_F9 ||
		scan == sc_F7 ||
		scan == sc_F8)			// pop up quit dialog
	{
		ClearMemory ();
		ClearSplitVWB ();
		VW_ScreenToScreen (displayofs,bufferofs,80,160);
		US_ControlPanel(scan);

		 DrawAllPlayBorderSides ();

		if (scan == sc_F9)
		  StartMusic ();

		PM_CheckMainMem ();
		SETFONTCOLOR(0,15);
		IN_ClearKeysDown();
		return;
	}

	if ( (scan >= SL_FKEY1 && scan <= sc_F9) || scan == sc_Escape)	// SLIM: from F2 (SLIM.H)
	{
		StopMusic ();
		ClearMemory ();
		VW_FadeOut ();

		US_ControlPanel(scan);

		SETFONTCOLOR(0,15);
		IN_ClearKeysDown();
		DrawPlayScreen ();
		if (!startgame && !loadedgame)
		{
			VW_FadeIn ();
			StartMusic ();
		}
		if (loadedgame)
			playstate = ex_abort;
		lasttimecount = TimeCount;
		if (MousePresent)
			WL_Mouse(MDelta,0,0);	// Clear accumulated mouse movement
		PM_CheckMainMem ();
		return;
	}

//
// TAB-? debug keys
//
	if (Keyboard[sc_Tab] && DebugOk)
	{
		CA_CacheGrChunk (STARTFONT);
		fontnumber=0;
		SETFONTCOLOR(0,15);
		DebugKeys();
		if (MousePresent)
			WL_Mouse(MDelta,0,0);	// Clear accumulated mouse movement
		lasttimecount = TimeCount;
		return;
	}

}


//===========================================================================

/*
#############################################################################

				  The objlist data structure

#############################################################################

objlist containt structures for every actor currently playing.  The structure
is accessed as a linked list starting at *player, ending when ob->next ==
NULL.  GetNewObj inserts a new object at the end of the list, meaning that
if an actor spawn another actor, the new one WILL get to think and react the
same frame.  RemoveObj unlinks the given object and returns it to the free
list, but does not damage the objects ->next pointer, so if the current object
removes itself, a linked list following loop can still safely get to the
next element.

<backwardly linked free list>

#############################################################################
*/


/*
=========================
=
= InitActorList
=
= Call to clear out the actor object lists returning them all to the free
= list.  Allocates a special spot for the player.
=
=========================
*/

int	objcount;

void InitActorList (void)
{
	int	i;

//
// init the actor lists
//
	for (i=0;i<MAXACTORS;i++)
	{
		objlist[i].prev = &objlist[i+1];
		objlist[i].next = NULL;
	}

	objlist[MAXACTORS-1].prev = NULL;

	objfreelist = &objlist[0];
	lastobj = NULL;

	objcount = 0; LG3DIRTY ();

//
// give the player the first free spots
//
	GetNewActor ();
	player = new;

}

//===========================================================================

/*
=========================
=
= GetNewActor
=
= Sets the global variable new to point to a free spot in objlist.
= The free spot is inserted at the end of the liked list
=
= When the object list is full, the caller can either have it bomb out ot
= return a dummy object pointer that will never get used
=
=========================
*/

void GetNewActor (void)
{
	if (!objfreelist)
		Quit ("GetNewActor: No free spots in objlist!");

	new = objfreelist;
	objfreelist = new->prev;
	memset (new,0,sizeof(*new));

	if (lastobj)
		lastobj->next = new;
	new->prev = lastobj;	// new->next is allready NULL from memset

	new->active = false;
	lastobj = new;

	objcount++; LG3DIRTY ();
}

//===========================================================================

/*
=========================
=
= RemoveObj
=
= Add the given object back into the free list, and unlink it from it's
= neighbors
=
=========================
*/

void RemoveObj (objtype *gone)
{
	objtype **spotat;

	if (gone == player)
		Quit ("RemoveObj: Tried to remove the player!");

	gone->state = NULL;

//
// fix the next object's back link
//
	if (gone == lastobj)
		lastobj = (objtype *)gone->prev;
	else
		gone->next->prev = gone->prev;

//
// fix the previous object's forward link
//
	gone->prev->next = gone->next;

//
// add it back in to the free list
//
	gone->prev = objfreelist;
	objfreelist = gone;

	objcount--; LG3DIRTY ();
}

/*
=============================================================================

						MUSIC STUFF

=============================================================================
*/


/*
=================
=
= StopMusic
=
=================
*/

void StopMusic(void)
{
	int	i;

	SD_MusicOff();
	for (i = 0;i < LASTMUSIC;i++)
		if (audiosegs[STARTMUSIC + i])
		{
			MM_SetPurge(&audiosegs[STARTMUSIC + i],3);
			MM_SetLock(&audiosegs[STARTMUSIC + i],false);
		}
}

//==========================================================================


/*
=================
=
= StartMusic
=
=================
*/

void StartMusic(void)
{
	musicnames	chunk;

	SD_MusicOff();
	chunk = songs[gamestate.mapon+gamestate.episode*10];

//	if ((chunk == -1) || (MusicMode != smm_AdLib))
//DEBUG control panel		return;

	MM_BombOnError (false);
	CA_CacheAudioChunk(STARTMUSIC + chunk);
	MM_BombOnError (true);
	if (mmerror)
		mmerror = false;
	else
	{
		MM_SetLock(&audiosegs[STARTMUSIC + chunk],true);
		SD_StartMusic((MusicGroup far *)MEMPTR(audiosegs[STARTMUSIC + chunk]));
	}
}


/*
=============================================================================

					PALETTE SHIFTING STUFF

=============================================================================
*/

#define NUMREDSHIFTS	6
#define REDSTEPS		8

#define NUMWHITESHIFTS	3
#define WHITESTEPS		20
#define WHITETICS		6


byte	far redshifts[NUMREDSHIFTS][768];
byte	far whiteshifts[NUMREDSHIFTS][768];

int		damagecount,bonuscount;
boolean	palshifted;

extern 	byte	far	gamepal;

/*
=====================
=
= InitRedShifts
=
=====================
*/

void InitRedShifts (void)
{
	byte	far *workptr, far *baseptr;
	int		i,j,delta;


//
// fade through intermediate frames
//
	for (i=1;i<=NUMREDSHIFTS;i++)
	{
		workptr = (byte far *)&redshifts[i-1][0];
		baseptr = &gamepal;

		for (j=0;j<=255;j++)
		{
			delta = 64-*baseptr;
			*workptr++ = *baseptr++ + delta * i / REDSTEPS;
			delta = -*baseptr;
			*workptr++ = *baseptr++ + delta * i / REDSTEPS;
			delta = -*baseptr;
			*workptr++ = *baseptr++ + delta * i / REDSTEPS;
		}
	}

	for (i=1;i<=NUMWHITESHIFTS;i++)
	{
		workptr = (byte far *)&whiteshifts[i-1][0];
		baseptr = &gamepal;

		for (j=0;j<=255;j++)
		{
			delta = 64-*baseptr;
			*workptr++ = *baseptr++ + delta * i / WHITESTEPS;
			delta = 62-*baseptr;
			*workptr++ = *baseptr++ + delta * i / WHITESTEPS;
			delta = 0-*baseptr;
			*workptr++ = *baseptr++ + delta * i / WHITESTEPS;
		}
	}
}


/*
=====================
=
= ClearPaletteShifts
=
=====================
*/

void ClearPaletteShifts (void)
{
	bonuscount = damagecount = 0;
}


/*
=====================
=
= StartBonusFlash
=
=====================
*/

void StartBonusFlash (void)
{
	bonuscount = NUMWHITESHIFTS*WHITETICS;		// white shift palette
}


/*
=====================
=
= StartDamageFlash
=
=====================
*/

void StartDamageFlash (int damage)
{
	damagecount += damage;
}


/*
=====================
=
= UpdatePaletteShifts
=
=====================
*/

void UpdatePaletteShifts (void)
{
	int	red,white;

	if (bonuscount)
	{
		white = bonuscount/WHITETICS +1;
		if (white>NUMWHITESHIFTS)
			white = NUMWHITESHIFTS;
		bonuscount -= tics;
		if (bonuscount < 0)
			bonuscount = 0;
	}
	else
		white = 0;


	if (damagecount)
	{
		red = damagecount/10 +1;
		if (red>NUMREDSHIFTS)
			red = NUMREDSHIFTS;

		damagecount -= tics;
		if (damagecount < 0)
			damagecount = 0;
	}
	else
		red = 0;

	// T44: no wait for the vertical retrace before the palette load. The DAC gets the same
	// 768 bytes at the same point of the frame sequence (before ThreeDRefresh), so every frame's
	// palette at its page flip is unchanged; only the wait (up to one refresh, 14.3 ms) goes.
	// An unsynchronised DAC write can show as sparkle or a colour change part way down the
	// screen on a real card: to be checked by eye on the TVGA9000i.
	if (red)
	{
		VL_SetPalette (redshifts[red-1]);
		palshifted = true;
	}
	else if (white)
	{
		VL_SetPalette (whiteshifts[white-1]);
		palshifted = true;
	}
	else if (palshifted)
	{
		VL_SetPalette (&gamepal);		// back to normal
		palshifted = false;
	}
}


/*
=====================
=
= FinishPaletteShifts
=
= Resets palette to normal if needed
=
=====================
*/

void FinishPaletteShifts (void)
{
	if (palshifted)
	{
		palshifted = 0;
		VL_SetPalette (&gamepal);
	}
}


/*
=============================================================================

						CORE PLAYLOOP

=============================================================================
*/


/*
=====================
=
= DoActor
=
=====================
*/

/*
	LG2B: DoActor calls think and action through ob->state, as the
	source reads them, instead of through a copy of the far pointer in a stack frame: Watcom
	stored both words to the stack, tested them there and called through them, and needed the
	frame for it. ob->state is read again for the call; nothing runs between the test and the
	call, and the statetypes are never written, so the same function is called with the same
	argument. Every other step is unchanged.
*/
void DoActor (objtype *ob)
{

	if (!ob->active && !areabyplayer[ob->areanumber])
		return;

	if (!(ob->flags&(FL_NONMARK|FL_NEVERMARK)) )
		actorat[ob->tilex][ob->tiley] = NULL;

//
// non transitional object
//

	if (!ob->ticcount)
	{
		if (ob->state->think)
		{
			ob->state->think (ob);
			if (!ob->state)
			{
				RemoveObj (ob);
				return;
			}
		}

		if (ob->flags&FL_NEVERMARK)
			return;

		if ( (ob->flags&FL_NONMARK) && actorat[ob->tilex][ob->tiley])
			return;

		actorat[ob->tilex][ob->tiley] = ob;
		return;
	}

//
// transitional object
//
	ob->ticcount-=tics;
	while ( ob->ticcount <= 0)
	{
		if (ob->state->action)				// end of state action
		{
			ob->state->action (ob);
			if (!ob->state)
			{
				RemoveObj (ob);
				return;
			}
		}

		ob->state = ob->state->next;

		if (!ob->state)
		{
			RemoveObj (ob);
			return;
		}

		if (!ob->state->tictime)
		{
			ob->ticcount = 0;
			goto think;
		}

		ob->ticcount += ob->state->tictime;
	}

think:
	//
	// think
	//
	if (ob->state->think)
	{
		ob->state->think (ob);
		if (!ob->state)
		{
			RemoveObj (ob);
			return;
		}
	}

	if (ob->flags&FL_NEVERMARK)
		return;

	if ( (ob->flags&FL_NONMARK) && actorat[ob->tilex][ob->tiley])
		return;

	actorat[ob->tilex][ob->tiley] = ob;
}

//==========================================================================


/*
===================
=
= PlayLoop
=
===================
*/
long funnyticount;


/*
	LGA: LGNextActor(ob) is the first actor from ob on (along ->next)
	that DoActor would not return from at once: active != ac_no, or areabyplayer[areanumber]
	!= 0 (the whole int, as the C test reads it); NULL at the end of the list. DoActor is
	never called for the actors it walks over, as with T41B's test, and PlayLoop calls
	DoActor on exactly the actors T41B's loop calls it on, in the same order.

	Watcom compiled T41B's test as 30 code bytes and two taken jumps an actor that is skipped
	(about 147 clocks, some 170 actors a frame on demo 0). Here: 26 code bytes and one taken
	jump. DH stays 0 through the walk, so DX is areanumber; SI = 2 x areanumber indexes the
	word array. Offsets in objtype (WL_DEF.H, -zp2): active 0, areanumber 1Ch, next 38h,
	checked by LGOffsets below.
*/
#include <stddef.h>
typedef char LGOffsets[(offsetof(objtype,active) == 0 && offsetof(objtype,areanumber) == 0x1c
	&& offsetof(objtype,next) == 0x38 && sizeof(areabyplayer[0]) == 2) ? 1 : -1];

objtype *LGNextActor (objtype *ob);
#pragma aux LGNextActor =					\
	"test bx,bx"							\
	"jz lgdone"								\
	"xor dx,dx"								\
"lgwalk:"										\
	"cmp word ptr [bx],0"					\
	"jne lgdone"								\
	"mov dl,byte ptr [bx+1ch]"				\
	"mov si,dx"								\
	"add si,si"								\
	"cmp word ptr areabyplayer[si],0"		\
	"jne lgdone"								\
	"mov bx,word ptr [bx+38h]"				\
	"test bx,bx"							\
	"jnz lgwalk"								\
"lgdone:"										\
	parm [bx] value [bx] modify exact [bx dx si];

/*
	LG2A: LGNextActor, and the walk also passes over the actors for which
	DoActor would store nothing and call nothing: FL_NEVERMARK or FL_NONMARK set, ticcount 0,
	state->think NULL (a corpse's last state, among others), and FL_NEVERMARK, or FL_NONMARK
	with actorat[tilex][tiley] already taken. DoActor's path for such an actor: the active/area
	test passes; actorat is not cleared (one of the two flags is set); ticcount is 0 and there
	is no think to call; then FL_NEVERMARK returns, or FL_NONMARK with the tile taken returns.
	It only reads memory, so skipping the call is exact. Every other actor gets DoActor, as
	before. The tests run where DoActor would have run (after the DoActor of the actor before
	it), on the same memory. About 6.7 of demo 0's 15.2 DoActor calls a frame are such corpses.
	Offsets (WL_DEF.H, -zp2): ticcount 2, state 6, flags 8, tilex 18h, tiley 1Ah; statetype:
	think 6 (a far pointer); actorat[x][y] is the word at (x * 64 + y) * 2. LG2Offsets checks them.
*/
typedef char LG2Offsets[(offsetof(objtype,ticcount) == 2 && offsetof(objtype,state) == 6
	&& offsetof(objtype,flags) == 8 && offsetof(objtype,tilex) == 0x18
	&& offsetof(objtype,tiley) == 0x1a && offsetof(statetype,think) == 6
	&& sizeof(((statetype *)0)->think) == 4 && sizeof(actorat[0][0]) == 2
	&& sizeof(actorat[0]) == 128 && FL_NEVERMARK == 4 && FL_NONMARK == 0x80) ? 1 : -1];

objtype *LG2NextActor (objtype *ob);
#pragma aux LG2NextActor =					\
	"test bx,bx"							\
	"jz lg2done"							\
	"xor dx,dx"								\
"lg2walk:"									\
	"cmp word ptr [bx],0"					\
	"jne lg2act"							\
	"mov dl,byte ptr [bx+1ch]"				\
	"mov si,dx"								\
	"add si,si"								\
	"cmp word ptr areabyplayer[si],0"		\
	"jne lg2act"							\
"lg2next:"									\
	"mov bx,word ptr [bx+38h]"				\
	"test bx,bx"							\
	"jnz lg2walk"							\
	"jmp lg2done"							\
"lg2act:"									\
	"test byte ptr [bx+8],84h"				\
	"je lg2done"							\
	"cmp word ptr [bx+2],0"					\
	"jne lg2done"							\
	"mov si,word ptr [bx+6]"				\
	"mov ax,word ptr [si+6]"				\
	"or ax,word ptr [si+8]"					\
	"jne lg2done"							\
	"test byte ptr [bx+8],4"				\
	"jne lg2next"							\
	"mov si,word ptr [bx+18h]"				\
	"shl si,7"								\
	"add si,word ptr [bx+1ah]"				\
	"add si,word ptr [bx+1ah]"				\
	"cmp word ptr actorat[si],0"			\
	"jne lg2next"							\
"lg2done:"									\
	parm [bx] value [bx] modify exact [ax bx dx si];

/*
	LG3B: the walk's DoActor. LG3A's walk calls DoActor only on actors
	that have just passed its first test (LG3Need or LG2NextActor made it, on the same memory,
	with nothing in between), so here DoActor's body runs without that test, as a function of
	its own (far: LG3Fast's assembly calls it). Everything after the test is DoActor's (LG2B's form),
	statement for statement.
*/
void LG3DoActor (objtype *ob);		// (far: LG3Fast calls it)
void LG3DoActor (objtype *ob)
{
	if (!(ob->flags&(FL_NONMARK|FL_NEVERMARK)) )
		actorat[ob->tilex][ob->tiley] = NULL;

	if (!ob->ticcount)
	{
		if (ob->state->think)
		{
			ob->state->think (ob);
			if (!ob->state)
			{
				RemoveObj (ob);
				return;
			}
		}

		if (ob->flags&FL_NEVERMARK)
			return;

		if ( (ob->flags&FL_NONMARK) && actorat[ob->tilex][ob->tiley])
			return;

		actorat[ob->tilex][ob->tiley] = ob;
		return;
	}

	ob->ticcount-=tics;
	while ( ob->ticcount <= 0)
	{
		if (ob->state->action)
		{
			ob->state->action (ob);
			if (!ob->state)
			{
				RemoveObj (ob);
				return;
			}
		}

		ob->state = ob->state->next;

		if (!ob->state)
		{
			RemoveObj (ob);
			return;
		}

		if (!ob->state->tictime)
		{
			ob->ticcount = 0;
			goto think;
		}

		ob->ticcount += ob->state->tictime;
	}

think:
	if (ob->state->think)
	{
		ob->state->think (ob);
		if (!ob->state)
		{
			RemoveObj (ob);
			return;
		}
	}

	if (ob->flags&FL_NEVERMARK)
		return;

	if ( (ob->flags&FL_NONMARK) && actorat[ob->tilex][ob->tiley])
		return;

	actorat[ob->tilex][ob->tiley] = ob;
}
#define	LG3DOACTOR(ob)	LG3DoActor (ob)
/*
	LG3A: the walk over the actor list with a cache. Of demo 0's 146
	actors about 131 fail the walk's test every frame (active == ac_no and areabyplayer[area]
	== 0) and LG2NextActor still reads each of them (about 150 clocks an actor). What decides
	that test, and where it is written:
	- the list (player, ->next): InitActorList, GetNewActor, RemoveObj (here) and nothing else
	  (LoadTheGame reads *player over the links, after InitActorList);
	- ob->areanumber: SpawnNewObj, SpawnStand (after GetNewActor), TryWalk (the actor's own
	  move: only an actor that gets DoActor moves), the player's (WL_AGENT.C);
	- areabyplayer[0..NUMAREAS-1]: ConnectAreas, InitAreas, InitDoorList (WL_ACT1.C), and
	  LoadTheGame (between SetupGameLevel and InitActorList);
	- ob->active: the spawns (after GetNewActor), SpawnPlayer, and the renderer, which sets it
	  for every actor it sees (DrawScaleds), the one writer outside this file and WL_ACT1.C.
	Every writer of the first three sets lg3dirty (LG3DIRTY). The walk then builds the cache as
	it goes (LG3Rebuild: the walk of LG2A, which also records, for each actor at its turn,
	whether it passed): the candidates (it passed, or its areanumber is NUMAREAS or more, so
	the test reads memory past areabyplayer, which nothing here tracks) in list order, and the
	idle actors (it failed: active == 0, areanumber < NUMAREAS, areabyplayer[areanumber] == 0).
	While lg3dirty stays clear, an idle actor can only start to pass if its active word is set:
	so every frame LG3IdleOK first checks that the idle actors' active words are all still 0
	(a lodsw, an xchg and an or an actor: about 45 clocks), and the walk then visits the
	candidates only, in list order, each tested as LG2NextActor tests it (LG3Need: the walk's
	test, then LG2A's corpse test). That calls DoActor on the same actors in the same order as
	LG2A's walk: the idle actors would fail its test at their turn. The tests only read. If a
	DoActor sets lg3dirty (an actor removed or spawned, the list changed), the rest of the list
	is walked as LG2A walks it, from ob->next (RemoveObj leaves gone->next), and the next frame
	builds the cache again; so does a frame whose LG3IdleOK finds an active word set. Far data
	(DGROUP is full); offsets as LG2Offsets checks them.
*/
static objtype	* __far	lg3cand[MAXACTORS + 1];	// the candidates, in list order, NULL-terminated
static struct
{
	unsigned	n;						// the idle actors
	objtype		*ob[MAXACTORS];
} __far	lg3idle;

// 0 when every idle actor's active word is still 0 (the OR of them all)
unsigned LG3IdleOK (void);
#pragma aux LG3IdleOK =						\
	"mov ax,seg lg3idle"					\
	"mov es,ax"								\
	"mov cx,word ptr es:lg3idle"			\
	"mov si,offset lg3idle+2"				\
	"xor dx,dx"								\
	"jcxz lg3iok"							\
"lg3iwalk:"									\
	"lods word ptr es:[si]"					\
	"xchg ax,bx"							\
	"or dx,word ptr [bx]"					\
	"loop lg3iwalk"							\
"lg3iok:"									\
	value [dx] modify exact [ax bx cx dx si es];

// nonzero when LG2A's walk would call DoActor on ob: the walk's test (active, else the word
// areabyplayer[areanumber]), then LG2A's corpse test (LG2NextActor's lg2act)
unsigned LG3Need (objtype *ob);
#pragma aux LG3Need =						\
	"xor ax,ax"								\
	"cmp word ptr [bx],0"					\
	"jne lg3act"							\
	"mov al,byte ptr [bx+1ch]"				\
	"mov si,ax"								\
	"add si,si"								\
	"cmp word ptr areabyplayer[si],0"		\
	"je lg3no"								\
"lg3act:"									\
	"test byte ptr [bx+8],84h"				\
	"je lg3yes"								\
	"cmp word ptr [bx+2],0"					\
	"jne lg3yes"							\
	"mov si,word ptr [bx+6]"				\
	"mov ax,word ptr [si+6]"				\
	"or ax,word ptr [si+8]"					\
	"jne lg3yes"							\
	"test byte ptr [bx+8],4"				\
	"jne lg3no"								\
	"mov si,word ptr [bx+18h]"				\
	"shl si,7"								\
	"add si,word ptr [bx+1ah]"				\
	"add si,word ptr [bx+1ah]"				\
	"cmp word ptr actorat[si],0"			\
	"jne lg3no"								\
"lg3yes:"									\
	"mov ax,1"								\
	"jmp lg3end"							\
"lg3no:"									\
	"xor ax,ax"								\
"lg3end:"									\
	parm [bx] value [ax] modify exact [ax si];

#define	LG3TEST()	0
// the rest of the list from ob on, as LG2A walks it
static void LG3Plain (objtype *ob)
{
	for (ob = LG2NextActor (ob);ob;ob = LG2NextActor (ob->next))
		LG3DOACTOR (ob);
}

// LG2A's walk, building the cache (lg3dirty cleared first: a DoActor that sets it again leaves
// the cache incomplete, and the rest of the list is walked plainly)
static void LG3Rebuild (void)
{
	objtype	*ob;
	unsigned	nc = 0,ni = 0;

	lg3dirty = 0;
	for (ob = player;ob;ob = ob->next)
	{
		if (ob->active || areabyplayer[ob->areanumber])
		{
			lg3cand[nc++] = ob;
			if (LG3Need (ob))
			{
				LG3DOACTOR (ob);
				if (LG3TEST () || lg3dirty)
				{
					LG3Plain (ob->next);
					return;
				}
			}
		}
		else if (ob->areanumber >= NUMAREAS)
			lg3cand[nc++] = ob;
		else
			lg3idle.ob[ni++] = ob;
	}
	lg3cand[nc] = NULL;
	lg3idle.n = ni;
}

/*
	LG3Fast: the walk with a valid cache, in one assembly sequence. 0: done; 2: the cache is to
	be built (lg3dirty set, or an idle actor's active word set: LG3Rebuild walks the list);
	1: a DoActor set lg3dirty, DX = that actor (the rest of the list from its ->next is walked
	plainly). The idle check ORs the active words four a loop; then each candidate in order gets
	LG3Need's tests (the same instructions, the object in BX, DI for the indexes) and, when they
	pass, DoActor (LG3B: LG3DoActor) with AX = the actor. Watcom's functions keep every register
	but AX (and ES): BX (the actor), SI (the next candidate) and CX/DX/DI survive the call.
*/
#define	LG3DOACTORASM	"call LG3DoActor"
#define	LG3TASM
#define	LG3FLOOP	"je lg3fnext"
#define	LG3FEND		"jz lg3fend"
unsigned long LG3Fast (void);
#pragma aux LG3Fast =						\
	"mov ax,seg lg3dirty"					\
	"mov es,ax"								\
	"cmp byte ptr es:lg3dirty,0"			\
	"je lg3fidle"							\
"lg3freb:"									\
	"mov ax,2"								\
	"jmp lg3fx"								\
"lg3fidle:"									\
	"mov ax,seg lg3idle"					\
	"mov es,ax"								\
	"mov cx,word ptr es:lg3idle"			\
	"mov si,offset lg3idle+2"				\
	"xor dx,dx"								\
	"shr cx,1"								\
	"jnc lg3fi2"							\
	"lods word ptr es:[si]"					\
	"xchg ax,bx"							\
	"or dx,word ptr [bx]"					\
"lg3fi2:"									\
	"shr cx,1"								\
	"jnc lg3fi4"							\
	"lods word ptr es:[si]"					\
	"xchg ax,bx"							\
	"or dx,word ptr [bx]"					\
	"lods word ptr es:[si]"					\
	"xchg ax,bx"							\
	"or dx,word ptr [bx]"					\
"lg3fi4:"									\
	"jcxz lg3fidone"						\
"lg3filoop:"								\
	"lods word ptr es:[si]"					\
	"xchg ax,bx"							\
	"or dx,word ptr [bx]"					\
	"lods word ptr es:[si]"					\
	"xchg ax,bx"							\
	"or dx,word ptr [bx]"					\
	"lods word ptr es:[si]"					\
	"xchg ax,bx"							\
	"or dx,word ptr [bx]"					\
	"lods word ptr es:[si]"					\
	"xchg ax,bx"							\
	"or dx,word ptr [bx]"					\
	"loop lg3filoop"						\
"lg3fidone:"								\
	"test dx,dx"							\
	"jnz lg3freb"							\
	"mov si,offset lg3cand"					\
"lg3fnext:"									\
	"mov ax,seg lg3cand"					\
	"mov es,ax"								\
	"lods word ptr es:[si]"					\
	"test ax,ax"							\
	LG3FEND									\
	"mov bx,ax"								\
	"cmp word ptr [bx],0"					\
	"jne lg3fact"							\
	"mov al,byte ptr [bx+1ch]"				\
	"xor ah,ah"								\
	"mov di,ax"								\
	"add di,di"								\
	"cmp word ptr areabyplayer[di],0"		\
	"je lg3fnext"							\
"lg3fact:"									\
	"test byte ptr [bx+8],84h"				\
	"je lg3fdo"								\
	"cmp word ptr [bx+2],0"					\
	"jne lg3fdo"							\
	"mov di,word ptr [bx+6]"				\
	"mov ax,word ptr [di+6]"				\
	"or ax,word ptr [di+8]"					\
	"jne lg3fdo"							\
	"test byte ptr [bx+8],4"				\
	"jne lg3fnext"							\
	"mov di,word ptr [bx+18h]"				\
	"shl di,7"								\
	"add di,word ptr [bx+1ah]"				\
	"add di,word ptr [bx+1ah]"				\
	"cmp word ptr actorat[di],0"			\
	"jne lg3fnext"							\
"lg3fdo:"									\
	"mov ax,bx"								\
	LG3DOACTORASM							\
	LG3TASM									\
	"mov ax,seg lg3dirty"					\
	"mov es,ax"								\
	"cmp byte ptr es:lg3dirty,0"			\
	LG3FLOOP								\
	"mov dx,bx"								\
	"mov ax,1"								\
	"jmp lg3fx"								\
"lg3fend:"									\
	"xor ax,ax"								\
"lg3fx:"									\
	value [dx ax] modify [ax bx cx dx si di es];

static void LG3Walk (void)
{
	unsigned long	r = LG3Fast ();

	if ((word)r == 2)
		LG3Rebuild ();
	else if ((word)r == 1)
		LG3Plain (((objtype *)(word)(r >> 16))->next);
}



void PlayLoop (void)
{
	int		give;
	int	helmetangle;

	TimeCount = lasttimecount = 0; playstate = ex_stillplaying;	// not chained: TimeCount is volatile
	frameon = 0;
	running = false;
	anglefrac = 0;
	facecount = 0;
	funnyticount = 0;
	memset (buttonstate,0,sizeof(buttonstate));
	ClearPaletteShifts ();

	if (MousePresent)
		WL_Mouse(MDelta,0,0);	// Clear accumulated mouse movement

	if (demoplayback)
		IN_StartAck ();

	do
	{
		if (virtualreality)
		{
			helmetangle = peek (0x40,0xf0);
			player->angle += helmetangle;
			if (player->angle >= ANGLES)
				player->angle -= ANGLES;
		}


		PollControls();

//
// actor thinking
//
		madenoise = false;

		MoveDoors ();
		MovePWalls ();

		// LGA: T41B's loop, with the walk over the actors that need no
		// DoActor in registers (LGNextActor, below): the same test (active, else the word
		// areabyplayer[areanumber]), the same actors in the same order, and ob->next read
		// after DoActor, as T41B reads it.
		{
			objtype	*ob;

			// LG3A: LG2A's walk with a cache (LG3Walk, above)
			LG3Walk ();
			obj = NULL;
		}

		UpdatePaletteShifts ();

		ThreeDRefresh ();

		//
		// MAKE FUNNY FACE IF BJ DOESN'T MOVE FOR AWHILE
		//
		#ifdef SPEAR
		funnyticount += tics;
		if (funnyticount > 30l*70)
		{
			funnyticount = 0;
			StatusDrawPic (17,4,BJWAITING1PIC+(US_RndT()&1));
			facecount = 0;
		}
		#endif

		gamestate.TimeCount+=tics;

		SD_Poll ();
		UpdateSoundLoc();	// JAB

		if (screenfaded)
			VW_FadeIn ();

		CheckKeys();

//
// debug aids
//
		if (singlestep)
		{
			VW_WaitVBL(14);
			lasttimecount = TimeCount;
		}
		if (extravbls)
			VW_WaitVBL(extravbls);

		if (demoplayback)
		{
			if (timedemo)
				timedemoframes++;
			if (IN_CheckAck ())
			{
				IN_ClearKeysDown ();
				playstate = ex_abort;
			}
		}


		if (virtualreality)
		{
			player->angle -= helmetangle;
			if (player->angle < 0)
				player->angle += ANGLES;
		}

	}while (!playstate && !startgame);

	if (demoplayback && timedemo)
		timedemotics += TimeCount - lasttimecount;	// the last frame

	if (playstate != ex_died)
		FinishPaletteShifts ();
}

