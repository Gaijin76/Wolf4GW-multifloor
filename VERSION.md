# Wolf4GW Architectural 2.5D Fork — Version History

**Current Release:** **`v1.0.7`** (`2026-12-28`)  
**Previous Release:** `v1.0.6` (`2026-12-26`)  
**Branch:** `ray64-opt` / `mod-dev` / `main`

---

## Versioning & Release History

### `v1.0.7` — 2026-12-28 (Current Release)
- **Column Doubling & Panorama Column Reuse (`WL_DRAW.CPP`, `WL_MENU.CPP`, `ID_US_1.CPP`):**
  - Added dynamic column doubling while moving/turning (`opt_half_cols = 3` default, `HALF`/`NOHALF` CLI switches) and rotating-buffer panorama reuse (`opt_pano = false` default, `PANO`/`NOPANO` CLI switches) with plane-batched Mode X output and exact `pixelangle[]`-based vertical scaling.
  - Added symmetric half-pixel vertical centering (`src_fp0 = half_h ± (step_fp >> 1)`), `pano_wh` `[0, 0x7FFFL]` clamping, and `col_topdoor_*`/`col_botdoor_*` occlusion capture/restore during `Pano`.
  - Tracked exact wall spans (`col_solid_y0`/`col_solid_y1`, combined with `col_p2_ceil_min`) so `Pano` leaves `VGAClearScreen()` floors/ceilings crisp and untouched when `opt_floors` is disabled.
  - Fixed `Half` span copy under walls and preserved `col_uncov_top` before `FinalizeColSpan(c2)` in `RasterizeMergedWallSpan`.
- **Pushwall Upper-Wall & Vault Preservation (`WL_ACT1.CPP`, `WL_DRAW.CPP`, `WL_DEF.H`):**
  - Lowered `tileheight[pwallx][pwally].ceilz` to `TILE_UNIT_HEIGHT` (64) on `PushWall` activation inside high-ceiling rooms so only the lower block slides away while the upper wall (`64..128`) and ceiling vault remain intact.
  - Added `InvalidateVaultCaches()` calls on `PushWall` and `MovePWalls` transitions, guarded `tilemap[...] != 64` in `BuildVaultTileCache`, and called `DrawOpenTileArchVault` + `CheckHeightTransitionVert`/`Horiz` on `tilehit == 64` DDA crossings.
- **Wolfmoon3D Project Page (`WOLFMOON3D.md`):**
  - Added project overview page for the sister multi-floor dungeon-crawler fork (`Wolfmoon3D`).

---

### `v1.0.6` — 2026-12-26 (`ad24e81`)
- **Dual FPU / Integer Special-Cell Paths & `NOFPU`/`SX` Switch (`WL_DRAW.CPP`, `ID_US_1.CPP`, `ID_US.H`):**
  - Restored hardware FPU (`double`) as the default path for `ComputeRadialFilletAt`, `ApplyQuarterCol`, `Bevel90RayTest`, and `PillarRayTest` (~7.7× faster per call than 64-bit software `isqrt64` + `__I8D` on Pentium/486DX/DOSBox), while keeping the `__int64`/`isqrt64` integer path selectable via command-line `NOFPU` or `SX` for 386/486SX systems without an FPU, and keeping `atan_oct_lut` + `isqrt32` active in both modes.

---

### `v1.0.5` — 2026-12-26 (`562f405`)
- **Integer / Fixed-Point Special-Cell Raycasting (`WL_DRAW.CPP`):**
  - Replaced `double`, `sqrt()`, `atan2()`, and `fabs()` in `ComputeRadialFilletAt`, `ApplyQuarterCol`, `Bevel90RayTest`, `PillarRayTest`, `ApplyPillarTex`, and `sqrt_lut` fallbacks with 64-bit integer arithmetic (`__int64`), `isqrt32`/`isqrt64`, and a 65-entry octant `atan_oct_lut`, eliminating per-column FPU stalls on curved fillets, quarter-columns, bevels, and cylindrical pillars.

