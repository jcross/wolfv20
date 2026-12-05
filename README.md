# WOLFV20 and SPEARV20

Wolfenstein 3D and Spear of Destiny, fast on an XT-class PC with a NEC V20.

WOLFV20.EXE (Wolfenstein 3D 1.4) and SPEARV20.EXE (Spear of Destiny 1.0) are builds of id
Software's source code, ported to Open Watcom v2 and NASM and rewritten where it counts for a
NEC V20 at 9.55 MHz with a VGA card on the 8-bit bus. They keep the largest view (304 x 152)
and the game itself: the demos play as in the originals. On a Monotech NuXT, Wolfenstein 3D
goes from 2.0 to 8.7 frames a second.

The speed comes in two parts. Seven rounds of exact work (a raycaster for the V20, compiled
scalers in a compact encoding, sprites and game logic in assembly, fewer EMS maps, a music
timer that interrupts only when needed) make the game two and a half times as fast without
changing a single pixel. Then one trade: the walls are drawn in 4-pixel columns, while the
sprites that are small on the screen stay at full detail.

The trade is the default: `FULLDETAIL` on the command line keeps every pixel of the original,
at 4.9 frames a second.

For machines whose Sound Blaster DMA spoils the screen or the sound, as the NuXT's does, `NODMA`
plays the digitized sounds without DMA.

![Demo 0 on the NuXT: the original at 2.0 frames a second, WOLFV20 FULLDETAIL at 4.9, WOLFV20 at 8.7](docs/nuxt-fps.gif)

*Demo 0 on a Monotech NuXT, side by side: the original (2.0 frames a second), WOLFV20
FULLDETAIL (4.9) and WOLFV20 (8.7), each panel at the frame rate measured on the machine. A
frame advances the game by at most a seventh of a second, so below 7 frames a second the game
itself runs slower than real time: the original falls behind.*

## Requirements

- A PC with a NEC V20 or V30, or any other CPU that has the 80186 instructions (80186, 80188,
  and every 286 or later). An 8088 or 8086 cannot run it: there the EXEs say so and quit.
  An 8087 is not needed.
- VGA. The work was measured on a Trident TVGA9000i on the 8-bit bus.
- 640 KB of memory; EMS is recommended, as for the original game.
- DOS (tested with PC DOS 7).
- The game data, which is not included: Wolfenstein 3D 1.4, the full version (the *.WL6 files,
  as in the GOG release), and for SPEARV20 Spear of Destiny 1.0, the FormGen release (the *.SOD
  files; other versions have not been tried).
- Sound as in the original: AdLib music and effects, Sound Blaster digitized effects, PC speaker.

## Running

Copy WOLFV20.EXE into the directory that holds the Wolfenstein 3D *.WL6 files, or SPEARV20.EXE
next to the Spear of Destiny *.SOD files, and start it there. It shows "Wolfenstein 3D (V20) -
loading..." while it loads; then the title comes up. The game is the original game, with its
menus, options and keys (F1 in play does nothing: the boss key is gone).

`WOLFV20 timedemo` plays the four demos as fast as the machine can and prints the frames, tics
and frames per second of each; `WOLFV20 timedemo 0` plays demo 0 only. The numbers below were
measured this way.

### Spear of Destiny's mission packs

SPEARV20 also plays FormGen's two mission packs (1994). Copy GAMEMAPS.SD2, MAPHEAD.SD2 and
VSWAP.SD2 (Mission 2, Return to Danger) and GAMEMAPS.SD3, MAPHEAD.SD3 and VSWAP.SD3 (Mission 3,
Ultimate Challenge) next to the *.SOD files and start `SPEARV20 MISSION2` or `SPEARV20 MISSION3`
(`/MISSION2`, `-mission2` and `--mission 2` work too). The mission's maps, walls and sprites
come from its .SD2 or .SD3 files, everything else from the *.SOD files; each mission keeps its
own settings, high scores and saved games (CONFIG.SD2, SAVEGAM0.SD2, ...). Without the option
SPEARV20 plays the original mission.

FormGen's menu, SOD.EXE, is not needed: it renames the files instead (the chosen mission's
become *.SOD, the others *.SD1, *.SD2, *.SD3) and types SPEAR for you. Do not run SOD.EXE in
that directory without the MAPHEAD.SD1 its installer makes: it then overwrites MAPHEAD.SOD and
cannot go back to the original mission. If the menu has already renamed the files, start
SPEARV20 with no option for the mission it chose last, and `SPEARV20 MISSION1` for the original
(its files are then *.SD1).

### Full detail: FULLDETAIL

