//#define SPEAR
//#define JAPAN
// Open Watcom port: SPEAR comes from the build's command line. The Spear build
// reproduces Spear of Destiny v1.0, the FormGen release (SODVER.H's defines: no GOODTIMES, so the copy-protection quiz runs);
// SPEAR10 marks where v1.0 differs from id's 1995 source.
#ifdef SPEAR
#define SPEAR10
#else
#define GOODTIMES
#endif
// SPEAR10_ONLY(code) is v1.0's code, NOT_SPEAR10(code) id's: each sits on an existing line of id's code
#ifdef SPEAR10
#define SPEAR10_ONLY(...)	__VA_ARGS__
#define NOT_SPEAR10(...)
#else
#define SPEAR10_ONLY(...)
#define NOT_SPEAR10(...)	__VA_ARGS__
#endif
#define ARTSEXTERN
#define DEMOSEXTERN
//#define MYPROFILE
//#define DEBCHECK
#define CARMACIZED
//#define UPLOAD
