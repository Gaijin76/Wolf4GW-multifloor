# Changelog

All notable changes introduced in this **Wolf4GW Architectural 2.5D Fork** (current release **`v1.0.7`**, compared against upstream `origin/main` and previous `v1.0.6`). See [`VERSION.md`](VERSION.md) for the complete version-by-version history and [`WOLFMOON3D.md`](WOLFMOON3D.md) for the companion **Wolfmoon3D** project page.

## [v1.0.7] — 2026-12-28
### Added / Optimized
- **Dynamic Column Doubling & Panorama Column Reuse (`WL_DRAW.CPP`, `WL_MENU.CPP`, `ID_US_1.CPP`)**: Integrated `opt_half_cols` (`HALF`/`NOHALF`, default `3` active when moving/turning) and `opt_pano` (`PANO`/`NOPANO`, default `false`) from the `ray64-opt` experiment, with plane-batched Mode X panorama scaling, `pixelangle[]`-calibrated `pano_cos`/`pano_turn`, nodal camera under `Pano`, symmetric half-pixel vertical centering (`src_fp0 = half_h ± (step_fp >> 1)`), `pano_wh` `[0, 0x7FFFL]` clamping, and `col_topdoor_*`/`col_botdoor_*` occlusion capture/restore.
- **Wolfmoon3D Project Page (`WOLFMOON3D.md`)**: Added dedicated project documentation page covering the companion multi-floor dungeon-crawler fork, procedural dungeon generator, and web map/asset editor.

### Fixed
- **Dirty Floors/Ceilings Under `Pano` Without Textured Floors (`WL_DRAW.CPP`)**: Added `col_solid_y0`/`col_solid_y1` (merged with `col_p2_ceil_min`) so `PanoShowRange` writes only the actual wall/door/vault vertical span when `opt_floors` is disabled, preserving crisp `VGAClearScreen()` floors/ceilings and avoiding stretched wall pixels or warped `opt_planes` bands.
- **Pushwall Ceiling & Vault Preservation (`WL_ACT1.CPP`, `WL_DRAW.CPP`, `WL_DEF.H`)**: Lowered the departing pushwall cell to `TILE_UNIT_HEIGHT` (`64`, `flags = 0`) in high-ceiling rooms so only the lower block slides away while the upper wall and room vault stay intact; added `InvalidateVaultCaches()` on `PushWall` and `MovePWalls` state changes; guarded `tilemap[...] != 64` in `BuildVaultTileCache`; and ran `DrawOpenTileArchVault` + `CheckHeightTransitionVert`/`Horiz` for `tilehit == 64`.
- **`HALF` Span Integrity (`WL_DRAW.CPP`)**: Fixed `HALF` span copying under walls and preserved `col_uncov_top` before `FinalizeColSpan(c2)` in `RasterizeMergedWallSpan`.

## [v1.0.6] — 2026-12-26
### Changed / Added
- **Dual FPU / Integer Special-Cell Paths & `NOFPU` / `SX` Switch (`WL_DRAW.CPP`, `ID_US_1.CPP`, `ID_US.H`)**: Restored hardware FPU (`double`) as the default path for special-cell raycasting (`ComputeRadialFilletAt`, `ApplyQuarterCol`, `Bevel90RayTest`, `PillarRayTest`), while keeping the `__int64` / `isqrt64` integer fallback selectable via command-line `NOFPU` or `SX` for 386/486SX CPUs without a math coprocessor (retaining `atan_oct_lut` and `isqrt32` in both modes).

## [v1.0.5] — 2026-12-26
### Changed / Optimized
- **Integer / Fixed-Point Special-Cell Raycasting (`WL_DRAW.CPP`)**: Replaced `double`, `sqrt()`, `atan2()`, and `fabs()` in `ComputeRadialFilletAt`, `ApplyQuarterCol`, `Bevel90RayTest`, `PillarRayTest`, `ApplyPillarTex`, and `sqrt_lut` fallbacks with `__int64` arithmetic, `isqrt32`/`isqrt64`, and a 65-entry octant `atan_oct_lut` to avoid FPU overhead on 386/486/Pentium systems.

## [v1.0.4] — 2026-12-25
### Fixed
- **Ceiling Lamps & Hanging Sprites (`WL_DRAW.CPP`)**: Updated `ScaleShape()` to use `cur_sprite_z` and `cur_viewz` when computing `upperedge`, fixing split chandeliers/ceiling lamps (`SPR_CLS_SPLIT_CEIL`) and hanging fixtures (`SPR_CLS_HANG_CEIL`) that previously ignored `cur_sprite_z` and rendered floating at standard floor height.

## [v1.0.3] — 2026-12-25
### Fixed
- **Toroidal Elbow Corridor Vaults (`WL_DRAW.CPP`, `WL_GAME.CPP`)**: Restored `CELL_FULL90` + `TH_ARCH_CUTOUT` on 90-degree 1-tile corridor turns and fixed `DrawElbowVault()` to clamp negative `ddist` instead of returning early without drawing, plus distance-adaptive stepping.

