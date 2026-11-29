; NODMA.INC
;
; NODMA: digitized sound through the DSP's direct DAC (NODMA.H). Included at the end of
; ID_SD_A.ASM, in its code segment, after T53's code: it uses T53's state, T53Stop, T53t0, LGC's
; LGt0FastNoSS and MyDS.
;
; While NODMA has the timer (NDSwitchIn), PIT counter 0 runs in mode 2 at NDP counts a sample and
; INT 08h is one of two ISRs:
; - NDt0, a segment playing: each interrupt sends its sample to the DSP (OUTSB [DS:SI] to the
;   command/data port; the interrupt before already sent the sample's direct DAC command, 10h),
;   then the next sample's 10h (the DSP waits for its byte until the next interrupt, so this path
;   reads no status), until SI reaches the limit patched into its CMP: the segment's end or the
;   next look at the clock;
; - NDi0, no segment playing: counts nd_run down to the next look, and starts the segment ND_Play
;   gave (nd_ready).
; The clock is PIT counter 2, free-running in mode 2 at 65,536 (nd_c2 = 1), or, with PC speaker
; effects (their tones are counter 2's), the sample edges counted (nd_c2 = 0: the virtual clock
; nd_vc). nd_g is the clock at the next grid tick of the game's own timer (nd_div counts a tick:
; its TimerDivisor). When it has passed, the ISR jumps to that timer's ISR (nd_host), which does
; the tick's work as it always does, acknowledges the interrupt and returns from it; when nd_leave
; is set and no segment is left, NDi0 first puts that timer back (nd_final), its first period
; ending at the next grid tick. A sample interrupt lost behind a long interrupts-off stretch delays
; the sound by a sample; the grid is the clock's, and a tick is done at the first look after it.
;
; State in the code segment (DGROUP has no room). Two immediates of NDt0 are written while NDt0 is
; not running in that interrupt (the assembly checks their encodings): the DSP's port, at each
; switch-in, and the limit, at each look (the instruction comes before the look's code).

NDP		equ	169				; PIT counts a sample: 7,060 Hz (the DSP's DMA rate: 7,042 Hz)
NDLAT	equ	24				; PIT counts from a sample edge to a look's clock read, about
NDKIN	equ	2				; switch-in: PIT counts from counter 0's latch to counter 2's
NDKOUT	equ	24				; switch-out: PIT counts from counter 2's latch to counter 0's load
NDKV	equ	12				; switch-in, virtual clock: PIT counts from the latch to the load
NDMIN	equ	128				; switch-out: counts to the tick at the look, at least (+NDKOUT): the first
						; period, about 60 counts shorter, still ends after the IRR's read

global	_nd_ptr, _nd_end, _nd_rptr, _nd_rend, _nd_port, _nd_g, _nd_div, _nd_vc, _nd_host, _nd_final
global	_nd_run, _nd_k, _nd_ready, _nd_armed, _nd_leave, _nd_inst, _nd_c2, _nd_first, _nd_rout, _nd_stale
_nd_ptr		dd	0			; the next sample (far; NDt0's)
_nd_end		dw	0			; the offset where its segment ends
_nd_rptr	dd	0			; the segment ND_Play gave, not started yet (nd_ready)
_nd_rend	dw	0			; and its end's offset
_nd_port	dw	22ch		; the DSP's command/data port (base + 0Ch)
_nd_g		dw	0			; the clock at the next grid tick (the clock counts down)
_nd_div		dw	0			; the clock's counts a grid tick
_nd_vc		dw	0			; the virtual clock: NDP a sample edge
_nd_host	dd	0			; the ISR that does a grid tick's work
_nd_final	dd	0			; the ISR the switch-out puts back
ndpw		dw	NDP			; (DIV's operand)
_nd_run		db	1			; NDi0: interrupts to the next look at the clock
_nd_k		db	1			; interrupts from one look to the next, as set (the virtual clock's step)
_nd_ready	db	0			; 1: nd_rptr / nd_rend wait to be played
_nd_armed	db	0			; 1: the DSP has a 10h and waits for its byte (NDt0 in INT 08h)
_nd_leave	db	0			; 1: no more samples: switch out at the next grid tick
_nd_inst	db	0			; 1: NDt0 / NDi0 have the timer
_nd_c2		db	0			; 1: counter 2 is the clock
_nd_first	db	0			; 1: the switch-out's first period runs (INT 08h = NDfirst)
_nd_rout	dw	0			; that period's counts (to the grid tick)
_nd_stale	db	0			; 1: a sample edge was pending at the switch-out (NDfirst ignores it)

;
;	NDCLOCK: AX = the clock (counter 2; or the virtual clock, NDP a sample edge since the last look)
;
%macro	NDCLOCK 0
	cmp	byte [cs:_nd_c2],0
	je	%%v
	mov	al,80h					; latch counter 2
	out	43h,al
	in	al,42h
	mov	ah,al
	in	al,42h
	xchg	al,ah
	jmp	short %%x
%%v:
	mov	al,[cs:_nd_k]
	mov	ah,NDP
	mul	ah
	sub	[cs:_nd_vc],ax
	mov	ax,[cs:_nd_vc]
%%x:
%endmacro

;
;	NDt0: a segment playing
;
global	_NDt0
_NDt0:
	push	ax
	push	dx
	push	si
	push	ds
	lds	si,[cs:_nd_ptr]
.port:
	mov	dx,22ch					; nd_port (NDSwitchIn writes it here)
.porte:
	outsb						; the sample (the DSP has its 10h)
.lim:
	cmp	si,strict word 0		; the limit (each look writes it here): the segment's end or the
.lime:							;  look after this one
	je	.slow
	mov	al,10h					; the next sample's command; its byte at the next interrupt
	out	dx,al
	mov	[cs:_nd_ptr],si
	mov	al,20h
	out	20h,al
	pop	ds
	pop	si
	pop	dx
	pop	ax
	iret

.slow:							; AX DX SI DS pushed; SI the next sample, DX the port
	mov	[cs:_nd_ptr],si
	cmp	si,[cs:_nd_end]
	je	.segend
	mov	al,10h
	out	dx,al
.look:							; AX DX SI DS pushed, SI the next sample, armed: the look
	NDCLOCK
	sub	ax,[cs:_nd_g]			; counts to the grid tick
	test	ax,ax				; (its sign: the clock wraps)
	jg	.ahead
	mov	dx,[cs:_nd_div]			; it is due: the one after it
	sub	[cs:_nd_g],dx
	add	ax,dx
	call	ndlim
	pop	ds
	pop	si
	pop	dx
	pop	ax
	jmp	far [cs:_nd_host]		; the tick's work (the host acknowledges the interrupt, returns)
.ahead:
	call	ndlim
	mov	al,20h
	out	20h,al
	pop	ds
	pop	si
	pop	dx
	pop	ax
	iret

.segend:						; the segment's last sample is out (the DSP's IRQ at a block's end)
	mov	byte [cs:_nd_armed],0
	push	es
	pusha
	mov	ds,[cs:MyDS]
	call	far _SDL_DigitizedDone	; the next segment (ND_Play: nd_ready), or none
	popa
	pop	es
	cmp	byte [cs:_nd_ready],0
	je	.over
	call	ndtake
	lds	si,[cs:_nd_ptr]
	call	ndarm					; (the DSP may still be busy with that last byte)
	jmp	short .look
.over:
	mov	byte [cs:_nd_leave],1	; none: NDi0 until the timer goes back at the next grid tick
	mov	ax,_NDi0
	call	ndvec
	pop	ds
	pop	si
	jmp	ndilook					; (AX DX pushed)

;
;	ndlim: AX = counts from the clock's read to the next look (1 interrupt when it is 0 or less):
;	the limit for NDt0's CMP, SI + the interrupts, at most the segment's end; nd_k the same count
;	(SI the next sample; uses DX)
;
ndlim:
	mov	dx,1
	test	ax,ax
	jle	.one
	add	ax,NDP-1+NDLAT			; the interrupts until the look's edge is at or after the tick
	cwd
	div	word [cs:ndpw]
	mov	dx,ax
.one:
	add	dx,si
	cmp	dx,[cs:_nd_end]
	jbe	.st
	mov	dx,[cs:_nd_end]
.st:
	mov	[cs:_NDt0.lim+2],dx
	sub	dx,si
	mov	[cs:_nd_k],dl
	ret

;
;	NDi0: no segment playing
;
global	_NDi0
_NDi0:
	push	ax
	cmp	byte [cs:_nd_ready],0	; a segment to start?
	jne	.start
	dec	byte [cs:_nd_run]
	jz	.look
	mov	al,20h
	out	20h,al
	pop	ax
	iret
.look:
	push	dx
	jmp	short ndilook
.start:							; its first 10h now, its first sample at the next interrupt
	push	dx
	push	si
	push	ds
	mov	al,[cs:_nd_k]			; (the virtual clock: the interrupts since the last look)
	sub	al,[cs:_nd_run]
	inc	al
	mov	[cs:_nd_k],al
	call	ndtake
	lds	si,[cs:_nd_ptr]
	mov	dx,[cs:_nd_port]
	call	ndarm
	mov	ax,_NDt0
	call	ndvec
	mov	byte [cs:_nd_leave],0
	jmp	_NDt0.look

;
;	ndilook: NDi0's look at the clock (AX DX pushed): a grid tick due goes to the host; with
;	nd_leave, the timer goes back first
;
ndilook:
	NDCLOCK
	sub	ax,[cs:_nd_g]			; counts to the grid tick
	test	ax,ax
	jg	.ahead
	mov	dx,[cs:_nd_div]			; it is due: the one after it
	sub	[cs:_nd_g],dx
	add	ax,dx
	call	ndirun
	cmp	byte [cs:_nd_leave],0
	jne	.leave
.host:
	pop	dx
	pop	ax
	jmp	far [cs:_nd_host]		; the tick's work (the host acknowledges the interrupt, returns)
.ahead:
	call	ndirun
	pop	dx
	mov	al,20h
	out	20h,al
	pop	ax
	iret

.leave:							; AX = counts to the next grid tick, as of the clock
	cmp	byte [cs:_nd_ready],0
	jne	.host					; a segment came after all
	cmp	ax,NDKOUT+NDMIN			; the tick too near (or past: catching up): out at the next look
	jl	.host
	cmp	byte [cs:_nd_c2],0
	je	.lv
	mov	al,80h					; the clock again, next to the PIT's writes
	out	43h,al
	in	al,42h
	mov	ah,al
	in	al,42h
	xchg	al,ah
	sub	ax,[cs:_nd_g]
.lv:
	sub	ax,NDKOUT				; counts from counter 0's load to the grid tick
	mov	dx,ax
	mov	al,34h					; counter 0, mode 2: its first period ends at the grid tick,
	out	43h,al
	mov	al,dl
	out	40h,al
	mov	al,dh
	out	40h,al
	mov	ax,[cs:_nd_div]			;  the next ones are the timer's ticks (the count register:
	out	40h,al					;  loaded when that first period ends)
	mov	al,ah
	out	40h,al
	mov	[cs:_nd_rout],dx
	mov	byte [cs:_nd_first],1
	mov	al,0ah					; a sample edge that came during this ISR is still pending: it
	out	20h,al					;  is not the first period's end (NDfirst lets it go)
	in	al,20h
	and	al,1
	mov	[cs:_nd_stale],al
	mov	ax,_NDfirst				; INT 08h: NDfirst, once, then the timer the game runs between sounds
	call	ndvec
	mov	byte [cs:_nd_inst],0
	cmp	word [cs:_nd_final],_T53t0
	jne	.host
	mov	ax,cs
	cmp	[cs:_nd_final+2],ax
	jne	.host
	call	ndt53arm
	jmp	.host

;
;	NDfirst: INT 08h for the switch-out's first period: its edge is the grid tick NDi0 left to the
;	game's timer, so from here on it is that timer's (a switch-in before this edge knows the period
;	running is the switch-out's, nd_rout counts long)
;
global	_NDfirst
_NDfirst:
	cmp	byte [cs:_nd_stale],0
	jne	.stale
	mov	byte [cs:_nd_first],0
	push	ax
	push	ds
	xor	ax,ax
	mov	ds,ax
	mov	ax,[cs:_nd_final]
	mov	[8*4],ax
	mov	ax,[cs:_nd_final+2]
	mov	[8*4+2],ax
	pop	ds
	pop	ax
	jmp	far [cs:_nd_final]
.stale:							; the sample edge that was pending at the switch-out
	mov	byte [cs:_nd_stale],0
	push	ax
	mov	al,20h
	out	20h,al
	pop	ax
	iret

;
;	ndirun: AX = counts from the clock's read to the next grid tick: nd_run (and nd_k) = the
;	interrupts to the look after it (1 when it is due already), at most 255. Keeps AX; uses DX.
;
ndirun:
	push	ax
	mov	dx,1
	test	ax,ax
	jle	.one
	add	ax,NDP-1+NDLAT
	cwd
	div	word [cs:ndpw]
	mov	dx,ax
	cmp	dx,255
	jbe	.one
	mov	dl,255
.one:
	mov	[cs:_nd_run],dl
	mov	[cs:_nd_k],dl
	pop	ax
	ret

;
;	ndtake: the segment ND_Play gave becomes NDt0's (keeps every register but AX)
;
ndtake:
	mov	ax,[cs:_nd_rptr]
	mov	[cs:_nd_ptr],ax
	mov	ax,[cs:_nd_rptr+2]
	mov	[cs:_nd_ptr+2],ax
	mov	ax,[cs:_nd_rend]
	mov	[cs:_nd_end],ax
	mov	byte [cs:_nd_ready],0
	ret

;
;	ndarm: DX = the DSP's port: the next sample's 10h, once its write status says ready (at most
;	256 reads: a DSP that stays busy gets it anyway)
;
ndarm:
	push	cx
	mov	cx,256
.w:
	in	al,dx
	test	al,al
	jns	.go
	loop	.w
.go:
	mov	al,10h
	out	dx,al
	mov	byte [cs:_nd_armed],1
	pop	cx
	ret

;
;	ndvec: INT 08h = AX (NDt0 or NDi0: this segment)
;
ndvec:
	push	ds
	push	bx
	xor	bx,bx
	mov	ds,bx
	mov	[8*4],ax
	mov	[8*4+2],cs
	pop	bx
	pop	ds
	ret

;
;	ndt53arm: T53's state as T53Start leaves it, without its PIT writes (the switch-out made them):
;	the first interrupt one tick on; the BIOS clock's carry counted from TimerCount after this
;	tick (the host adds a tick); a song SD_MusicOn started while the host ran it (sqActive 2) runs
;
ndt53arm:
	push	cx
	push	dx
	push	ds
	mov	ds,[cs:MyDS]
	mov	byte [cs:_t53el],1
	mov	byte [cs:_t53cur],1
	mov	byte [cs:_t53x],0
	mov	byte [cs:_t53x0],0
	mov	cx,[_TimerCount]
	add	cx,T53TICK
	mov	ax,T53TICK-1
	sub	ax,cx
	mov	dx,1
	sbb	dx,0					; 65536 + T53TICK - 1 - TimerCount'
	mov	cx,T53TICK
	div	cx						; ticks to TimerCount's next carry
	mov	[cs:_t53bios],al
	mov	[cs:_t53bj],al
	cmp	byte [_sqActive],2
	jne	.a
	mov	byte [_sqActive],1
.a:
	pop	ds
	pop	dx
	pop	cx
	ret

;
;	NDSwitchIn: void far cdecl NDSwitchIn(word grid), from ND_Start (nd_host, nd_final, nd_c2,
;	nd_port set; nd_ready: a segment to play): NDi0 takes the timer over. With IRQ 0 not pending
;	(the last edge's ISR has run; at most 8 tries), interrupts off: T53's counters as of its last
;	interrupt (T53Stop) when the timer is T53t0; counter 2 started as the clock; counter 0 and
;	counter 2 latched together; the next grid tick = the clock at the running period's start (the
;	last edge) - grid; counter 0 in mode 2 at NDP; INT 08h = NDi0, its first interrupt a look at
;	the clock (and the segment's start).
;
global	_NDSwitchIn
_NDSwitchIn:
	push	bp
	mov	bp,sp
	push	bx
	push	cx
	push	dx
	push	di
	pushf
	cli
	cmp	byte [cs:_nd_c2],0
	je	.c2
	mov	al,0b4h					; counter 2: mode 2, binary, 65,536 counts: the clock
	out	43h,al
	xor	al,al
	out	42h,al
	out	42h,al
	in	al,61h					; its gate on (port 61h bit 0; the speaker, bit 1, as it is)
	or	al,1
	out	61h,al
.c2:
	mov	bx,8
.irr:
	mov	al,0ah					; OCW3: the next read of port 20h gives the IRR
	out	20h,al
	in	al,20h
	test	al,1
	jz	.latch
.let:
	sti							; IRQ 0 pending: let its ISR run first
	nop
	nop
	cli
	dec	bx
	jnz	.irr
.latch:
	cmp	byte [cs:_nd_c2],0
	je	.l0
	xor	al,al					; latch counter 0, then counter 2
	out	43h,al
	mov	al,80h
	out	43h,al
	in	al,40h
	mov	cl,al
	in	al,40h
	mov	ch,al					; CX = what is left of the period running
	in	al,42h
	mov	ah,al
	in	al,42h
	xchg	al,ah
	add	ax,NDKIN				; the clock at counter 0's latch
	jmp	short .l2
.l0:
	xor	ax,ax					; (the virtual clock: 0 here)
	out	43h,al
	in	al,40h
	mov	cl,al
	in	al,40h
	mov	ch,al
.l2:
	mov	dx,ax
	mov	al,0ah					; an edge between the IRR's read and the latch: its ISR first,
	out	20h,al					;  then again (an edge after the latch is NDi0's to do)
	in	al,20h
	test	al,1
	jz	.clear
	or	bx,bx
	jnz	.let
.clear:
	push	dx
	mov	bx,[bp+6]				; BX: the period running, DI: from its start to the next tick
	mov	di,bx					;  not done yet; id's ISRs and T53S's: a grid tick each
	cmp	byte [cs:_nd_first],0
	je	.t53
	mov	bx,[cs:_nd_rout]		; the switch-out's first period still runs: its end is the tick
	mov	di,bx					;  (and T53 has not run since the switch-out)
	mov	byte [cs:_nd_first],0
	mov	byte [cs:_nd_stale],0
	jmp	short .have
.t53:
	cmp	word [cs:_nd_final],_T53t0
	jne	.have
	mov	ax,cs
	cmp	[cs:_nd_final+2],ax
	jne	.have
	call	far _T53Stop		; T53's counters as id's would have them at its last interrupt
	mov	al,[cs:_t53el]			; T53: the period running is t53el ticks
	xor	ah,ah
	mov	dx,T53TICK
	mul	dx
	mov	bx,ax
.have:
	pop	ax						; the clock at the latch
	cmp	byte [cs:_nd_c2],0
	jne	.h1
	mov	word [cs:_nd_vc],-NDKV	; the virtual clock: 0 at the latch, the load NDKV later
.h1:
	add	ax,bx					; the clock at the period's start (it counts down)
	sub	ax,cx
	sub	ax,di					; the next grid tick
	mov	[cs:_nd_g],ax
	mov	ax,[bp+6]
	mov	[cs:_nd_div],ax
	mov	ax,[cs:_nd_port]
	mov	[cs:_NDt0.port+1],ax	; NDt0's port (an immediate: no memory read a sample)
	mov	byte [cs:_nd_run],1
	mov	byte [cs:_nd_k],1
	mov	byte [cs:_nd_leave],0
	mov	byte [cs:_nd_armed],0
	mov	al,34h					; counter 0: mode 2, a sample
	out	43h,al
	mov	al,NDP
	out	40h,al
	xor	al,al
	out	40h,al
	mov	ax,_NDi0				; INT 08h = NDi0
	call	ndvec
	mov	byte [cs:_nd_inst],1
	popf
	pop	di
	pop	dx
	pop	cx
	pop	bx
	pop	bp
	retf

;
;	NDQuiet: void far cdecl NDQuiet(void), from ND_Shut (interrupts off, after NDStop(1)): when NODMA
;	had the timer (or its switch-out's first period runs), INT 08h acknowledges and does nothing
;	until SD_Shutdown, right after, puts id's PIT mode and the BIOS's INT 08h back (no grid tick
;	on a clock ND_Shut has just given back)
;
global	_NDQuiet
_NDQuiet:
	mov	al,[cs:_nd_inst]
	or	al,[cs:_nd_first]
	jz	.done
	mov	ax,ndnull
	call	ndvec
	mov	byte [cs:_nd_inst],0
	mov	byte [cs:_nd_first],0
.done:
	retf
ndnull:
	push	ax
	mov	al,20h
	out	20h,al
	pop	ax
	iret

;
;	NDStop: void far cdecl NDStop(int off), interrupts off inside: no segment to start; the DSP's
;	pending 10h gets its byte (the next sample), so the DSP is idle; NDi0 until the timer goes back
;	at the next grid tick; off: NODMA gives up the timer at once (the caller puts another ISR and
;	the PIT's mode in place right after).
;
global	_NDStop
_NDStop:
	push	bp
	mov	bp,sp
	push	si
	push	dx
	pushf
	cli
	mov	byte [cs:_nd_ready],0
	cmp	byte [cs:_nd_armed],0
	je	.idle
	push	ds
	lds	si,[cs:_nd_ptr]
	mov	dx,[cs:_nd_port]
	mov	ah,0
.w:
	in	al,dx
	test	al,al
	jns	.go
	dec	ah
	jnz	.w
.go:
	outsb
	pop	ds
	mov	byte [cs:_nd_armed],0
	mov	ax,[cs:_NDt0.lim+2]		; NDi0's look at its first interrupt; the virtual clock's step:
	sub	ax,[cs:_nd_ptr]			;  the interrupts since NDt0's last look (its count less the
	mov	dl,[cs:_nd_k]			;  samples it had left to its limit), and that one
	sub	dl,al
	inc	dl
	mov	[cs:_nd_k],dl
	mov	byte [cs:_nd_run],1
.idle:
	cmp	byte [cs:_nd_inst],0
	je	.done
	mov	byte [cs:_nd_leave],1
	mov	ax,_NDi0
	call	ndvec
	cmp	word [bp+6],0
	je	.done
	mov	byte [cs:_nd_inst],0
.done:
	popf
	pop	dx
	pop	si
	pop	bp
	retf