---

### `v1.0.4` — 2026-12-25 (`0b07d9b`)
- **Ceiling Lamp & Hanging Sprite Z-Offset Fix (`WL_DRAW.CPP`):**
  - Updated `ScaleShape()` to compute `upperedge` from `cur_sprite_z` and `cur_viewz` (`viewheight / 2 - (((cur_sprite_z + TILE_UNIT_HEIGHT - cur_viewz) * height) / 256L)`) instead of a hardcoded `viewheight / 2 - scale`, so ceiling-split chandeliers/lamps (`SPR_CLS_SPLIT_CEIL`) and hanging fixtures (`SPR_CLS_HANG_CEIL`) anchor flush to the ceiling while their floor glow/shadow stays on the floor.

---

### `v1.0.3` — 2026-12-25 (`d7795a5`)
- **Toroidal Elbow Vault Fix (`WL_DRAW.CPP`, `WL_GAME.CPP`):**
  - Restored `CELL_FULL90` + `TH_ARCH_CUTOUT` on 1-tile 90-degree corridor elbow turns in `InitTileHeights()` and fixed `DrawElbowVault()` so rays near the outer curved boundary (`ddist <= 0`) no longer abort without drawing the toroidal vault, and matched `DrawElbowVault` step selection to distance.

---

### `v1.0.2` — 2026-12-25 (`fb15827`)
- **Elbow Corridors Replaced with Normal Cells (`WL_GAME.CPP`):**
  - Removed `CELL_FULL90` toroidal elbow fillet/vault assignment and `is_elbow` 1-tile ceiling forcing in `InitTileHeights()`, replacing 90-degree corridor turns with standard 2-story `CELL_NORMAL` cells so straight arched corridors open cleanly into corridor turns without toroidal vault seams or cutouts.

---

### `v1.0.1` — 2026-12-25 (`8e6d1f2`)
Bugfix release addressing rendering, doorway geometry, and sprite issues reported in `v1.0`:

- **Weapon Sprite Rendering Fix (`WL_DRAW.CPP`):**
  - Restored `SimpleScaleShape` vertical centering (`upperedge = viewheight / 2 - scale`) so the player's HUD weapon is no longer shifted off the bottom of the screen by `cur_sprite_z` / `cur_viewz`.
- **Ceiling Vaults Over Doorways (`WL_DRAW.CPP`):**
  - Replaced global `cur_ceilz` checks in `IsVaultSolid` / `IsWallBetweenQuarterCols` with `IsVaultSolidForCeil(nx, ny, ref_ceilz)` using each cell's `tileheight[tx][ty].ceilz` inside `BuildVaultTileCache()`, ensuring vaults extend cleanly over lowered doorways and architraves.
- **Seamless Tiled Floors & Ceilings (`WL_DRAW.CPP`):**
  - Added cached border-stripped `64x64` plane textures (`plane_tex64` in `GetOrBuildPlaneMip`) to eliminate 1-texel VSWAP wall-block bevel seams between adjacent floor and ceiling tiles across all mip levels (`64`/`16`/`8`).
- **Doorway Arch, Jamb & `CELL_DOOR_TOP` Fixes (`WL_DRAW.CPP`):**
  - Raised `CELL_DOOR_TOP` maximum lift to `cur_ceilz + 32` when `TH_ARCH_CUTOUT` is active so open top-sliding doors retract completely above the arch, and split 2nd-story door-jamb walls above `TILE_UNIT_HEIGHT` to use the flanking `PlainWallTile` texture instead of stretching `DOORWALL`.
