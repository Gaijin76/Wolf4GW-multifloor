# Wolf4GW Architectural 2.5D Fork (`v1.0.7`)

An enhanced 32-bit DOS (`DOS/4GW`) fork of **Wolf4GW** built with **Open Watcom V2** (see [`VERSION.md`](VERSION.md) and [`CHANGELOG.md`](CHANGELOG.md) for version history). This fork keeps full compatibility with vanilla Wolfenstein 3D `.WL6` levels while transforming standard orthogonal maps at runtime into richer 2.5D architectural spaces featuring multi-height rooms, curved wall fillets, cylindrical pillars, barrel and toroidal vaults, atmospheric distance fog, textured floors/ceilings, new door kinematics, adaptive sparse DDA + Pass 2 3D vault batching, dynamic column doubling, panorama column reuse, and 486/Pentium Assembly fast paths.

> Looking for the full multi-floor dungeon-crawler sister engine with procedural dungeon generator and web map editor? See the **[Wolfmoon3D project page](WOLFMOON3D.md)**.

---

## Key Features (Compared to Upstream Wolf4GW)

### 1. Procedural 2.5D Architectural Raycaster (`WL_GAME.CPP`, `WL_DRAW.CPP`, `WL_DEF.H`)
- **Multi-Height Rooms & 2-Story Ceilings (`2nd Floor` / `opt_high_ceil`)**:
  - 1-tile-wide straight corridors and 90-degree corridor turns retain classic 1x wall height (`64` units).
  - Multi-tile rooms, intersections, and landings automatically elevate to 2x height (`128` units) with seamless multi-ceiling doorway span clipping (`col_topdoor_y` / `col_botdoor_y`).
  - **Plain Base Upper Walls (`DrawWallSliceWithUpper` / `PlainWallTile`)**: Above decorated 1st-story walls (flags, banners, eagles, Hitler portraits, signs, blood/moss variants across both Wolfenstein 3D and Spear of Destiny `#ifdef SPEAR`), the upper half (`z >= 64`) and adjacent room vaults automatically render the matching plain base stone/brick/wood texture instead of repeating portraits or banners.
  - **3-Part Tall Column Sprites (`SPR_STAT_7` / `SPR_STAT_48` + VSWAP Auto-Detection)**: In high-ceiling rooms, column sprites are split into three clean architectural segments (`ScaleTallColumnShape`, `DecodeSpriteColumn64`, `EmitTallColumnSlice`) — top capital anchored to the ceiling (`0..11`), seamless repeating middle shaft (`20..32`, avoiding duplicate base rings), and bottom base anchored to the floor (`52..63`) — replacing the earlier vertically mirrored double-sprite hack.
  - **Split Ceiling Chandeliers & Hanging Fixtures (`ClassifyStaticSprite`)**: In high-ceiling rooms, ceiling lamps and chandeliers (`SPR_STAT_4`, `SPR_STAT_14`, `SPR_STAT_40` under `#ifdef SPEAR`, plus any non-blocking VSWAP ceiling fixture with a transparent middle gap) automatically split so the upper fixture hangs flush from the ceiling (`ceilz`) while the floor glow/shadow pool stays anchored on the floor (`floorz`). Pure hanging fixtures without a floor shadow (such as kitchen utensils) anchor directly to the ceiling. Both columns and ceiling fixtures also support cached VSWAP geometric auto-detection for Spear Mission Packs (`SD2`/`SD3`) and custom mods.
- **Curved & Beveled Wall Primitives (`Edge Control` / `opt_edge_control`)**:
  - Concave 90-degree quarter-circle corner fillets (`CELL_FILL90` R=0.5 and `CELL_FULL90` R=1.0).
  - Convex 45-degree staircase bevels (`CELL_BEVEL90`) and inward concave quarter-columns (`CELL_QUARTERCOL`).
  - Smooth radial corner texture coordinate blending and corner shading (`CalcRadialUV`, corner LUTs).
  - 180-degree rounded dead-end corridor apses (`CELL_FILL180`) and inverse semicircular back-wall niches (`CELL_NICCHIA`).
- **Cylindrical Pillars & Lintels**:
  - Single isolated wall tiles in open rooms render as textured cylindrical columns (`CELL_PILLAR`), while adjacent doorway entrances receive flat 1.5x architraves (`ceilz = 96`).
