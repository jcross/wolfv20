// SODM.C
//
// SODMISSION (SODM.H has the what and why): the mission packs' file names from the command line.
// Included at the end of WL_MAIN.C when SODMISSION is defined. No near data.

unsigned char __far	sodmission;				// 0: *.SOD; '1'..'3': GAMEMAPS, MAPHEAD, VSWAP, CONFIG
											// and SAVEGAM? are *.SDn

static const char __far	sodm_key[] = "mission";

//
// CheckForEpisodes calls this once, before it builds the names (and before CA_Startup opens the
// map files). MISSIONn (n 1..3) is one word; "mission n" (n 0..3, Wolf4SDL's --mission) two.
// Each word is read as MS_CheckParm reads it: the characters before the first letter skipped,
// the letters compared without case. The last one given counts.
//
void SODM_Parse (void)
{
	int		i;
	char	*parm,c;

	for (i = 1;i < _argc;i++)
	{
		parm = _argv[i];
		while (*parm && !isalpha(*parm))
			parm++;
		if (_fstrnicmp (parm,sodm_key,7))
			continue;
		c = parm[7];
		if (c >= '1' && c <= '3' && !parm[8])
			sodmission = c;
		else if (!c && i + 1 < _argc && _argv[i+1][0] >= '0' && _argv[i+1][0] <= '3' && !_argv[i+1][1])
			sodmission = (_argv[i+1][0] == '0')? 0 : _argv[i+1][0];
	}
}

//
// name ends in the extension (SOD): with a mission, its last two characters become Dn
//
void SODM_Ext (char *name)
{
	if (sodmission)
	{
		name += strlen (name);
		name[-2] = 'D';
		name[-1] = sodmission;
	}
}