## [v1.0.2] — 2026-12-25
### Changed / Fixed
- **Elbow Corridors as Normal Cells (`WL_GAME.CPP`)**: Replaced `CELL_FULL90` toroidal elbow fillets and 1-tile `is_elbow` ceiling overrides in `InitTileHeights()` with standard 2-story `CELL_NORMAL` cells, eliminating broken toroidal elbow vault cutouts.

## [v1.0.1] — 2026-12-25
### Fixed
- **Missing HUD Weapon (`WL_DRAW.CPP`)**: Restored `SimpleScaleShape` vertical centering (`upperedge = viewheight / 2 - scale`) so player weapons are not clipped below the viewport.
- **Missing Ceiling Vaults Over Doorways (`WL_DRAW.CPP`)**: Introduced `IsVaultSolidForCeil(nx, ny, ref_ceilz)` in `BuildVaultTileCache` and `IsWallBetweenQuarterCols` so room vaults properly contact lowered doorways and architraves during map-load caching.
- **1-Texel Floor & Ceiling Tile Seams (`WL_DRAW.CPP`)**: Added cached border-stripped `64x64` copies (`plane_tex64`) in `GetOrBuildPlaneMip` to strip VSWAP wall-edge bevel lines on tiled floors and ceilings across 64/16/8 mip levels.
- **Outward `CELL_DOOR_SWING` Swing & Clearance (`WL_ACT1.CPP`, `WL_GAME.CPP`, `WL_DRAW.CPP`)**: Fixed `OpenDoor` to always swing outward (`(dooredge == 0) ? -1 : 1`) instead of inward into the doorway arch, corrected `open_x`/`open_y` area-copy signs and `DoorSwingRayTestDir` fallback direction, and added `IsSwingOpenSideSafe` 2x2 clearance validation with `CELL_DOOR_SPLIT` fallback.
- **Doorway Arch & Jamb Rendering (`WL_DRAW.CPP`)**: Fixed `CELL_DOOR_TOP` lift range under `TH_ARCH_CUTOUT` (`cur_ceilz + 32`) so open doors retract cleanly above the arch, and rendered 2nd-story door-jamb walls above `z = 64` with the flanking `PlainWallTile`.
- **Decorated Cell Wall Upper Repetition (`WL_GAME.CPP`)**: Fixed `PlainWallTile` so blue cell-bar/skeleton walls (`Tile 5` and `Tile 7`) map to plain blue brick (`8`), along with `20 -> 17`, `21 -> 13`, and `49 -> 35`.

