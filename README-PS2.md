# Doom on maxsdk (PS2)

PrBoom+ (GPL) with its OpenGL renderer, built for the PS2 with `libs/maxsdk` and `libs/libgl`
(clang, R5900) by `Makefile`. `prboom2/` is upstream, with the changes under `__PS2__`; `ps2/`
has the platform layer in place of `prboom2/src/SDL/`, except the game's own mixer
(`SDL/i_sound.c`), which runs on a small SDL audio shim.

```
make [FRAMES=n] [ARGS="-warp 1 -skill 3"]   $(OUT)/doom.elf and prboom-plus.wad (build/games/doom)
```

The game reads its data from `/doom` on the host: put `prboom-plus.wad` and your own IWAD there
(`doom2.wad` by default; `ARGS="-iwad doom.wad"` for another).

The game runs in virtual memory (an MXOS program), started by the kernel (`apps/mxos`), libgl in
core, paged to the system's swap file. Large maps need it: Doom II's MAP29 swaps 118 pages
out and 17 in, nearly all at the load, and holds 50 frames a second.

`FRAMES=n` ends the program after n frames with a picture (`host:doom.tga`), the slowest second,
the fields dropped, the GS and beam racing counters and the audio's, then the test end marker.
`ARGS` is added to the command line. Other variables: `PLAY=1` walks by script, `STATS=1` shows
libgl's counters (L3 + R3 too), `MODE=n` sets libgl's mode (1 NTSC, 2 PAL, 3 1080i, +256 beam racing,
+512 24-bit).

## Picture

Options, General, Screen Resolution chooses the mode and Apply Screen Resolution sets it
(`screen_resolution`, kept in the config; one chosen and not applied is set at the next start):
`auto` (the default) is the system's, MXOS's `video.mode`; the others are the modes MXOS allows
on this TV (`video.allowed`: `480p`, `720p`, `1080i`, ...), by name. Every mode is drawn as the
system draws (libgl's `MXGL_SYSTEM`: the shell's beam racing and colour depth), a frame a
field. The game's defaults are set in `ps2_defaults` (`ps2/ps2_video.c`), after the config is
read:

- The aspect of the picture (16:9 in the 720 and 1080 line modes and with the system's
  `video.aspect` 16:9, else 4:3), the status bar stretched to the screen.
- The sky is the sky dome: the standard one needs `glTexGen`, not in libgl.
- Fog based lighting: the GS's fog gives distance as in Doom, at no cost.
- No screen wipe: it copies the screen, which beam racing has not got.
- The stencil is used for flooding gaps of missing textures only where libgl has one
  (`GL_STENCIL_BITS`): not with beam racing, where such gaps show as without a stencil.
- The floors' and ceilings' texture coordinates (map units / 64) are moved by whole repeats
  near 0, per sector (`gld_MarkSectorsForClamp`): the GS divides S and T by Q in fewer bits
  than a float, and the large ones of a map far from its origin showed as streaks.

## Controls

Pad 0, as in Quake 1/2/3: the left stick moves and strafes, the right stick turns, the d-pad
is the arrow keys; R1 and R2 fire, X uses (Enter in the menu), O uses (Backspace in the menu),
square and triangle the next and previous weapon, L1 runs, START the menu, SELECT the map.
The sticks are not used while the menu is open (`I_StickTiccmd`, `ps2/ps2_video.c`).

## Sound

Effects and music are mixed by the game at 22050 Hz, once a frame, into maxsdk's PCM stream
(`ps2/ps2_sound.c`). The music is the game's OPL synth, with the instruments in the IWAD's
`GENMIDI`; it takes about 8% of the EE. There is no sound during a level's load.

## Not done

- The status bar in the 720 and 1080 line modes is stretched to 16:9.
- UMAPINFO (its parser is C++): some community WADs use it.
