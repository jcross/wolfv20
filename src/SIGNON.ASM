; SIGNON.ASM
;
; The 320x200 signon screen. id linked it as OBJ\SIGNON.OBJ, made by MakeOBJ from SIGNON.BIN into
; its own paragraph-aligned far segment, SignonSeg; SIGNON.BIN is that object's data, byte for
; byte. WL_MAIN.C hands the segment to the memory manager once the screen has been shown.
;
; SLIM: no signon picture; the object is empty.

	cpu	186

segment SignonSeg private class=FAR_DATA align=16
; a group of its own, so that wlink does not pack other far segments into its frame: the screen
; is at offset 0, alone in its 4000 paragraphs, as with TLINK
group SIGNON_GROUP SignonSeg

global	_signon
_signon:
%ifdef SPEAR
	incbin	"SODSIGN.BIN"	; Spear's signon screen, cut from SPEAR.EXE by the build
%else
	incbin	"SIGNON.BIN"
%endif