`WOLFV20 FULLDETAIL` (or `SPEARV20 FULLDETAIL`; `/FULLDETAIL` and `-fulldetail` work too) draws
the 3D view at full detail, every frame as the original game draws it, at the speed of round 7
below. Without it the walls are drawn in 4-pixel columns. The choice is made once, at start-up,
for the whole game: the renderer not chosen is given back as free memory. It goes with the
mission packs too, `SPEARV20 MISSION2 FULLDETAIL`, and with timedemo: `WOLFV20 timedemo 0
FULLDETAIL`.

### Sound Blaster without DMA: NODMA

On some machines the Sound Blaster's DMA corrupts the screen or the sound: on the NuXT used
here it made noise and put wrong pixels into the status bar (see Performance). `WOLFV20 NODMA`
(or `SPEARV20 NODMA`; `/NODMA` and `-nodma` work too) plays the digitized sounds without DMA:
the CPU sends each sample to the card itself, about 7,000 a second while a sound plays. In the
game's sound menu set Digitized Sound to Sound Blaster, with AdLib music and AdLib sound
effects. The game is slower while a sound plays: in demo 0 on the NuXT, 18% at 4-pixel detail
and 12% at full detail. A sound can also run slightly long, when the drawing holds a sample
back.
Without the word the sounds go by DMA, as in the original.

The options go together, in any order, with the mission packs and with timedemo too:
`WOLFV20 FULLDETAIL NODMA`, `SPEARV20 MISSION2 FULLDETAIL NODMA`, `WOLFV20 timedemo 0 NODMA`.

## Performance

Frames per second on a Monotech NuXT v2.0 (NEC V20 at 9.55 MHz, Trident TVGA9000i on the 8-bit
bus, EMS, PC DOS 7): `timedemo 0` at the largest view, with AdLib music and Sound Blaster
effects.

| build | what it draws | FPS on the NuXT |
|---|---|---:|
| The original game, and the port | the original picture | 2.00 |
| Rounds 1-5 (exact) | the original picture | 4.42 [1] |
| Rounds 1-7 (exact), and **WOLFV20 FULLDETAIL** | the original picture | **4.93** [5] |
| 4-pixel columns | walls and sprites in 4-pixel columns | 9.33 |
| 4-pixel walls, distant sprites at full detail | sprites under 38 pixels at full detail | 8.71 |
| **WOLFV20**, the default | as above, a smaller EXE | **8.69** [2] |
| WOLFV20 NODMA | as WOLFV20, Sound Blaster sound without DMA | 7.08 [6] |
| WOLFV20 FULLDETAIL NODMA | the original picture, Sound Blaster sound without DMA | 4.31 [6] |
| SPEARV20 (estimate) | the same, for Spear of Destiny | 9.6-9.7 [3] |
| SPEARV20 FULLDETAIL (estimate) | the original picture, for Spear of Destiny | 5.2 [3] |
| Spear of Destiny, the original (estimate) | the original picture | 2.2 [3] |
| SPEARV20 MISSION2 (estimate) | Mission 2: Return to Danger | 11.8-11.9 [4] |
| SPEARV20 MISSION3 (estimate) | Mission 3: Ultimate Challenge | 11.2-11.3 [4] |

[1] Measured with a build of that stage made before a later push-wall fix.

[2] WOLFV20 is the build above it, made smaller and with the FULLDETAIL and NODMA options;
measured with release v0.1.0.

[3] An estimate from the Wolfenstein 3D measurements: Spear of Destiny has not run on the NuXT
yet.

[4] An estimate as [3], over all four demos (`SPEARV20 timedemo mission2`). The demos were
recorded on the original maps: on the packs' maps the player mostly faces a wall or dies early,
so these are lighter scenes than the base game's demos. They show that the packs' maps and art
cost what Spear of Destiny's do.

[5] Measured with the build of round 7, and again with WOLFV20 FULLDETAIL of release v0.1.0,
which runs the same renderer: 4.93 both times.

[6] Measured with release v0.1.0. The CPU sends each sample itself, about 7,000 a second while
a sound plays, which costs 18% of the speed at 4-pixel detail (7.08 against 8.69) and 12% at
full detail (4.31 against 4.93).

Two more modes were measured and left out of this release: 4-pixel walls with 2-pixel distant
sprites (9.10) and 4 x 2 blocks, every row drawn twice (9.78). In real play, without the demos'
"Demo" sign, and with sound off, the game runs a few percent faster than in these runs.

On the NuXT used here, Sound Blaster digitized sound by DMA made noise and put wrong pixels into
the status bar; another VGA game with Sound Blaster sound showed the same, and the fault was traced
to that machine's DMA path, not to the game. With AdLib alone it plays clean. NODMA (under
Running) plays the Sound Blaster's sounds without DMA, for such machines.

