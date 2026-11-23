; GAMEPAL.ASM
;
; The game palette, 256 x RGB (6 bits each). id linked it as OBJ\GAMEPAL.OBJ, made by MakeOBJ
; from GAMEPAL.BIN into _DATA (DGROUP); GAMEPAL.BIN is that object's data, byte for byte.
;
; SPEAR: Spear of Destiny's palette, which is Wolf3D's with colours 166 and 167 changed: made
; below from GAMEPAL.BIN and the two new colours. As in the FormGen SOD EXE, it is a far segment
; of its own (GamePal), not DGROUP: every C reference is `byte far gamepal`.

	cpu	186

%ifdef SPEAR
segment GamePal private class=FAR_DATA align=16

global	_gamepal
_gamepal:
	incbin	"GAMEPAL.BIN", 0, 166*3
	db	0, 14, 0				; 166 (Wolf3D: 45, 8, 63)
	db	0, 10, 0				; 167 (Wolf3D: 42, 0, 63)
	incbin	"GAMEPAL.BIN", 168*3
%else
segment _DATA public class=DATA align=2
group DGROUP _DATA

global	_gamepal
_gamepal:
	incbin	"GAMEPAL.BIN"
%endif