- **Arches, Barrel Vaults, Toroidal Elbows & Pitched Roofs (`Arc`, `Volta`, `Slate`)**:
  - Semicircular arched doorways (`CELL_ARCHWAY`) rendered over plain undecorated wall textures (`PlainWallTile`).
  - Semi-cylindrical **Barrel Vaults & Cross Vaults (`Volta`, `opt_vault == 1`)** over corridors and vaulted rooms, with Pass 2 archetypal 3D vault quad batching (up to 8 contiguous tiles per wall run), calibrated horizontal projection, uniform arc-length vertical UV mapping (`volta_zt = { 0, 9, 16, 24, 31 }`), exact ceiling-seam boundary interpolation (`d_ceil = 26` for Volta, `32` for 2-strip Slate), and `PlainWallTile` base textures above decorated walls.
  - **Toroidal Elbow Barrel Vaults** curving continuously around 1-tile 90-degree corridor turns.
  - **Gabled / Pitched Roofs (`Slate`, `opt_vault == 2`)** alternative ceiling geometry.

### 2. New Door Kinematics & Unification (`WL_ACT1.CPP`, `WL_STATE.CPP`, `WL_GAME.CPP`, `WL_DRAW.CPP`)
- **`DoorTop` (`CELL_DOOR_TOP`)**: Doom-style vertical upward-sliding doors.
- **`DoorSplit` (`CELL_DOOR_SPLIT`)**: Bi-parting horizontal split doors opening from the center outward.
- **`DoorSwing` (`CELL_DOOR_SWING`)**: Hinged doors swinging outward into adjacent room tiles (`doorswingdir`, `dooredge`, `swing_adj`), automatically falling back to `DoorSplit` inside narrow corridors.
- **Wall-Line Door Unification**: `UnifyWallLineDoors()` unifies door styles across doors sharing a continuous room wall.
- **Updated Enemy Line-of-Sight**: `CheckLine()` (`IsDoorBlockingLine` in `WL_STATE.CPP`) matches the opening behavior of vertical, split, and swinging doors.

### 3. Textured Planes, Distance Fog & Lighting (`WL_DRAW.CPP`, `WL_GAME.CPP`)
- **Textured Floors & Ceilings (`Floors` / `opt_floors`)**: Perspective-correct fixed-point span rendering using dominant wall textures per area (`area_dom_wall`, `area_floor_tex`).
- **Atmospheric Distance Fog (`Fog` / `opt_planes`)**: 8-level palette lookup shading (`wall_shade_lut`, `dark_wall_shade_lut`, `half_bright_lut`, `fog_lut`) across walls, floors, ceilings, and vaults.
- **Room Lighting (`Room Light` / `opt_room_light`)**: Automatic lamp detection (`area_has_lamp`) from chandeliers, floor lamps, and ceiling lights to dim unlit rooms.

### 4. In-Game `Graphics` Options Menu (`WL_MENU.CPP`)
Replaces `Change View` in the main options menu with a dedicated **Graphics** submenu allowing real-time toggles:
- `Change View` (viewport size)
- `Edge Control` (corner fillets, quarter-columns, bevels)
- `Arc` (semicircular doorway arches & niches)
- `Fog` (distance fog & dark plane shading)
- `Room Light` (lamp-based room illumination)
- `Floors` (textured floor & ceiling spans)
- `2nd Floor` (multi-height rooms & 2-story pillars)
- `Volta` (barrel vaults, cross vaults & toroidal turn vaults)
- `Slate` (gabled/pitched roof geometry)