## Screenshots

The same frames at full detail (the original, every exact build, and WOLFV20 FULLDETAIL) and as
WOLFV20 draws them by default:

| full detail (the original) | WOLFV20 |
|---|---|
| ![Corridor, full detail](docs/corridor-full.png) | ![Corridor, WOLFV20](docs/corridor-wolfv20.png) |
| ![Open hall, full detail](docs/open-full.png) | ![Open hall, WOLFV20](docs/open-wolfv20.png) |
| ![Room, full detail](docs/room-full.png) | ![Room, WOLFV20](docs/room-wolfv20.png) |
| ![Close to a wall, full detail](docs/closewall-full.png) | ![Close to a wall, WOLFV20](docs/closewall-wolfv20.png) |
| ![Enemy, full detail](docs/enemy-full.png) | ![Enemy, WOLFV20](docs/enemy-wolfv20.png) |

## What was done

Each stage is one commit of this repository's history, built and checked on its own: its EXEs
match the hashes in its HASHES file, both games' from the port on. Up to round 7 every frame of
the demos is exactly the original's; the two stages after it trade picture for speed, the next
one size; then come Spear of Destiny's mission packs, two options, full detail and Sound
Blaster sound without DMA, and a CPU check. The short codes (T06, R2, SP4, ...) name the
techniques; the source's comments use them.

1. **The port** to Open Watcom v2 (C99, 16-bit) and NASM: 186 instructions at most, no 286 or 386 code left, every frame as the original's; a `timedemo` option; Spear of Destiny 1.0 from the same tree (`SPEAR`).
2. **Round 1**: the raycaster's loop rewritten for the V20 (T06) with ray interpolation (T05); compiled scalers in a compact encoding (T02, T03, T20); near ScalePost (T08); the visibility map cleared only when its frame stamp wraps (T09); `rep outsb` palette loads (T43).
3. **Round 2**: a sprite's column walk and ScaleLine in one assembly routine (T21A); cheaper sprite visibility tests (T21, T21B); a lean 700 Hz music interrupt (T50).
4. **Round 3**: the raycaster, second round (R2: records in place, wall hits in assembly, CalcHeight cached per face, doorways filled, T42B); wall scalers with SS on the screen, sprite texels with `lodsb` (S2); hot C of the game logic in assembly (T41); wall and sprite pages in conventional memory (T60, T60S); no retrace wait before a palette load (T44).
5. **Round 4**: an edge walk predicts where a wall face ends (R3); the sprite routine reworked, the transforms in assembly, small sprites drawn by their columns (SP2).
6. **Round 5**: new wall posts and their heights in place (R4); the actor scan, the draw order and the draws in assembly (SP3); the actor loop, PM_GetPage's hit, the sound interrupt, the doors and CheckLine leaner (LG).
7. **Round 6**: the sprite drawing inside the scalers' own code segment (SP4); predictions per wall variant and whole planes filled at once (R5); the actor walk, DoActor and PM_GetPage again (LG2); a music timer that interrupts only when something is due (T53, T53S).
8. **Round 7**: the edge walk's reach and doors (R6); the actor scan's half-plane test and DrawScaleds in assembly (SP5); an actor walk with a cache, the AdLib effect start and the Sound Blaster page search in assembly (LG3). Every frame still the original's: **4.93 FPS**.
9. **4-pixel columns** (T74): one ray per 4 pixels; the walls and sprites in 4-pixel strips. The game itself unchanged. 9.33 FPS.
10. **Sharp distant sprites** (T76S): a sprite narrower than 38 pixels on screen is drawn at full detail over the 4-pixel walls, so distant enemies and items stay readable. 8.71 FPS.
11. **WOLFV20 and SPEARV20** (SLIM): no signon picture, PC-13 screen, boss key or printf, and no copy-protection quiz in Spear; a loading line instead. 70 KB smaller, the same speed.
12. **The mission packs** (SPEARV20): `SPEARV20 MISSION2` or `MISSION3` plays FormGen's Mission 2 (Return to Danger) or Mission 3 (Ultimate Challenge) from their own files, each with its own settings and saved games.
13. **FULLDETAIL** (WOLFV20, SPEARV20): both renderers in one EXE; `FULLDETAIL` on the command line runs round 7's, every frame the original's. Chosen once at start-up, with no cost to either mode.
14. **NODMA** (WOLFV20, SPEARV20): `NODMA` on the command line plays the Sound Blaster's digitized sounds without DMA, the CPU sending each sample to the card, for machines whose DMA spoils the screen or the sound.
15. **The CPU check** (WOLFV20, SPEARV20): on an 8088 or 8086, which lack the 186 instructions the game's code uses, the EXEs say so and quit instead of crashing.