## [v1.0] — 2026-12-20
### Added / Changed
- **Adaptive 3-Ray Sparse DDA & Perspective Wall Merging (`WL_DRAW.CPP`)**: Ported sparse DDA wall tracing (`SR_COARSE_DIVS = 24`, `TraceAndRenderColumn`, `CanMergeThreeProbes`, `ProcessSparseInterval`, `RasterizeMergedWallSpan`) to skip intermediate raycasts on straight homogeneous room walls (`CELL_NORMAL`) with 8-column perspective sub-spans while preserving exact per-column tracing on corner fillets, bevels, quarter-columns, archways, niches, doors, height transitions, and vaulted corridors. Added an O(1) prefix-sum screen-span guard (`BuildColNoMergePref` / `p2_pillar_list`) so distant `CELL_PILLAR` columns and active moving pushwalls (`pwallstate`) are never missed between coarse probes.
- **Pass 2 Archetypal 3D Vault Quads & Arc-Length UV Alignment (`WL_DRAW.CPP`, `WL_DRAW_A.ASM`)**: Upgraded straight room vaults to merged Pass 2 3D quads (up to 8 contiguous wall tiles per run, Mode X plane-batched `VGAMAPMASK`) with `pixelangle[]`-calibrated projection (`d_cx = viewwidth/2`, exact `focallength + MINDIST` scale), sub-texel `63.998 - coord` horizontal alignment, uniform arc-length vertical texture mapping (`volta_zt = { 0, 9, 16, 24, 31 }`, 2-strip `Slate`, and matching `(((z_off_v + d_min) * 31 + 29) / 58)` in Pass 1 `DrawRoomVault`), neighbor-aware seam padding (`1536L` on continuing vaults, `256L` on 45° miters, `128L` on open ends), `col_prev_p2_vault` + `col_vocc` seamless blending against bevel/fillet/outer-corner Pass 1 vaults, and consistent `0->1` / `63->62` row clamping in `_AsmDrawVaultSpan`.
- **64/16/8 Distant Floor & Ceiling Mipmapping (`WL_DRAW.CPP`, `WL_DRAW_A.ASM`)**: Added cached RGB444 box-filtered `16x16` (`256 B`) and `8x8` (`64 B`) mipmaps (`GetOrBuildPlaneMip`, `DrawPlaneSpanMipC`, `_AsmDrawPlaneRowMip16`, `_AsmDrawPlaneRowMip8`) selected per scanline distance in `DrawTexturedFloor` for 486/Pentium L1 cache efficiency and reduced distant moiré, plus skipping `VGAClearScreen()` when `opt_floors` is enabled.
- **Reverse-Projection Sprites & Open-Area Visibility (`WL_DRAW.CPP`)**: Upgraded `DrawScaleds` to Doom-style reverse projection (`vis_area` BFS expansion of `areabyplayer` across open non-door passages + frustum + `wallheight[x0..x1]`), eliminating corner sprite/enemy popping without altering `areabyplayer` AI sound propagation.
- **Updated `Volta`/`Slate` Ceiling Seam Fix (`WL_DRAW.CPP`)**: Upgraded `DrawRoomVault` and `DrawVaultSpan` to the latest boundary-interpolated ceiling join (`d_ceil = 26` for Volta / `32` for Slate, `mode = 1` without `[3..60]` clamping, centered `z_fp`, `flat_mid` corridor skip, and `PlainWallTile` base textures in `BuildVaultTileCache`).
- **Plain Base Upper Walls (`WL_DRAW.CPP`, `WL_GAME.CPP`)**: Added `DrawWallSliceWithUpper` on wall and pushwall hits so the upper story (`z >= 64`) above decorated walls (flags, banners, portraits, signs) renders the matching plain base wall texture (including `#ifdef SPEAR` wall mappings for Spear of Destiny).
- **Split Ceiling Chandeliers / Lamps & Multi-Version VSWAP Auto-Detection (`WL_DRAW.CPP`)**: Added `ClassifyStaticSprite` (cached per `shapenum`) to split ceiling lamps/chandeliers (`SPR_STAT_4`, `SPR_STAT_14`, `#ifdef SPEAR` `SPR_STAT_40`, plus any non-blocking ceiling fixture with a transparent vertical gap) so the fixture hangs from the ceiling (`ceilz`) while the floor glow/shadow remains on the floor (`floorz`), anchor pure hanging fixtures (`SPR_STAT_15`) to the ceiling, and auto-detect alternative columns/ceiling fixtures in Spear Mission Packs (`SD2`/`SD3`) and custom VSWAP mods.
- **3-Part Tall Column Sprites (`WL_DRAW.CPP`)**: Replaced the vertically mirrored `double_tall`/`sprite_flip_v` column rendering with a clean 3-part vertical composite (`DecodeSpriteColumn64`, `EmitTallColumnSlice`, `ScaleTallColumnShape`): top capital (`0..11`) anchored to the ceiling, seamless repeating middle shaft (`20..32`) free of base drum rings, and bottom base (`52..63`) anchored to the floor.
- **Continuous 1-Tile Corridor Vault Batching (`WL_DRAW.CPP`)**: Added `DrawOpenTileArchVault` and `FlushCorrVaultRun` to batch up to 4 contiguous homogeneous straight 1-tile corridor cells into a single continuous vault span across both `DrawArchVault` (`TH_ARCH_CUTOUT`) and `DrawRoomVault` (`0x03`/`0x0C`), with distance/delta-adaptive stepping and exact endpoint snapping.
- **DOS/Pentium Optimizations & Z-Buffer Safety (`Makefile`, `Makefile.asm`, `WL_DRAW_A.ASM`, `WL_DRAW.CPP`)**: Enabled `-ot -oi -ol -or -s -5r` on engine/gameplay modules (`-oe -fp5` on `WL_DRAW.CPP`, keeping `-od` on `ID_IN`/`ID_SD`), optimized `_AsmDrawWallFast` with pre-inverted stepping and Pentium U/V-pipe pairing, and reset `wallheight[pixx] = 0` at the start of every column in `AsmRefresh`.
- **Docs (`README.md`, `CHANGELOG.md`, `VERSION.md`)**: Added dedicated `VERSION.md` tracking releases from upstream base and `v0.9-beta` to `v1.0`, removed DOSBox configuration notes from `README.md`, and updated branch documentation (`WL_DEF.H`/`ID_IN.H` casing and new rendering features).

## [mod-dev] — 2026-12-09 (`bba105d`)
- Added `.gitignore` excluding copyrighted `.WL1`/`.WL6`/`.SOD`/`.SDM` game data, saves, configs, Open Watcom build artifacts, and `release/` output.
- Standardized all header filenames and local `#include "..."` directives to Wolf4GW's canonical uppercase naming (`WL_DEF.H`, `ID_*.H`, `WL_MENU.H`, `H/*.H`, `WLINK.LNK`) and removed lowercase duplicates/symlinks for clean cross-platform Git checkouts and Open Watcom V2 builds on Linux/WSL2 and Windows/DOS.
- Added `README.md`, `CHANGELOG.md`, and portable Linux/WSL `build.sh`.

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