- **Outward `CELL_DOOR_SWING` Direction & Clearance (`WL_GAME.CPP`, `WL_ACT1.CPP`, `WL_DRAW.CPP`):**
  - Fixed `OpenDoor` to always swing outward (`(dooredge == 0) ? -1 : 1`), corrected `open_x`/`open_y` area-copy signs and `DoorSwingRayTestDir` fallback direction, and added `IsSwingOpenSideSafe` 2x2 clearance validation with automatic `CELL_DOOR_SPLIT` fallback.
- **Plain Upper Walls Above Decorated Tiles (`WL_GAME.CPP`):**
  - Updated `PlainWallTile` so blue cell-bar/skeleton walls (`Tile 5` and `Tile 7`) map to plain blue brick (`8`), plus `#ifndef SPEAR` banner/switch mappings (`20 -> 17`, `21 -> 13`, `49 -> 35`).

---

### `v1.0` — 2026-12-20 (`7430e05`)
Major rendering & performance release upgrading the 32-bit DOS/4GW fork from `v0.9-beta` to a full 5-part 2.5D acceleration pipeline, seam-accurate architectural geometry, and Open Watcom V2 / Pentium tuning:

- **Adaptive 3-Ray Sparse DDA & Perspective Wall Merging (`WL_DRAW.CPP`):**
  - Splits `AsmRefresh()` into a coarse 24-interval probe pass (`SR_COARSE_DIVS = 24`), recursive interval subdivision (`ProcessSparseInterval`), homogeneous wall verification (`CanMergeThreeProbes`), and 8-column perspective-correct span rasterization (`RasterizeMergedWallSpan`).
  - Zero extra DDA rays across long flat walls while keeping full per-column precision around corner fillets, bevels, quarter-columns, archways, niches, swinging/sliding/split doors, height transitions, and vaulted corridors.
  - O(1) prefix-sum screen-span guard (`BuildColNoMergePref` / `p2_pillar_list`) prevents narrow distant `CELL_PILLAR` columns and active moving pushwalls (`pwallstate`) from ever being skipped between coarse probes.
- **Pass 2 Archetypal 3D Vault Quads & Arc-Length UV Alignment (`WL_DRAW.CPP`, `WL_DRAW_A.ASM`) (`3f37e62`, `1e8ffbc`):**
  - Merges straight contiguous room vaults (up to 8 wall tiles per run) into Mode X plane-batched 3D quads (`EnsurePass2VaultCatalog` / `RenderPass2VaultQuads`) with `pixelangle[]`-calibrated horizontal projection, uniform arc-length UVs (`volta_zt = { 0, 9, 16, 24, 31 }`, 2-strip `Slate`), neighbor-aware seam padding (`1536L` on continuing vaults / `256L` on 45° miters / `128L` on open ends), `col_prev_p2_vault` + `col_vocc` seamless bevel/quarter-column joins, and consistent `0->1`/`63->62` row clamping in `_AsmDrawVaultSpan`.
- **64 / 16 / 8 Distant Floor & Ceiling Mipmapping (`WL_DRAW.CPP`, `WL_DRAW_A.ASM`) (`3f37e62`):**
  - Adds cached RGB444 box-filtered `16x16` (`256 B`) and `8x8` (`64 B`) mipmaps (`GetOrBuildPlaneMip`, `DrawPlaneSpanMipC`, `_AsmDrawPlaneRowMip16`, `_AsmDrawPlaneRowMip8`) selected dynamically per scanline distance in `DrawTexturedFloor`, plus skipping `VGAClearScreen()` when `opt_floors` is active.
- **Reverse-Projection Sprites & Open-Area Visibility (`WL_DRAW.CPP`) (`3f37e62`):**
  - Upgrades `DrawScaleds` to Doom-style reverse projection using `vis_area` BFS expansion across open non-door passages (`UpdateVisAreas`), frustum bounds, and `wallheight[x0..x1]` clipping to prevent corner sprite popping under sparse DDA.
