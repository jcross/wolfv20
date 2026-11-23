// ID_HEAD.H


#define	EXTENSION	"WLF"
#define WOLF

#define	TEXTGR	0
#define	CGAGR	1
#define	EGAGR	2
#define	VGAGR	3

#define GRMODE	VGAGR

#include "VERSION.H"
#include "ID_PORT.H"

typedef	enum	{false,true}	boolean;
typedef	uint8_t			byte;
typedef	unsigned int		word;		// 16 bits; not uint16_t (unsigned short), a different type
typedef	uint32_t		longword;
typedef	byte *					Ptr;

typedef	struct
		{
			int	x,y;
		} Point;

typedef	struct
		{
			Point	ul,lr;
		} Rect;


void	Quit (char *error);		// defined in user program

