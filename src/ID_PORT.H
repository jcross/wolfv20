// ID_PORT.H
//
// Borland C++ 3.x -> Open Watcom v2 (16-bit, medium model) mappings for the Wolf3D port.
// Every mapping here keeps the Borland meaning has the reasons.
// Included by ID_HEAD.H and ID_HEADS.H, so every module sees it.

#ifndef __ID_PORT__
#define __ID_PORT__

#include <stdint.h>
#include <dos.h>
#include <i86.h>
#include <conio.h>
#include <string.h>
#include <limits.h>

// Borland's dos.h port macros are inline IN/OUT; so are these
#pragma intrinsic(inp, outp, inpw, outpw, _enable, _disable)

#define inportb(port)		((uint8_t)inp(port))
#define outportb(port,val)	outp((port),(val))
#define inport(port)		((int)inpw(port))
#define outport(port,val)	outpw((port),(val))
#define disable()			_disable()
#define enable()			_enable()

// far memory access (Borland dos.h: peek returns int, peekb char)
#define peekb(s,o)			(*(char __far *)MK_FP((s),(o)))
#define peek(s,o)			(*(int __far *)MK_FP((s),(o)))
#define pokeb(s,o,v)		(*(char __far *)MK_FP((s),(o)) = (v))
#define poke(s,o,v)			(*(int __far *)MK_FP((s),(o)) = (v))

// The halves of a far pointer as lvalues. Borland code wrote "(unsigned)farptr = x" to set the
// offset word in place; FP_OFF_W(farptr) = x does the same.
#define FP_OFF_W(p)			(*(uint16_t *)&(p))
#define FP_SEG_W(p)			(*((uint16_t *)&(p) + 1))

// interrupt vectors; a Borland "void interrupt f(void)" is a "void __interrupt __far f(void)"
typedef void (__interrupt __far *isr_t)(void);
#define getvect(n)			_dos_getvect(n)
#define setvect(n,isr)		_dos_setvect((n),(isr))

// Borland values.h
#define MAXINT			INT_MAX
#define MAXLONG			LONG_MAX

// Borland's command line globals
#define _argc				__argc
#define _argv				__argv

// SLIM: a smaller EXE: no signon picture, no PC-13 screen, no printf.
// Always included: without SLIM its SL_ names stand for the original calls
#include "SLIM.H"

// SODMISSION: the Spear mission packs (*.SD2, *.SD3) from the command line.
// Always included: it turns SODMISSION on for Spear; without it its SODM_ names stand for the
// original calls
#include "SODM.H"

// FULLDET: both renderers in one EXE, FULLDETAIL on the command line (FULLDET.H)
#include "FULLDET.H"

#endif
