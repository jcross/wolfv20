; ID_US_A.ASM
;
; NASM version of id's TASM (IDEAL, MODEL MEDIUM,C) source: the same instructions, in the same
; order. C prototypes (ID_US.H): void __cdecl US_InitRndT(boolean), int __cdecl US_RndT(void).

	cpu	186

;	Assembly portion of the User Mgr. This is just John Carmack's table
;		driven pseudo-random number generator, and we put it in the User Mgr
;		because we couldn't figure out where it should go


;============================================================================
;
;                           RANDOM ROUTINES
;
;============================================================================

; TASM's FARDATA: a private, paragraph-aligned far segment. It is a group of its own, so that
; wlink does not pack it into the frame of another far segment: rndindex stays at offset 0 and
; rndtable at 2 (US_RndT indexes [es:bx+2]), as with TLINK.
segment FAR_DATA private class=FAR_DATA align=16
group US_A_FARGROUP FAR_DATA

rndindex	dw	0

global	_rndtable
_rndtable:
	db    0,   8, 109, 220, 222, 241, 149, 107,  75, 248, 254, 140,  16,  66
	db   74,  21, 211,  47,  80, 242, 154,  27, 205, 128, 161,  89,  77,  36
	db   95, 110,  85,  48, 212, 140, 211, 249,  22,  79, 200,  50,  28, 188
	db   52, 140, 202, 120,  68, 145,  62,  70, 184, 190,  91, 197, 152, 224
	db  149, 104,  25, 178, 252, 182, 202, 182, 141, 197,   4,  81, 181, 242
	db  145,  42,  39, 227, 156, 198, 225, 193, 219,  93, 122, 175, 249,   0
	db  175, 143,  70, 239,  46, 246, 163,  53, 163, 109, 168, 135,   2, 235
	db   25,  92,  20, 145, 138,  77,  69, 166,  78, 176, 173, 212, 166, 113
	db   94, 161,  41,  50, 239,  49, 111, 164,  70,  60,   2,  37, 171,  75
	db  136, 156,  11,  56,  42, 146, 138, 229,  73, 146,  77,  61,  98, 196
	db  135, 106,  63, 197, 195,  86,  96, 203, 113, 101, 170, 247, 181, 113
	db   80, 250, 108,   7, 255, 237, 129, 226,  79, 107, 112, 166, 103, 241
	db   24, 223, 239, 120, 198,  58,  60,  82, 128,   3, 184,  66, 143, 224
	db  145, 224,  81, 206, 163,  45,  63,  90, 168, 114,  59,  33, 159,  95
	db   28, 139, 123,  98, 125, 196,  15,  70, 194, 253,  54,  14, 109, 226
	db   71,  17, 161,  93, 186,  87, 244, 138,  20,  52, 123, 251,  26,  36
	db   17,  46,  52, 231, 232,  76,  31, 221,  84,  37, 216, 165, 212, 106
	db  197, 242,  98,  43,  39, 175, 254, 145, 190,  84, 118, 222, 187, 136
	db  120, 163, 236, 249


segment ID_US_A_TEXT public class=CODE align=1

LastRnd		dw	0

;=================================================
;
; void US_InitRndT (boolean randomize)
; Init table based RND generator
; if randomize is false, the counter is set to 0
;
;=================================================

global	_US_InitRndT
_US_InitRndT:					; PROC US_InitRndT randomize:word, uses si,di
	push	bp
	mov	bp,sp
	push	si
	push	di
%define randomize	bp+6

	mov	ax,SEG _rndtable
	mov	es,ax

	mov	ax,[randomize]
	or	ax,ax
	jne	.timeit			;if randomize is true, really random

	mov	dx,0			;set to a definite value
	jmp	short .setit
	nop				; TASM's forward jmp: EB xx 90

.timeit:
	mov	ah,2ch
	int	21h			;GetSystemTime
	and	dx,0ffh

.setit:
	mov	[es:rndindex],dx
	pop	di
	pop	si
	pop	bp
	retf

%undef randomize

;=================================================
;
; int US_RndT (void)
; Return a random # between 0-255
; Exit : AX = value
;
;=================================================

global	_US_RndT
_US_RndT:
	mov	ax,SEG _rndtable
	mov	es,ax
	mov	bx,[es:rndindex]
	inc	bx
	and	bx,0ffh
	mov	[es:rndindex],bx
	mov	al,[es:bx+(_rndtable-rndindex)]	; TASM knew the offset (2): disp8
	xor	ah,ah
	retf

;=================================================
;
; int US_CheckCPU (void)
; 1 on a NEC V20 or V30, an 80186 or 80188, or any 286 or later: the CPUs that have the 186
; instructions, which the game's code uses. On an 8088 or 8086 it prints a message and returns
; 0, and main exits (exit undoes what the C library's start-up hooked). main calls it first: up
; to the test only 8086 instructions run.
;
; Byte 60h is PUSHA on those CPUs. An 8088 or 8086 runs 60h-6Fh as the jumps 70h-7Fh: 60h is
; JO, not taken here (XOR clears OF), and the NOP after it is its displacement.
;
;=================================================

global	_US_CheckCPU
_US_CheckCPU:
	xor	ax,ax
	mov	dx,sp
	db	60h			; PUSHA, or JO $+3 on an 8088
	nop
	sub	dx,sp			; 16 after PUSHA, 0 on an 8088
	add	sp,dx
	or	dx,dx
	jz	.old
	inc	ax
	retf

.old:
	push	ds
	push	cs
	pop	ds
	mov	dx,.message
	mov	ah,9
	int	21h
	pop	ds
	xor	ax,ax
	retf

.message:
%ifdef SPEAR
	db	'SPEARV20'
%else
	db	'WOLFV20'
%endif
	db	' needs a NEC V20 or V30, an 80186 or 80188, or a 286 or later.',13,10
	db	'An 8088 or 8086 cannot run it.',13,10,'$'