### 5. Performance Optimizations & Bug Fixes
- **Adaptive 3-Ray Sparse DDA & Perspective Wall Merging (`WL_DRAW.CPP`)**: Uses a coarse 24-interval probe pass (`SR_COARSE_DIVS = 24`) with homogeneous-span validation (`CanMergeThreeProbes`), recursive interval subdivision (`ProcessSparseInterval`), and 8-column perspective-correct wall rasterization (`RasterizeMergedWallSpan`) to eliminate redundant DDA rays across straight room walls while automatically switching to exact per-column tracing near curved fillets, bevels, quarter-columns, archways, niches, doors, height transitions, and vaulted corridors. An O(1) prefix-sum screen guard (`BuildColNoMergePref`) ensures distant `CELL_PILLAR` columns and active moving pushwalls are never skipped between coarse rays.
- **Pass 2 3D Vault Quads, 64/16/8 Plane Mipmapping & Reverse-Projection Sprites (`WL_DRAW.CPP`, `WL_DRAW_A.ASM`)**: Contiguous straight room vaults are projected as Mode X plane-batched 3D quads (`EnsurePass2VaultCatalog` / `RenderPass2VaultQuads`) with neighbor-aware seam padding and seamless Pass 1 bevel/outer-corner transitions (`col_prev_p2_vault`, `col_vocc`); distant floor and ceiling scanlines automatically switch to cached `16x16` and `8x8` RGB444 box-filtered mipmaps (`_AsmDrawPlaneRowMip16`, `_AsmDrawPlaneRowMip8`) while skipping `VGAClearScreen()` when textured floors are active; static and active sprites use `vis_area` + frustum + `wallheight` reverse projection (`DrawScaleds`) to eliminate corner popping.
- **Continuous 1-Tile Corridor Vault Batching (`WL_DRAW.CPP`)**: Contiguous homogeneous straight 1-tile corridor cells (up to 4 tiles per run) are batched into a single continuous vault span via `DrawOpenTileArchVault` and `FlushCorrVaultRun` (covering both `TH_ARCH_CUTOUT` corridors in `DrawArchVault` and tall vaulted corridors in `DrawRoomVault`), with distance/delta-adaptive stepping to reduce per-column overhead and eliminate tile-boundary seams.
- **32-bit x86 / 486 / Pentium Assembly Fast Paths (`WL_DRAW_A.ASM` -> `WOLF3DA.EXE`)**: Hand-tuned flat-model assembly loops (`_AsmDrawWallFast` with pre-inverted fixed-point stepping and Pentium U/V-pipe instruction pairing, `_AsmDrawVaultSpan`, `_AsmDrawPlaneRow`, `_AsmDrawPlaneRowMip16`, `_AsmDrawPlaneRowMip8`) alongside 486 integer vault/span optimizations in `WL_DRAW.CPP`.
- **Release Compiler Optimizations (`Makefile`, `Makefile.asm`)**: Full `-ot -oi -ol -or -s -5r` speed optimizations across gameplay and engine modules, `-oe -fp5` added for `WL_DRAW.CPP`, and safe `-od` retained specifically on `ID_IN.CPP` and `ID_SD.CPP` interrupt/hardware modules.
- **Dynamic Column Doubling & Panorama Column Reuse (`WL_DRAW.CPP`, `WL_MENU.CPP`)**: Adds optional horizontal column doubling while moving/turning (`HALF`/`NOHALF`), rotating-buffer panorama reuse (`PANO`/`NOPANO`, off by default) with symmetric half-pixel vertical centering, door occlusion capture/restore (`col_topdoor_*`/`col_botdoor_*`), clean `!opt_floors` flat/shaded floor & ceiling preservation (`col_solid_y0`/`col_solid_y1`), and dual FPU/integer special-cell math (`NOFPU`/`SX`).
- **Pushwall Vault & Multi-Height Preservation (`WL_ACT1.CPP`, `WL_DRAW.CPP`, `WL_DEF.H`)**: Keeps the room's upper wall (`64..128`) and ceiling vault intact when a secret pushwall slides out of a double-height room wall, and invalidates vault caches (`InvalidateVaultCaches`) on pushwall activation, tile crossing, and stop.
- **Sprite Z-Buffer & Save-Overwrite Fixes (`WL_DRAW.CPP`, `ID_IN.CPP`, `ID_IN.H`)**: Resets `wallheight[pixx] = 0` at the start of every rendered column to prevent stale-frame sprite occlusion glitches; marks interrupt-driven keyboard globals (`Keyboard`, `LastScan`, `LastASCII`) as `volatile` with an explicit volatile clear loop.

---

## Building with Open Watcom V2

Two executables are built cleanly with `-w4`:
- **`WOLF3D.EXE`**: Pure C++ 32-bit DOS/4GW build (`Makefile`).
- **`WOLF3DA.EXE`**: C++ + `WL_DRAW_A.ASM` x86 Assembly fast-path build (`Makefile.asm`, defines `-DUSE_ASM`).