- **Volta/Slate Seam Upgrade, Plain Upper Walls, Split Ceiling Lamps & Pentium Tuning (`5ce0863`):**
  - Boundary-interpolated ceiling joins in `DrawRoomVault`/`DrawVaultSpan` (`d_ceil = 26` Volta / `32` Slate) with `PlainWallTile` base upper walls (`DrawWallSliceWithUpper`) above banners/portraits/emblems (Wolf3D + Spear `#ifdef SPEAR`).
  - Cached VSWAP geometric auto-detection (`ClassifyStaticSprite`) to split ceiling lamps/chandeliers onto ceiling + floor glow and anchor pure hanging fixtures across Wolf3D, Spear of Destiny, `SD2`/`SD3`, and custom mods.
  - Full `-ot -oi -ol -or -s -5r` compiler tuning (`-oe -fp5` on `WL_DRAW.CPP`, `-od` on `ID_IN`/`ID_SD`), Pentium U/V-pipe pairing in `_AsmDrawWallFast`, and `wallheight[pixx] = 0` Z-buffer safety.
- **3-Part Tall Column Sprites & Continuous 1-Tile Corridor Vault Batching (`4ce6edc`):**
  - Replaces vertically mirrored double-height columns with a 3-segment composite (`0..11` capital at ceiling, `20..32` seamless shaft, `52..63` base at floor) and batches up to 4 homogeneous 1-tile corridor vault cells via `DrawOpenTileArchVault` / `FlushCorrVaultRun`.
- **Public Release Cleanup & Door/Vault Foundations (`bba105d`, `6c9cc9a`, `e75bb34`):**
  - Added `.gitignore`, uppercase canonical header includes for Linux/WSL2 + Windows Open Watcom V2 builds, toroidal elbow barrel vaults on 1-tile 90° turns, and `CELL_DOOR_TOP` / `CELL_DOOR_SPLIT` / `CELL_DOOR_SWING` doors with wall-line unification and LOS updates.

---

### `v0.9-beta` — 2026-11-17 (`39961df`)
- Added vertical span clipping (`col_ytop` / `col_ybot`, `col_topdoor_*` / `col_botdoor_*`), multi-ceiling doorway scaling across height transitions, and barrel-vault / floor-span optimization passes in `WL_DRAW.CPP`.

---

### Pre-`v0.9-beta` `mod-dev` Foundations — 2026-11-16 to 2026-11-17
- **`89baeee` (2026-11-17):** Fixed save-overwrite freeze/crash by scoping `-ot/-oi/-ol/-or` to `WL_DRAW.CPP` and marking interrupt-driven keyboard globals (`Keyboard`, `LastASCII`, `LastScan`) `volatile`.
- **`48fa434` (2026-11-17):** Introduced `WL_DRAW_A.ASM` + `Makefile.asm` (`WOLF3DA.EXE`) with 32-bit x86 Assembly loops (`_AsmDrawWallFast`, `_AsmDrawVaultSpan`, `_AsmDrawPlaneRow`).
- **`f1631d7` (2026-11-17):** Added Open Watcom V2 `Makefile`, palette shading LUTs (`wall_shade_lut`, `dark_wall_shade_lut`, `half_bright_lut`), fixed-point plane spans, and fixes for `CELL_FULL90`/`CELL_FILL90` and ceiling height transitions.
- **`beb904c` (2026-11-16):** Added `CELL_PILLAR` cylindrical room columns, 1.5x corridor architraves (`ceilz = 96`), 2-story sprite pillars, and turn landings.
- **`b4f3d14` (2026-11-16):** Initial 2.5D architectural raycaster branch: double-height rooms, curved fillets/bevels/quarter-columns/niches/archways, textured floors & ceilings, distance fog, lamp room lighting, barrel/slate ceilings, and `Graphics` options menu.

---

### Upstream Base (`b3531cb`, `8b5217a`, `81d3074` — 2024-03-31)
- Original **Wolf4GW** 32-bit DOS/4GW port of Wolf4SDL (`Zombieskittles/Wolf4GW`).
