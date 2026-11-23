; ID_VH_A.ASM
;
; NASM version of id's TASM (IDEAL, MODEL MEDIUM,C) source: the same instructions, in the same
; order. C prototype (ID_VH.H): void __cdecl VH_UpdateScreen(void).

	cpu	186

	%include "ID_VL.EQU"

SCREENSEG	equ	0a000h

UPDATEWIDE	equ	20
UPDATEHIGH	equ	13

segment _DATA public class=DATA align=2
group DGROUP _DATA

extern	_bufferofs			;WORD
extern	_displayofs			;WORD
extern	_ylookup			;WORD
extern	_linewidth			;WORD
extern	_blockstarts			;WORD	;offsets from drawofs for each update block

extern	_update				;BYTE


segment ID_VH_A_TEXT public class=CODE align=1


;=================
;
; VH_UpdateScreen
;
;=================

global	_VH_UpdateScreen
_VH_UpdateScreen:				; PROC VH_UpdateScreen, USES si,di (no args: no bp frame)
	push	si
	push	di

	mov	dx,SC_INDEX
	mov	ax,SC_MAPMASK+15*256
	out	dx,ax

	mov dx,GC_INDEX
	mov al,GC_MODE
	out dx,al

	inc dx
	in	al,dx
	and al,252
	or	al,1
	out dx,al

	mov	bx,UPDATEWIDE*UPDATEHIGH-1		; bx is the tile number
	mov	dx,[_linewidth]

;
; see if the tile needs to be copied
;
.checktile:
	test	byte [_update+bx],1
	jnz	.copytile
.next:
	dec	bx
	jns	.checktile

;
; done
;
	mov dx,GC_INDEX+1
	in	al,dx
	and al,~3
	or	al,0
	out dx,al
	pop	di
	pop	si
	retf

;
; copy a tile
;
.copytile:
	mov	byte [_update+bx],0
	shl	bx,1
	mov	si,[_blockstarts+bx]
	shr	bx,1
	mov	di,si
	add	si,[_bufferofs]
	add	di,[_displayofs]

	mov	ax,SCREENSEG
	mov	ds,ax

%rep	16
	mov	al,[si]
	mov	[di],al
	mov	al,[si+1]
	mov	[di+1],al
	mov	al,[si+2]
	mov	[di+2],al
	mov	al,[si+3]
	mov	[di+3],al
	add	si,dx
	add	di,dx
%endrep

	mov	ax,ss
	mov	ds,ax
	jmp	.next
