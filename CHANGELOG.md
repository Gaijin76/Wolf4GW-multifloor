# Changelog

All notable changes introduced in this **Wolf4GW Architectural 2.5D Fork** (branch `mod-dev`, compared against upstream `origin/main`):

## Unreleased / Release Package
- Added `.gitignore` excluding copyrighted `.WL1`/`.WL6`/`.SOD`/`.SDM` game data, saves, configs, Open Watcom build artifacts, and `release/` output.
- Standardized all header filenames and local `#include "..."` directives to Wolf4GW's canonical uppercase naming (`WL_DEF.H`, `ID_*.H`, `WL_MENU.H`, `H/*.H`, `WLINK.LNK`) and removed lowercase duplicates/symlinks for clean cross-platform Git checkouts and Open Watcom V2 builds on Linux/WSL2 and Windows/DOS.
- Added `README.md`, `CHANGELOG.md`, `CREDITS.txt`, `README.txt`, and portable Linux/WSL `build.sh`.

## [mod-dev] — 2026-11-20 (`6c9cc9a`)
### Added
- **Toroidal Elbow Barrel Vaults**: Smoothly curved barrel vaults bending continuously around 1-tile 90-degree corridor turns (`WL_DRAW.CPP`, `WL_GAME.CPP`).

## [mod-dev] — 2026-11-18 (`e75bb34`)
### Added
- **New Special Door Types**:
  - `CELL_DOOR_TOP`: Doom-style upward vertical-sliding doors.
  - `CELL_DOOR_SPLIT`: Bi-parting horizontal center-split doors.
  - `CELL_DOOR_SWING`: Hinged doors swinging outward into adjacent room tiles (`doorswingdir`, `dooredge`, `swing_adj`) with automatic fallback to `DoorSplit` in narrow corridors.
- **Wall-Line Door Unification (`UnifyWallLineDoors`)**: Unifies door styles across doors along the same continuous room wall.
- **Plain Archway Walls (`PlainWallTile`)**: Strips decorative wall emblems/banners on doorway arch frames.
- **Door Line-of-Sight (`IsDoorBlockingLine`)**: Updated enemy `CheckLine` in `WL_STATE.CPP` for split, top-slide, and swing doors.

## [v0.9-beta] — 2026-11-17 (`39961df`)
### Changed / Optimized
- Added vertical span clipping and multi-ceiling doorway scaling across height transitions.
- Optimized barrel vault and floor span rendering loops in `WL_DRAW.CPP`.

## [mod-dev] — 2026-11-17 (`89baeee`)
### Fixed
- **Save Overwrite Freeze / Crash Fix**: Scoped aggressive `-ot -oi -ol -or` optimizations exclusively to `WL_DRAW.CPP` while keeping `-od` on gameplay/I/O modules in `Makefile` and `Makefile.asm`.
- Marked keyboard interrupt globals (`Keyboard`, `LastASCII`, `LastScan`) as `volatile` in `ID_IN.CPP` and `id_in.h`, replacing `memset` in `IN_ClearKeysDown()` with an explicit volatile loop.

## [mod-dev] — 2026-11-17 (`48fa434`)
### Added / Optimized
- Added **`WL_DRAW_A.ASM`** + **`Makefile.asm`** (`WOLF3DA.EXE`) with 32-bit x86 Assembly routines: `_AsmDrawWallFast`, `_AsmDrawVaultSpan`, and `_AsmDrawPlaneRow`.
- Added 486 integer arithmetic optimizations for textured planes and vaulted ceiling spans.

## [mod-dev] — 2026-11-17 (`f1631d7`)
### Changed / Fixed
- Added Open Watcom V2 `Makefile` with `-w4` and `-5r` flat-model flags.
- Added palette lookup shading tables (`wall_shade_lut`, `dark_wall_shade_lut`, `half_bright_lut`) and fixed-point plane spans.
- Fixed `CELL_FULL90`, `CELL_FILL90` concave corner rendering and ceiling height transitions.

## [mod-dev] — 2026-11-16 (`beb904c`)
### Added
- **Cylindrical Pillars (`CELL_PILLAR`)** on isolated single-tile room obstacles, with flat 1.5x architraves (`ceilz = 96`) on adjacent corridor entrances.
- **2-Story Sprite Pillars** (`SPR_STAT_7`, `SPR_STAT_48`) scaling vertically in double-height rooms.
- Turn landings and doorway arch adjustments.

## [mod-dev] — 2026-11-16 (`b4f3d14`)
### Added
- **2.5D Architectural Raycaster Enhancements** (`wl_def.h`, `WL_GAME.CPP`, `WL_DRAW.CPP`):
  - Multi-height rooms (`ceilz = 128`) vs 1x corridors (`ceilz = 64`).
  - Concave 90-degree corner fillets (`CELL_FILL90`, `CELL_FULL90`), 45-degree staircase bevels (`CELL_BEVEL90`), quarter-columns (`CELL_QUARTERCOL`), 180-degree rounded dead-end apses (`CELL_FILL180`), semicircular niches (`CELL_NICCHIA`), and arched passages (`CELL_ARCHWAY`).
  - Textured floor & ceiling spans using dominant wall texture per room (`area_dom_wall`, `area_floor_tex`).
  - Distance fog LUT (`fog_lut`) and lamp-based room lighting (`area_has_lamp`).
  - Barrel/cross vaults (`Volta`) and gabled/pitched ceilings (`Slate`).
- **Graphics Options Menu** in `WL_MENU.CPP` (`Edge Control`, `Arc`, `Fog`, `Room Light`, `Floors`, `2nd Floor`, `Volta`, `Slate`, `Change View`).
- Linux Open Watcom include case compatibility (`WL_DEBUG.CPP` `<bios.h>`, `WL_GAME.CPP` `<time.h>`).
