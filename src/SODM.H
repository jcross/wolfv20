// SODM.H
//
// SODMISSION: FormGen's Spear of Destiny mission packs (1994: Mission 2 "Return to Danger",
// Mission 3 "Ultimate Challenge") from the command line.
// The packs bring their own GAMEMAPS, MAPHEAD and VSWAP (*.SD2, *.SD3) and use the base game's
// VGAGRAPH, VGAHEAD, VGADICT, AUDIOT and AUDIOHED (*.SOD). id's code keeps one extension
// (ID_CA.C's extension[]), set to SOD by CheckForEpisodes, so the original only opens *.SOD:
// FormGen's launcher (SOD.EXE) renames the mission's GAMEMAPS and VSWAP to *.SOD (and the active
// mission's back to *.SD1/2/3), copies its MAPHEAD.SDn over MAPHEAD.SOD, renames the mission's
// CONFIG.SDn and SAVEGAM?.SDn to *.SOD (each mission keeps its own), then types SPEAR and Enter
// into the BIOS keyboard buffer and exits: SPEAR.EXE starts with no parameter.
//
// With SODMISSION, `MISSIONn` on the command line (n = 1, 2, 3; any prefix MS_CheckParm skips,
// so also /MISSION2, -mission2; and Wolf4SDL's two-word form `--mission n`, n = 0..3) opens
// GAMEMAPS, MAPHEAD, VSWAP, CONFIG and SAVEGAM? with the extension SDn, the names the launcher
// keeps a mission's files under while another mission is active (MISSION1: the original's, as
// the launcher parks them). Everything else stays *.SOD. Without the parameter nothing changes.
//
// SODMISSION is on for Spear of Destiny. No near data: the mission is a __far byte, the
// parameter's name a __far string (DGROUP is full). Each SODM_ name stands on an existing line of
// id's code: without SODMISSION (Wolfenstein 3D) it expands to the original's tokens. The code is
// SODM.C, included at the end of WL_MAIN.C.

#ifndef __SODM_H__
#define __SODM_H__
#if defined(SPEAR) && !defined(SPEARDEMO)
#define SODMISSION
#endif

#ifdef SODMISSION

#if !defined(SPEAR) || defined(SPEARDEMO)
#error SODMISSION: the mission packs are Spear of Destiny's (SPEAR, not SPEARDEMO)
#endif

extern unsigned char __far	sodmission;		// 0: *.SOD; '1'..'3': the mission's *.SDn

void SODM_Parse (void);						// the command line -> sodmission
void SODM_Ext (char *name);					// "...SOD" -> "...SDn" when a mission is chosen

#define SODM_PARSE()		SODM_Parse ()
#define SODM_STRCAT(n,e)	(strcat ((n),(e)), SODM_Ext (n))

#else

#define SODM_PARSE()
#define SODM_STRCAT			strcat

#endif

#endif