## Tried and dropped

Not every idea paid. These were built or worked out, timed, and left out. The figures are
estimates for the NuXT unless they say they were measured on it.

**Slower, or no faster:**

- **A face renderer** in place of the raycaster: each tile's visible wall faces precomputed and projected front to back into the columns. Visually equivalent, but about 4% slower: after rounds 3 to 6 the raycaster already costs about what another design costs on this CPU.
- **Foveated detail**: full-detail columns in the centre, wider ones towards the edges. The centre carries the cost: about 6.6 frames a second in play, against 8.2 for 4-pixel columns everywhere.
- **The 8087** for the divides and products: exact, but handing work to the 8087 over the 8-bit bus costs more than the V20's own MUL and DIV (an exchange about 134 clocks, an IDIV 65): 0.4 to 0.7% slower.
- **The V20's own instructions** (bit fields, bit tests, nibble rotates, BCD strings): each is a 3- to 6-byte opcode, at 4 clocks a byte on this bus, and the game has no longer sequence for one of them to replace. The 80186 instructions the V20 also runs did pay (shifts by an immediate count, `rep outsb`).
- **Drawing the columns plane by plane**, to save VGA plane switches: exact, but holding each post until its plane comes round costs about 280 clocks to save one 14-clock OUT.
- **Word writes for pairs of columns**: the 8-bit bus splits every word into two byte cycles anyway, and the most it could save (about 1%) is less than holding each post until its partner is known.
- **Floor and ceiling redrawn only where they changed, or never overdrawn**: exact, but finding and restoring the changed spans costs more than the writes it saves; `rep stosw` is the cheapest write this machine has.
- **Rejecting wholly hidden sprites early**: the test costs as much as it saves; only about 1 sprite in 14 is wholly hidden.
- **A pre-scaled weapon, or the weapon by latch copies**: the weapon is masked over a changing view, so latch copies cannot draw it exactly, and pre-scaled copies would take 3 to 17 KB of memory for each weapon frame to save about 1%.
- **A fixed EMS window per level**: the page maps it would remove cost about 0.15% of a frame.
- **A back buffer in RAM, copied to the VGA**: every pixel would cross the 8-bit bus twice.
- **Dirty rectangles**: nearly every pixel of the view changes while the player moves.
- **A panorama turned by hardware panning**: free only when turning on the spot; moving forward redraws six times the columns, and the projection bends the walls.
- **Aligning code and data**: an 8-bit bus fetches a byte at a time, so alignment saves nothing.
- **The 8088 ports' edits** (the 186 shifts split into 8086 ones): the V20 runs the 186 forms itself.

**Blocked by this machine:**

- **No chipset wait states for the VGA** (measured): at the FE2010A's fastest bus setting the TVGA9000i corrupts reads and writes; at the next one VGA writes are no faster, because the card itself holds the bus.
- **A slower DRAM refresh** (measured): the NuXT has static RAM and runs no refresh at all.
- **Hardware line doubling with a mid-frame split** (measured): the CRTC shows each row twice, so only half the rows are drawn (about 8% faster with 4 x 2 blocks), and a timer interrupt switches back to single rows for the status bar. On the TVGA9000i the split flickers in the status bar.
- **A status bar drawn without VGA latch copies**, to avoid the grey dashes that the NuXT's Sound Blaster DMA leaves there: it could not help the noise, which comes from the same fault. NODMA avoids the DMA instead.

## Building

On Linux with GNU make. `tools/toolchain.sh` downloads and checks the pinned toolchain (Open
Watcom v2 snapshot 2026-11-01-Build and NASM 2.14.02), then:

    eval "$(tools/toolchain.sh "$HOME/wolfv20-tools")"
    make wolf spear check WATCOM=$WATCOM NASM=$NASM

This builds build/WOLFV20.EXE and build/SPEARV20.EXE and checks them against HASHES: with this
toolchain they match byte for byte. CI does the same on every push and publishes a release for
each `v*` tag.

## Credits and license

Wolfenstein 3D and Spear of Destiny are id Software's games. This is their source code, as id
Software released it in 1995 under the Limited Use Software License in LICENSE, with the
changes described above. The license does not cover the game data: you need your own copy of
the games.

Ideas came from James Howard's WolfensteinCGA, Frenkel Smeijers's Doom8088 and
Wolf3D-Mac-for-DOS, Michael Abrash's Graphics Programming Black Book and Fabien Sanglard's
Game Engine Black Book: Wolfenstein 3D. The gamesrc-ver-recreation project's rebuilt sources
showed where Spear of Destiny 1.0 differs from id's source.
