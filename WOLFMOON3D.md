# Wolfmoon3D — 2.5D DOS Dungeon Crawler Engine & Toolset

**Wolfmoon3D** is the sister dungeon-crawler fork of **Wolf4GW Architectural 2.5D**, built for 32-bit DOS (`DOS/4GW`) with **Open Watcom V2** (`wpp386`, `wasm`, `wlink`) and hand-tuned 32-bit x86 Assembly (`WL_DRAW_A.ASM`). It expands the raycaster into a full multi-floor 2.5D dungeon engine paired with a deterministic procedural dungeon generator and a browser-based map & asset editor.

> **Note:** No copyrighted game assets are distributed here. Both engine and editor operate strictly on user-supplied assets or custom sidecar packs (`WMTEX.WL6`).

---

## Key Engine Features (`WL_DRAW.CPP`, `WL_GAME.CPP`, `WL_ACT*.CPP`)

- **Multi-Level 2.5D Geometry (`-192 .. +256` elevation)**
  - `specialcell_t` definitions tagged via `Plane 1` / `Plane 2` and sidecar **`WMTEX.WL6`** (`WMTX` + `WMX2`).
  - Ramps and sloped ceilings (`TH_SLOPE_CEIL`), stairs, pits, raised walkways/bridges (`CELL_BRIDGE`), trapdoors (`CELL_TRAPDOOR`), wall niches (`CELL_WALL_NICHE`), 45° diagonals (`CELL_DIAG45`), bevels (`CELL_BEVEL90`, `CELL_BEVEL50`, `CELL_BEVEL_CURVE`), concave fillets (`CELL_FILL90`, `CELL_FULL90`, `CELL_CONCAVE32`), quarter-columns (`CELL_QUARTERCOL`), isolated cylindrical pillars (`CELL_PILLAR`, `CELL_OPEN_PILLAR`), small/quarter boxes, and floor sprites (`CELL_FLOOR_SPRITE`).
  - **Ceiling Vaults & Roofs (`Volta/Slate`)**: Pass 2 3D quad-batched barrel/cross vaults (with automatic `+` and `T` groin vaults `CELL_GROIN_VAULT`), toroidal elbow vaults (`DrawElbowVault` with analytical radial fillet clipping), and pitched `Slate` roofs — all preserving original texture orientation and lighting.
  - **Doors & Kinematics**: Vertical upward-sliding (`CELL_DOOR_TOP`), bi-parting center-split (`CELL_DOOR_SPLIT`), hinged outward-swinging (`CELL_DOOR_SWING`), revolving (`CELL_DOOR_REVOLVE`), and pivot doors (`CELL_DOOR_PIVOT`).
  - **Dynamic Lighting & Shadows**: 3D point lights with line-of-sight and local frustum/area culling (`BuildFrameShadows`, `UpdateFrameVisEffects`), cast wall/floor shadows, contact shadows, soft diffuse shadow toggle, and fixed-world-light sprite mirroring (moon direction in `TH_SKY` courtyards).
  - **3-Part Tall Column Sprites & Split Chandeliers**: Capital/shaft/base vertical composition for tall columns and ceiling-anchored hanging lamps/chandeliers.
  - **3rd-Person Camera (`V`)** with automatic collision pullback and first-person fallback in narrow spaces.

- **3-Mode Automap (`M`)**
  1. **HUD Mini-Map** (Blake Stone style inside the weapon slot) with key-coded doors and discovered secrets.
  2. **Duke-Style Transparent Overlay** rendered with complete 2D architectural geometry.
  3. **Doom-Style Full-View Map** with zoom, pan, rotate, fit, obstacle dots for blocking sprites, and **8-color Google-Maps-style Pins** with editable in-game notes saved to `SAVEPIN<N>.TXT` / `SAVEEXP<N>.BIN` (RLE exploration bitmask).