By default, `WL_DEF.H` defines `#define GOODTIMES` (Wolfenstein 3D Full v1.4 GT/ID/Activision `.WL6`). To target Shareware v1.4 (`.WL1`), Apogee v1.4, or Spear of Destiny (`.SOD`), edit the `#define` flags at the top of `WL_DEF.H`.

### Linux / WSL2
Ensure **Open Watcom V2** (`wpp386`, `wasm`, `wlink`, `wmake`) is installed (e.g., `/opt/watcom`):
```bash
export WATCOM=/opt/watcom
export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h"

# Clean build (pure C++ and ASM builds)
./build.sh
```
Or invoke `wmake` directly:
```bash
wmake -h clean && wmake -h
wmake -h -f Makefile.asm clean && wmake -h -f Makefile.asm
```

### DOS / Windows (Open Watcom V2 Command Prompt)
Initialize your Open Watcom V2 environment (`owsetenv.bat`), then build from inside this directory:
```bat
wmake -h
wmake -h -f Makefile.asm
```
*(Notes: `Makefile` / `Makefile.asm` are the primary Open Watcom V2 build files; legacy `BUILD.BAT` is retained from upstream Watcom 10.6 for reference. `Makefile` uses `rm -f` for cleanup — on pure Windows `cmd.exe` without Unix coreutils, clean temporary `link.rsp` / `*.OBJ` files with `del` between full rebuilds. All repository local `#include "..."` directives match Wolf4GW's canonical UPPERCASE filenames (`WL_DEF.H`, `ID_*.H`, etc.) while standard C/DOS system `<...>` headers remain lowercase for Open Watcom V2 Linux compatibility without POSIX symlinks or Windows case collisions.)*

---

## Running the Game

**No copyrighted game assets are distributed in this repository or release.** You must supply your own legally owned **Wolfenstein 3D v1.4 (`.WL6`)** (or Shareware `.WL1` if compiled with `UPLOAD`) game data files:

```text
AUDIOHED.WL6
AUDIOT.WL6
GAMEMAPS.WL6
MAPHEAD.WL6
VGADICT.WL6
VGAGRAPH.WL6
VGAHEAD.WL6
VSWAP.WL6
```

Place `WOLF3D.EXE` (or `WOLF3DA.EXE`), `DOS4GW.EXE`, and your `.WL6` files in the same folder, then launch `WOLF3DA.EXE` (recommended, with Assembly fast paths) or `WOLF3D.EXE`.

### Command-Line Parameters
| Parameter | Description |
|---|---|
| `goobers` | Enables classic cheat keys (`Tab`+`G`+`F10`, `Tab`+`P` screenshot/etc.) |
| `debugmode` | Enables debug keys (`Tab` + key) and bypasses low-memory check |
| `nowait` | Skips intro delay / wait prompts |
| `tedlevel <N>` | Launches directly into level index `<N>` (`baby`, `easy`, `normal`, `hard` set skill) |
| `nofpu` / `sx` | Forces integer special-cell math for 386/486SX CPUs without an FPU |
| `half` / `nohalf` | Forces or disables dynamic column doubling |
| `pano` / `nopano` | Enables or disables panorama column reuse |
| `nomouse` | Disables mouse input |
| `nojoys` | Disables joystick input |
| `noal`, `nosb`, `nopro`, `noss` | Disables AdLib / Sound Blaster / SB Pro / Sound Source detection |
| `sst`, `ss1`, `ss2`, `ss3` | Configures Disney Sound Source port/override |

---

## Credits

- **id Software** — Original *Wolfenstein 3D* engine and game code (John Carmack, John Romero, Adrian Carmack, Kevin Cloud, Tom Hall, Bobby Prince).
- **Moritz "Ripper" Kroll** — *Wolf4SDL*, whose clean source base and debugging/compatibility fixes underpin modern Wolf3D ports.
- **Chris Chokan** — *Wolf4GW*, the original 32-bit DOS/4GW Watcom port backported from Wolf4SDL.
- **Zombieskittles & Upstream Wolf4GW Maintainers** — Original GitHub repository hosting the Wolf4GW codebase (`https://github.com/Zombieskittles/Wolf4GW`).
- **Wolf4GW Architectural 2.5D Fork** — Architectural geometry (`CELL_*`), vault/gable ceiling renderers, `DoorTop`/`DoorSplit`/`DoorSwing`, distance fog, textured planes, `Graphics` menu, and `WL_DRAW_A.ASM` 486 optimizations.