- **High-Speed 2.5D Rendering Pipeline (`ray64-opt`)**
  - **Adaptive 3-Ray Sparse DDA** (`SR_COARSE_DIVS = 24`) with perspective-correct 8-column wall merging (`CanMergeThreeProbes`, `RasterizeMergedWallSpan`).
  - **Pass 2 Object-Space Open Specials** (`EnsurePass2SpecCatalog` / `RenderPass2OpenSpecials`) and **Pass 2 3D Vault Quads** (`RenderPass2VaultQuads`).
  - **64 / 16 / 8 Plane Mipmapping** (`_AsmDrawPlaneRowMip16`, `_AsmDrawPlaneRowMip8`) for distant textured floors and ceilings.
  - **Dynamic Column Doubling (`HALF` / `NOHALF`, `Graphics` menu)**: Halves horizontal wall raycasts during motion/rotation (including bevel/fillet/quarter-column/lit/vaulted walls) with crisp full-resolution recovery when stationary.
  - **Asymmetric Tall-Buffer Panorama Reuse (`Pano Reuse`, `PANO` / `NOPANO`)**: Reuses previously rendered columns in a rotating ring buffer (`PANO_H = 248`) during horizontal turns — including **looking up and down** via an asymmetric horizon-shifted buffer (`PanoCalcTallLayout`, `pano_horiz_override`) and exact half-pixel vertical scaling. Saves, scales, and restores full per-column occlusion buffers (`col_socc`, `col_clip`, `col_topdoor_*`, `col_botdoor_*`) so courtyard column sprites, lamps, and enemies stay properly occluded by walls, columns, arches, and doors.
  - **Dual FPU / Integer Special-Cell Paths**: Hardware FPU default, with `NOFPU` / `SX` command-line integer fallback for 386/486SX systems.
  - **5-State Debug Key (`T`)**: Cycles `NoTex (face colors)` -> `NoTex (avg colors)` -> `Column Doubling (red odd cols)` -> `Pano Reuse (green bands/seams)` -> `Normal`.
  - **Uncapped `rdtsc` Frame Timer**: Reports true `ThreeDRefresh` render speed (`fps` & `ms`) with automatic `TimeCount` calibration (falls back to `TimeCount` under `NOFPU`).

---

## Companion Tools

- **Procedural Dungeon Generator (`tools/dungeon_gen/w3d_gen`, C89)**:
  - Deterministic seed-based generation (`--random`, `--seed N`, per-level `[pinned]` seeds).
  - Supports non-rectangular `.w3p` v2 prefabs (`start`, `mid`, `exit`, `boss`, extras), compound L/T/cross rooms, MST+loop connectivity, 1-tile A* corridors, door-jamb protection (`bad_door_jambs` validator), multi-socket prefabs, and `WMTEX.WL6` export.
- **Web Map & Asset Studio (`editor/`)**:
  - Browser-based map editor (`wolfmoon_editor.html`) and asset studio (`asset_studio.html`) served locally via `editor/start_editor.sh` (`http://localhost:8765/wolfmoon_editor.html`).
  - Integrates direct `w3d_gen` regeneration, 2D preview, favorite map slot composition (`tools/saved_maps/*.json`), and native WSL folder browsing.

---

## Building & Running (Local Layout)

```bash
# Compile C++ and Assembly engines (outputs game/WOLF3D.EXE & game/WOLF3DA.EXE)
./build.sh && ./build_asm.sh

# Launch in DOSBox
./run.sh

# Launch the Map & Asset Editor server
cd editor && ./start_editor.sh

# Build & run the procedural dungeon generator
make -C tools/dungeon_gen test
```

### Command-Line Switches
| Switch | Description |
|---|---|
| `TEDLEVEL <N>` | Jump directly to level index `<N>` |
| `NOWAIT` | Skip intro wait prompts |
| `NOFPU` / `SX` | Force integer special-cell math for 386/486SX CPUs |
| `HALF` / `NOHALF` | Force or disable dynamic column doubling |
| `PANO` / `NOPANO` | Enable or disable panorama column reuse |

---

## Status & Repository

**Wolfmoon3D** is currently developed locally in two paired Git repositories (`wolfmoon3d` for tools/editor/docs on branch `ray64-opt`, and `wolfmoon3d/src` for the C++/ASM engine on branch `wolfmoon3d`). This page serves as its project overview inside [`Wolf4GW-multifloor`](README.md).
