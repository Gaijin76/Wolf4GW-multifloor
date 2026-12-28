// WL_DRAW.C

#include "WL_DEF.H"
#include <dos.h>
#pragma hdrstop

#define PROFILE_WOLF 0

#if PROFILE_WOLF
#include <stdio.h>

static unsigned long prof_rdtsc(void);
#pragma aux prof_rdtsc = \
   "rdtsc" \
   value [eax] \
   modify [edx];

enum {
   PROF_THREED = 0,
   PROF_VGACLEAR,
   PROF_TEX_PLANES,
   PROF_TEX_CEIL,
   PROF_TEX_FLOOR,
   PROF_WALLREFRESH,
   PROF_DRAW_SLICE,
   PROF_VAULT_SPAN,
   PROF_ROOM_VAULT,
   PROF_ARCH_VAULT,
   PROF_HT_VERT,
   PROF_HT_HORIZ,
   PROF_RADIAL_FILLET,
   PROF_QUARTER_COL,
   PROF_BEVEL90,
   PROF_PILLAR_RAY,
   PROF_PILLAR_TEX,
   PROF_BISECTOR_TEX,
   PROF_CORNER_SHADE,
   PROF_FILLET_BLEND,
   PROF_FOG_SHADE,
   PROF_BLEND50,
   PROF_DRAW_SCALEDS,
   PROF_COUNT
};

typedef struct {
   const char *name;
   unsigned long calls;
   double total_cycles;
} prof_slot_t;

static prof_slot_t prof_slots[PROF_COUNT] = {
   {"ThreeDRefresh (total)",    0, 0.0},
   {"VGAClearScreen",           0, 0.0},
   {"DrawTexturedFloor (tot)",  0, 0.0},
   {"  DrawTexturedCeil",       0, 0.0},
   {"  DrawTexturedFloorPass",  0, 0.0},
   {"WallRefresh",              0, 0.0},
   {"DrawWallSlice",            0, 0.0},
   {"DrawVaultSpan",            0, 0.0},
   {"DrawRoomVault",            0, 0.0},
   {"DrawArchVault",            0, 0.0},
   {"CheckHeightTransVert",     0, 0.0},
   {"CheckHeightTransHoriz",    0, 0.0},
   {"ApplyRadialFillet",        0, 0.0},
   {"ApplyQuarterCol",          0, 0.0},
   {"Bevel90RayTest",           0, 0.0},
   {"PillarRayTest",            0, 0.0},
   {"ApplyPillarTex",           0, 0.0},
   {"ApplyBisectorWallTex",     0, 0.0},
   {"CalcCornerShadeLevel",     0, 0.0},
   {"CalcFilletBlendLevel",     0, 0.0},
   {"CalcFogShadeLevel",        0, 0.0},
   {"Blend50",                  0, 0.0},
   {"DrawScaleds",              0, 0.0}
};

static unsigned long prof_frames = 0;

struct ProfScope {
   int id;
   unsigned long t0;
   ProfScope(int i) : id(i), t0(prof_rdtsc()) {}
   ~ProfScope() {
      unsigned long dt = prof_rdtsc() - t0;
      prof_slots[id].calls++;
      prof_slots[id].total_cycles += (double)dt;
   }
};

static void ProfDumpToFile(void)
{
   FILE *fp;
   int order[PROF_COUNT];
   int i, j;
   double frame_cyc;

   if (prof_frames == 0)
      return;
   frame_cyc = prof_slots[PROF_THREED].total_cycles;
   if (frame_cyc <= 0.0)
      frame_cyc = 1.0;

   for (i = 0; i < PROF_COUNT; i++)
      order[i] = i;
   for (i = 0; i < PROF_COUNT - 1; i++)
   {
      for (j = i + 1; j < PROF_COUNT; j++)
      {
         if (prof_slots[order[j]].total_cycles > prof_slots[order[i]].total_cycles)
         {
            int tmp = order[i];
            order[i] = order[j];
            order[j] = tmp;
         }
      }
   }

   fp = fopen("PROFILE.TXT", "wt");
   if (!fp)
      return;
   fprintf(fp, "Wolf4GW Profiling Report (Frames: %lu, Avg Cycles/Frame: %.0f)\n",
           prof_frames, frame_cyc / (double)prof_frames);
   fprintf(fp, "%-25s %10s %8s %12s %12s %7s\n",
           "Function", "Calls", "Calls/Fr", "Cyc/Call", "Cyc/Frame", "%Frame");
   fprintf(fp, "------------------------------------------------------------------------------\n");
   for (i = 0; i < PROF_COUNT; i++)
   {
      int idx = order[i];
      double c = prof_slots[idx].total_cycles;
      unsigned long n = prof_slots[idx].calls;
      double c_per_call = (n > 0) ? (c / (double)n) : 0.0;
      fprintf(fp, "%-25s %10lu %8.1f %12.1f %12.0f %6.2f%%\n",
              prof_slots[idx].name, n,
              (double)n / (double)prof_frames,
              c_per_call,
              c / (double)prof_frames,
              (c * 100.0) / frame_cyc);
   }
   fclose(fp);
}

#define PROF_SCOPE(id) ProfScope _prof_##id(id)
#else
#define PROF_SCOPE(id)
#endif

//#define DEBUGWALLS

/*
=============================================================================

                                                 LOCAL CONSTANTS

=============================================================================
*/

// the door is the last picture before the sprites
#define DOORWALL        (PMSpriteStart-8)

#define ACTORSIZE       0x4000

/*
=============================================================================

                                                 GLOBAL VARIABLES

=============================================================================
*/

#ifdef DEBUGWALLS
unsigned screenloc[3]= {0,0,0};
#else
unsigned screenloc[3]= {PAGE1START,PAGE2START,PAGE3START};
#endif
unsigned freelatch = FREESTART;

long    lasttimecount;
long    frameon;
boolean fpscounter = true;

int         fps_frames=0, fps_time=0, fps=0;

int wallheight[MAXVIEWWIDTH];

//
// math tables
//
short pixelangle[MAXVIEWWIDTH];
long finetangent[FINEANGLES/4];
fixed sintable[ANGLES+ANGLES/4];
fixed *costable = sintable+(ANGLES/4);

//
// refresh variables
//
fixed   viewx,viewy;                    // the focal point
short viewangle;
fixed   viewsin,viewcos;

void    TransformActor (objtype *ob);
void    BuildTables (void);
void    ClearScreen (void);
int     CalcRotate (objtype *ob);
void    DrawScaleds (void);
void    CalcTics (void);
void    FixOfs (void);
void    ThreeDRefresh (void);



//
// wall optimization variables
//
int     lastside;               // true for vertical
long    lastintercept;
int     lasttilehit;
int     lasttexture;

//
// ray tracing variables
//
short focaltx,focalty,viewtx,viewty;
longword xpartialup,xpartialdown,ypartialup,ypartialdown;

short midangle,angle;

word tilehit;
int pixx;

short xtile,ytile;
short xtilestep,ytilestep;
long xintercept,yintercept;
word xstep,ystep; // long
word xspot,yspot;
int texdelta;

word horizwall[MAXWALLTILES],vertwall[MAXWALLTILES];


/*
============================================================================

                           3 - D  DEFINITIONS

============================================================================
*/

/*
========================
=
= TransformActor
=
= Takes paramaters:
=   gx,gy               : globalx/globaly of point
=
= globals:
=   viewx,viewy         : point of view
=   viewcos,viewsin     : sin/cos of viewangle
=   scale               : conversion from global value to screen value
=
= sets:
=   screenx,transx,transy,screenheight: projected edge location and size
=
========================
*/


//
// transform actor
//
void TransformActor (objtype *ob)
{
        fixed gx,gy,gxt,gyt,nx,ny;

//
// translate point to view centered coordinates
//
        gx = ob->x-viewx;
        gy = ob->y-viewy;

//
// calculate newx
//
        gxt = FixedMul(gx,viewcos);
        gyt = FixedMul(gy,viewsin);
        nx = gxt-gyt-ACTORSIZE;         // fudge the shape forward a bit, because
                                                                // the midpoint could put parts of the shape
                                                                // into an adjacent wall

//
// calculate newy
//
        gxt = FixedMul(gx,viewsin);
        gyt = FixedMul(gy,viewcos);
        ny = gyt+gxt;

//
// calculate perspective ratio
//
        ob->transx = nx;
        ob->transy = ny;

        if (nx<mindist)                 // too close, don't overflow the divide
        {
          ob->viewheight = 0;
          return;
        }

        ob->viewx = (word)(centerx + ny*scale/nx);      // DEBUG: use assembly divide

//
// calculate height (heightnumerator/(nx>>8))
//
        ob->viewheight = (word)(heightnumerator/(nx>>8));
}

//==========================================================================

/*
========================
=
= TransformTile
=
= Takes paramaters:
=   tx,ty               : tile the object is centered in
=
= globals:
=   viewx,viewy         : point of view
=   viewcos,viewsin     : sin/cos of viewangle
=   scale               : conversion from global value to screen value
=
= sets:
=   screenx,transx,transy,screenheight: projected edge location and size
=
= Returns true if the tile is withing getting distance
=
========================
*/

boolean TransformTile (int tx, int ty, short *dispx, short *dispheight)
{
        fixed gx,gy,gxt,gyt,nx,ny;

//
// translate point to view centered coordinates
//
        gx = ((long)tx<<TILESHIFT)+0x8000-viewx;
        gy = ((long)ty<<TILESHIFT)+0x8000-viewy;

//
// calculate newx
//
        gxt = FixedMul(gx,viewcos);
        gyt = FixedMul(gy,viewsin);
        nx = gxt-gyt-0x2000;            // 0x2000 is size of object

//
// calculate newy
//
        gxt = FixedMul(gx,viewsin);
        gyt = FixedMul(gy,viewcos);
        ny = gyt+gxt;


//
// calculate height / perspective ratio
//
        if (nx<mindist)                 // too close, don't overflow the divide
                *dispheight = 0;
        else
        {
                *dispx = (short)(centerx + ny*scale/nx);        // DEBUG: use assembly divide
                *dispheight = (short)(heightnumerator/(nx>>8));
        }

//
// see if it should be grabbed
//
        if (nx<TILEGLOBAL && ny>-TILEGLOBAL/2 && ny<TILEGLOBAL/2)
                return true;
        else
                return false;
}

//==========================================================================

/*
====================
=
= CalcHeight
=
= Calculates the height of xintercept,yintercept from viewx,viewy
=
====================
*/

int CalcHeight();
#pragma aux CalcHeight = \
        "mov    eax,dword ptr xintercept" \
        "sub    eax,dword ptr viewx" \
        "imul   dword ptr viewcos" \
        "shrd   eax,edx,16" \
        "mov    edi,eax" \
        "mov    eax,dword ptr yintercept" \
        "sub    eax,dword ptr viewy" \
        "imul   dword ptr viewsin" \
        "shrd   eax,edx,16" \
        "sub    edi,eax" \
        "cmp    edi,1024" \
        "jge    dontclip" \
        "mov    edi,1024" \
        "dontclip:" \
        "xor    edx,edx" \
        "sar    edi,9" \
        "mov    eax,dword ptr heightnumerator" \
        "sar    eax,1" \
        "div    edi" \
        value [eax] \
        modify exact [eax edx edi]

//==========================================================================

/*
===================
=
= ScalePost
=
===================
*/

byte *postsource;
int postx;
int postwidth;

// usage: masks[width-1][xpos&3]
byte masks[4][4]={{1,2,4,8},{3,6,12,0},{7,14,0,0},{15,0,0,0}};

void ScalePost()
{
   int ywcount,yoffs,yw,yd,yendoffs;
   byte col;

   VGAMAPMASK(masks[postwidth-1][postx&3]);
   ywcount=yd=wallheight[postx]>>3;

   if(yd<=0) yd=100;
   yoffs=(viewheight/2-ywcount)*80;
   if(yoffs<0) yoffs=0;
   yoffs+=postx>>2;
   yendoffs=viewheight/2+ywcount-1;
   yw=63;
   while(yendoffs>=viewheight)
   {
      ywcount-=32;
      while(ywcount<=0)
      {
         ywcount+=yd;
         yw--;
      }
      yendoffs--;
   }
   if(yw<0) return;
   col=((byte *)postsource)[yw];
   yendoffs=yendoffs*80+(postx>>2);
   while(yoffs<=yendoffs)
   {
      vbuf[yendoffs]=col;
      ywcount-=32;
      if(ywcount<=0)
      {
         do
         {
            ywcount+=yd;
            yw--;
         }
         while(ywcount<=0);
         if(yw<0) break;
         col=postsource[yw];
      }
      yendoffs-=80;
   }
}

boolean opt_edge_control = true;
boolean opt_arc = true;
boolean opt_planes = true;
boolean opt_room_light = true;
boolean opt_floors = true;
boolean opt_high_ceil = true;
int opt_vault = 1;
int opt_half_cols = 3;
boolean opt_pano = false;
static boolean half_active_now = false;
static long prev_half_vx = -1, prev_half_vy = -1;
static int prev_half_va = -1;
static int half_idle_tics = 100;
static int p2_clip_x0 = 0, p2_clip_x1 = MAXVIEWWIDTH - 1;
static short col_p2_ceil_min[MAXVIEWWIDTH];
static boolean p2_clip_y_active = false;
static short p2_clip_y_bot[MAXVIEWWIDTH];

static short cur_floorz, cur_ceilz, cur_viewz, arch_niche_ceilz;
static int col_ytop, col_ybot;
static byte hit_door_arch, arch_niche_dir;

#define MAX_CEIL_SPANS 8
static short col_ceil_y0[MAXVIEWWIDTH][MAX_CEIL_SPANS];
static short col_ceil_y1[MAXVIEWWIDTH][MAX_CEIL_SPANS];
static byte  col_ceil_ci[MAXVIEWWIDTH][MAX_CEIL_SPANS];
static byte  col_ceil_cnt[MAXVIEWWIDTH];
static short col_floor_y0[MAXVIEWWIDTH];
static short col_floor_cap[MAXVIEWWIDTH];
static short col_solid_y0[MAXVIEWWIDTH];
static short col_solid_y1[MAXVIEWWIDTH];
static short col_ceil_cap[MAXVIEWWIDTH];
static int   col_topdoor_wh[MAXVIEWWIDTH];
static short col_topdoor_y[MAXVIEWWIDTH];
static int   col_botdoor_wh[MAXVIEWWIDTH];
static short col_botdoor_y[MAXVIEWWIDTH];
#define MAX_COL_VOCC 8
static int   col_vocc_wh[MAXVIEWWIDTH][MAX_COL_VOCC];
static short col_vocc_y0[MAXVIEWWIDTH][MAX_COL_VOCC];
static short col_vocc_y1[MAXVIEWWIDTH][MAX_COL_VOCC];
static byte  col_vocc_cnt[MAXVIEWWIDTH];
static int   col_uncov_top, span_half_h;

static void PushColVaultOcc(int x, int wh, int y0, int y1_excl)
{
   byte cnt;
   if(x < 0 || x >= viewwidth || y1_excl <= y0)
      return;
   cnt = col_vocc_cnt[x];
   if(cnt > 0 && col_vocc_wh[x][cnt - 1] == wh &&
      y0 <= (int)col_vocc_y1[x][cnt - 1] && y1_excl >= (int)col_vocc_y0[x][cnt - 1])
   {
      if(y0 < (int)col_vocc_y0[x][cnt - 1]) col_vocc_y0[x][cnt - 1] = (short)y0;
      if(y1_excl > (int)col_vocc_y1[x][cnt - 1]) col_vocc_y1[x][cnt - 1] = (short)y1_excl;
      return;
   }
   if(cnt < MAX_COL_VOCC)
   {
      col_vocc_wh[x][cnt] = wh;
      col_vocc_y0[x][cnt] = (short)y0;
      col_vocc_y1[x][cnt] = (short)y1_excl;
      col_vocc_cnt[x] = (byte)(cnt + 1);
   }
}
static int   span_max_ceil_y, span_min_ceil_cov_y;
static int   span_min_floor_y, span_max_floor_y, span_min_floor_cap;
static boolean col_skip_ceil_span = false;
static int   span_ceil_ci_mask;
static int   span_ceil_max_y[3];

static byte CeilIndexFromZ(short cz)
{
   int dz = (int)cz - 32;
   if(dz >= 96) return 2;
   if(dz >= 64) return 1;
   return 0;
}

static void PushUncovCeilSpan(int x, int y0, int y1, byte ci)
{
   if(y1 >= (int)col_ceil_cap[x])
      y1 = (int)col_ceil_cap[x] - 1;
   if(y0 <= y1 && col_ceil_cnt[x] < MAX_CEIL_SPANS)
   {
      int idx = col_ceil_cnt[x]++;
      col_ceil_y0[x][idx] = (short)y0;
      col_ceil_y1[x][idx] = (short)y1;
      col_ceil_ci[x][idx] = ci;
   }
}

static void MarkColDrawnSpan(int x, int y0, int y1)
{
   int top_end;
   if(y0 < (int)col_solid_y0[x])
      col_solid_y0[x] = (short)y0;
   if(y1 > (int)col_solid_y1[x])
      col_solid_y1[x] = (short)y1;
   if(!opt_floors)
      return;
   if(col_skip_ceil_span)
   {
      if(y0 < (int)col_ceil_cap[x])
         col_ceil_cap[x] = (short)y0;
      if(y1 + 1 > col_floor_y0[x])
         col_floor_y0[x] = (short)(y1 + 1);
      return;
   }
   top_end = (y0 < span_half_h) ? (y0 - 1) : (span_half_h - 1);
   if(col_uncov_top <= top_end)
      PushUncovCeilSpan(x, col_uncov_top, top_end, CeilIndexFromZ(cur_ceilz));
   if(y1 + 1 > col_uncov_top)
      col_uncov_top = y1 + 1;
   if(y1 + 1 > col_floor_y0[x])
      col_floor_y0[x] = (short)(y1 + 1);
}

static boolean cv_active = false;
static void FlushCorrVaultRun(void);

static void FinalizeColSpan(int x)
{
   int c, k;
   if(cv_active)
      FlushCorrVaultRun();
   if(!opt_floors)
      return;
   if(col_uncov_top < span_half_h)
      PushUncovCeilSpan(x, col_uncov_top, span_half_h - 1, CeilIndexFromZ(cur_ceilz));
   if(col_floor_y0[x] > viewheight)
      col_floor_y0[x] = (short)viewheight;
   if(col_floor_cap[x] < span_min_floor_cap)
      span_min_floor_cap = col_floor_cap[x];
   if(col_floor_y0[x] < span_min_floor_y)
      span_min_floor_y = col_floor_y0[x];
   if(col_floor_y0[x] > span_max_floor_y)
      span_max_floor_y = col_floor_y0[x];
   c = col_ceil_cnt[x];
   if(c == 0)
      span_min_ceil_cov_y = 0;
   else
   {
      int last_y1 = col_ceil_y1[x][c - 1];
      if(last_y1 > span_max_ceil_y)
         span_max_ceil_y = last_y1;
      if(col_ceil_y0[x][0] > 0)
         span_min_ceil_cov_y = 0;
      else if(col_ceil_y1[x][0] + 1 < span_min_ceil_cov_y)
         span_min_ceil_cov_y = col_ceil_y1[x][0] + 1;
      for(k = 0; k < c; k++)
      {
         int ci = col_ceil_ci[x][k];
         int y1 = col_ceil_y1[x][k];
         span_ceil_ci_mask |= (1 << ci);
         if(y1 > span_ceil_max_y[ci])
            span_ceil_max_y[ci] = y1;
      }
   }
}

// Semicircular arch cutout profile (0 at u=0,63; 32 at u=31,32)
static const byte arch_offset[64] = {
   0,  8, 11, 13, 15, 17, 19, 20,
  21, 22, 24, 24, 25, 26, 27, 28,
  28, 29, 29, 30, 30, 30, 31, 31,
  31, 31, 32, 32, 32, 32, 32, 32,
  32, 32, 32, 32, 32, 32, 31, 31,
  31, 31, 30, 30, 30, 29, 29, 28,
  28, 27, 26, 25, 24, 24, 22, 21,
  20, 19, 17, 15, 13, 11,  8,  0
};

static int WallTexRow(int z, int z_top)
{
   int row = (~z) & 63;
   if(z_top > 64)
   {
      if(z == 63 && row == 0)
         row = 1;
      else if(z == 64 && row == 63)
         row = 62;
   }
   return row;
}

static byte wall_shade_lut[8][256];
static byte dark_wall_shade_lut[8][256];
static byte half_bright_lut[256];
static byte ident_lut[256];
static boolean wall_shade_built = false;

#ifdef USE_ASM
#if AREATILE != 107 || NUMAREAS != 37
#error "Update AREATILE/NUMAREAS in WL_DRAW_A.ASM"
#endif
extern "C" {
void __cdecl AsmDrawWallFast(byte *vmem, int count, long z_fp, long z_step,
                             const byte *tex, const byte *slut, int is_tall);
void __cdecl AsmDrawVaultSpan(byte *vmem, int count, long z_fp, long z_step,
                              long v_fp, long v_step, const byte *tex_base,
                              const byte *slut, int mode);
void __cdecl AsmDrawPlaneRow(byte *dst, int row_bytes, long wx, long wy,
                             long step4_x, long step4_y, const word *map0,
                             byte **area_ftex, const byte *area_dark,
                             const byte *lit_slut, const byte *dark_slut,
                             const byte *cur_ftex, const byte *cur_slut);
void __cdecl AsmDrawPlaneRowMip16(byte *dst, int row_bytes, long wx, long wy,
                                  long step4_x, long step4_y, const word *map0,
                                  byte **area_ftex, const byte *area_dark,
                                  const byte *lit_slut, const byte *dark_slut,
                                  const byte *cur_ftex, const byte *cur_slut);
void __cdecl AsmDrawPlaneRowMip8(byte *dst, int row_bytes, long wx, long wy,
                                 long step4_x, long step4_y, const word *map0,
                                 byte **area_ftex, const byte *area_dark,
                                 const byte *lit_slut, const byte *dark_slut,
                                 const byte *cur_ftex, const byte *cur_slut);
}
#endif

static int vis_area_adj_map = -1;
static byte vis_area_adj[NUMAREAS][NUMAREAS];
static byte vis_area[NUMAREAS];

static void EnsureVisAreaAdj(void)
{
   int tx, ty;
   int cur_map = gamestate.episode * 10 + mapon;
   if(vis_area_adj_map == cur_map)
      return;
   memset(vis_area_adj, 0, sizeof(vis_area_adj));
   for(tx = 0; tx < mapwidth; tx++)
   {
      for(ty = 0; ty < mapheight; ty++)
      {
         word a0;
         int idx0;
         if(tilemap[tx][ty] != 0)
            continue;
         a0 = *(mapsegs[0] + (ty << mapshift) + tx);
         if(a0 < AREATILE || a0 >= AREATILE + NUMAREAS)
            continue;
         idx0 = (int)(a0 - AREATILE);
         if(tx + 1 < mapwidth && tilemap[tx + 1][ty] == 0)
         {
            word a1 = *(mapsegs[0] + (ty << mapshift) + (tx + 1));
            if(a1 >= AREATILE && a1 < AREATILE + NUMAREAS)
            {
               int idx1 = (int)(a1 - AREATILE);
               if(idx1 != idx0)
               {
                  vis_area_adj[idx0][idx1] = 1;
                  vis_area_adj[idx1][idx0] = 1;
               }
            }
         }
         if(ty + 1 < mapheight && tilemap[tx][ty + 1] == 0)
         {
            word a1 = *(mapsegs[0] + ((ty + 1) << mapshift) + tx);
            if(a1 >= AREATILE && a1 < AREATILE + NUMAREAS)
            {
               int idx1 = (int)(a1 - AREATILE);
               if(idx1 != idx0)
               {
                  vis_area_adj[idx0][idx1] = 1;
                  vis_area_adj[idx1][idx0] = 1;
               }
            }
         }
      }
   }
   vis_area_adj_map = cur_map;
}

static void UpdateVisAreas(void)
{
   byte q[NUMAREAS];
   int qh = 0, qt = 0, a, b;
   EnsureVisAreaAdj();
   for(a = 0; a < NUMAREAS; a++)
   {
      if(areabyplayer[a])
      {
         vis_area[a] = 1;
         q[qt++] = (byte)a;
      }
      else
         vis_area[a] = 0;
   }
   if((unsigned)focaltx < (unsigned)mapwidth && (unsigned)focalty < (unsigned)mapheight)
   {
      word af = *(mapsegs[0] + (focalty << mapshift) + focaltx);
      if(af >= AREATILE && af < AREATILE + NUMAREAS && !vis_area[af - AREATILE])
      {
         vis_area[af - AREATILE] = 1;
         q[qt++] = (byte)(af - AREATILE);
      }
   }
   if(player && (unsigned)player->tilex < (unsigned)mapwidth && (unsigned)player->tiley < (unsigned)mapheight)
   {
      word ap = *(mapsegs[0] + (player->tiley << mapshift) + player->tilex);
      if(ap >= AREATILE && ap < AREATILE + NUMAREAS && !vis_area[ap - AREATILE])
      {
         vis_area[ap - AREATILE] = 1;
         q[qt++] = (byte)(ap - AREATILE);
      }
   }
   while(qh < qt)
   {
      a = (int)q[qh++];
      for(b = 0; b < NUMAREAS; b++)
      {
         if(!vis_area[b] && vis_area_adj[a][b])
         {
            vis_area[b] = 1;
            q[qt++] = (byte)b;
         }
      }
   }
}

static boolean IsTileVisAreaConnected(int tx, int ty)
{
   word atile;
   if(tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return false;
   atile = *(mapsegs[0] + (ty << mapshift) + tx);
   if(atile >= AREATILE && atile < AREATILE + NUMAREAS)
      return vis_area[atile - AREATILE] != 0;
   if(tx > 0)
   {
      atile = *(mapsegs[0] + (ty << mapshift) + (tx - 1));
      if(atile >= AREATILE && atile < AREATILE + NUMAREAS && vis_area[atile - AREATILE]) return true;
   }
   if(tx < mapwidth - 1)
   {
      atile = *(mapsegs[0] + (ty << mapshift) + (tx + 1));
      if(atile >= AREATILE && atile < AREATILE + NUMAREAS && vis_area[atile - AREATILE]) return true;
   }
   if(ty > 0)
   {
      atile = *(mapsegs[0] + ((ty - 1) << mapshift) + tx);
      if(atile >= AREATILE && atile < AREATILE + NUMAREAS && vis_area[atile - AREATILE]) return true;
   }
   if(ty < mapheight - 1)
   {
      atile = *(mapsegs[0] + ((ty + 1) << mapshift) + tx);
      if(atile >= AREATILE && atile < AREATILE + NUMAREAS && vis_area[atile - AREATILE]) return true;
   }
   return false;
}
static int col_shade_level = -1;
static byte *col_blend_tex = NULL;
static int col_blend_level = 0;
static boolean col_dark_room = false;
static int col_z_tex_shift = 0;
static boolean col_z_tex_double = false;
static boolean col_mirror_top = false;
static void BuildWallShadeLUT(void);
static byte Blend50(byte c1, byte c2);
static byte blend50_lut[256][256];
static byte blend50_valid[256][32];

#define FAST_BLEND50(c1, c2) \
   (((c1) == (c2)) ? (c1) : \
    ((blend50_valid[c1][(c2) >> 3] & (1 << ((c2) & 7))) ? blend50_lut[c1][c2] : Blend50((c1), (c2))))

static signed char fog_lut[1024];
static int fog_lut_vh = -1;
static byte sqrt_lut[81][81];
static long inv_span_lut[512];
static long z_step_lut[1024];
static int wh_lut[4096];
static long wh_lut_hn = -1;
static boolean fast_luts_built = false;

static void BuildWhLUT(void)
{
   long hn_half = heightnumerator >> 1;
   int i;
   for(i = 2; i < 4096; i++)
   {
      int v = (int)(hn_half / (long)i);
      wh_lut[i] = (v > 0) ? v : 800;
   }
   wh_lut[0] = wh_lut[2];
   wh_lut[1] = wh_lut[2];
   wh_lut_hn = heightnumerator;
}

static unsigned long isqrt32(unsigned long n)
{
   unsigned long res = 0;
   unsigned long bit = 1UL << 30;
   while(bit > n) bit >>= 2;
   while(bit != 0)
   {
      if(n >= res + bit)
      {
         n -= res + bit;
         res = (res >> 1) + bit;
      }
      else
         res >>= 1;
      bit >>= 2;
   }
   return res;
}

static unsigned long isqrt64(unsigned __int64 n)
{
   unsigned __int64 res = 0;
   unsigned __int64 bit = (unsigned __int64)1 << 62;
   while(bit > n) bit >>= 2;
   while(bit != 0)
   {
      if(n >= res + bit)
      {
         n -= res + bit;
         res = (res >> 1) + bit;
      }
      else
         res >>= 1;
      bit >>= 2;
   }
   return (unsigned long)res;
}

static const byte atan_oct_lut[65] = {
   0, 1, 1, 2, 3, 3, 4, 4, 5, 6, 6, 7, 8, 8, 9, 9,
   10, 11, 11, 12, 12, 13, 13, 14, 15, 15, 16, 16, 17, 17, 18, 18,
   19, 19, 20, 20, 21, 21, 22, 22, 23, 23, 24, 24, 25, 25, 25, 26,
   26, 27, 27, 27, 28, 28, 29, 29, 29, 30, 30, 30, 31, 31, 31, 32, 32
};

static byte vault_lut_u[33];
static byte vault_lut_z[33];
static byte vault_lut_v[33];

static void BuildFastMathLUTs(void)
{
   int i, j;
   for(i = 0; i <= 32; i++)
   {
      int u = 32 - (int)(32.0 * cos((double)i * 3.1415926535897932 / 32.0) + 0.5);
      if(u < 0) u = 0;
      else if(u > 63) u = 63;
      vault_lut_u[i] = (byte)u;
      vault_lut_z[i] = arch_offset[u];
      vault_lut_v[i] = (byte)((i * 63) / 32);
   }
   for(i = 0; i < 81; i++)
      for(j = 0; j < 81; j++)
         sqrt_lut[i][j] = (byte)sqrt((double)(i * i + j * j));
   inv_span_lut[0] = 65536L;
   for(i = 1; i < 512; i++)
      inv_span_lut[i] = 65536L / (long)i;
   z_step_lut[0] = 16777216L;
   for(i = 1; i < 1024; i++)
      z_step_lut[i] = 16777216L / (long)i;
   BuildWhLUT();
   for(i = 0; i < 256; i++)
      ident_lut[i] = (byte)i;
   fast_luts_built = true;
}

static void BuildFogLUT(void)
{
   int shade_h = ((viewheight >> 1) * 3) / 4;
   int i;
   for(i = 0; i < 1024; i++)
   {
      if(shade_h <= 0 || i >= shade_h)
         fog_lut[i] = -1;
      else
      {
         int s = 7 - (i * 8) / shade_h;
         if(s < 0) s = 0;
         if(s > 7) s = 7;
         fog_lut[i] = (signed char)s;
      }
   }
   fog_lut_vh = viewheight;
}

static boolean IsCellDark(int tx, int ty)
{
   word t;
   if(!opt_room_light)
      return false;
   if(tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return false;
   t = *(mapsegs[0] + (ty << mapshift) + tx);
   if(t >= AREATILE && t < AREATILE + NUMAREAS)
      return !area_has_lamp[t - AREATILE];
   if(player && player->areanumber < NUMAREAS)
      return !area_has_lamp[player->areanumber];
   return false;
}

static byte SampleWallTex(byte *tex, int row, byte *btex, int blevel, byte *slut, boolean dark)
{
   byte c1 = tex[row];
   if(blevel > 0 && btex)
   {
      byte c2 = btex[row];
      if(c1 != c2)
      {
         if(blevel >= 8)      c1 = c2;
         else if(blevel == 7) c1 = FAST_BLEND50(c2, FAST_BLEND50(c2, FAST_BLEND50(c1, c2)));
         else if(blevel == 6) c1 = FAST_BLEND50(c2, FAST_BLEND50(c1, c2));
         else if(blevel == 5) c1 = FAST_BLEND50(FAST_BLEND50(c1, c2), FAST_BLEND50(c2, FAST_BLEND50(c1, c2)));
         else if(blevel == 4) c1 = FAST_BLEND50(c1, c2);
         else if(blevel == 2) c1 = FAST_BLEND50(c1, FAST_BLEND50(c1, c2));
         else if(blevel == 1) c1 = FAST_BLEND50(c1, FAST_BLEND50(c1, FAST_BLEND50(c1, c2)));
         else                 c1 = FAST_BLEND50(FAST_BLEND50(c1, c2), FAST_BLEND50(c1, FAST_BLEND50(c1, c2)));
      }
   }
   if(slut)
      c1 = slut[c1];
   if(dark)
      c1 = half_bright_lut[c1];
   return c1;
}

static int CalcFogShadeLevel(int wh)
{
   int dy_eq;
   PROF_SCOPE(PROF_FOG_SHADE);
   if(!opt_planes)
      return -1;
   if(fog_lut_vh != viewheight)
      BuildFogLUT();
   dy_eq = wh >> 3;
   if(dy_eq < 0) dy_eq = 0;
   if(dy_eq >= 1024) return -1;
   return (int)fog_lut[dy_eq];
}

static void DrawWallSlice(int x, int zbot, int ztop, int wallh, byte *tex, int yclip_top, int yclip_bot)
{
   int y1, y2, y_cur, y_start;
   int eff_shade, fog_s, prev_z;
   long z_step, z_fp;
   byte col;
   byte *vmem;
   byte *slut = NULL;
   PROF_SCOPE(PROF_DRAW_SLICE);

   if(ztop <= zbot || yclip_top > yclip_bot)
      return;

   if(wallh <= 0) wallh = 800;

   eff_shade = col_shade_level;
   fog_s = CalcFogShadeLevel(wallh);
   if(fog_s >= 0)
   {
      if(eff_shade < 0)
         eff_shade = fog_s;
      else
      {
         eff_shade = fog_s + (eff_shade >> 1);
         if(eff_shade > 7) eff_shade = 7;
      }
   }

   if(eff_shade >= 0 || col_dark_room)
   {
      if(!wall_shade_built)
         BuildWallShadeLUT();
      if(eff_shade >= 0)
         slut = col_dark_room ? dark_wall_shade_lut[eff_shade] : wall_shade_lut[eff_shade];
      else
         slut = half_bright_lut;
   }

   y1 = viewheight / 2 - (int)(((long)(ztop - cur_viewz) * (long)wallh) / 256L);
   y2 = viewheight / 2 - (int)(((long)(zbot - cur_viewz) * (long)wallh) / 256L) - 1;

   if(y1 > yclip_bot || y2 < yclip_top || y1 > y2)
      return;

   y_cur = y2;
   y_start = (y1 < yclip_top) ? yclip_top : y1;
   if(!fast_luts_built)
      BuildFastMathLUTs();
   z_step = (wallh < 1024) ? z_step_lut[wallh] : (16777216L / (long)wallh);
   z_fp = (long)(zbot - col_z_tex_shift) << 16;
   if(col_z_tex_double)
   {
      z_step <<= 1;
      z_fp <<= 1;
   }

   if(y_cur > yclip_bot)
   {
      z_fp += (long)(y_cur - yclip_bot) * z_step;
      y_cur = yclip_bot;
   }

   MarkColDrawnSpan(x, y_start, y_cur);
   vmem = vbuf + y_cur * 80 + (x >> 2);
   prev_z = -1;
   col = 0;

   if(col_mirror_top)
   {
      while(y_cur >= y_start)
      {
         int z_tex = (int)(z_fp >> 16);
         if(z_tex != prev_z)
         {
            int row = (z_tex >= 64) ? ((z_tex - 64) & 63) : ((~z_tex) & 63);
            prev_z = z_tex;
            col = tex[row];
            if(slut) col = slut[col];
         }
         *vmem = col;
         vmem -= 80;
         y_cur--;
         z_fp += z_step;
      }
   }
   else if(!col_blend_tex || col_blend_level <= 0)
   {
#ifdef USE_ASM
      AsmDrawWallFast(vmem, y_cur - y_start + 1, z_fp, z_step, tex,
                      slut ? slut : ident_lut, (!col_z_tex_double && ztop > 64) ? 1 : 0);
#else
      while(y_cur >= y_start)
      {
         int z_tex = (int)(z_fp >> 16);
         if(z_tex != prev_z)
         {
            int row = (~z_tex) & 63;
            prev_z = z_tex;
            if(!col_z_tex_double && ztop > 64)
            {
               if(z_tex == 63 && row == 0) row = 1;
               else if(z_tex == 64 && row == 63) row = 62;
            }
            col = tex[row];
            if(slut) col = slut[col];
         }
         *vmem = col;
         vmem -= 80;
         y_cur--;
         z_fp += z_step;
      }
#endif
   }
   else
   {
      while(y_cur >= y_start)
      {
         int z_tex = (int)(z_fp >> 16);
         if(z_tex != prev_z)
         {
            prev_z = z_tex;
            col = SampleWallTex(tex, WallTexRow(z_tex, ztop), col_blend_tex, col_blend_level, slut, false);
         }
         *vmem = col;
         vmem -= 80;
         y_cur--;
         z_fp += z_step;
      }
   }
}

static void DrawWallSliceWithUpper(int x, short zbot, short ztop, int wallh,
                                   int wallpic, int tex_off, int other_pic,
                                   int yclip_top, int yclip_bot)
{
   byte base_idx, up_idx;
   boolean is_vert;
   short split_z;
   byte *save_blend = col_blend_tex;

   if(ztop <= zbot || yclip_top > yclip_bot)
      return;
   if(wallpic < 0 || wallpic >= DOORWALL || col_z_tex_double)
   {
      DrawWallSlice(x, zbot, ztop, wallh, Pages + (wallpic << 12) + tex_off, yclip_top, yclip_bot);
      return;
   }

   base_idx = (byte)((wallpic >> 1) + 1);
   is_vert = (wallpic & 1) != 0;
   up_idx = PlainWallTile(base_idx);
   if(up_idx == 0 || up_idx == base_idx)
   {
      DrawWallSlice(x, zbot, ztop, wallh, Pages + (wallpic << 12) + tex_off, yclip_top, yclip_bot);
      return;
   }

   split_z = (short)(cur_floorz + TILE_UNIT_HEIGHT);
   if(zbot >= split_z)
   {
      int up_wp = is_vert ? vertwall[up_idx] : horizwall[up_idx];
      if(save_blend != NULL && other_pic >= 0 && other_pic < DOORWALL)
      {
         byte o_up = PlainWallTile((byte)((other_pic >> 1) + 1));
         int op_hi = (other_pic & 1) ? vertwall[o_up] : horizwall[o_up];
         col_blend_tex = Pages + (op_hi << 12) + tex_off;
      }
      DrawWallSlice(x, zbot, ztop, wallh, Pages + (up_wp << 12) + tex_off, yclip_top, yclip_bot);
      col_blend_tex = save_blend;
      return;
   }

   if(ztop > split_z)
   {
      int up_wp = is_vert ? vertwall[up_idx] : horizwall[up_idx];
      /* Draw upper half first so MarkColDrawnSpan advances monotonically top-to-bottom */
      if(save_blend != NULL && other_pic >= 0 && other_pic < DOORWALL)
      {
         byte o_up = PlainWallTile((byte)((other_pic >> 1) + 1));
         int op_hi = (other_pic & 1) ? vertwall[o_up] : horizwall[o_up];
         col_blend_tex = Pages + (op_hi << 12) + tex_off;
      }
      DrawWallSlice(x, split_z, ztop, wallh, Pages + (up_wp << 12) + tex_off, yclip_top, yclip_bot);
      col_blend_tex = save_blend;
      DrawWallSlice(x, zbot, split_z, wallh, Pages + (wallpic << 12) + tex_off, yclip_top, yclip_bot);
      return;
   }

   DrawWallSlice(x, zbot, ztop, wallh, Pages + (wallpic << 12) + tex_off, yclip_top, yclip_bot);
}

static int PickArchTextureVert(int nx, int ny);
static int PickArchTextureHoriz(int nx, int ny);

static void DrawVaultSpan(int y_target, int wpic, int v0, int v1, int z0, int z1, boolean vault_dark, int fog_s)
{
   int span, y_end;
   long inv_s, z_fp, z_step, v_fp, v_step;
   byte *vmem;
   byte *tex_base;
   byte *slut = NULL;
   PROF_SCOPE(PROF_VAULT_SPAN);

   if(y_target <= col_ytop || col_ytop > col_ybot)
      return;
   if(wpic < 0)
   {
      col_ytop = (y_target <= col_ybot + 1) ? y_target : col_ybot + 1;
      return;
   }

   if(fog_s >= 0)
   {
      if(!wall_shade_built)
         BuildWallShadeLUT();
      slut = vault_dark ? dark_wall_shade_lut[fog_s] : wall_shade_lut[fog_s];
   }

   if(!fast_luts_built)
      BuildFastMathLUTs();

   span = y_target - col_ytop;
   inv_s = (span < 512) ? inv_span_lut[span] : (65536L / (long)span);
   z_step = (long)(z1 - z0) * inv_s;
   v_step = (long)(v1 - v0) * inv_s;
   z_fp = (long)z0 * 65536L + (z_step >> 1);
   if(z_step == 0L && z0 >= cur_ceilz && (z0 & 63) == 0)
      z_fp = (long)(z0 - 1) * 65536L;
   v_fp = ((long)v0 << 16) + 0x8000L;
   tex_base = Pages + (wpic << 12);

   y_end = (y_target - 1 < col_ybot) ? (y_target - 1) : col_ybot;
   vmem = vbuf + col_ytop * 80 + (pixx >> 2);
#ifdef USE_ASM
   {
      int cnt = y_end - col_ytop + 1;
      if(cnt > 0)
      {
         MarkColDrawnSpan(pixx, col_ytop, y_end);
         AsmDrawVaultSpan(vmem, cnt, z_fp, z_step, v_fp, v_step, tex_base,
                          slut ? slut : (vault_dark ? half_bright_lut : ident_lut), 1);
         col_ytop += cnt;
      }
   }
#else
   if(col_ytop <= y_end)
      MarkColDrawnSpan(pixx, col_ytop, y_end);
   while(col_ytop <= y_end)
   {
      int z_interp = (int)(z_fp >> 16);
      int v_interp = (int)(v_fp >> 16);
      int vrow = WallTexRow(z_interp, cur_ceilz);
      byte pcol = (tex_base + ((v_interp & 63) << 6))[vrow];
      if(slut)
         pcol = slut[pcol];
      else if(vault_dark)
         pcol = half_bright_lut[pcol];
      *vmem = pcol;
      vmem += 80;
      col_ytop++;
      z_fp += z_step;
      v_fp += v_step;
   }
#endif
}

static int VaultHeightOffset(int d)
{
   if(d >= 32)
      return 32;
   if(d < 0)
      d = 0;
   if(opt_vault == 2)
      return d;
   return arch_offset[d];
}

static int VaultDistToNeighbor(int tx, int ty, int ux_raw, int uy_raw, int dir)
{
   int nx = tx, ny = ty;
   int d, d_bev;
   byte bf;

   if(dir == 0)      { nx = tx - 1; d = ux_raw; }
   else if(dir == 1) { nx = tx + 1; d = 63 - ux_raw; }
   else if(dir == 2) { ny = ty - 1; d = uy_raw; }
   else              { ny = ty + 1; d = 63 - uy_raw; }

   if(opt_edge_control && nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight &&
      tileheight[nx][ny].special == CELL_BEVEL90)
   {
      bf = tilefillet[nx][ny];
      if(dir == 0)
      {
         int lx = 64 + ux_raw, ly = uy_raw;
         if((bf & FILLET_NE) && ly < 16)       { d_bev = ((lx - ly - 48) * 181) >> 8; if(d_bev > d) d = d_bev; }
         else if((bf & FILLET_SE) && ly >= 48) { d_bev = ((lx + ly - 112) * 181) >> 8; if(d_bev > d) d = d_bev; }
      }
      else if(dir == 1)
      {
         int lx = ux_raw - 64, ly = uy_raw;
         if((bf & FILLET_NW) && ly < 16)       { d_bev = ((16 - lx - ly) * 181) >> 8; if(d_bev > d) d = d_bev; }
         else if((bf & FILLET_SW) && ly >= 48) { d_bev = ((ly - lx - 48) * 181) >> 8; if(d_bev > d) d = d_bev; }
      }
      else if(dir == 2)
      {
         int lx = ux_raw, ly = 64 + uy_raw;
         if((bf & FILLET_SW) && lx < 16)       { d_bev = ((ly - lx - 48) * 181) >> 8; if(d_bev > d) d = d_bev; }
         else if((bf & FILLET_SE) && lx >= 48) { d_bev = ((lx + ly - 112) * 181) >> 8; if(d_bev > d) d = d_bev; }
      }
      else
      {
         int lx = ux_raw, ly = uy_raw - 64;
         if((bf & FILLET_NW) && lx < 16)       { d_bev = ((16 - lx - ly) * 181) >> 8; if(d_bev > d) d = d_bev; }
         else if((bf & FILLET_NE) && lx >= 48) { d_bev = ((lx - ly - 48) * 181) >> 8; if(d_bev > d) d = d_bev; }
      }
   }

   if(d < 0) d = 0;
   return d;
}

static boolean IsVaultSolidForCeil(int nx, int ny, short ref_ceilz)
{
   byte t;
   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return false;
   t = tilemap[nx][ny];
   return ((t != 0 && !(t & 0x80) && t != 64) || tileheight[nx][ny].ceilz < ref_ceilz);
}

static int VaultDistToDiagCorner(int tx, int ty, int ux_raw, int uy_raw, int diag_dir, int *out_vtex)
{
   int nx, ny, dx, dy, d;
   byte opp_corner;

   if(diag_dir == 0)      { nx = tx - 1; ny = ty - 1; dx = ux_raw;      dy = uy_raw;      opp_corner = FILLET_SE; }
   else if(diag_dir == 1) { nx = tx + 1; ny = ty - 1; dx = 63 - ux_raw; dy = uy_raw;      opp_corner = FILLET_SW; }
   else if(diag_dir == 2) { nx = tx - 1; ny = ty + 1; dx = ux_raw;      dy = 63 - uy_raw; opp_corner = FILLET_NE; }
   else                   { nx = tx + 1; ny = ty + 1; dx = 63 - ux_raw; dy = 63 - uy_raw; opp_corner = FILLET_NW; }

   if(opt_edge_control && tileheight[nx][ny].special == CELL_BEVEL90 &&
      (tilefillet[nx][ny] & opp_corner))
   {
      if(dx - dy > 16)
      {
         int ax = (dx < 0) ? -dx : dx, ay = dy + 16;
         if(ay < 0) ay = -ay;
         d = (ax < 81 && ay < 81) ? sqrt_lut[ax][ay] : (int)isqrt32((unsigned long)(dx * dx + (dy + 16) * (dy + 16)));
      }
      else if(dy - dx > 16)
      {
         int ax = dx + 16, ay = (dy < 0) ? -dy : dy;
         if(ax < 0) ax = -ax;
         d = (ax < 81 && ay < 81) ? sqrt_lut[ax][ay] : (int)isqrt32((unsigned long)((dx + 16) * (dx + 16) + dy * dy));
      }
      else
         d = ((dx + dy + 16) * 181) >> 8;
      *out_vtex = (32 + dx - dy) & 63;
   }
   else
   {
      if(opt_vault == 2)
         d = (dx > dy) ? dx : dy;
      else
      {
         int ax = (dx < 0) ? -dx : dx, ay = (dy < 0) ? -dy : dy;
         d = (ax < 81 && ay < 81) ? sqrt_lut[ax][ay] : (int)isqrt32((unsigned long)(dx * dx + dy * dy));
      }
      *out_vtex = (dx > dy) ? dy : dx;
   }

   if(d < 0) d = 0;
   return d;
}

static boolean IsWallBetweenQuarterCols(int tx, int ty, int dir, short ref_ceilz)
{
   int step, s;
   boolean found[2];

   if(!opt_edge_control)
      return false;

   for(s = 0; s < 2; s++)
   {
      int d = (s == 0) ? -1 : 1;
      found[s] = false;
      for(step = 1; step <= 8; step++)
      {
         int cx = tx + ((dir >= 2) ? step * d : 0);
         int cy = ty + ((dir < 2) ? step * d : 0);
         int wx = cx + ((dir == 0) ? -1 : (dir == 1) ? 1 : 0);
         int wy = cy + ((dir == 2) ? -1 : (dir == 3) ? 1 : 0);
         if(cx < 0 || cx >= mapwidth || cy < 0 || cy >= mapheight)
            break;
         if(tileheight[cx][cy].special == CELL_QUARTERCOL)
         {
            found[s] = true;
            break;
         }
         if(IsVaultSolidForCeil(cx, cy, ref_ceilz) || !IsVaultSolidForCeil(wx, wy, ref_ceilz))
            break;
      }
   }
   return (found[0] && found[1]);
}

static int VaultFilletDist(int tx, int ty, int ux_raw, int uy_raw)
{
   byte sp, f;
   int cx, cy, R, dx, dy, dist;
   if(!opt_edge_control)
      return 64;
   sp = tileheight[tx][ty].special;
   f = tilefillet[tx][ty];
   if(!f)
      return 64;
   if(sp == CELL_FILL90)
   {
      if((f & FILLET_NW) && ux_raw < 32 && uy_raw < 32)      { cx = 32; cy = 32; }
      else if((f & FILLET_NE) && ux_raw >= 32 && uy_raw < 32) { cx = 32; cy = 32; }
      else if((f & FILLET_SW) && ux_raw < 32 && uy_raw >= 32) { cx = 32; cy = 32; }
      else if((f & FILLET_SE) && ux_raw >= 32 && uy_raw >= 32){ cx = 32; cy = 32; }
      else return 64;
      R = 32;
   }
   else if(sp == CELL_FULL90)
   {
      if(f & FILLET_NW)      { cx = 64; cy = 64; }
      else if(f & FILLET_NE) { cx = 0;  cy = 64; }
      else if(f & FILLET_SW) { cx = 64; cy = 0;  }
      else if(f & FILLET_SE) { cx = 0;  cy = 0;  }
      else return 64;
      R = 64;
   }
   else
      return 64;
   dx = cx - ux_raw;
   dy = cy - uy_raw;
   {
      int ax = (dx < 0) ? -dx : dx, ay = (dy < 0) ? -dy : dy;
      dist = R - ((ax < 81 && ay < 81) ? (int)sqrt_lut[ax][ay] : (int)isqrt32((unsigned long)(dx * dx + dy * dy)));
   }
   return (dist < 0) ? 0 : dist;
}

static byte vault_mask_cache[MAPSIZE][MAPSIZE];
static byte vault_flags_cache[MAPSIZE][MAPSIZE];
static short vault_wpic_cache[MAPSIZE][MAPSIZE][8];
static byte vault_dark_cache[MAPSIZE][MAPSIZE];
static int vault_cache_map = -1;
static boolean vault_cache_edge = false;
static boolean vault_cache_light = false;

static void BuildVaultTileCache(void)
{
   int tx, ty;
   for(tx = 0; tx < mapwidth; tx++)
   {
      for(ty = 0; ty < mapheight; ty++)
      {
         byte mask = 0;
         byte vflags = 0;
         boolean raw_w, raw_e, raw_n, raw_s;
         boolean w_sol, e_sol, n_sol, s_sol;
         boolean nw_sol, ne_sol, sw_sol, se_sol;

         vault_dark_cache[tx][ty] = IsCellDark(tx, ty) ? 1 : 0;
         if(tilemap[tx][ty] != 0 || tileheight[tx][ty].ceilz < TILE_UNIT_HEIGHT * 2 ||
            (opt_edge_control && tileheight[tx][ty].special == CELL_QUARTERCOL))
         {
            vault_mask_cache[tx][ty] = 0;
            vault_flags_cache[tx][ty] = 0;
            continue;
         }

         if(opt_edge_control)
         {
            byte sp = tileheight[tx][ty].special;
            int dx_n, dy_n;
            if(tilefillet[tx][ty] != 0 && (sp == CELL_FILL90 || sp == CELL_FULL90))
               vflags |= 0x01;
            for(dx_n = -1; dx_n <= 1 && !(vflags & 0x02); dx_n++)
            {
               for(dy_n = -1; dy_n <= 1; dy_n++)
               {
                  int nbx = tx + dx_n, nby = ty + dy_n;
                  if((dx_n || dy_n) && nbx >= 0 && nbx < mapwidth && nby >= 0 && nby < mapheight &&
                     tileheight[nbx][nby].special == CELL_BEVEL90)
                  {
                     vflags |= 0x02;
                     break;
                  }
               }
            }
         }
         vault_flags_cache[tx][ty] = vflags;

         {
            short cell_cz = tileheight[tx][ty].ceilz;
            raw_w = IsVaultSolidForCeil(tx - 1, ty, cell_cz);
            raw_e = IsVaultSolidForCeil(tx + 1, ty, cell_cz);
            raw_n = IsVaultSolidForCeil(tx, ty - 1, cell_cz);
            raw_s = IsVaultSolidForCeil(tx, ty + 1, cell_cz);
            w_sol = raw_w && !IsWallBetweenQuarterCols(tx, ty, 0, cell_cz);
            e_sol = raw_e && !IsWallBetweenQuarterCols(tx, ty, 1, cell_cz);
            n_sol = raw_n && !IsWallBetweenQuarterCols(tx, ty, 2, cell_cz);
            s_sol = raw_s && !IsWallBetweenQuarterCols(tx, ty, 3, cell_cz);
            nw_sol = (!raw_w && !raw_n && IsVaultSolidForCeil(tx - 1, ty - 1, cell_cz));
            ne_sol = (!raw_e && !raw_n && IsVaultSolidForCeil(tx + 1, ty - 1, cell_cz));
            sw_sol = (!raw_w && !raw_s && IsVaultSolidForCeil(tx - 1, ty + 1, cell_cz));
            se_sol = (!raw_e && !raw_s && IsVaultSolidForCeil(tx + 1, ty + 1, cell_cz));
         }

         if(w_sol)  { mask |= 0x01; vault_wpic_cache[tx][ty][0] = (tilemap[tx - 1][ty] != 0 && !(tilemap[tx - 1][ty] & 0x80) && tilemap[tx - 1][ty] != 64) ? vertwall[PlainWallTile(tilemap[tx - 1][ty] & 63)] : PickArchTextureVert(tx - 1, ty); }
         if(e_sol)  { mask |= 0x02; vault_wpic_cache[tx][ty][1] = (tilemap[tx + 1][ty] != 0 && !(tilemap[tx + 1][ty] & 0x80) && tilemap[tx + 1][ty] != 64) ? vertwall[PlainWallTile(tilemap[tx + 1][ty] & 63)] : PickArchTextureVert(tx + 1, ty); }
         if(n_sol)  { mask |= 0x04; vault_wpic_cache[tx][ty][2] = (tilemap[tx][ty - 1] != 0 && !(tilemap[tx][ty - 1] & 0x80) && tilemap[tx][ty - 1] != 64) ? horizwall[PlainWallTile(tilemap[tx][ty - 1] & 63)] : PickArchTextureHoriz(tx, ty - 1); }
         if(s_sol)  { mask |= 0x08; vault_wpic_cache[tx][ty][3] = (tilemap[tx][ty + 1] != 0 && !(tilemap[tx][ty + 1] & 0x80) && tilemap[tx][ty + 1] != 64) ? horizwall[PlainWallTile(tilemap[tx][ty + 1] & 63)] : PickArchTextureHoriz(tx, ty + 1); }
         if(nw_sol) { mask |= 0x10; vault_wpic_cache[tx][ty][4] = (tilemap[tx - 1][ty - 1] != 0 && !(tilemap[tx - 1][ty - 1] & 0x80) && tilemap[tx - 1][ty - 1] != 64) ? vertwall[PlainWallTile(tilemap[tx - 1][ty - 1] & 63)] : PickArchTextureVert(tx - 1, ty - 1); }
         if(ne_sol) { mask |= 0x20; vault_wpic_cache[tx][ty][5] = (tilemap[tx + 1][ty - 1] != 0 && !(tilemap[tx + 1][ty - 1] & 0x80) && tilemap[tx + 1][ty - 1] != 64) ? vertwall[PlainWallTile(tilemap[tx + 1][ty - 1] & 63)] : PickArchTextureVert(tx + 1, ty - 1); }
         if(sw_sol) { mask |= 0x40; vault_wpic_cache[tx][ty][6] = (tilemap[tx - 1][ty + 1] != 0 && !(tilemap[tx - 1][ty + 1] & 0x80) && tilemap[tx - 1][ty + 1] != 64) ? vertwall[PlainWallTile(tilemap[tx - 1][ty + 1] & 63)] : PickArchTextureVert(tx - 1, ty + 1); }
         if(se_sol) { mask |= 0x80; vault_wpic_cache[tx][ty][7] = (tilemap[tx + 1][ty + 1] != 0 && !(tilemap[tx + 1][ty + 1] & 0x80) && tilemap[tx + 1][ty + 1] != 64) ? vertwall[PlainWallTile(tilemap[tx + 1][ty + 1] & 63)] : PickArchTextureVert(tx + 1, ty + 1); }
         vault_mask_cache[tx][ty] = mask;
      }
   }
   vault_cache_map = gamestate.episode * 10 + mapon;
   vault_cache_edge = opt_edge_control;
   vault_cache_light = opt_room_light;
}

#define VAULT_FAST_DIAG(sol, cx_e, cy_e, wp) \
   if(sol) { \
      int cdx = (cx_e), cdy = (cy_e); \
      int adx = (cdx < 0) ? -cdx : cdx, ady = (cdy < 0) ? -cdy : cdy; \
      int dd = use_lin ? ((cdx > cdy) ? cdx : cdy) \
                       : ((adx < 81 && ady < 81) ? (int)sqrt_lut[adx][ady] : (int)isqrt32((unsigned long)(cdx * cdx + cdy * cdy))); \
      if(dd < 0) dd = 0; \
      if(dd < d_min) { d_min = dd; wpic = (wp); v_tex = (cdx > cdy) ? cdy : cdx; } \
   }

static byte cv_mode = 0, cv_mask = 0, cv_dark = 0;
static boolean cv_ns = false, cv_drawing_batch = false;
static int cv_tx = 0, cv_ty = 0, cv_run_tiles = 0;
static long cv_x0 = 0, cv_y0 = 0, cv_x1 = 0, cv_y1 = 0;
static short cv_ceilz = 0, cv_wp0 = -1, cv_wp1 = -1;

static void EnsureVaultTileCache(void)
{
   if(vault_cache_map != gamestate.episode * 10 + mapon ||
      vault_cache_edge != opt_edge_control ||
      vault_cache_light != opt_room_light)
      BuildVaultTileCache();
}

typedef struct {
   boolean mergeable;
   byte side;             /* 0=vert, 1=horiz */
   signed char step_sign; /* xtilestep (side==0) or ytilestep (side==1) */
   byte hit_tile;
   short plane_coord;     /* xtile (side==0) or ytile (side==1) */
   long u_cont;           /* continuous texel coord along plane */
   int wh;
   int wallpic;
   short floorz;
   short ceilz;
   byte dark;
} sr_probe_t;

static sr_probe_t *sr_cur_probe = NULL;
static boolean sr_ray_dirty = false;

#define MAX_P2_PILLARS 128

typedef struct {
   byte tx, ty, area;
   fixed cx, cy;
} p2_pillar_t;

static p2_pillar_t p2_pillar_list[MAX_P2_PILLARS];
static int p2_pillar_cnt = 0;
static byte col_no_merge[MAXVIEWWIDTH];
static short col_no_merge_pref[MAXVIEWWIDTH];
static boolean col_no_merge_active = false;

static byte p2_vault_tile[MAPSIZE][MAPSIZE];
static boolean col_prev_p2_vault = false;
static int col_prev_p2_tx = 0, col_prev_p2_ty = 0;
static short col_prev_p2_cz = 0;
static int col_ceil_enter_wh = 32000;

static void DrawRoomVault(int tx, int ty, long x0, long y0, long x1, long y1)
{
   byte mask;
   boolean w_sol, e_sol, n_sol, s_sol;
   boolean nw_sol, ne_sol, sw_sol, se_sol;
   int steps, shift, k, d_ceil;
   long dx, dy, dist0, dist1, ddist, step_dist;
   long rx_fp, ry_fp, step_rx, step_ry, dist, prev_dist = 0;
   boolean vault_dark, use_lin, from_p2_vault;
   int prev_p2_tx = col_prev_p2_tx, prev_p2_ty = col_prev_p2_ty;
   short prev_p2_cz = col_prev_p2_cz;
   byte vflags;
   int prev_z_v = cur_ceilz, prev_z_tex = cur_ceilz - 1, prev_v_tex = 0, prev_d = 64, prev_wpic = -1;
   int z_tex_top = cur_ceilz - 1;
   boolean have_prev_y = false;
   int rv_occ_y0 = viewheight, rv_occ_y1 = -1, rv_occ_wh = 32767;

   short *wpic_arr;
   int wpic_w, wpic_e, wpic_n, wpic_s;
   int wpic_nw, wpic_ne, wpic_sw, wpic_se;
   PROF_SCOPE(PROF_ROOM_VAULT);

   if(!opt_vault)
      return;
   if(tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return;
   if(!fast_luts_built)
      BuildFastMathLUTs();
   else if(wh_lut_hn != heightnumerator)
      BuildWhLUT();
   EnsureVaultTileCache();
   if(p2_vault_tile[tx][ty])
   {
      col_prev_p2_vault = true;
      col_prev_p2_tx = tx;
      col_prev_p2_ty = ty;
      col_prev_p2_cz = cur_ceilz;
      return;
   }
   from_p2_vault = col_prev_p2_vault;
   col_prev_p2_vault = false;
   sr_ray_dirty = true;

   mask = vault_mask_cache[tx][ty];
   if(!mask)
      return;
   if(col_ytop > col_ybot || cur_ceilz < TILE_UNIT_HEIGHT * 2)
      return;

   vflags = vault_flags_cache[tx][ty];
   w_sol  = (mask & 0x01) != 0;
   e_sol  = (mask & 0x02) != 0;
   n_sol  = (mask & 0x04) != 0;
   s_sol  = (mask & 0x08) != 0;
   nw_sol = (mask & 0x10) != 0;
   ne_sol = (mask & 0x20) != 0;
   sw_sol = (mask & 0x40) != 0;
   se_sol = (mask & 0x80) != 0;

   wpic_arr = vault_wpic_cache[tx][ty];
   wpic_w = wpic_arr[0]; wpic_e = wpic_arr[1]; wpic_n = wpic_arr[2]; wpic_s = wpic_arr[3];
   wpic_nw = wpic_arr[4]; wpic_ne = wpic_arr[5]; wpic_sw = wpic_arr[6]; wpic_se = wpic_arr[7];

   vault_dark = vault_dark_cache[tx][ty] != 0;
   if(vault_dark && !wall_shade_built)
      BuildWallShadeLUT();
   sr_ray_dirty = true;

   dx = x1 - x0;
   dy = y1 - y0;
   dist0 = FixedMul(x0 - viewx, viewcos) - FixedMul(y0 - viewy, viewsin);
   dist1 = FixedMul(x1 - viewx, viewcos) - FixedMul(y1 - viewy, viewsin);
   ddist = dist1 - dist0;

   if(dist0 >= 1024 && dist1 >= 1024)
   {
      unsigned long d9_0 = (unsigned long)(dist0 >> 9);
      unsigned long d9_1 = (unsigned long)(dist1 >> 9);
      int wh0_chk = (d9_0 < 4096UL) ? wh_lut[d9_0] : (int)((heightnumerator >> 1) / (long)d9_0);
      int wh1_chk = (d9_1 < 4096UL) ? wh_lut[d9_1] : (int)((heightnumerator >> 1) / (long)d9_1);
      int min_wh = (wh0_chk < wh1_chk) ? wh0_chk : wh1_chk;
      int y_max_poss = viewheight / 2 - (int)(((long)(cur_ceilz - 32 - cur_viewz) * (long)min_wh) / 256L);
      if(y_max_poss <= col_ytop)
         return;
   }

   rx_fp = (x0 - ((long)tx << TILESHIFT)) << 6;
   ry_fp = (y0 - ((long)ty << TILESHIFT)) << 6;
   use_lin = (opt_vault == 2);
   d_ceil = use_lin ? 32 : 26;

   if(!vflags)
   {
      int ux0_raw = (int)(rx_fp >> 16);
      int uy0_raw = (int)(ry_fp >> 16);
      int ux1_raw = (int)((x1 - ((long)tx << TILESHIFT)) >> 10);
      int uy1_raw = (int)((y1 - ((long)ty << TILESHIFT)) >> 10);
      boolean need_w = (ux0_raw < 32 || ux1_raw < 32);
      boolean need_e = (ux0_raw > 31 || ux1_raw > 31);
      boolean need_n = (uy0_raw < 32 || uy1_raw < 32);
      boolean need_s = (uy0_raw > 31 || uy1_raw > 31);
      boolean flat_mid = ((mask == 0x03 && ux0_raw >= d_ceil && ux0_raw <= 63 - d_ceil &&
                           ux1_raw >= d_ceil && ux1_raw <= 63 - d_ceil) ||
                          (mask == 0x0C && uy0_raw >= d_ceil && uy0_raw <= 63 - d_ceil &&
                           uy1_raw >= d_ceil && uy1_raw <= 63 - d_ceil));
      if(flat_mid ||
         !( (w_sol && need_w) || (e_sol && need_e) || (n_sol && need_n) || (s_sol && need_s) ||
            (nw_sol && need_w && need_n) || (ne_sol && need_e && need_n) ||
            (sw_sol && need_w && need_s) || (se_sol && need_e && need_s) ))
      {
         if(dist1 >= 1024)
         {
            unsigned long d9_1 = (unsigned long)(dist1 >> 9);
            int wh1 = (d9_1 < 4096UL) ? wh_lut[d9_1] : (int)((heightnumerator >> 1) / (long)d9_1);
            int y1_scr;
            if(wh1 <= 0) wh1 = 800;
            y1_scr = viewheight / 2 - (int)(((long)(cur_ceilz - cur_viewz) * (long)wh1) / 256L);
            if(y1_scr > col_ytop)
               col_ytop = (y1_scr <= col_ybot + 1) ? y1_scr : col_ybot + 1;
         }
         return;
      }
   }

   shift = (dist0 > 524288L) ? 1 : ((dist0 > 196608L) ? 2 : ((dist0 > 65536L) ? 3 : 4));
   if(!vflags)
   {
      int ux0_raw = (int)(rx_fp >> 16);
      int uy0_raw = (int)(ry_fp >> 16);
      int ux1_raw = (int)((x1 - ((long)tx << TILESHIFT)) >> 10);
      int uy1_raw = (int)((y1 - ((long)ty << TILESHIFT)) >> 10);
      int du = (ux1_raw >= ux0_raw) ? (ux1_raw - ux0_raw) : (ux0_raw - ux1_raw);
      int dv = (uy1_raw >= uy0_raw) ? (uy1_raw - uy0_raw) : (uy0_raw - uy1_raw);
      int max_duv = (du > dv) ? du : dv;
      if(max_duv <= 2 && shift > 1) shift = 1;
      else if(max_duv <= 4 && shift > 2) shift = 2;
      else if(max_duv <= 8 && shift > 3) shift = 3;
   }
   steps = 1 << shift;
   step_rx = (dx * 64L) >> shift;
   step_ry = (dy * 64L) >> shift;
   step_dist = ddist >> shift;
   dist = dist0;

   for(k = 0; k <= steps; k++, dist += step_dist, rx_fp += step_rx, ry_fp += step_ry)
   {
      unsigned long d9;
      int wh, ux_raw, uy_raw, ux, uy, d_min, v_tex, wpic, z_v, y_v;

      if(k == steps)
      {
         dist = dist1;
         rx_fp = (x1 - ((long)tx << TILESHIFT)) * 64L;
         ry_fp = (y1 - ((long)ty << TILESHIFT)) * 64L;
      }

      if(dist < 1024)
         continue;

      d9 = (unsigned long)(dist >> 9);
      wh = (d9 < 4096UL) ? wh_lut[d9] : (int)((heightnumerator >> 1) / (long)d9);
      if(wh <= 0) wh = 800;

      ux_raw = (int)(rx_fp >> 16);
      uy_raw = (int)(ry_fp >> 16);
      ux = ux_raw; uy = uy_raw;
      if(ux < 0) ux = 0; if(ux > 63) ux = 63;
      if(uy < 0) uy = 0; if(uy > 63) uy = 63;
      d_min = 64;
      wpic = -1;
      v_tex = ux;

      if(!vflags)
      {
         if(w_sol) { int dw = (ux_raw < 0) ? 0 : ux_raw; if(dw < d_min) { d_min = dw; wpic = wpic_w; v_tex = cv_drawing_batch ? (63 - uy_raw) : (63 - uy); } }
         if(e_sol) { int de = 63 - ux_raw; if(de < 0) de = 0; if(de < d_min) { d_min = de; wpic = wpic_e; v_tex = cv_drawing_batch ? uy_raw : uy; } }
         if(n_sol) { int dn = (uy_raw < 0) ? 0 : uy_raw; if(dn < d_min) { d_min = dn; wpic = wpic_n; v_tex = cv_drawing_batch ? ux_raw : ux; } }
         if(s_sol) { int ds = 63 - uy_raw; if(ds < 0) ds = 0; if(ds < d_min) { d_min = ds; wpic = wpic_s; v_tex = cv_drawing_batch ? (63 - ux_raw) : (63 - ux); } }
         if(mask & 0xF0)
         {
            VAULT_FAST_DIAG(nw_sol, ux_raw, uy_raw, wpic_nw);
            VAULT_FAST_DIAG(ne_sol, 63 - ux_raw, uy_raw, wpic_ne);
            VAULT_FAST_DIAG(sw_sol, ux_raw, 63 - uy_raw, wpic_sw);
            VAULT_FAST_DIAG(se_sol, 63 - ux_raw, 63 - uy_raw, wpic_se);
         }
      }
      else
      {
         if(w_sol)  { int dw = VaultDistToNeighbor(tx, ty, ux_raw, uy_raw, 0); if(dw < d_min) { d_min = dw; wpic = wpic_w; v_tex = 63 - uy; } }
         if(e_sol)  { int de = VaultDistToNeighbor(tx, ty, ux_raw, uy_raw, 1); if(de < d_min) { d_min = de; wpic = wpic_e; v_tex = uy; } }
         if(n_sol)  { int dn = VaultDistToNeighbor(tx, ty, ux_raw, uy_raw, 2); if(dn < d_min) { d_min = dn; wpic = wpic_n; v_tex = ux; } }
         if(s_sol)  { int ds = VaultDistToNeighbor(tx, ty, ux_raw, uy_raw, 3); if(ds < d_min) { d_min = ds; wpic = wpic_s; v_tex = 63 - ux; } }
         if(nw_sol) { int dv, dd = VaultDistToDiagCorner(tx, ty, ux_raw, uy_raw, 0, &dv); if(dd < d_min) { d_min = dd; wpic = wpic_nw; v_tex = dv; } }
         if(ne_sol) { int dv, dd = VaultDistToDiagCorner(tx, ty, ux_raw, uy_raw, 1, &dv); if(dd < d_min) { d_min = dd; wpic = wpic_ne; v_tex = dv; } }
         if(sw_sol) { int dv, dd = VaultDistToDiagCorner(tx, ty, ux_raw, uy_raw, 2, &dv); if(dd < d_min) { d_min = dd; wpic = wpic_sw; v_tex = dv; } }
         if(se_sol) { int dv, dd = VaultDistToDiagCorner(tx, ty, ux_raw, uy_raw, 3, &dv); if(dd < d_min) { d_min = dd; wpic = wpic_se; v_tex = dv; } }
         if(vflags & 0x01) { int df = VaultFilletDist(tx, ty, ux_raw, uy_raw); if(df < d_min) d_min = df; }
      }

      {
         int z_tex, z_off_v;
         z_off_v = (d_min < d_ceil) ? VaultHeightOffset(d_min) : 32;
         z_v = (d_min < d_ceil) ? (cur_ceilz - 32 + z_off_v) : cur_ceilz;
         if(use_lin)
            z_tex = (z_v > z_tex_top) ? z_tex_top : z_v;
         else
            z_tex = (d_min <= 0) ? (cur_ceilz - 32)
                  : ((d_min >= d_ceil) ? z_tex_top : (cur_ceilz - 32 + (((z_off_v + d_min) * 31 + 29) / 58)));
         if(z_tex > z_tex_top) z_tex = z_tex_top;
         y_v = viewheight / 2 - (int)(((long)(z_v - cur_viewz) * (long)wh) / 256L);

         if(!have_prev_y)
         {
            if(z_v < cur_ceilz)
            {
               int z_cap = cur_ceilz;
               int z_cap_tex = z_tex_top;
               int y_ceil0;
               if(from_p2_vault && prev_p2_cz == cur_ceilz)
               {
                  int pux = (int)((x0 - ((long)prev_p2_tx << TILESHIFT)) >> 10);
                  int puy = (int)((y0 - ((long)prev_p2_ty << TILESHIFT)) >> 10);
                  byte pm = vault_mask_cache[prev_p2_tx][prev_p2_ty];
                  int p_dc = use_lin ? 32 : 26;
                  int pd = 64;
                  if(pux < 0) pux = 0; else if(pux > 63) pux = 63;
                  if(puy < 0) puy = 0; else if(puy > 63) puy = 63;
                  if((pm & 0x01) && pux < pd) pd = pux;
                  if((pm & 0x02) && (63 - pux) < pd) pd = 63 - pux;
                  if((pm & 0x04) && puy < pd) pd = puy;
                  if((pm & 0x08) && (63 - puy) < pd) pd = 63 - puy;
                  if(pd < p_dc)
                  {
                     int pz_off = VaultHeightOffset(pd);
                     z_cap = cur_ceilz - 32 + pz_off;
                     z_cap_tex = use_lin ? z_cap : (cur_ceilz - 32 + (((pz_off + pd) * 31 + 29) / 58));
                     if(z_cap_tex > z_tex_top) z_cap_tex = z_tex_top;
                  }
               }
               y_ceil0 = viewheight / 2 - (int)(((long)(z_cap - cur_viewz) * (long)wh) / 256L);
               if(y_ceil0 > col_ytop)
                  col_ytop = (y_ceil0 <= col_ybot + 1) ? y_ceil0 : (col_ybot + 1);
               if(y_v > col_ytop)
               {
                  int y0_b = col_ytop;
                  DrawVaultSpan(y_v, wpic, v_tex, v_tex, z_cap_tex, z_tex, vault_dark, CalcFogShadeLevel(wh));
                  if(col_ytop > y0_b)
                  {
                     if(y0_b < rv_occ_y0) rv_occ_y0 = y0_b;
                     if(col_ytop - 1 > rv_occ_y1) rv_occ_y1 = col_ytop - 1;
                     if(wh < rv_occ_wh) rv_occ_wh = wh;
                  }
               }
            }
            else if(y_v > col_ytop)
            {
               col_ytop = (y_v <= col_ybot + 1) ? y_v : (col_ybot + 1);
            }
            have_prev_y = true;
            prev_d = d_min;
            prev_z_v = z_v;
            prev_z_tex = z_tex;
            prev_v_tex = v_tex;
            prev_wpic = wpic;
            prev_dist = dist;
            if(col_ytop > col_ybot)
               break;
            continue;
         }

         if(prev_d >= d_ceil && d_min < d_ceil)
         {
            int dd_span = prev_d - d_min;
            long t_fp = (dd_span > 0 && dd_span < 512) ? ((long)(prev_d - d_ceil) * inv_span_lut[dd_span]) : 0L;
            long dist_32 = prev_dist + (((dist - prev_dist) * (t_fp >> 4)) >> 12);
            unsigned long d9_32 = (dist_32 >= 1024L) ? (unsigned long)(dist_32 >> 9) : 2UL;
            int wh_32 = (d9_32 < 4096UL) ? wh_lut[d9_32] : (int)((heightnumerator >> 1) / (long)d9_32);
            int y_32;
            if(wh_32 <= 0) wh_32 = 800;
            y_32 = viewheight / 2 - (int)(((long)(cur_ceilz - cur_viewz) * (long)wh_32) / 256L);
            if(y_32 > col_ytop)
               col_ytop = (y_32 <= col_ybot + 1) ? y_32 : (col_ybot + 1);
            if(col_ytop > col_ybot)
               break;
            if(y_v > col_ytop)
            {
               int y0_b = col_ytop;
               DrawVaultSpan(y_v, wpic, v_tex, v_tex, z_tex_top, z_tex, vault_dark, CalcFogShadeLevel(wh));
               if(col_ytop > y0_b)
               {
                  if(y0_b < rv_occ_y0) rv_occ_y0 = y0_b;
                  if(col_ytop - 1 > rv_occ_y1) rv_occ_y1 = col_ytop - 1;
                  if(wh < rv_occ_wh) rv_occ_wh = wh;
               }
               if(col_ytop > col_ybot)
                  break;
            }
         }
         else if(prev_d < d_ceil && d_min >= d_ceil)
         {
            int dd_span = d_min - prev_d;
            long t_fp = (dd_span > 0 && dd_span < 512) ? ((long)(d_ceil - prev_d) * inv_span_lut[dd_span]) : 0L;
            long dist_32 = prev_dist + (((dist - prev_dist) * (t_fp >> 4)) >> 12);
            unsigned long d9_32 = (dist_32 >= 1024L) ? (unsigned long)(dist_32 >> 9) : 2UL;
            int wh_32 = (d9_32 < 4096UL) ? wh_lut[d9_32] : (int)((heightnumerator >> 1) / (long)d9_32);
            int y_32;
            int use_wpic = (prev_wpic >= 0) ? prev_wpic : wpic;
            if(wh_32 <= 0) wh_32 = 800;
            y_32 = viewheight / 2 - (int)(((long)(cur_ceilz - cur_viewz) * (long)wh_32) / 256L);
            if(y_32 > col_ytop)
            {
               int y0_b = col_ytop;
               DrawVaultSpan(y_32, use_wpic, prev_v_tex, prev_v_tex, prev_z_tex, z_tex_top, vault_dark, CalcFogShadeLevel(wh_32));
               if(col_ytop > y0_b)
               {
                  if(y0_b < rv_occ_y0) rv_occ_y0 = y0_b;
                  if(col_ytop - 1 > rv_occ_y1) rv_occ_y1 = col_ytop - 1;
                  if(wh_32 < rv_occ_wh) rv_occ_wh = wh_32;
               }
               if(col_ytop > col_ybot)
                  break;
            }
            if(y_v > col_ytop)
               col_ytop = (y_v <= col_ybot + 1) ? y_v : (col_ybot + 1);
            if(col_ytop > col_ybot)
               break;
         }
         else if(d_min < d_ceil || prev_d < d_ceil)
         {
            if(!(d_min == 0 && prev_d == 0) && y_v > col_ytop)
            {
               int y0_b = col_ytop;
               int span_v0 = (wpic != prev_wpic) ? v_tex : prev_v_tex;
               DrawVaultSpan(y_v, wpic, span_v0, v_tex, prev_z_tex, z_tex, vault_dark, CalcFogShadeLevel(wh));
               if(col_ytop > y0_b)
               {
                  if(y0_b < rv_occ_y0) rv_occ_y0 = y0_b;
                  if(col_ytop - 1 > rv_occ_y1) rv_occ_y1 = col_ytop - 1;
                  if(wh < rv_occ_wh) rv_occ_wh = wh;
               }
               if(col_ytop > col_ybot)
                  break;
            }
         }
         else
         {
            if(y_v > col_ytop)
               col_ytop = (y_v <= col_ybot + 1) ? y_v : (col_ybot + 1);
            if(col_ytop > col_ybot)
               break;
         }

         prev_d = d_min;
         prev_z_v = z_v;
         prev_z_tex = z_tex;
         prev_v_tex = v_tex;
         prev_wpic = wpic;
         prev_dist = dist;
      }
   }
   if(rv_occ_y0 <= rv_occ_y1 && rv_occ_wh < 32767)
      PushColVaultOcc(pixx, rv_occ_wh, rv_occ_y0, rv_occ_y1 + 1);
}
#undef VAULT_FAST_DIAG

#define MAX_P2_VAULT_RUNS 1024

typedef struct {
   byte dir;
   byte area;
   byte tx0, ty0;
   byte len;
   byte dark;
   byte is_slate;
   byte miter_flags;
   short ceilz;
   short wpic;
} p2_vault_run_t;

static p2_vault_run_t p2_vault_runs[MAX_P2_VAULT_RUNS];
static int p2_vault_run_cnt = 0;
static int p2_vault_cache_map = -1;

void InvalidateVaultCaches(void)
{
   vault_cache_map = -1;
   p2_vault_cache_map = -1;
}
static int p2_vault_cache_opt = -1;
static boolean p2_vault_cache_hc = false;
static boolean p2_vault_cache_arc = false;
static boolean p2_vault_cache_edge = false;
static boolean p2_vault_cache_rlight = false;

static int FastFloorDouble(double v)
{
   int i = (int)v;
   return ((double)i > v) ? (i - 1) : i;
}

static void EnsurePass2VaultCatalog(void)
{
   int tx, ty, dir;
   int cur_map = gamestate.episode * 10 + mapon;
   EnsureVaultTileCache();
   if(p2_vault_cache_map == cur_map &&
      p2_vault_cache_opt == opt_vault &&
      p2_vault_cache_hc == opt_high_ceil &&
      p2_vault_cache_arc == opt_arc &&
      p2_vault_cache_edge == opt_edge_control &&
      p2_vault_cache_rlight == opt_room_light)
      return;

   memset(p2_vault_tile, 0, sizeof(p2_vault_tile));
   p2_vault_run_cnt = 0;
   p2_pillar_cnt = 0;

   for(tx = 0; tx < mapwidth; tx++)
   {
      for(ty = 0; ty < mapheight; ty++)
      {
         if(tilemap[tx][ty] != 0 && !(tilemap[tx][ty] & 0x80) && tilemap[tx][ty] != 64 &&
            tileheight[tx][ty].special == CELL_PILLAR && p2_pillar_cnt < MAX_P2_PILLARS)
         {
            p2_pillar_t *pl = &p2_pillar_list[p2_pillar_cnt++];
            word atile = 0;
            pl->tx = (byte)tx;
            pl->ty = (byte)ty;
            pl->cx = ((long)tx << TILESHIFT) + 0x8000L;
            pl->cy = ((long)ty << TILESHIFT) + 0x8000L;
            if(tx > 0 && tilemap[tx - 1][ty] == 0)
               atile = *(mapsegs[0] + (ty << mapshift) + (tx - 1));
            else if(tx + 1 < mapwidth && tilemap[tx + 1][ty] == 0)
               atile = *(mapsegs[0] + (ty << mapshift) + (tx + 1));
            else if(ty > 0 && tilemap[tx][ty - 1] == 0)
               atile = *(mapsegs[0] + ((ty - 1) << mapshift) + tx);
            else if(ty + 1 < mapheight && tilemap[tx][ty + 1] == 0)
               atile = *(mapsegs[0] + ((ty + 1) << mapshift) + tx);
            pl->area = (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                       ? (byte)(atile - AREATILE) : (byte)254;
         }
      }
   }

   if(opt_vault && opt_arc && opt_high_ceil)
   {
      for(tx = 0; tx < mapwidth; tx++)
      {
         for(ty = 0; ty < mapheight; ty++)
         {
            const tileheight_t *th = &tileheight[tx][ty];
            byte mask;
            if(tilemap[tx][ty] != 0 || th->special != CELL_NORMAL)
               continue;
            if(th->flags & TH_ARCH_CUTOUT)
               continue;
            if(th->ceilz < TILE_UNIT_HEIGHT * 2)
               continue;
            if(vault_flags_cache[tx][ty] != 0)
               continue;
            mask = vault_mask_cache[tx][ty];
            if((mask & 0x0F) == 0 || (mask & 0xF0) != 0)
               continue;
            p2_vault_tile[tx][ty] = 1;
         }
      }

      for(dir = 0; dir < 4; dir++)
      {
         byte bit = (byte)(1 << dir);
         byte m_start_bit = (dir < 2) ? 0x04 : 0x01;
         byte m_end_bit   = (dir < 2) ? 0x08 : 0x02;
         byte slate_val = (opt_vault == 2) ? 1 : 0;
         if(dir < 2)
         {
            for(tx = 0; tx < mapwidth; tx++)
            {
               ty = 0;
               while(ty < mapheight)
               {
                  byte mask0, dark0, area0, last_mask;
                  short cz0, wp0;
                  word atile;
                  int len = 1;
                  if(!p2_vault_tile[tx][ty] || !(vault_mask_cache[tx][ty] & bit)) { ty++; continue; }
                  mask0 = vault_mask_cache[tx][ty];
                  cz0 = tileheight[tx][ty].ceilz;
                  wp0 = vault_wpic_cache[tx][ty][dir];
                  dark0 = vault_dark_cache[tx][ty];
                  atile = *(mapsegs[0] + (ty << mapshift) + tx);
                  area0 = (atile >= AREATILE && atile < AREATILE + NUMAREAS) ? (byte)(atile - AREATILE) : (byte)254;
                  last_mask = mask0;
                  while(ty + len < mapheight && len < 8 && !(last_mask & m_end_bit))
                  {
                     int ny = ty + len;
                     byte nm, na;
                     word nat;
                     if(!p2_vault_tile[tx][ny]) break;
                     nm = vault_mask_cache[tx][ny];
                     if(!(nm & bit) || (nm & m_start_bit)) break;
                     if(tileheight[tx][ny].ceilz != cz0 || vault_wpic_cache[tx][ny][dir] != wp0 ||
                        vault_dark_cache[tx][ny] != dark0)
                        break;
                     nat = *(mapsegs[0] + (ny << mapshift) + tx);
                     na = (nat >= AREATILE && nat < AREATILE + NUMAREAS) ? (byte)(nat - AREATILE) : (byte)254;
                     if(na != area0) break;
                     last_mask = nm;
                     len++;
                  }
                  if(wp0 >= 0 && p2_vault_run_cnt < MAX_P2_VAULT_RUNS)
                  {
                     p2_vault_run_t *r = &p2_vault_runs[p2_vault_run_cnt++];
                     r->dir = (byte)dir; r->area = area0;
                     r->tx0 = (byte)tx; r->ty0 = (byte)ty; r->len = (byte)len;
                     r->dark = dark0; r->is_slate = slate_val;
                     r->miter_flags = (byte)(((mask0 & m_start_bit) ? 1 : 0) | ((last_mask & m_end_bit) ? 2 : 0));
                     r->ceilz = cz0; r->wpic = wp0;
                  }
                  else if(wp0 >= 0)
                  {
                     int k;
                     for(k = 0; k < len; k++) p2_vault_tile[tx][ty + k] = 0;
                  }
                  ty += len;
               }
            }
         }
         else
         {
            for(ty = 0; ty < mapheight; ty++)
            {
               tx = 0;
               while(tx < mapwidth)
               {
                  byte mask0, dark0, area0, last_mask;
                  short cz0, wp0;
                  word atile;
                  int len = 1;
                  if(!p2_vault_tile[tx][ty] || !(vault_mask_cache[tx][ty] & bit)) { tx++; continue; }
                  mask0 = vault_mask_cache[tx][ty];
                  cz0 = tileheight[tx][ty].ceilz;
                  wp0 = vault_wpic_cache[tx][ty][dir];
                  dark0 = vault_dark_cache[tx][ty];
                  atile = *(mapsegs[0] + (ty << mapshift) + tx);
                  area0 = (atile >= AREATILE && atile < AREATILE + NUMAREAS) ? (byte)(atile - AREATILE) : (byte)254;
                  last_mask = mask0;
                  while(tx + len < mapwidth && len < 8 && !(last_mask & m_end_bit))
                  {
                     int nx = tx + len;
                     byte nm, na;
                     word nat;
                     if(!p2_vault_tile[nx][ty]) break;
                     nm = vault_mask_cache[nx][ty];
                     if(!(nm & bit) || (nm & m_start_bit)) break;
                     if(tileheight[nx][ty].ceilz != cz0 || vault_wpic_cache[nx][ty][dir] != wp0 ||
                        vault_dark_cache[nx][ty] != dark0)
                        break;
                     nat = *(mapsegs[0] + (ty << mapshift) + nx);
                     na = (nat >= AREATILE && nat < AREATILE + NUMAREAS) ? (byte)(nat - AREATILE) : (byte)254;
                     if(na != area0) break;
                     last_mask = nm;
                     len++;
                  }
                  if(wp0 >= 0 && p2_vault_run_cnt < MAX_P2_VAULT_RUNS)
                  {
                     p2_vault_run_t *r = &p2_vault_runs[p2_vault_run_cnt++];
                     r->dir = (byte)dir; r->area = area0;
                     r->tx0 = (byte)tx; r->ty0 = (byte)ty; r->len = (byte)len;
                     r->dark = dark0; r->is_slate = slate_val;
                     r->miter_flags = (byte)(((mask0 & m_start_bit) ? 1 : 0) | ((last_mask & m_end_bit) ? 2 : 0));
                     r->ceilz = cz0; r->wpic = wp0;
                  }
                  else if(wp0 >= 0)
                  {
                     int k;
                     for(k = 0; k < len; k++) p2_vault_tile[tx + k][ty] = 0;
                  }
                  tx += len;
               }
            }
         }
      }
   }

   p2_vault_cache_map = cur_map;
   p2_vault_cache_opt = opt_vault;
   p2_vault_cache_hc = opt_high_ceil;
   p2_vault_cache_arc = opt_arc;
   p2_vault_cache_edge = opt_edge_control;
   p2_vault_cache_rlight = opt_room_light;
}

typedef struct {
   double cx, cz;
   double z, z_tex, v_tex;
} vq_vert_t;

typedef struct {
   double sx, sy;
   double wh, vw, ztw;
} vq_scr_t;

static unsigned short vq_seen[MAXVIEWWIDTH];
static unsigned short vq_seq = 0;
static double vq_yt[MAXVIEWWIDTH], vq_yb[MAXVIEWWIDTH];
static double vq_wht[MAXVIEWWIDTH], vq_whb[MAXVIEWWIDTH];
static double vq_vwt[MAXVIEWWIDTH], vq_vwb[MAXVIEWWIDTH];
static double vq_zwt[MAXVIEWWIDTH], vq_zwb[MAXVIEWWIDTH];

static void ProjectAndDrawVaultQuad(const vq_vert_t in_v[4], int wpic, boolean vault_dark, short ceilz)
{
   vq_vert_t poly[6];
   vq_scr_t scr[6];
   int nout = 0, i, x, p, min_x = viewwidth, max_x = -1;
   double z_near = 4096.0;
   double hn256 = (double)heightnumerator * 256.0;
   double d_hv = (double)(viewwidth >> 1);
   double d_cx = d_hv;
   double d_scale = (d_hv > 1.0)
                    ? ((d_hv * (double)(focallength + MINDIST) / 32768.0) * (d_hv - 0.5) / (d_hv - 1.0))
                    : (double)scale;
   double d_hy = (double)(viewheight >> 1);
   double d_vz = (double)cur_viewz;
   byte *tex_base;

   for(i = 0; i < 4; i++)
   {
      const vq_vert_t *a = &in_v[i];
      const vq_vert_t *b = &in_v[(i + 1) & 3];
      boolean a_in = (a->cz >= z_near);
      boolean b_in = (b->cz >= z_near);
      if(a_in) poly[nout++] = *a;
      if(a_in != b_in)
      {
         double t = (z_near - a->cz) / (b->cz - a->cz);
         vq_vert_t *c = &poly[nout++];
         c->cx = a->cx + t * (b->cx - a->cx);
         c->cz = z_near;
         c->z = a->z + t * (b->z - a->z);
         c->z_tex = a->z_tex + t * (b->z_tex - a->z_tex);
         c->v_tex = a->v_tex + t * (b->v_tex - a->v_tex);
      }
   }
   if(nout < 3)
      return;

   for(i = 0; i < nout; i++)
   {
      double inv_cz = 1.0 / poly[i].cz;
      double wh = hn256 * inv_cz;
      scr[i].sx = d_cx + poly[i].cx * d_scale * inv_cz;
      scr[i].sy = d_hy - ((poly[i].z - d_vz) * wh) * (1.0 / 256.0);
      scr[i].wh = wh;
      scr[i].vw = poly[i].v_tex * wh;
      scr[i].ztw = poly[i].z_tex * wh;
   }

   vq_seq++;
   if(vq_seq == 0)
   {
      memset(vq_seen, 0, sizeof(vq_seen));
      vq_seq = 1;
   }

   for(i = 0; i < nout; i++)
   {
      const vq_scr_t *a = &scr[i];
      const vq_scr_t *b = &scr[(i + 1 < nout) ? (i + 1) : 0];
      double dx, inv_dx;
      int xs, xe;
      if(a->sx > b->sx) { const vq_scr_t *tmp = a; a = b; b = tmp; }
      dx = b->sx - a->sx;
      if(dx < 1e-4) continue;
      xs = FastFloorDouble(a->sx + 0.5);
      xe = FastFloorDouble(b->sx + 0.5) - 1;
      if(xe < 0 || xs >= viewwidth || xs > xe) continue;
      if(xs < 0) xs = 0;
      if(xe >= viewwidth) xe = viewwidth - 1;
      if(xs < min_x) min_x = xs;
      if(xe > max_x) max_x = xe;
      inv_dx = 1.0 / dx;
      for(x = xs; x <= xe; x++)
      {
         double t = ((double)x + 0.5 - a->sx) * inv_dx;
         double sy = a->sy + t * (b->sy - a->sy);
         double wh = a->wh + t * (b->wh - a->wh);
         double vw = a->vw + t * (b->vw - a->vw);
         double ztw = a->ztw + t * (b->ztw - a->ztw);
         if(vq_seen[x] != vq_seq)
         {
            vq_seen[x] = vq_seq;
            vq_yt[x] = sy; vq_yb[x] = sy;
            vq_wht[x] = wh; vq_whb[x] = wh;
            vq_vwt[x] = vw; vq_vwb[x] = vw;
            vq_zwt[x] = ztw; vq_zwb[x] = ztw;
         }
         else
         {
            if(sy < vq_yt[x]) { vq_yt[x] = sy; vq_wht[x] = wh; vq_vwt[x] = vw; vq_zwt[x] = ztw; }
            if(sy > vq_yb[x]) { vq_yb[x] = sy; vq_whb[x] = wh; vq_vwb[x] = vw; vq_zwb[x] = ztw; }
         }
      }
   }

   if(min_x < p2_clip_x0) min_x = p2_clip_x0;
   if(max_x > p2_clip_x1) max_x = p2_clip_x1;
   if(min_x > max_x)
      return;

   if(vault_dark && !wall_shade_built)
      BuildWallShadeLUT();
   sr_ray_dirty = true;
   tex_base = Pages + (wpic << 12);

   for(p = 0; p < 4; p++)
   {
      int x0_p = min_x + ((p - (min_x & 3)) & 3);
      if(x0_p > max_x) continue;
      VGAMAPMASK(1 << p);
      for(x = x0_p; x <= max_x; x += 4)
      {
         int y0_raw, y1_raw, y0, y1, yc_top, yc_bot, k, scnt;
         int seg_a[8], seg_b[8];
         int wh_t, wh_b, wh_mid, wh_max, fog_s;
         double span_d, v_top, v_bot, zt_top, zt_bot;
         byte *slut;

         if(vq_seen[x] != vq_seq) continue;
         y0_raw = FastFloorDouble(vq_yt[x] + 0.5);
         y1_raw = FastFloorDouble(vq_yb[x] + 0.5) - 1;
         if(y1_raw < 0 || y0_raw >= viewheight || y0_raw > y1_raw) continue;

         wh_t = (int)vq_wht[x];
         wh_b = (int)vq_whb[x];
         wh_max = (wh_t > wh_b) ? wh_t : wh_b;
         wh_mid = (wh_t + wh_b) >> 1;
         if(wh_max + 2 < wallheight[x]) continue;

         yc_top = 0;
         yc_bot = viewheight - 1;
         if(p2_clip_y_active)
         {
            if(p2_clip_y_bot[x] < 0) continue;
            yc_bot = (int)p2_clip_y_bot[x];
         }
         else
         {
            if(col_topdoor_wh[x] > wh_mid + 2 && col_topdoor_y[x] > yc_top)
               yc_top = col_topdoor_y[x];
            if(col_botdoor_wh[x] > wh_mid + 2 && col_botdoor_y[x] - 1 < yc_bot)
               yc_bot = col_botdoor_y[x] - 1;
         }
         y0 = (y0_raw < yc_top) ? yc_top : y0_raw;
         y1 = (y1_raw > yc_bot) ? yc_bot : y1_raw;
         if(y0 > y1) continue;

         seg_a[0] = y0; seg_b[0] = y1; scnt = 1;
         if(!p2_clip_y_active)
         for(k = 0; k < (int)col_vocc_cnt[x] && scnt > 0; k++)
         {
            int oy0, oy1, si;
            if(col_vocc_wh[x][k] <= wh_mid + 2) continue;
            oy0 = (int)col_vocc_y0[x][k];
            oy1 = (int)col_vocc_y1[x][k] - 1;
            if(oy1 < y0 || oy0 > y1) continue;
            for(si = 0; si < scnt; )
            {
               int a = seg_a[si], b = seg_b[si];
               if(oy1 < a || oy0 > b) { si++; continue; }
               if(oy0 <= a && oy1 >= b)
               {
                  seg_a[si] = seg_a[scnt - 1]; seg_b[si] = seg_b[scnt - 1]; scnt--; continue;
               }
               if(oy0 <= a) { seg_a[si] = oy1 + 1; si++; }
               else if(oy1 >= b) { seg_b[si] = oy0 - 1; si++; }
               else
               {
                  seg_b[si] = oy0 - 1;
                  if(scnt < 8) { seg_a[scnt] = oy1 + 1; seg_b[scnt] = b; scnt++; }
                  si++;
               }
            }
         }
         if(scnt == 0) continue;

         fog_s = CalcFogShadeLevel(wh_mid);
         if(fog_s >= 0)
         {
            if(!wall_shade_built) BuildWallShadeLUT();
            slut = vault_dark ? dark_wall_shade_lut[fog_s] : wall_shade_lut[fog_s];
         }
         else
         {
            slut = vault_dark ? half_bright_lut : ident_lut;
         }

         v_top = (vq_wht[x] > 1e-6) ? (vq_vwt[x] / vq_wht[x]) : 0.0;
         v_bot = (vq_whb[x] > 1e-6) ? (vq_vwb[x] / vq_whb[x]) : v_top;
         zt_top = (vq_wht[x] > 1e-6) ? (vq_zwt[x] / vq_wht[x]) : (double)(ceilz - 1);
         zt_bot = (vq_whb[x] > 1e-6) ? (vq_zwb[x] / vq_whb[x]) : zt_top;
         span_d = vq_yb[x] - vq_yt[x];
         if(span_d < 1.0) span_d = 1.0;

         {
            long z_step = (long)(((zt_bot - zt_top) / span_d) * 65536.0);
            long v_step = (long)(((v_bot - v_top) / span_d) * 65536.0);
            long z_base_fp = (long)(zt_top * 65536.0);
            long v_base_fp = (long)(v_top * 65536.0);
            for(k = 0; k < scnt; k++)
            {
               int yy = seg_a[k], ye = seg_b[k];
               int cnt = ye - yy + 1;
               double off_y = ((double)yy + 0.5) - vq_yt[x];
               long z_fp = z_base_fp + (long)(off_y * (double)z_step);
               long v_fp = v_base_fp + (long)(off_y * (double)v_step);
               byte *vmem = vbuf + yy * 80 + (x >> 2);
               if(yy < col_p2_ceil_min[x])
                  col_p2_ceil_min[x] = (short)yy;
#ifdef USE_ASM
               AsmDrawVaultSpan(vmem, cnt, z_fp, z_step, v_fp, v_step, tex_base, slut, 1);
#else
               while(cnt-- > 0)
               {
                  int z_interp = (int)(z_fp >> 16);
                  int v_interp = (int)(v_fp >> 16);
                  byte pcol = (tex_base + ((v_interp & 63) << 6))[WallTexRow(z_interp, ceilz)];
                  *vmem = slut[pcol];
                  vmem += 80;
                  z_fp += z_step;
                  v_fp += v_step;
               }
#endif
            }
         }
      }
   }
}

static void RenderPass2VaultQuads(void)
{
   static const int volta_d[5]  = {  0,  3,  8, 16, 26 };
   static const int volta_z[5]  = {  0, 13, 21, 28, 32 };
   static const int volta_zt[5] = {  0,  9, 16, 24, 31 };
   static const int slate_d[3]  = {  0, 16, 32 };
   static const int slate_z[3]  = {  0, 16, 32 };
   static const int slate_zt[3] = {  0, 16, 31 };
   int i, s;

   if(p2_vault_run_cnt == 0 || !opt_vault)
      return;

   for(i = 0; i < p2_vault_run_cnt; i++)
   {
      const p2_vault_run_t *r = &p2_vault_runs[i];
      long wx = 0, wy = 0, a0, a1, mid_x, mid_y, half_len;
      fixed gx, gy, m_nx, m_ny;
      int n_strips;
      const int *d_arr, *z_arr, *zt_arr;
      int m0 = (r->miter_flags & 1) ? 1 : 0;
      int m1 = (r->miter_flags & 2) ? 1 : 0;

      if(r->area < NUMAREAS)
      {
         if(!vis_area[r->area]) continue;
      }
      else if(!IsTileVisAreaConnected(r->tx0, r->ty0))
         continue;

      if(r->dir == 0)
      {
         wx = (long)r->tx0 << TILESHIFT;
         if(viewx < wx) continue;
         a0 = (long)r->ty0 << 6; a1 = (long)(r->ty0 + r->len) << 6;
         mid_x = wx + 16384L; mid_y = ((a0 + a1) >> 1) << 10;
      }
      else if(r->dir == 1)
      {
         wx = (long)(r->tx0 + 1) << TILESHIFT;
         if(viewx > wx) continue;
         a0 = (long)r->ty0 << 6; a1 = (long)(r->ty0 + r->len) << 6;
         mid_x = wx - 16384L; mid_y = ((a0 + a1) >> 1) << 10;
      }
      else if(r->dir == 2)
      {
         wy = (long)r->ty0 << TILESHIFT;
         if(viewy < wy) continue;
         a0 = (long)r->tx0 << 6; a1 = (long)(r->tx0 + r->len) << 6;
         mid_x = ((a0 + a1) >> 1) << 10; mid_y = wy + 16384L;
      }
      else
      {
         wy = (long)(r->ty0 + 1) << TILESHIFT;
         if(viewy > wy) continue;
         a0 = (long)r->tx0 << 6; a1 = (long)(r->tx0 + r->len) << 6;
         mid_x = ((a0 + a1) >> 1) << 10; mid_y = wy - 16384L;
      }

      half_len = ((long)r->len << 15) + 32768L;
      gx = mid_x - viewx; gy = mid_y - viewy;
      m_nx = FixedMul(gx, viewcos) - FixedMul(gy, viewsin);
      if(m_nx + half_len < 4096L) continue;
      m_ny = FixedMul(gx, viewsin) + FixedMul(gy, viewcos);
      if(m_ny < 0) m_ny = -m_ny;
      if(m_ny - half_len > m_nx + half_len) continue;

      if(r->is_slate)
      {
         n_strips = 2; d_arr = slate_d; z_arr = slate_z; zt_arr = slate_zt;
      }
      else
      {
         n_strips = 4; d_arr = volta_d; z_arr = volta_z; zt_arr = volta_zt;
      }

      {
         long pad_lo, pad_hi;
         byte dbit = (byte)(1 << r->dir);
         boolean cont_lo = false, cont_hi = false;
         if(r->dir < 2)
         {
            if(r->ty0 > 0 && (vault_mask_cache[r->tx0][(int)r->ty0 - 1] & dbit))
               cont_lo = true;
            if((int)r->ty0 + (int)r->len < mapheight && (vault_mask_cache[r->tx0][(int)r->ty0 + (int)r->len] & dbit))
               cont_hi = true;
         }
         else
         {
            if(r->tx0 > 0 && (vault_mask_cache[(int)r->tx0 - 1][r->ty0] & dbit))
               cont_lo = true;
            if((int)r->tx0 + (int)r->len < mapwidth && (vault_mask_cache[(int)r->tx0 + (int)r->len][r->ty0] & dbit))
               cont_hi = true;
         }
         pad_lo = m0 ? 256L : (cont_lo ? 1536L : 128L);
         pad_hi = m1 ? 256L : (cont_hi ? 1536L : 128L);
      for(s = 0; s < n_strips; s++)
      {
         int d0 = d_arr[s], d1 = d_arr[s + 1];
         double zlo = (double)(r->ceilz - 32 + z_arr[s]);
         double zhi = (double)(r->ceilz - 32 + z_arr[s + 1]);
         double ztlo = (double)(r->ceilz - 32 + zt_arr[s]);
         double zthi = (double)(r->ceilz - 32 + zt_arr[s + 1]);
         long p0_x, p0_y, p1_x, p1_y, p2_x, p2_y, p3_x, p3_y;
         double v0, v1, v2, v3;
         vq_vert_t qv[4];
         int k;

         {
            if(r->dir == 0)
            {
               long y0_lo = a0 + (long)(m0 * d0), y1_lo = a1 - (long)(m1 * d0);
               long y0_hi = a0 + (long)(m0 * d1), y1_hi = a1 - (long)(m1 * d1);
               if(y1_lo <= y0_lo && y1_hi <= y0_hi) continue;
               p0_x = wx + ((long)d0 << 10); p0_y = (y0_lo << 10) - pad_lo; v0 = 63.998 - ((double)p0_y * (1.0 / 1024.0));
               p1_x = wx + ((long)d0 << 10); p1_y = (y1_lo << 10) + pad_hi; v1 = 63.998 - ((double)p1_y * (1.0 / 1024.0));
               p2_x = wx + ((long)d1 << 10); p2_y = (y1_hi << 10) + pad_hi; v2 = 63.998 - ((double)p2_y * (1.0 / 1024.0));
               p3_x = wx + ((long)d1 << 10); p3_y = (y0_hi << 10) - pad_lo; v3 = 63.998 - ((double)p3_y * (1.0 / 1024.0));
            }
            else if(r->dir == 1)
            {
               long y0_lo = a0 + (long)(m0 * d0), y1_lo = a1 - (long)(m1 * d0);
               long y0_hi = a0 + (long)(m0 * d1), y1_hi = a1 - (long)(m1 * d1);
               if(y1_lo <= y0_lo && y1_hi <= y0_hi) continue;
               p0_x = wx - ((long)d0 << 10); p0_y = (y0_lo << 10) - pad_lo; v0 = (double)p0_y * (1.0 / 1024.0);
               p1_x = wx - ((long)d0 << 10); p1_y = (y1_lo << 10) + pad_hi; v1 = (double)p1_y * (1.0 / 1024.0);
               p2_x = wx - ((long)d1 << 10); p2_y = (y1_hi << 10) + pad_hi; v2 = (double)p2_y * (1.0 / 1024.0);
               p3_x = wx - ((long)d1 << 10); p3_y = (y0_hi << 10) - pad_lo; v3 = (double)p3_y * (1.0 / 1024.0);
            }
            else if(r->dir == 2)
            {
               long x0_lo = a0 + (long)(m0 * d0), x1_lo = a1 - (long)(m1 * d0);
               long x0_hi = a0 + (long)(m0 * d1), x1_hi = a1 - (long)(m1 * d1);
               if(x1_lo <= x0_lo && x1_hi <= x0_hi) continue;
               p0_x = (x0_lo << 10) - pad_lo; p0_y = wy + ((long)d0 << 10); v0 = (double)p0_x * (1.0 / 1024.0);
               p1_x = (x1_lo << 10) + pad_hi; p1_y = wy + ((long)d0 << 10); v1 = (double)p1_x * (1.0 / 1024.0);
               p2_x = (x1_hi << 10) + pad_hi; p2_y = wy + ((long)d1 << 10); v2 = (double)p2_x * (1.0 / 1024.0);
               p3_x = (x0_hi << 10) - pad_lo; p3_y = wy + ((long)d1 << 10); v3 = (double)p3_x * (1.0 / 1024.0);
            }
            else
            {
               long x0_lo = a0 + (long)(m0 * d0), x1_lo = a1 - (long)(m1 * d0);
               long x0_hi = a0 + (long)(m0 * d1), x1_hi = a1 - (long)(m1 * d1);
               if(x1_lo <= x0_lo && x1_hi <= x0_hi) continue;
               p0_x = (x0_lo << 10) - pad_lo; p0_y = wy - ((long)d0 << 10); v0 = 63.998 - ((double)p0_x * (1.0 / 1024.0));
               p1_x = (x1_lo << 10) + pad_hi; p1_y = wy - ((long)d0 << 10); v1 = 63.998 - ((double)p1_x * (1.0 / 1024.0));
               p2_x = (x1_hi << 10) + pad_hi; p2_y = wy - ((long)d1 << 10); v2 = 63.998 - ((double)p2_x * (1.0 / 1024.0));
               p3_x = (x0_hi << 10) - pad_lo; p3_y = wy - ((long)d1 << 10); v3 = 63.998 - ((double)p3_x * (1.0 / 1024.0));
            }
         }

         {
            long px_a[4], py_a[4];
            double pz_a[4], pzt_a[4], pv_a[4];
            px_a[0] = p0_x; py_a[0] = p0_y; pz_a[0] = zlo; pzt_a[0] = ztlo; pv_a[0] = v0;
            px_a[1] = p1_x; py_a[1] = p1_y; pz_a[1] = zlo; pzt_a[1] = ztlo; pv_a[1] = v1;
            px_a[2] = p2_x; py_a[2] = p2_y; pz_a[2] = zhi; pzt_a[2] = zthi; pv_a[2] = v2;
            px_a[3] = p3_x; py_a[3] = p3_y; pz_a[3] = zhi; pzt_a[3] = zthi; pv_a[3] = v3;
            for(k = 0; k < 4; k++)
            {
               fixed vgx = px_a[k] - viewx;
               fixed vgy = py_a[k] - viewy;
               qv[k].cz = (double)(FixedMul(vgx, viewcos) - FixedMul(vgy, viewsin));
               qv[k].cx = (double)(FixedMul(vgx, viewsin) + FixedMul(vgy, viewcos));
               qv[k].z = pz_a[k];
               qv[k].z_tex = pzt_a[k];
               qv[k].v_tex = pv_a[k];
            }
         }
         ProjectAndDrawVaultQuad(qv, (int)r->wpic, r->dark != 0, r->ceilz);
      }
      }
   }
}

static int PickArchTextureVert(int nx, int ny)
{
   byte t;
   if(tileheight[nx][ny].special == CELL_DOOR_SWING && tileheight[nx][ny].archtex)
      return vertwall[tileheight[nx][ny].archtex];
   if(tileheight[nx][ny].archtex)
      return tileheight[nx][ny].archtex;
   if(ny > 0)
   {
      t = tilemap[nx][ny - 1];
      if(t != 0 && !(t & 0x80) && t != 64)
         return vertwall[PlainWallTile(t & 63)];
   }
   if(ny < mapheight - 1)
   {
      t = tilemap[nx][ny + 1];
      if(t != 0 && !(t & 0x80) && t != 64)
         return vertwall[PlainWallTile(t & 63)];
   }
   return vertwall[1];
}

static int PickArchTextureHoriz(int nx, int ny)
{
   byte t;
   if(tileheight[nx][ny].special == CELL_DOOR_SWING && tileheight[nx][ny].archtex)
      return horizwall[tileheight[nx][ny].archtex];
   if(tileheight[nx][ny].archtex)
      return tileheight[nx][ny].archtex;
   if(nx > 0)
   {
      t = tilemap[nx - 1][ny];
      if(t != 0 && !(t & 0x80) && t != 64)
         return horizwall[PlainWallTile(t & 63)];
   }
   if(nx < mapwidth - 1)
   {
      t = tilemap[nx + 1][ny];
      if(t != 0 && !(t & 0x80) && t != 64)
         return horizwall[PlainWallTile(t & 63)];
   }
   return horizwall[1];
}

static boolean ComputeRadialFilletAt(long cx, long cy, long R, long hitx, long hity, long *outx, long *outy);
static int CalcHeightAtPoint(long ox, long oy);

static void ElbowRadialTex(long sx, long sy, long cx, long cy, int *out_r, int *out_v, boolean *out_use_x)
{
   long dx_w = sx - cx;
   long dy_w = sy - cy;
   long sum;
   int dx64, dy64, r;

   if(dx_w < 0) dx_w = -dx_w;
   if(dy_w < 0) dy_w = -dy_w;
   dx64 = (int)((dx_w + 512L) >> 10);
   dy64 = (int)((dy_w + 512L) >> 10);
   if(dx64 > 80) dx64 = 80;
   if(dy64 > 80) dy64 = 80;
   r = sqrt_lut[dx64][dy64];
   if(r > 63) r = 63;
   sum = dx_w + dy_w;
   *out_r = r;
   *out_v = (sum > 0) ? (int)((dy_w * 63L) / sum) : 0;
   *out_use_x = (dx_w >= dy_w);
}

static boolean ComputeRadialFilletNoSqrt(long cx, long cy, long R,
                                         long x0, long y0, long x1, long y1,
                                         long *outx, long *outy)
{
   long dx1 = x1 - cx, dy1 = y1 - cy;
   __int64 r_sq = (__int64)R * R;
   __int64 d1_sq = (__int64)dx1 * dx1 + (__int64)dy1 * dy1;
   long dx0, dy0;
   __int64 d0_sq;

   if(d1_sq <= r_sq)
   {
      *outx = x1;
      *outy = y1;
      return false;
   }

   dx0 = x0 - cx;
   dy0 = y0 - cy;
   d0_sq = (__int64)dx0 * dx0 + (__int64)dy0 * dy0;
   if(d0_sq <= r_sq)
   {
      long vx = x1 - x0, vy = y1 - y0;
      long lo = 0, hi = 6, k;
      for(k = 1; k <= 6; k++)
      {
         long mx = x0 + (vx * k) / 6;
         long my = y0 + (vy * k) / 6;
         long mdx = mx - cx, mdy = my - cy;
         if((__int64)mdx * mdx + (__int64)mdy * mdy > r_sq)
         {
            lo = ((k - 1) << 16) / 6;
            hi = (k << 16) / 6;
            break;
         }
      }
      if(k > 6) { lo = 0; hi = 65536L; }
      for(k = 0; k < 5; k++)
      {
         long mid = (lo + hi) >> 1;
         long mx = x0 + (long)(((__int64)vx * mid) >> 16);
         long my = y0 + (long)(((__int64)vy * mid) >> 16);
         long mdx = mx - cx, mdy = my - cy;
         if((__int64)mdx * mdx + (__int64)mdy * mdy > r_sq)
            hi = mid;
         else
            lo = mid;
      }
      *outx = x0 + (long)(((__int64)vx * lo) >> 16);
      *outy = y0 + (long)(((__int64)vy * lo) >> 16);
      return true;
   }
   return ComputeRadialFilletAt(cx, cy, R, x1, y1, outx, outy);
}

static void DrawElbowVault(int tx, int ty, long x0, long y0, long x1, long y1)
{
   byte f = tilefillet[tx][ty];
   long cx = (long)tx << TILESHIFT;
   long cy = (long)ty << TILESHIFT;
   int wx, wy, wpic_x, wpic_y;
   long fx, fy, dx, dy, dist0, dist1, ddist, step_wx, step_wy, step_dist, cur_wx, cur_wy, dist;
   int shift, steps, k, half_vh;
   int prev_r, prev_v_tex, prev_z_v, prev_y_v;
   boolean prev_use_x;
   boolean hit_curved = false;
   boolean vault_dark = IsCellDark(tx, ty);

   if(!fast_luts_built)
      BuildFastMathLUTs();
   else if(wh_lut_hn != heightnumerator)
      BuildWhLUT();
   if(vault_dark && !wall_shade_built)
      BuildWallShadeLUT();
   sr_ray_dirty = true;

   if(f & FILLET_NW)      { cx += TILEGLOBAL; cy += TILEGLOBAL; }
   else if(f & FILLET_NE) { cy += TILEGLOBAL; }
   else if(f & FILLET_SW) { cx += TILEGLOBAL; }

   if(opt_edge_control && ComputeRadialFilletNoSqrt(cx, cy, 65536L, x0, y0, x1, y1, &fx, &fy))
   {
      x1 = fx;
      y1 = fy;
      hit_curved = true;
   }

   wx = (f & (FILLET_NW | FILLET_SW)) ? (tx - 1) : (tx + 1);
   wy = (f & (FILLET_NW | FILLET_NE)) ? (ty - 1) : (ty + 1);
   wpic_x = (wx >= 0 && wx < mapwidth && tilemap[wx][ty] != 0 && !(tilemap[wx][ty] & 0x80))
            ? vertwall[PlainWallTile(tilemap[wx][ty] & 63)] : PickArchTextureVert(wx, ty);
   wpic_y = (wy >= 0 && wy < mapheight && tilemap[tx][wy] != 0 && !(tilemap[tx][wy] & 0x80))
            ? horizwall[PlainWallTile(tilemap[tx][wy] & 63)] : PickArchTextureHoriz(tx, wy);

   dx = x1 - x0;
   dy = y1 - y0;
   dist0 = FixedMul(x0 - viewx, viewcos) - FixedMul(y0 - viewy, viewsin);
   dist1 = FixedMul(x1 - viewx, viewcos) - FixedMul(y1 - viewy, viewsin);
   ddist = dist1 - dist0;
   if(ddist < 0)
      ddist = 0;

   half_vh = viewheight >> 1;
   shift = (dist0 > 524288L) ? 1 : ((dist0 > 196608L) ? 2 : ((dist0 > 65536L) ? 3 : 4));
   steps = 1 << shift;
   step_wx = dx / steps;
   step_wy = dy / steps;
   step_dist = ddist >> shift;
   cur_wx = x0;
   cur_wy = y0;
   dist = dist0 + step_dist;

   ElbowRadialTex(x0, y0, cx, cy, &prev_r, &prev_v_tex, &prev_use_x);
   prev_z_v = cur_ceilz + arch_offset[prev_r];
   prev_y_v = -20000;
   if(dist0 >= 1024L)
   {
      unsigned long d9 = (unsigned long)(dist0 >> 9);
      int wh0 = (d9 < 4096UL) ? wh_lut[d9] : (int)((heightnumerator >> 1) / (long)d9);
      if(wh0 <= 0) wh0 = 800;
      prev_y_v = half_vh - (int)(((long)(prev_z_v - cur_viewz) * (long)wh0) / 256L);
   }

   for(k = 1; k <= steps; k++, dist += step_dist)
   {
      unsigned long d9;
      int wh, r, v_tex, z_v, y_v, y_end, wpic;
      boolean use_x;
      long sx, sy, sdist;
      byte *vmem;

      cur_wx += step_wx;
      cur_wy += step_wy;
      sx = (k == steps) ? x1 : cur_wx;
      sy = (k == steps) ? y1 : cur_wy;
      sdist = (k == steps) ? dist1 : dist;

      ElbowRadialTex(sx, sy, cx, cy, &r, &v_tex, &use_x);
      if(k == steps && hit_curved)
         r = 63;
      z_v = cur_ceilz + arch_offset[r];

      if(sdist < 1024L)
      {
         prev_r = r;
         prev_v_tex = v_tex;
         prev_z_v = z_v;
         continue;
      }

      if(k == steps && hit_curved)
         wh = CalcHeightAtPoint(x1, y1);
      else
      {
         d9 = (unsigned long)(sdist >> 9);
         wh = (d9 < 4096UL) ? wh_lut[d9] : (int)((heightnumerator >> 1) / (long)d9);
         if(wh <= 0) wh = 800;
      }
      y_v = half_vh - (int)(((long)(z_v - cur_viewz) * (long)wh) / 256L);

      if(y_v > col_ytop)
      {
         int span = y_v - col_ytop;
         int p_zv = prev_z_v;
         int p_vt = prev_v_tex;
         long inv_s, z_step, v_step, z_fp, v_fp;
         int fog_s = CalcFogShadeLevel(wh);
         byte *slut = NULL;
         byte *tex_base;
         if(prev_y_v < col_ytop && prev_y_v > -10000)
         {
            int full_s = y_v - prev_y_v;
            if(full_s > span && full_s > 0)
            {
               long adj = (long)(col_ytop - prev_y_v);
               p_zv += (int)(((long)(z_v - prev_z_v) * adj) / (long)full_s);
               p_vt += (int)(((long)(v_tex - prev_v_tex) * adj) / (long)full_s);
            }
         }
         inv_s = (span < 512) ? inv_span_lut[span] : (65536L / (long)span);
         z_step = (long)(z_v - p_zv) * inv_s;
         v_step = (long)(v_tex - p_vt) * inv_s;
         z_fp = ((long)p_zv << 16) + 0x8000L;
         v_fp = ((long)p_vt << 16) + 0x8000L;
         if(fog_s >= 0)
         {
            if(!wall_shade_built)
               BuildWallShadeLUT();
            slut = vault_dark ? dark_wall_shade_lut[fog_s] : wall_shade_lut[fog_s];
         }
         wpic = use_x ? wpic_x : wpic_y;
         y_end = (y_v - 1 < col_ybot) ? (y_v - 1) : col_ybot;
         vmem = vbuf + col_ytop * 80 + (pixx >> 2);
         tex_base = Pages + (wpic << 12);
#ifdef USE_ASM
         {
            int cnt = y_end - col_ytop + 1;
            if(cnt > 0)
            {
               int mode = (r >= 32) ? 1 : 2;
               MarkColDrawnSpan(pixx, col_ytop, y_end);
               AsmDrawVaultSpan(vmem, cnt, z_fp, z_step, v_fp, v_step, tex_base,
                                slut ? slut : (vault_dark ? half_bright_lut : ident_lut), mode);
               col_ytop += cnt;
            }
         }
#else
         if(col_ytop <= y_end)
            MarkColDrawnSpan(pixx, col_ytop, y_end);
         while(col_ytop <= y_end)
         {
            int z_interp = (int)(z_fp >> 16);
            int v_interp = (int)(v_fp >> 16);
            int v_col = (r < 32) ? (63 - (v_interp & 63)) : (v_interp & 63);
            byte pcol = (tex_base + (v_col << 6))[WallTexRow(z_interp, TILE_UNIT_HEIGHT * 2)];
            if(slut)
               pcol = slut[pcol];
            else if(vault_dark)
               pcol = half_bright_lut[pcol];
            *vmem = pcol;
            vmem += 80;
            col_ytop++;
            z_fp += z_step;
            v_fp += v_step;
         }
#endif
         if(col_ytop > col_ybot)
            break;
      }

      prev_r = r;
      prev_v_tex = v_tex;
      prev_z_v = z_v;
      prev_y_v = y_v;
   }
}

static void DrawArchVault(int tx, int ty, long x0, long y0, long x1, long y1);

static void FlushCorrVaultRun(void)
{
   byte mode;
   if(!cv_active)
      return;
   cv_active = false;
   mode = cv_mode;
   cv_mode = 0;
   if(col_ytop <= col_ybot)
   {
      short sv_ceil = cur_ceilz;
      cur_ceilz = cv_ceilz;
      cv_drawing_batch = (cv_run_tiles > 1);
      if(mode == 1)
         DrawArchVault(cv_tx, cv_ty, cv_x0, cv_y0, cv_x1, cv_y1);
      else if(mode == 2 && cv_ceilz >= TILE_UNIT_HEIGHT * 2)
         DrawRoomVault(cv_tx, cv_ty, cv_x0, cv_y0, cv_x1, cv_y1);
      cv_drawing_batch = false;
      cur_ceilz = sv_ceil;
   }
   cv_run_tiles = 0;
}

static void DrawArchVault(int tx, int ty, long x0, long y0, long x1, long y1)
{
   boolean ns_corridor, ew_corridor;
   int wallpic_a, wallpic_b;
   int steps = 24;
   int k;
   long dx, dy;
   PROF_SCOPE(PROF_ARCH_VAULT);

   if(cv_active)
      FlushCorrVaultRun();

   if(!opt_arc || !opt_high_ceil)
      return;
   if(tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return;
   if(!(tileheight[tx][ty].flags & TH_ARCH_CUTOUT))
   {
      if(tileheight[tx][ty].ceilz >= TILE_UNIT_HEIGHT * 2)
         DrawRoomVault(tx, ty, x0, y0, x1, y1);
      return;
   }
   sr_ray_dirty = true;
   if(col_ytop > col_ybot)
      return;
   if(tileheight[tx][ty].special == CELL_FULL90 && tilefillet[tx][ty])
   {
      DrawElbowVault(tx, ty, x0, y0, x1, y1);
      return;
   }

   ns_corridor = (tx > 0 && tx < mapwidth - 1 &&
                  tilemap[tx - 1][ty] != 0 && !(tilemap[tx - 1][ty] & 0x80) && tilemap[tx - 1][ty] != 64 &&
                  tilemap[tx + 1][ty] != 0 && !(tilemap[tx + 1][ty] & 0x80) && tilemap[tx + 1][ty] != 64);
   ew_corridor = (ty > 0 && ty < mapheight - 1 &&
                  tilemap[tx][ty - 1] != 0 && !(tilemap[tx][ty - 1] & 0x80) && tilemap[tx][ty - 1] != 64 &&
                  tilemap[tx][ty + 1] != 0 && !(tilemap[tx][ty + 1] & 0x80) && tilemap[tx][ty + 1] != 64);

   if(!ns_corridor && !ew_corridor)
      return;

   if(ns_corridor)
   {
      wallpic_a = vertwall[PlainWallTile(tilemap[tx - 1][ty] & 63)];
      wallpic_b = vertwall[PlainWallTile(tilemap[tx + 1][ty] & 63)];
   }
   else
   {
      wallpic_a = horizwall[PlainWallTile(tilemap[tx][ty - 1] & 63)];
      wallpic_b = horizwall[PlainWallTile(tilemap[tx][ty + 1] & 63)];
   }
   if(tileheight[tx][ty].special == CELL_DOOR_SWING)
   {
      if(tileheight[tx][ty].archtex)
         wallpic_a = wallpic_b = ns_corridor ? vertwall[tileheight[tx][ty].archtex] : horizwall[tileheight[tx][ty].archtex];
      else
      {
         word atile = MAPSPOT(tx, ty, 0);
         if(atile >= AREATILE && atile < AREATILE + NUMAREAS)
            wallpic_a = wallpic_b = area_floor_tex[atile - AREATILE];
      }
   }
   else if(tilemap[tx][ty] & 0x80)
   {
      wallpic_a = wallpic_b = ns_corridor ? (DOORWALL + 3) : (DOORWALL + 2);
   }

   dx = x1 - x0;
   dy = y1 - y0;

   {
      boolean vault_dark = IsCellDark(tx, ty);
      long dist0 = FixedMul(x0 - viewx, viewcos) - FixedMul(y0 - viewy, viewsin);
      long dist1 = FixedMul(x1 - viewx, viewcos) - FixedMul(y1 - viewy, viewsin);
      long ddist = dist1 - dist0;
      long rx0 = (x0 - ((long)tx << TILESHIFT)) * 64L;
      long ry0 = (y0 - ((long)ty << TILESHIFT)) * 64L;
      long rx1 = (x1 - ((long)tx << TILESHIFT)) * 64L;
      long ry1 = (y1 - ((long)ty << TILESHIFT)) * 64L;
      long u_fp = ns_corridor ? rx0 : ry0;
      long v_fp = ns_corridor ? ry0 : rx0;
      long u1_fp = ns_corridor ? rx1 : ry1;
      long v1_fp = ns_corridor ? ry1 : rx1;
      int shift = (dist0 > 524288L) ? 1 : ((dist0 > 196608L) ? 2 : ((dist0 > 65536L) ? 3 : 4));
      long step_u, step_v, step_dist, dist;
      int prev_z_v, prev_v_tex, prev_u;
      if(cv_drawing_batch && dist0 <= 196608L && shift < 3)
         shift = 3;
      else if(!cv_drawing_batch)
      {
         int du = (int)(u1_fp >> 16) - (int)(u_fp >> 16);
         if(du < 0) du = -du;
         if(du <= 2 && shift > 2) shift = 2;
         else if(du <= 6 && shift > 3) shift = 3;
      }
      step_u = ((ns_corridor ? dx : dy) * 64L) >> shift;
      step_v = ((ns_corridor ? dy : dx) * 64L) >> shift;
      step_dist = ddist >> shift;
      dist = dist0 + step_dist;
      if(vault_dark && !wall_shade_built)
         BuildWallShadeLUT();
      prev_u = (int)(u_fp >> 16);
      if(prev_u < 0) prev_u = 0; else if(prev_u > 63) prev_u = 63;
      prev_v_tex = (int)(v_fp >> 16);
      if(!cv_drawing_batch)
      {
         if(prev_v_tex < 0) prev_v_tex = 0; else if(prev_v_tex > 63) prev_v_tex = 63;
      }
      prev_z_v = cur_ceilz + arch_offset[prev_u];

      steps = 1 << shift;
      if(!fast_luts_built)
         BuildFastMathLUTs();
      else if(wh_lut_hn != heightnumerator)
         BuildWhLUT();

      if(opt_vault == 1)
      {
         int u0_i = (int)(u_fp >> 16);
         int u1_i = (int)(u1_fp >> 16);
         int v0_i = (int)(v_fp >> 16);
         int v1_i = (int)(v1_fp >> 16);
         int du_i = u1_i - u0_i;
         int dv_i = v1_i - v0_i;
         int k0 = 0, k1 = 32, kstep;
         if(u0_i < 0) u0_i = 0; else if(u0_i > 63) u0_i = 63;
         if(u1_i < 0) u1_i = 0; else if(u1_i > 63) u1_i = 63;
         if(!cv_drawing_batch)
         {
            if(v0_i < 0) v0_i = 0; else if(v0_i > 63) v0_i = 63;
            if(v1_i < 0) v1_i = 0; else if(v1_i > 63) v1_i = 63;
            dv_i = v1_i - v0_i;
         }
         while(k0 < 32 && vault_lut_u[k0 + 1] <= u0_i) k0++;
         while(k1 > 0 && vault_lut_u[k1 - 1] >= u1_i) k1--;
         kstep = (u1_i >= u0_i) ? 1 : -1;
         prev_u = u0_i;
         prev_v_tex = v0_i;
         prev_z_v = cur_ceilz + arch_offset[u0_i];
         if(du_i == 0 || (du_i > -2 && du_i < 2))
         {
            int u = u1_i;
            int v_tex = v1_i;
            int z_v = cur_ceilz + arch_offset[u];
            if(dist1 >= 1024)
            {
               unsigned long d9 = (unsigned long)(dist1 >> 9);
               int wh = (d9 < 4096UL) ? wh_lut[d9] : (int)((heightnumerator >> 1) / (long)d9);
               int y_v;
               if(wh <= 0) wh = 800;
               y_v = viewheight / 2 - (int)(((long)(z_v - cur_viewz) * (long)wh) / 256L);
               if(y_v > col_ytop)
               {
                  int span = y_v - col_ytop;
                  long inv_s = (span < 512) ? inv_span_lut[span] : (65536L / (long)span);
                  long z_step = (long)(z_v - prev_z_v) * inv_s;
                  long v_step = (long)(v_tex - prev_v_tex) * inv_s;
                  long z_fp_s = ((long)prev_z_v << 16) + 0x8000L;
                  long v_fp_s = ((long)prev_v_tex << 16) + 0x8000L;
                  int fog_s = CalcFogShadeLevel(wh);
                  byte *slut = NULL;
                  int y_end = (y_v - 1 < col_ybot) ? (y_v - 1) : col_ybot;
                  byte *vmem = vbuf + col_ytop * 80 + (pixx >> 2);
                  int wpic = (u < 32) ? wallpic_a : wallpic_b;
                  byte *tex_base = Pages + (wpic << 12);
                  if(fog_s >= 0)
                  {
                     if(!wall_shade_built) BuildWallShadeLUT();
                     slut = vault_dark ? dark_wall_shade_lut[fog_s] : wall_shade_lut[fog_s];
                  }
#ifdef USE_ASM
                  {
                     int cnt = y_end - col_ytop + 1;
                     if(cnt > 0)
                     {
                        int mode = ((ns_corridor && u < 32) || (!ns_corridor && u >= 32)) ? 2 : 1;
                        MarkColDrawnSpan(pixx, col_ytop, y_end);
                        AsmDrawVaultSpan(vmem, cnt, z_fp_s, z_step, v_fp_s, v_step, tex_base,
                                         slut ? slut : (vault_dark ? half_bright_lut : ident_lut), mode);
                     }
                  }
#else
                  {
                     int yy;
                     for(yy = col_ytop; yy <= y_end; yy++, vmem += 80)
                     {
                        int z_tex = (int)(z_fp_s >> 16);
                        int vc = (int)(v_fp_s >> 16) & 63;
                        int tx_row;
                        byte pix;
                        if(z_tex < cur_ceilz) z_tex = cur_ceilz;
                        else if(z_tex >= cur_ceilz + 32) z_tex = cur_ceilz + 31;
                        tx_row = z_tex & 63;
                        if((ns_corridor && u < 32) || (!ns_corridor && u >= 32))
                           tx_row = 63 - tx_row;
                        pix = tex_base[(vc << 6) + tx_row];
                        if(slut) pix = slut[pix];
                        *vmem = pix;
                        z_fp_s += z_step;
                        v_fp_s += v_step;
                     }
                     if(y_end >= col_ytop) MarkColDrawnSpan(pixx, col_ytop, y_end);
                  }
#endif
                  col_ytop = y_v;
               }
            }
         }
         else
         {
            int k_cur = (kstep > 0) ? (k0 + 1) : k0;
            int k_lim = k1;
            if(kstep < 0 && vault_lut_u[k_cur] == u0_i) k_cur--;
            for(; (kstep > 0) ? (k_cur <= k_lim + 1) : (k_cur >= k_lim - 1); k_cur += kstep)
            {
               boolean is_end = (kstep > 0) ? (k_cur > k_lim) : (k_cur < k_lim);
               int u = is_end ? u1_i : (int)vault_lut_u[k_cur];
               int z_v = cur_ceilz + (is_end ? arch_offset[u] : (int)vault_lut_z[k_cur]);
               long rel = (long)(u - u0_i);
               long sdist = is_end ? dist1 : (dist0 + (rel * ddist) / du_i);
               int v_tex = is_end ? v1_i : (v0_i + (int)((rel * dv_i) / du_i));
               unsigned long d9;
               int wh, y_v, y_end, wpic;
               byte *vmem;

               if(!is_end && ((kstep > 0) ? (u <= prev_u) : (u >= prev_u))) continue;
               if(col_ytop > col_ybot) break;
               if(sdist < 1024)
               {
                  prev_u = u;
                  prev_v_tex = v_tex;
                  prev_z_v = z_v;
                  continue;
               }
               d9 = (unsigned long)(sdist >> 9);
               wh = (d9 < 4096UL) ? wh_lut[d9] : (int)((heightnumerator >> 1) / (long)d9);
               if(wh <= 0) wh = 800;
               y_v = viewheight / 2 - (int)(((long)(z_v - cur_viewz) * (long)wh) / 256L);
               if(y_v > col_ytop)
               {
                  int span = y_v - col_ytop;
                  long inv_s = (span < 512) ? inv_span_lut[span] : (65536L / (long)span);
                  long z_step = (long)(z_v - prev_z_v) * inv_s;
                  long v_step = (long)(v_tex - prev_v_tex) * inv_s;
                  long z_fp_s = ((long)prev_z_v << 16) + 0x8000L;
                  long v_fp_s = ((long)prev_v_tex << 16) + 0x8000L;
                  int fog_s = CalcFogShadeLevel(wh);
                  byte *slut = NULL;
                  byte *tex_base;
                  if(fog_s >= 0)
                  {
                     if(!wall_shade_built) BuildWallShadeLUT();
                     slut = vault_dark ? dark_wall_shade_lut[fog_s] : wall_shade_lut[fog_s];
                  }
                  wpic = (u < 32) ? wallpic_a : wallpic_b;
                  y_end = (y_v - 1 < col_ybot) ? (y_v - 1) : col_ybot;
                  vmem = vbuf + col_ytop * 80 + (pixx >> 2);
                  tex_base = Pages + (wpic << 12);
#ifdef USE_ASM
                  {
                     int cnt = y_end - col_ytop + 1;
                     if(cnt > 0)
                     {
                        int mode = ((ns_corridor && u < 32) || (!ns_corridor && u >= 32)) ? 2 : 1;
                        MarkColDrawnSpan(pixx, col_ytop, y_end);
                        AsmDrawVaultSpan(vmem, cnt, z_fp_s, z_step, v_fp_s, v_step, tex_base,
                                         slut ? slut : (vault_dark ? half_bright_lut : ident_lut), mode);
                     }
                  }
#else
                  {
                     int yy;
                     for(yy = col_ytop; yy <= y_end; yy++, vmem += 80)
                     {
                        int z_tex = (int)(z_fp_s >> 16);
                        int vc = (int)(v_fp_s >> 16) & 63;
                        int tx_row;
                        byte pix;
                        if(z_tex < cur_ceilz) z_tex = cur_ceilz;
                        else if(z_tex >= cur_ceilz + 32) z_tex = cur_ceilz + 31;
                        tx_row = z_tex & 63;
                        if((ns_corridor && u < 32) || (!ns_corridor && u >= 32))
                           tx_row = 63 - tx_row;
                        pix = tex_base[(vc << 6) + tx_row];
                        if(slut) pix = slut[pix];
                        *vmem = pix;
                        z_fp_s += z_step;
                        v_fp_s += v_step;
                     }
                     if(y_end >= col_ytop) MarkColDrawnSpan(pixx, col_ytop, y_end);
                  }
#endif
                  col_ytop = y_v;
                  if(col_ytop > col_ybot) break;
               }
               prev_u = u;
               prev_v_tex = v_tex;
               prev_z_v = z_v;
               if(is_end) break;
            }
         }
         return;
      }

      for(k = 1; k <= steps; k++, dist += step_dist)
      {
         unsigned long d9;
         int wh, u, v_tex, z_v, y_v, y_end, wpic;
         byte *vmem;

         if(k == steps)
         {
            dist = dist1;
            u_fp = u1_fp;
            v_fp = v1_fp;
         }
         else
         {
            u_fp += step_u;
            v_fp += step_v;
         }
         if(dist < 1024)
            continue;

         d9 = (unsigned long)(dist >> 9);
         wh = (d9 < 4096UL) ? wh_lut[d9] : (int)((heightnumerator >> 1) / (long)d9);
         if(wh <= 0) wh = 800;

         u = (int)(u_fp >> 16);
         if(u < 0) u = 0; else if(u > 63) u = 63;
         v_tex = (int)(v_fp >> 16);
         if(!cv_drawing_batch)
         {
            if(v_tex < 0) v_tex = 0; else if(v_tex > 63) v_tex = 63;
         }

         z_v = cur_ceilz + arch_offset[u];
         y_v = viewheight / 2 - (int)(((long)(z_v - cur_viewz) * (long)wh) / 256L);

         if(y_v > col_ytop)
         {
            int span = y_v - col_ytop;
            long inv_s = (span < 512) ? inv_span_lut[span] : (65536L / (long)span);
            long z_step = (long)(z_v - prev_z_v) * inv_s;
            long v_step = (long)(v_tex - prev_v_tex) * inv_s;
            long z_fp = ((long)prev_z_v << 16) + 0x8000L;
            long v_fp = ((long)prev_v_tex << 16) + 0x8000L;
            int fog_s = CalcFogShadeLevel(wh);
            byte *slut = NULL;
            if(fog_s >= 0)
            {
               if(!wall_shade_built)
                  BuildWallShadeLUT();
               slut = vault_dark ? dark_wall_shade_lut[fog_s] : wall_shade_lut[fog_s];
            }
            wpic = (u < 32) ? wallpic_a : wallpic_b;
            y_end = (y_v - 1 < col_ybot) ? (y_v - 1) : col_ybot;
            vmem = vbuf + col_ytop * 80 + (pixx >> 2);
            {
               byte *tex_base = Pages + (wpic << 12);
#ifdef USE_ASM
               int cnt = y_end - col_ytop + 1;
               if(cnt > 0)
               {
                  int mode = ((ns_corridor && u < 32) || (!ns_corridor && u >= 32)) ? 2 : 1;
                  MarkColDrawnSpan(pixx, col_ytop, y_end);
                  AsmDrawVaultSpan(vmem, cnt, z_fp, z_step, v_fp, v_step, tex_base,
                                   slut ? slut : (vault_dark ? half_bright_lut : ident_lut), mode);
                  col_ytop += cnt;
               }
#else
               if(col_ytop <= y_end)
                  MarkColDrawnSpan(pixx, col_ytop, y_end);
               while(col_ytop <= y_end)
               {
                  int z_interp = (int)(z_fp >> 16);
                  int v_interp = (int)(v_fp >> 16);
                  int v_col = ((ns_corridor && u < 32) || (!ns_corridor && u >= 32))
                              ? (63 - (v_interp & 63)) : (v_interp & 63);
                  byte pcol = (tex_base + (v_col << 6))[WallTexRow(z_interp, TILE_UNIT_HEIGHT * 2)];
                  if(slut)
                     pcol = slut[pcol];
                  else if(vault_dark)
                     pcol = half_bright_lut[pcol];
                  *vmem = pcol;
                  vmem += 80;
                  col_ytop++;
                  z_fp += z_step;
                  v_fp += v_step;
               }
#endif
            }
            if(col_ytop > col_ybot)
               break;
         }

         prev_z_v = z_v;
         prev_v_tex = v_tex;
      }
   }
}

static void DrawOpenTileArchVault(int tx, int ty, long x0, long y0, long x1, long y1)
{
   if(!opt_arc || !opt_high_ceil || col_ytop > col_ybot ||
      tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
   {
      if(cv_active) FlushCorrVaultRun();
      return;
   }
   if(tilemap[tx][ty] == 0 && tileheight[tx][ty].special == CELL_NORMAL)
   {
      if(tileheight[tx][ty].flags & TH_ARCH_CUTOUT)
      {
         boolean ns_corridor = (tx > 0 && tx < mapwidth - 1 &&
                                tilemap[tx - 1][ty] != 0 && !(tilemap[tx - 1][ty] & 0x80) && tilemap[tx - 1][ty] != 64 &&
                                tilemap[tx + 1][ty] != 0 && !(tilemap[tx + 1][ty] & 0x80) && tilemap[tx + 1][ty] != 64);
         boolean ew_corridor = (ty > 0 && ty < mapheight - 1 &&
                                tilemap[tx][ty - 1] != 0 && !(tilemap[tx][ty - 1] & 0x80) && tilemap[tx][ty - 1] != 64 &&
                                tilemap[tx][ty + 1] != 0 && !(tilemap[tx][ty + 1] & 0x80) && tilemap[tx][ty + 1] != 64);
         if(ns_corridor != ew_corridor)
         {
            short wp0 = ns_corridor ? (short)vertwall[PlainWallTile(tilemap[tx - 1][ty] & 63)]
                                    : (short)horizwall[PlainWallTile(tilemap[tx][ty - 1] & 63)];
            short wp1 = ns_corridor ? (short)vertwall[PlainWallTile(tilemap[tx + 1][ty] & 63)]
                                    : (short)horizwall[PlainWallTile(tilemap[tx][ty + 1] & 63)];
            byte dark = IsCellDark(tx, ty) ? 1 : 0;
            if(cv_active && cv_mode == 1 && x0 == cv_x1 && y0 == cv_y1 && cv_run_tiles < 4 &&
               ns_corridor == cv_ns && cur_ceilz == cv_ceilz &&
               wp0 == cv_wp0 && wp1 == cv_wp1 && dark == cv_dark &&
               ((ns_corridor && tx == cv_tx) || (!ns_corridor && ty == cv_ty)))
            {
               cv_x1 = x1;
               cv_y1 = y1;
               cv_run_tiles++;
               return;
            }
            if(cv_active)
               FlushCorrVaultRun();
            if(col_ytop > col_ybot)
               return;
            cv_active = true;
            cv_mode = 1;
            cv_tx = tx;
            cv_ty = ty;
            cv_x0 = x0;
            cv_y0 = y0;
            cv_x1 = x1;
            cv_y1 = y1;
            cv_ns = ns_corridor;
            cv_mask = 0;
            cv_ceilz = cur_ceilz;
            cv_wp0 = wp0;
            cv_wp1 = wp1;
            cv_dark = dark;
            cv_run_tiles = 1;
            return;
         }
      }
      else if(opt_vault && tileheight[tx][ty].ceilz >= TILE_UNIT_HEIGHT * 2)
      {
         byte m;
         EnsureVaultTileCache();
         if(p2_vault_tile[tx][ty])
         {
            if(cv_active) FlushCorrVaultRun();
            col_prev_p2_vault = true;
            col_prev_p2_tx = tx;
            col_prev_p2_ty = ty;
            col_prev_p2_cz = cur_ceilz;
            return;
         }
         if(!vault_flags_cache[tx][ty] && ((m = vault_mask_cache[tx][ty]) == 0x03 || m == 0x0C))
         {
            short wp0 = (m == 0x03) ? vault_wpic_cache[tx][ty][0] : vault_wpic_cache[tx][ty][2];
            short wp1 = (m == 0x03) ? vault_wpic_cache[tx][ty][1] : vault_wpic_cache[tx][ty][3];
            byte dark = vault_dark_cache[tx][ty];
            if(cv_active && cv_mode == 2 && x0 == cv_x1 && y0 == cv_y1 && cv_run_tiles < 4 &&
               m == cv_mask && tileheight[tx][ty].ceilz == cv_ceilz &&
               wp0 == cv_wp0 && wp1 == cv_wp1 && dark == cv_dark &&
               ((m == 0x03 && tx == cv_tx) || (m == 0x0C && ty == cv_ty)))
            {
               cv_x1 = x1;
               cv_y1 = y1;
               cv_run_tiles++;
               return;
            }
            if(cv_active)
               FlushCorrVaultRun();
            if(col_ytop > col_ybot)
               return;
            cv_active = true;
            cv_mode = 2;
            cv_tx = tx;
            cv_ty = ty;
            cv_x0 = x0;
            cv_y0 = y0;
            cv_x1 = x1;
            cv_y1 = y1;
            cv_ns = false;
            cv_mask = m;
            cv_ceilz = tileheight[tx][ty].ceilz;
            cv_wp0 = wp0;
            cv_wp1 = wp1;
            cv_dark = dark;
            cv_run_tiles = 1;
            return;
         }
      }
   }
   DrawArchVault(tx, ty, x0, y0, x1, y1);
}

static void CheckHeightTransitionVert(int nx, int ny, int prev_x, int prev_y)
{
   short next_floorz, next_ceilz, cut_z;
   long old_xint;
   int wallh, y_bound, wallpic, texture, u;
   byte *tex;
   PROF_SCOPE(PROF_HT_VERT);

   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return;

   next_floorz = tileheight[nx][ny].floorz;
   next_ceilz = opt_high_ceil ? tileheight[nx][ny].ceilz : TILE_UNIT_HEIGHT;

   if(next_ceilz != cur_ceilz || next_floorz != cur_floorz)
   {
      sr_ray_dirty = true;
      if(cv_active)
         FlushCorrVaultRun();
      col_prev_p2_vault = false;
      old_xint = xintercept;
      xintercept = (xtilestep == -1) ? ((nx + 1) << TILESHIFT) : (nx << TILESHIFT);
      wallh = CalcHeight();
      xintercept = old_xint;

      if(wallh <= 0) wallh = 800;

      if(next_ceilz < cur_ceilz)
      {
         cut_z = next_ceilz;
         if(opt_arc && (tileheight[nx][ny].flags & TH_ARCH_CUTOUT))
         {
            u = ((yintercept + texdelta) >> 10) & 63;
            cut_z = next_ceilz + arch_offset[u];
            if(cut_z > cur_ceilz) cut_z = cur_ceilz;
            if(cur_ceilz > arch_niche_ceilz)
            {
               arch_niche_ceilz = cur_ceilz;
               arch_niche_dir = 1;
            }
         }

         wallpic = PickArchTextureVert(nx, ny);
         texture = ((yintercept + texdelta) >> 4) & 0xfc0;
         if(xtilestep == -1)
            texture = 0xfc0 - texture;
         tex = Pages + (wallpic << 12) + texture;
         col_dark_room = IsCellDark(prev_x, prev_y);
         DrawWallSlice(pixx, cut_z, cur_ceilz, wallh, tex, col_ytop, col_ybot);
         col_dark_room = false;

         y_bound = viewheight / 2 - (int)(((long)(cut_z - cur_viewz) * (long)wallh) / 256L);
         if(y_bound > col_ytop)
            col_ytop = y_bound;
         if(opt_floors && y_bound > col_uncov_top)
         {
            int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
            PushUncovCeilSpan(pixx, col_uncov_top, top_end, CeilIndexFromZ(cur_ceilz));
            col_uncov_top = y_bound;
         }
      }
      else if(next_ceilz > cur_ceilz)
      {
         cut_z = cur_ceilz;
         if(opt_arc && prev_x >= 0 && prev_x < mapwidth && prev_y >= 0 && prev_y < mapheight &&
            (tileheight[prev_x][prev_y].flags & TH_ARCH_CUTOUT))
         {
            u = ((yintercept + texdelta) >> 10) & 63;
            cut_z = cur_ceilz + arch_offset[u];
            if(cut_z > next_ceilz) cut_z = next_ceilz;
         }

         y_bound = viewheight / 2 - (int)(((long)(cut_z - cur_viewz) * (long)wallh) / 256L);
         if(y_bound > col_ytop)
            col_ytop = y_bound;
         if(opt_floors && y_bound > col_uncov_top)
         {
            int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
            PushUncovCeilSpan(pixx, col_uncov_top, top_end, CeilIndexFromZ(cur_ceilz));
            if(top_end >= col_uncov_top)
               PushColVaultOcc(pixx, col_ceil_enter_wh, col_uncov_top, top_end + 1);
            col_uncov_top = y_bound;
         }
      }

      if(next_ceilz != cur_ceilz)
         col_ceil_enter_wh = wallh;
      cur_floorz = next_floorz;
      cur_ceilz = next_ceilz;
   }
}

static void CheckHeightTransitionHoriz(int nx, int ny, int prev_x, int prev_y)
{
   short next_floorz, next_ceilz, cut_z;
   long old_yint;
   int wallh, y_bound, wallpic, texture, u;
   byte *tex;
   PROF_SCOPE(PROF_HT_HORIZ);

   if(nx < 0 || nx >= mapwidth || ny < 0 || ny >= mapheight)
      return;

   next_floorz = tileheight[nx][ny].floorz;
   next_ceilz = opt_high_ceil ? tileheight[nx][ny].ceilz : TILE_UNIT_HEIGHT;

   if(next_ceilz != cur_ceilz || next_floorz != cur_floorz)
   {
      sr_ray_dirty = true;
      if(cv_active)
         FlushCorrVaultRun();
      col_prev_p2_vault = false;
      old_yint = yintercept;
      yintercept = (ytilestep == -1) ? ((ny + 1) << TILESHIFT) : (ny << TILESHIFT);
      wallh = CalcHeight();
      yintercept = old_yint;

      if(wallh <= 0) wallh = 800;

      if(next_ceilz < cur_ceilz)
      {
         cut_z = next_ceilz;
         if(opt_arc && (tileheight[nx][ny].flags & TH_ARCH_CUTOUT))
         {
            u = ((xintercept + texdelta) >> 10) & 63;
            cut_z = next_ceilz + arch_offset[u];
            if(cut_z > cur_ceilz) cut_z = cur_ceilz;
            if(cur_ceilz > arch_niche_ceilz)
            {
               arch_niche_ceilz = cur_ceilz;
               arch_niche_dir = 2;
            }
         }

         wallpic = PickArchTextureHoriz(nx, ny);
         texture = ((xintercept + texdelta) >> 4) & 0xfc0;
         if(ytilestep != -1)
            texture = 0xfc0 - texture;
         tex = Pages + (wallpic << 12) + texture;
         col_dark_room = IsCellDark(prev_x, prev_y);
         DrawWallSlice(pixx, cut_z, cur_ceilz, wallh, tex, col_ytop, col_ybot);
         col_dark_room = false;

         y_bound = viewheight / 2 - (int)(((long)(cut_z - cur_viewz) * (long)wallh) / 256L);
         if(y_bound > col_ytop)
            col_ytop = y_bound;
         if(opt_floors && y_bound > col_uncov_top)
         {
            int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
            PushUncovCeilSpan(pixx, col_uncov_top, top_end, CeilIndexFromZ(cur_ceilz));
            col_uncov_top = y_bound;
         }
      }
      else if(next_ceilz > cur_ceilz)
      {
         cut_z = cur_ceilz;
         if(opt_arc && prev_x >= 0 && prev_x < mapwidth && prev_y >= 0 && prev_y < mapheight &&
            (tileheight[prev_x][prev_y].flags & TH_ARCH_CUTOUT))
         {
            u = ((xintercept + texdelta) >> 10) & 63;
            cut_z = cur_ceilz + arch_offset[u];
            if(cut_z > next_ceilz) cut_z = next_ceilz;
         }

         y_bound = viewheight / 2 - (int)(((long)(cut_z - cur_viewz) * (long)wallh) / 256L);
         if(y_bound > col_ytop)
            col_ytop = y_bound;
         if(opt_floors && y_bound > col_uncov_top)
         {
            int top_end = (y_bound <= span_half_h) ? (y_bound - 1) : (span_half_h - 1);
            PushUncovCeilSpan(pixx, col_uncov_top, top_end, CeilIndexFromZ(cur_ceilz));
            if(top_end >= col_uncov_top)
               PushColVaultOcc(pixx, col_ceil_enter_wh, col_uncov_top, top_end + 1);
            col_uncov_top = y_bound;
         }
      }

      if(next_ceilz != cur_ceilz)
         col_ceil_enter_wh = wallh;
      cur_floorz = next_floorz;
      cur_ceilz = next_ceilz;
   }
}


static boolean ComputeRadialFilletAt(long cx, long cy, long R, long hitx, long hity, long *outx, long *outy)
{
   if(!no_fpu)
   {
      double dx = (double)(hitx - cx);
      double dy = (double)(hity - cy);
      double dR = (double)R;
      double dist = sqrt(dx * dx + dy * dy);
      if(dist > dR)
      {
         double vx = (double)(hitx - viewx);
         double vy = (double)(hity - viewy);
         double px = (double)(viewx - cx);
         double py = (double)(viewy - cy);
         double a = vx * vx + vy * vy;
         double b = px * vx + py * vy;
         double c = px * px + py * py - dR * dR;
         double disc = b * b - a * c;
         if(a > 0.0 && disc >= 0.0)
         {
            double u = (-b + sqrt(disc)) / a;
            if(u > 0.0 && u < 1.0)
            {
               *outx = viewx + (long)(u * vx);
               *outy = viewy + (long)(u * vy);
               return true;
            }
         }
         {
            double s = dR / dist;
            *outx = cx + (long)(dx * s);
            *outy = cy + (long)(dy * s);
            return true;
         }
      }
      *outx = hitx;
      *outy = hity;
      return false;
   }
   else
   {
      long dx = hitx - cx;
      long dy = hity - cy;
      __int64 dist_sq = (__int64)dx * dx + (__int64)dy * dy;
      __int64 r_sq = (__int64)R * R;
      if(dist_sq > r_sq)
      {
         long orig_vx = hitx - viewx;
         long orig_vy = hity - viewy;
         long vx = orig_vx >> 7;
         long vy = orig_vy >> 7;
         long px = (viewx - cx) >> 7;
         long py = (viewy - cy) >> 7;
         long r_s = R >> 7;
         __int64 a = (__int64)vx * vx + (__int64)vy * vy;
         __int64 b = (__int64)px * vx + (__int64)py * vy;
         __int64 c = (__int64)px * px + (__int64)py * py - (__int64)r_s * r_s;
         __int64 disc = b * b - a * c;
         if(a > 0 && disc >= 0)
         {
            __int64 sq = (__int64)isqrt64((unsigned __int64)disc);
            __int64 num = -b + sq;
            if(num > 0 && num < a)
            {
               *outx = viewx + (long)((num * orig_vx) / a);
               *outy = viewy + (long)((num * orig_vy) / a);
               return true;
            }
         }
         {
            long dist = (long)isqrt64((unsigned __int64)dist_sq);
            if(dist > 0)
            {
               *outx = cx + (long)(((__int64)dx * R) / dist);
               *outy = cy + (long)(((__int64)dy * R) / dist);
            }
            else
            {
               *outx = cx;
               *outy = cy;
            }
            return true;
         }
      }
      *outx = hitx;
      *outy = hity;
      return false;
   }
}

static int CalcHeightAtPoint(long ox, long oy)
{
   long old_x = xintercept, old_y = yintercept;
   int wh;
   xintercept = ox;
   yintercept = oy;
   wh = CalcHeight();
   xintercept = old_x;
   yintercept = old_y;
   return (wh <= 0) ? 800 : wh;
}

static void ApplyRadialFillet(long cx, long cy, long R)
{
   long ox, oy;
   PROF_SCOPE(PROF_RADIAL_FILLET);
   sr_ray_dirty = true;
   if(ComputeRadialFilletAt(cx, cy, R, xintercept, yintercept, &ox, &oy))
   {
      xintercept = ox;
      yintercept = oy;
   }
}

static void ApplyCornerFillet(int tx, int ty)
{
   ApplyRadialFillet(((long)tx << TILESHIFT) + 0x8000L,
                     ((long)ty << TILESHIFT) + 0x8000L, 32768L);
}

static void ApplyFullCornerFillet(int tx, int ty, byte corner)
{
   long cx = (long)tx << TILESHIFT;
   long cy = (long)ty << TILESHIFT;
   if(corner == FILLET_NW)      { cx += TILEGLOBAL; cy += TILEGLOBAL; }
   else if(corner == FILLET_NE) { cy += TILEGLOBAL; }
   else if(corner == FILLET_SW) { cx += TILEGLOBAL; }
   ApplyRadialFillet(cx, cy, 65536L);
}

static void ApplyQuarterCol(int tx, int ty, byte corner)
{
   long cx = (long)tx << TILESHIFT;
   long cy = (long)ty << TILESHIFT;
   PROF_SCOPE(PROF_QUARTER_COL);
   sr_ray_dirty = true;

   if(corner == FILLET_NE)      { cx += TILEGLOBAL; }
   else if(corner == FILLET_SW) { cy += TILEGLOBAL; }
   else if(corner == FILLET_SE) { cx += TILEGLOBAL; cy += TILEGLOBAL; }

   if(!no_fpu)
   {
      double vx = (double)(xintercept - viewx);
      double vy = (double)(yintercept - viewy);
      double px = (double)(viewx - cx);
      double py = (double)(viewy - cy);
      double R = 32768.0;
      double a = vx * vx + vy * vy;
      double b = px * vx + py * vy;
      double c = px * px + py * py - R * R;
      double disc, u, ix, iy;

      if(c <= 0.0 || a <= 0.0)
         return;
      disc = b * b - a * c;
      if(disc < 0.0)
         return;
      u = (-b - sqrt(disc)) / a;
      if(u <= 0.0 || u >= 1.0)
         return;
      ix = (double)viewx + u * vx;
      iy = (double)viewy + u * vy;

      if(corner == FILLET_NW && (ix < (double)cx || iy < (double)cy)) return;
      if(corner == FILLET_NE && (ix > (double)cx || iy < (double)cy)) return;
      if(corner == FILLET_SW && (ix < (double)cx || iy > (double)cy)) return;
      if(corner == FILLET_SE && (ix > (double)cx || iy > (double)cy)) return;

      xintercept = (long)ix;
      yintercept = (long)iy;
   }
   else
   {
      long orig_vx = xintercept - viewx;
      long orig_vy = yintercept - viewy;
      long vx = orig_vx >> 7;
      long vy = orig_vy >> 7;
      long px = (viewx - cx) >> 7;
      long py = (viewy - cy) >> 7;
      __int64 a = (__int64)vx * vx + (__int64)vy * vy;
      __int64 b = (__int64)px * vx + (__int64)py * vy;
      __int64 c = (__int64)px * px + (__int64)py * py - (256L * 256L);
      __int64 disc, sq, num;
      long ix, iy;

      if(c <= 0 || a <= 0)
         return;
      disc = b * b - a * c;
      if(disc < 0)
         return;
      sq = (__int64)isqrt64((unsigned __int64)disc);
      num = -b - sq;
      if(num <= 0 || num >= a)
         return;

      ix = viewx + (long)((num * orig_vx) / a);
      iy = viewy + (long)((num * orig_vy) / a);

      if(corner == FILLET_NW && (ix < cx || iy < cy)) return;
      if(corner == FILLET_NE && (ix > cx || iy < cy)) return;
      if(corner == FILLET_SW && (ix < cx || iy > cy)) return;
      if(corner == FILLET_SE && (ix > cx || iy > cy)) return;

      xintercept = ix;
      yintercept = iy;
   }
}

static boolean Bevel90RayTest(int wx, int wy, byte corner, long hitx, long hity, long *outx, long *outy)
{
   PROF_SCOPE(PROF_BEVEL90);
   sr_ray_dirty = true;
   if(!no_fpu)
   {
      double x0 = (double)((long)wx << TILESHIFT);
      double y0 = (double)((long)wy << TILESHIFT);
      double q = 16384.0;
      double full = 65536.0;
      double rx = (double)hitx - x0;
      double ry = (double)hity - y0;
      double vx = (double)(hitx - viewx);
      double vy = (double)(hity - viewy);
      double ax, ay, rhs, denom, u, nx, ny;
      double xmin, xmax, ymin, ymax;

      if(corner == FILLET_NW)      { ax = 1.0;  ay = 1.0;  rhs = q;              xmin = 0.0;      xmax = q;    ymin = 0.0;      ymax = q; }
      else if(corner == FILLET_NE) { ax = 1.0;  ay = -1.0; rhs = full - q;       xmin = full - q; xmax = full; ymin = 0.0;      ymax = q; }
      else if(corner == FILLET_SW) { ax = -1.0; ay = 1.0;  rhs = full - q;       xmin = 0.0;      xmax = q;    ymin = full - q; ymax = full; }
      else                         { ax = 1.0;  ay = 1.0;  rhs = 2.0 * full - q; xmin = full - q; xmax = full; ymin = full - q; ymax = full; }

      denom = ax * vx + ay * vy;
      if(corner == FILLET_NW)
      {
         if(denom <= 0.0) return false;
      }
      else
      {
         if(denom >= 0.0) return false;
      }

      u = (rhs - (ax * rx + ay * ry)) / denom;
      if(u < -0.0001)
         return false;
      if(u < 0.0) u = 0.0;

      nx = rx + u * vx;
      ny = ry + u * vy;
      if(nx < xmin - 1.0 || nx > xmax + 1.0 || ny < ymin - 1.0 || ny > ymax + 1.0)
         return false;

      if(nx < xmin) nx = xmin;
      if(nx > xmax) nx = xmax;
      ny = (rhs - ax * nx) / ay;
      *outx = (long)(x0 + nx);
      *outy = (long)(y0 + ny);
      return true;
   }
   else
   {
      long x0 = (long)wx << TILESHIFT;
      long y0 = (long)wy << TILESHIFT;
      long q = 16384L;
      long full = 65536L;
      long rx = hitx - x0;
      long ry = hity - y0;
      long vx = hitx - viewx;
      long vy = hity - viewy;
      long ax, ay, rhs, denom, rhs_diff, nx, ny;
      long xmin, xmax, ymin, ymax;

      if(corner == FILLET_NW)      { ax = 1;  ay = 1;  rhs = q;              xmin = 0;        xmax = q;    ymin = 0;        ymax = q; }
      else if(corner == FILLET_NE) { ax = 1;  ay = -1; rhs = full - q;       xmin = full - q; xmax = full; ymin = 0;        ymax = q; }
      else if(corner == FILLET_SW) { ax = -1; ay = 1;  rhs = full - q;       xmin = 0;        xmax = q;    ymin = full - q; ymax = full; }
      else                         { ax = 1;  ay = 1;  rhs = 2 * full - q;   xmin = full - q; xmax = full; ymin = full - q; ymax = full; }

      denom = ax * vx + ay * vy;
      rhs_diff = rhs - (ax * rx + ay * ry);
      if(corner == FILLET_NW)
      {
         if(denom <= 0) return false;
         if(rhs_diff < -(denom / 10000L)) return false;
      }
      else
      {
         if(denom >= 0) return false;
         if(rhs_diff > -(denom / 10000L)) return false;
      }

      if((corner == FILLET_NW && rhs_diff < 0) || (corner != FILLET_NW && rhs_diff > 0))
      {
         nx = rx;
         ny = ry;
      }
      else
      {
         nx = rx + (long)(((__int64)rhs_diff * vx) / denom);
         ny = ry + (long)(((__int64)rhs_diff * vy) / denom);
      }
      if(nx < xmin - 1 || nx > xmax + 1 || ny < ymin - 1 || ny > ymax + 1)
         return false;

      if(nx < xmin) nx = xmin;
      if(nx > xmax) nx = xmax;
      ny = (rhs - ax * nx) * ay;
      *outx = x0 + nx;
      *outy = y0 + ny;
      return true;
   }
}

static void ApplyBevel90(int wx, int wy, byte corner)
{
   long ox, oy;
   if(Bevel90RayTest(wx, wy, corner, xintercept, yintercept, &ox, &oy))
   {
      xintercept = ox;
      yintercept = oy;
   }
}

static boolean PillarRayTest(int wx, int wy, long hitx, long hity, long *outx, long *outy)
{
   long cx = ((long)wx << TILESHIFT) + 0x8000L;
   long cy = ((long)wy << TILESHIFT) + 0x8000L;
   PROF_SCOPE(PROF_PILLAR_RAY);
   sr_ray_dirty = true;

   if(!no_fpu)
   {
      double R = 32768.0;
      double vx = (double)(hitx - viewx);
      double vy = (double)(hity - viewy);
      double px = (double)(viewx - cx);
      double py = (double)(viewy - cy);
      double a = vx * vx + vy * vy;
      double b = px * vx + py * vy;
      double c = px * px + py * py - R * R;
      double disc, u;

      if(c <= 0.0)
      {
         *outx = hitx;
         *outy = hity;
         return true;
      }
      if(a <= 0.0)
         return false;
      disc = b * b - a * c;
      if(disc < 0.0)
         return false;
      u = (-b - sqrt(disc)) / a;
      if(u < 0.0)
         return false;
      *outx = viewx + (long)(u * vx);
      *outy = viewy + (long)(u * vy);
      return true;
   }
   else
   {
      long orig_vx = hitx - viewx;
      long orig_vy = hity - viewy;
      long vx = orig_vx >> 7;
      long vy = orig_vy >> 7;
      long px = (viewx - cx) >> 7;
      long py = (viewy - cy) >> 7;
      __int64 a = (__int64)vx * vx + (__int64)vy * vy;
      __int64 b = (__int64)px * vx + (__int64)py * vy;
      __int64 c = (__int64)px * px + (__int64)py * py - (256L * 256L);
      __int64 disc, sq, num;

      if(c <= 0)
      {
         *outx = hitx;
         *outy = hity;
         return true;
      }
      if(a <= 0)
         return false;
      disc = b * b - a * c;
      if(disc < 0)
         return false;
      sq = (__int64)isqrt64((unsigned __int64)disc);
      num = -b - sq;
      if(num < 0)
         return false;
      *outx = viewx + (long)((num * orig_vx) / a);
      *outy = viewy + (long)((num * orig_vy) / a);
      return true;
   }
}

static void ApplyPillarTex(int wx, int wy, long ox, long oy, int *wallpic, int *other_pic, int *tex_col)
{
   long dx = ox - (((long)wx << TILESHIFT) + 0x8000L);
   long dy = oy - (((long)wy << TILESHIFT) + 0x8000L);
   long adx = (dx < 0) ? -dx : dx;
   long ady = (dy < 0) ? -dy : dy;
   int q_ang, ang256, t;
   byte wt = tilemap[wx][wy] & 63;
   PROF_SCOPE(PROF_PILLAR_TEX);
   if(adx >= ady)
   {
      *wallpic = vertwall[wt];
      *other_pic = horizwall[wt];
      if(adx > 0)
      {
         int idx = (int)((ady << 6) / adx);
         if(idx > 64) idx = 64;
         q_ang = (int)atan_oct_lut[idx];
         col_blend_level = (int)((ady * 4L + (adx >> 1)) / adx);
      }
      else
      {
         q_ang = 0;
         col_blend_level = 0;
      }
   }
   else
   {
      *wallpic = horizwall[wt];
      *other_pic = vertwall[wt];
      {
         int idx = (int)((adx << 6) / ady);
         if(idx > 64) idx = 64;
         q_ang = 64 - (int)atan_oct_lut[idx];
         col_blend_level = (int)((adx * 4L + (ady >> 1)) / ady);
      }
   }
   if(dx >= 0)
      ang256 = (dy >= 0) ? (128 + q_ang) : (128 - q_ang);
   else
      ang256 = (dy >= 0) ? (256 - q_ang) : q_ang;
   t = (ang256 + 32) & 63;
   if(col_blend_level > 4) col_blend_level = 4;
   *tex_col = t << 6;
}

static boolean IsSolidWallTile(int x, int y)
{
   byte t;
   if(x < 0 || x >= mapwidth || y < 0 || y >= mapheight)
      return true;
   t = tilemap[x][y];
   return (t != 0 && !(t & 0x80));
}

static int CalcCornerShadeLevel(int tx, int ty, long frac, long adj_frac, byte c1, byte c2, boolean is_vert)
{
   byte sp;
   PROF_SCOPE(PROF_CORNER_SHADE);
   (void)adj_frac;
   (void)c1;
   (void)c2;
   if(!opt_edge_control || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return -1;
   sp = tileheight[tx][ty].special;
   if(sp == CELL_FILL90 || sp == CELL_FULL90 || sp == CELL_FILL180 || sp == CELL_QUARTERCOL)
      return -1;
   // Non-fillet concave corners: 8 texels on each side
   if(frac < 0x2000L)
   {
      boolean has_corner = is_vert ? IsSolidWallTile(tx, ty - 1) : IsSolidWallTile(tx - 1, ty);
      if(has_corner)
         return 7 - (int)(frac >> 10);
   }
   if(frac >= 0xe000L)
   {
      boolean has_corner = is_vert ? IsSolidWallTile(tx, ty + 1) : IsSolidWallTile(tx + 1, ty);
      if(has_corner)
         return 7 - (int)((0xffffL - frac) >> 10);
   }
   return -1;
}

static int CalcFilletBlendLevel(int tx, int ty, long frac, byte c1, byte c2)
{
   byte sp, f;
   long d;
   PROF_SCOPE(PROF_FILLET_BLEND);
   if(!opt_edge_control || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return 0;
   sp = tileheight[tx][ty].special;
   if(sp != CELL_FILL90 && sp != CELL_FULL90 && sp != CELL_FILL180)
      return 0;
   f = tilefillet[tx][ty];
   if(!f)
      return 0;
   if(sp == CELL_FULL90)
   {
      int lvl;
      if(f & c1)      d = frac;
      else if(f & c2) d = 0x10000L - frac;
      else            return 0;
      if(d < 0x4af0L) d = 0x4af0L;
      lvl = (int)(((0x10000L - d) * 4L + 0x5a88L) / 0xb510L);
      return (lvl > 4) ? 4 : lvl;
   }
   // CELL_FILL90 / CELL_FILL180: radius 0.5 cell
   if((f & c1) && frac < 0x8000L)
      d = frac;
   else if((f & c2) && frac >= 0x8000L)
      d = 0x10000L - frac;
   else
      return 0;
   {
      int lvl;
      if(d < 0x257eL) d = 0x257eL;
      lvl = (int)(((0x8000L - d) * 4L + 0x2d41L) / 0x5a82L);
      return (lvl > 4) ? 4 : lvl;
   }
}

static void ApplyBisectorWallTex(int tx, int ty, long adj_x, long adj_y, boolean was_vert, int *wallpic, int *other_pic, int *tex_col)
{
   byte sp, f, corner = 0, wt;
   long rx, ry;
   boolean use_vert = false;
   int w_tx = tx, h_ty = ty;
   PROF_SCOPE(PROF_BISECTOR_TEX);

   (void)was_vert;
   if(!opt_edge_control || tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
      return;

   sp = tileheight[tx][ty].special;
   if(sp != CELL_FILL90 && sp != CELL_FULL90 && sp != CELL_FILL180 && sp != CELL_QUARTERCOL)
      return;

   f = tilefillet[tx][ty];
   if(!f)
      return;

   rx = adj_x - ((long)tx << TILESHIFT);
   ry = adj_y - ((long)ty << TILESHIFT);

   if(sp == CELL_FULL90)
   {
      if(f & FILLET_NW)      corner = FILLET_NW;
      else if(f & FILLET_NE) corner = FILLET_NE;
      else if(f & FILLET_SW) corner = FILLET_SW;
      else if(f & FILLET_SE) corner = FILLET_SE;
   }
   else if(sp == CELL_QUARTERCOL)
   {
      if((f & FILLET_NW) && rx <= 0x8010L && ry <= 0x8010L)      corner = FILLET_NW;
      else if((f & FILLET_NE) && rx >= 0x7ff0L && ry <= 0x8010L) corner = FILLET_NE;
      else if((f & FILLET_SW) && rx <= 0x8010L && ry >= 0x7ff0L) corner = FILLET_SW;
      else if((f & FILLET_SE) && rx >= 0x7ff0L && ry >= 0x7ff0L) corner = FILLET_SE;
   }
   else
   {
      if(rx <= 0x8010L && ry <= 0x8010L && (f & FILLET_NW))       corner = FILLET_NW;
      else if(rx >= 0x7ff0L && ry <= 0x8010L && (f & FILLET_NE)) corner = FILLET_NE;
      else if(rx <= 0x8010L && ry >= 0x7ff0L && (f & FILLET_SW)) corner = FILLET_SW;
      else if(rx >= 0x7ff0L && ry >= 0x7ff0L && (f & FILLET_SE)) corner = FILLET_SE;
   }

   if(!corner)
      return;

   if(corner == FILLET_NW)      { w_tx = tx - 1; h_ty = ty - 1; use_vert = (rx <= ry); }
   else if(corner == FILLET_NE) { w_tx = tx + 1; h_ty = ty - 1; use_vert = ((TILEGLOBAL - rx) <= ry); }
   else if(corner == FILLET_SW) { w_tx = tx - 1; h_ty = ty + 1; use_vert = (rx <= (TILEGLOBAL - ry)); }
   else                         { w_tx = tx + 1; h_ty = ty + 1; use_vert = ((TILEGLOBAL - rx) <= (TILEGLOBAL - ry)); }

   if(sp == CELL_QUARTERCOL)
   {
      int dv = 99, dh = 99, step;
      int dy = (h_ty < ty) ? 1 : -1;
      int dx = (w_tx < tx) ? 1 : -1;
      for(step = 1; step <= 6; step++)
      {
         int cy = ty + step * dy;
         if(cy < 0 || cy >= mapheight) break;
         if(tilemap[tx][cy] & 0x80) { dv = step; break; }
         if(w_tx >= 0 && w_tx < mapwidth && (tilemap[w_tx][cy] & 0x80)) { dv = step; break; }
         if(tilemap[tx][cy] != 0) break;
      }
      for(step = 1; step <= 6; step++)
      {
         int cx = tx + step * dx;
         if(cx < 0 || cx >= mapwidth) break;
         if(tilemap[cx][ty] & 0x80) { dh = step; break; }
         if(h_ty >= 0 && h_ty < mapheight && (tilemap[cx][h_ty] & 0x80)) { dh = step; break; }
         if(tilemap[cx][ty] != 0) break;
      }
      if(dv != dh)
         use_vert = (dv < dh);
      else
         use_vert = true;

      {
         long qdx = (corner == FILLET_NW || corner == FILLET_SW) ? rx : (TILEGLOBAL - rx);
         long qdy = (corner == FILLET_NW || corner == FILLET_NE) ? ry : (TILEGLOBAL - ry);
         long qsum;
         if(qdx < 0) qdx = 0; if(qdx > 0x8000L) qdx = 0x8000L;
         if(qdy < 0) qdy = 0; if(qdy > 0x8000L) qdy = 0x8000L;
         qsum = qdx + qdy;
         if(qsum > 0)
         {
            long num = use_vert ? qdx : qdy;
            col_blend_level = (int)((num * 8L + (qsum >> 1)) / qsum);
         }
         {
            double ang = use_vert ? atan2((double)qdx, (double)qdy) : atan2((double)qdy, (double)qdx);
            int t = (int)((ang / 1.5707963267948966) * 32.0);
            int qtex;
            if(t < 0) t = 0;
            if(t > 31) t = 31;
            if(use_vert)
               qtex = (corner == FILLET_NW || corner == FILLET_SE) ? (32 + t) : (31 - t);
            else
               qtex = (corner == FILLET_NE || corner == FILLET_SW) ? (32 + t) : (31 - t);
            *tex_col = qtex << 6;
         }
      }
   }
   else if(sp == CELL_FILL180)
   {
      double dx = (double)(rx - 0x8000L);
      double dy = (double)(ry - 0x8000L);
      double ang = 0.0;
      int t;
      if(f == (FILLET_NW | FILLET_NE))      ang = atan2(-dy, -dx);
      else if(f == (FILLET_SW | FILLET_SE)) ang = atan2(dy, dx);
      else if(f == (FILLET_NW | FILLET_SW)) ang = atan2(-dx, dy);
      else if(f == (FILLET_NE | FILLET_SE)) ang = atan2(dx, -dy);
      if(ang < 0.0) ang = 0.0;
      if(ang > 3.1415926535897932) ang = 3.1415926535897932;
      t = (int)((ang / 3.1415926535897932) * 64.0);
      if(t > 63) t = 63;
      *tex_col = (t & 63) << 6;
   }

   if(use_vert)
   {
      if(w_tx < 0 || w_tx >= mapwidth) return;
      wt = tilemap[w_tx][ty];
      if(wt == 0 || (wt & 0x80)) return;
      wt &= 63;
      *wallpic = vertwall[wt];
      *other_pic = horizwall[wt];
      if((!was_vert || sp == CELL_FULL90 || sp == CELL_FILL90) && sp != CELL_QUARTERCOL && sp != CELL_FILL180)
      {
         *tex_col = (int)(((adj_y + texdelta) >> 4) & 0xfc0);
         if(w_tx < tx)
            *tex_col = 0xfc0 - *tex_col;
      }
   }
   else
   {
      if(h_ty < 0 || h_ty >= mapheight) return;
      wt = tilemap[tx][h_ty];
      if(wt == 0 || (wt & 0x80)) return;
      wt &= 63;
      *wallpic = horizwall[wt];
      *other_pic = vertwall[wt];
      if((was_vert || sp == CELL_FULL90 || sp == CELL_FILL90) && sp != CELL_QUARTERCOL && sp != CELL_FILL180)
      {
         *tex_col = (int)(((adj_x + texdelta) >> 4) & 0xfc0);
         if(h_ty > ty)
            *tex_col = 0xfc0 - *tex_col;
      }
   }
}

static void ApplyEdgeControlVert(int tx, int ty, int wx, int wy)
{
   long frac = yintercept & 0xffffL;
   if(tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight)
   {
      byte f = tilefillet[tx][ty];
      if(f)
      {
         byte sp = tileheight[tx][ty].special;
         byte c1 = (xtilestep == -1) ? FILLET_NW : FILLET_NE;
         byte c2 = (xtilestep == -1) ? FILLET_SW : FILLET_SE;
         if(sp == CELL_FULL90)
         {
            if(f & c1) ApplyFullCornerFillet(tx, ty, c1);
            else if(f & c2) ApplyFullCornerFillet(tx, ty, c2);
         }
         else if(sp == CELL_QUARTERCOL)
         {
            if(f & c1) ApplyQuarterCol(tx, ty, c1);
            if(f & c2) ApplyQuarterCol(tx, ty, c2);
         }
         else
         {
            if((frac < 0x8000L && (f & c1)) || (frac >= 0x8000L && (f & c2)))
               ApplyCornerFillet(tx, ty);
         }
      }
   }
   if(wx >= 0 && wx < mapwidth && wy >= 0 && wy < mapheight &&
      tileheight[wx][wy].special == CELL_BEVEL90)
   {
      byte bf = tilefillet[wx][wy];
      byte b1 = (xtilestep == -1) ? FILLET_NE : FILLET_NW;
      byte b2 = (xtilestep == -1) ? FILLET_SE : FILLET_SW;
      if(frac < 0x4000L && (bf & b1))      ApplyBevel90(wx, wy, b1);
      else if(frac >= 0xc000L && (bf & b2)) ApplyBevel90(wx, wy, b2);
   }
}

static void ApplyEdgeControlHoriz(int tx, int ty, int wx, int wy)
{
   long frac = xintercept & 0xffffL;
   if(tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight)
   {
      byte f = tilefillet[tx][ty];
      if(f)
      {
         byte sp = tileheight[tx][ty].special;
         byte c1 = (ytilestep == -1) ? FILLET_NW : FILLET_SW;
         byte c2 = (ytilestep == -1) ? FILLET_NE : FILLET_SE;
         if(sp == CELL_FULL90)
         {
            if(f & c1) ApplyFullCornerFillet(tx, ty, c1);
            else if(f & c2) ApplyFullCornerFillet(tx, ty, c2);
         }
         else if(sp == CELL_QUARTERCOL)
         {
            if(f & c1) ApplyQuarterCol(tx, ty, c1);
            if(f & c2) ApplyQuarterCol(tx, ty, c2);
         }
         else
         {
            if((frac < 0x8000L && (f & c1)) || (frac >= 0x8000L && (f & c2)))
               ApplyCornerFillet(tx, ty);
         }
      }
   }
   if(wx >= 0 && wx < mapwidth && wy >= 0 && wy < mapheight &&
      tileheight[wx][wy].special == CELL_BEVEL90)
   {
      byte bf = tilefillet[wx][wy];
      byte b1 = (ytilestep == -1) ? FILLET_SW : FILLET_NW;
      byte b2 = (ytilestep == -1) ? FILLET_SE : FILLET_NE;
      if(frac < 0x4000L && (bf & b1))      ApplyBevel90(wx, wy, b1);
      else if(frac >= 0xc000L && (bf & b2)) ApplyBevel90(wx, wy, b2);
   }
}

static boolean IsBevel90Hit(int wx, int wy, long frac, byte b1, byte b2)
{
   byte bf;
   if(!opt_edge_control || wx < 0 || wx >= mapwidth || wy < 0 || wy >= mapheight)
      return false;
   if(tileheight[wx][wy].special != CELL_BEVEL90)
      return false;
   bf = tilefillet[wx][wy];
   return ((frac < 0x4000L && (bf & b1)) || (frac >= 0xc000L && (bf & b2)));
}

/*
====================
=
= HitVertWall
=
= tilehit bit 7 is 0, because it's not a door tile
= if bit 6 is 1 and the adjacent tile is a door tile, use door side pic
=
====================
*/

void HitVertWall (void)
{
        int wallpic;
        int texture;
        int wh;
        int tx, ty;
        int pillar_other_pic = -1;
        long old_xint, old_yint, adj_xint, adj_yint;

        texture = ((yintercept+texdelta)>>4)&0xfc0;
        if (xtilestep == -1)
        {
                texture = 0xfc0-texture;
                xintercept += TILEGLOBAL;
        }

        if (tilehit & 0x40)
        {                                                               // check for adjacent doors
                ytile = (short)(yintercept>>TILESHIFT);
                if ( tilemap[xtile-xtilestep][ytile]&0x80 )
                {
                        if (tileheight[xtile-xtilestep][ytile].special == CELL_DOOR_SWING)
                        {
                                int dw = tileheight[xtile-xtilestep][ytile].archtex;
                                wallpic = vertwall[(dw > 0) ? dw : 1];
                        }
                        else
                                wallpic = DOORWALL+3;
                }
                else
                        wallpic = vertwall[tilehit & ~0x40];
        }
        else
                wallpic = vertwall[tilehit];

        old_xint = xintercept;
        old_yint = yintercept;
        tx = xtile - xtilestep;
        ty = (int)(yintercept >> TILESHIFT);
        if (opt_edge_control && xtile >= 0 && xtile < mapwidth && ty >= 0 && ty < mapheight &&
            tileheight[xtile][ty].special == CELL_PILLAR)
        {
                long ox, oy;
                if (PillarRayTest(xtile, ty, xintercept, yintercept, &ox, &oy))
                {
                        xintercept = ox;
                        yintercept = oy;
                        ApplyPillarTex(xtile, ty, ox, oy, &wallpic, &pillar_other_pic, &texture);
                }
        }
        else if (opt_edge_control)
                ApplyEdgeControlVert(tx, ty, xtile, ty);

        wh = CalcHeight();
        adj_xint = xintercept;
        adj_yint = yintercept;
        xintercept = old_xint;
        yintercept = old_yint;
        if (!hit_door_arch)
                wallheight[pixx] = wh;

        {
                short wall_top = cur_ceilz;
                boolean is_niche_back = false;
                boolean is_door_jamb = ((tilehit & 0x40) && (tilemap[xtile - xtilestep][ytile] & 0x80));
                int other_pic = (pillar_other_pic >= 0) ? pillar_other_pic : horizwall[tilehit & ~0x40];
                if (!is_door_jamb)
                        ApplyBisectorWallTex(tx, ty, adj_xint, adj_yint, true, &wallpic, &other_pic, &texture);
                if (!is_door_jamb && tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight)
                {
                        byte sp = tileheight[tx][ty].special;
                        if (sp == CELL_NICCHIA || sp == CELL_FILL180)
                        {
                                int opp_x = tx - xtilestep;
                                if (opp_x >= 0 && opp_x < mapwidth &&
                                    (tilemap[opp_x][ty] == 0 || (tilemap[opp_x][ty] & 0x80)))
                                        is_niche_back = true;
                                else if (sp == CELL_FILL180 && tilefillet[tx][ty])
                                {
                                        byte ff = tilefillet[tx][ty];
                                        long rx = adj_xint - ((long)tx << TILESHIFT);
                                        long ry = adj_yint - ((long)ty << TILESHIFT);
                                        if ((ff == (FILLET_NW | FILLET_NE) && ry < 0x8000L) ||
                                            (ff == (FILLET_SW | FILLET_SE) && ry >= 0x8000L) ||
                                            (ff == (FILLET_NW | FILLET_SW) && rx < 0x8000L) ||
                                            (ff == (FILLET_NE | FILLET_SE) && rx >= 0x8000L))
                                                is_niche_back = true;
                                }
                        }
                }
                if (opt_arc && opt_high_ceil && (is_niche_back || (!(tilehit & 0x40) && arch_niche_dir == 1 && arch_niche_ceilz > cur_ceilz)))
                {
                        int arch_u = (texture >> 6) & 63;
                        if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                            tileheight[tx][ty].special == CELL_FILL180)
                        {
                                byte ff = tilefillet[tx][ty];
                                arch_u = (ff == (FILLET_NW | FILLET_NE) || ff == (FILLET_SW | FILLET_SE))
                                         ? (int)((adj_xint >> 10) & 63)
                                         : (int)((adj_yint >> 10) & 63);
                        }
                        wall_top = cur_ceilz + arch_offset[arch_u];
                        if (arch_niche_ceilz > cur_ceilz && wall_top > arch_niche_ceilz)
                                wall_top = arch_niche_ceilz;
                }
                col_shade_level = CalcCornerShadeLevel(
                        tx, ty, old_yint & 0xffffL, adj_yint & 0xffffL,
                        (xtilestep == -1) ? FILLET_NW : FILLET_NE,
                        (xtilestep == -1) ? FILLET_SW : FILLET_SE,
                        true);
                if (!is_door_jamb)
                {
                        if (col_blend_level == 0)
                                col_blend_level = CalcFilletBlendLevel(
                                        tx, ty, adj_yint & 0xffffL,
                                        (xtilestep == -1) ? FILLET_NW : FILLET_NE,
                                        (xtilestep == -1) ? FILLET_SW : FILLET_SE);
                        if (col_blend_level == 0 &&
                            IsBevel90Hit(xtile, ty, old_yint & 0xffffL,
                                         (xtilestep == -1) ? FILLET_NE : FILLET_NW,
                                         (xtilestep == -1) ? FILLET_SE : FILLET_SW))
                                col_blend_level = 4;
                        if (col_blend_level > 0)
                        {
                                if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                                    (tileheight[tx][ty].special == CELL_FILL90 ||
                                     tileheight[tx][ty].special == CELL_FULL90))
                                {
                                        int tc = (texture >> 6) & 63;
                                        if (tc < 3) tc = 3;
                                        else if (tc > 60) tc = 60;
                                        texture = tc << 6;
                                }
                                col_blend_tex = Pages + (other_pic << 12) + texture;
                        }
                }
                col_dark_room = IsCellDark(tx, ty);
                if (is_door_jamb && wall_top > cur_floorz + TILE_UNIT_HEIGHT && wallpic >= DOORWALL)
                {
                        short split_z = (short)(cur_floorz + TILE_UNIT_HEIGHT);
                        int up_idx = PlainWallTile(tilehit & ~0x40);
                        int up_wp = (up_idx > 0) ? vertwall[up_idx] : wallpic;
                        DrawWallSlice(pixx, split_z, wall_top, wh, Pages + (up_wp << 12) + texture, col_ytop, col_ybot);
                        DrawWallSlice(pixx, cur_floorz, split_z, wh, Pages + (wallpic << 12) + texture, col_ytop, col_ybot);
                }
                else
                        DrawWallSliceWithUpper(pixx, cur_floorz, wall_top, wh, wallpic, texture,
                                               (col_blend_level > 0) ? other_pic : -1, col_ytop, col_ybot);
                if (sr_cur_probe != NULL && !sr_ray_dirty && !is_door_jamb && !is_niche_back &&
                    !hit_door_arch && !(tilehit & 0x40) &&
                    !(opt_edge_control && tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                      tileheight[tx][ty].special != CELL_NORMAL) &&
                    !(opt_edge_control && xtile >= 0 && xtile < mapwidth && ty >= 0 && ty < mapheight &&
                      tileheight[xtile][ty].special != CELL_NORMAL) &&
                    !(opt_arc && opt_high_ceil && arch_niche_dir == 1 && arch_niche_ceilz > cur_ceilz) &&
                    col_shade_level < 0 && col_blend_level == 0 &&
                    col_ytop == 0 && col_ybot == viewheight - 1 &&
                    col_ceil_cnt[pixx] == 0 && col_vocc_cnt[pixx] == 0 &&
                    col_topdoor_wh[pixx] == 0 && col_botdoor_wh[pixx] == 0 &&
                    wall_top == cur_ceilz && texdelta == 0)
                {
                        sr_cur_probe->mergeable = true;
                        sr_cur_probe->side = 0;
                        sr_cur_probe->step_sign = (signed char)xtilestep;
                        sr_cur_probe->hit_tile = (byte)tilehit;
                        sr_cur_probe->plane_coord = (short)xtile;
                        sr_cur_probe->u_cont = old_yint >> 10;
                        sr_cur_probe->wh = wh;
                        sr_cur_probe->wallpic = wallpic;
                        sr_cur_probe->floorz = cur_floorz;
                        sr_cur_probe->ceilz = cur_ceilz;
                        sr_cur_probe->dark = col_dark_room ? 1 : 0;
                }
                col_dark_room = false;
                col_shade_level = -1;
                col_blend_level = 0;
                col_blend_tex = NULL;
        }
}


/*
====================
=
= HitHorizWall
=
= tilehit bit 7 is 0, because it's not a door tile
= if bit 6 is 1 and the adjacent tile is a door tile, use door side pic
=
====================
*/

void HitHorizWall (void)
{
        int wallpic;
        int texture;
        int wh;
        int tx, ty;
        int pillar_other_pic = -1;
        long old_xint, old_yint, adj_xint, adj_yint;

        texture = ((xintercept+texdelta)>>4)&0xfc0;
        if (ytilestep == -1)
                yintercept += TILEGLOBAL;
        else
                texture = 0xfc0-texture;

        if (tilehit & 0x40)
        {                                                               // check for adjacent doors
                xtile = (short)(xintercept>>TILESHIFT);
                if ( tilemap[xtile][ytile-ytilestep]&0x80)
                {
                        if (tileheight[xtile][ytile-ytilestep].special == CELL_DOOR_SWING)
                        {
                                int dw = tileheight[xtile][ytile-ytilestep].archtex;
                                wallpic = horizwall[(dw > 0) ? dw : 1];
                        }
                        else
                                wallpic = DOORWALL+2;
                }
                else
                        wallpic = horizwall[tilehit & ~0x40];
        }
        else
                wallpic = horizwall[tilehit];

        old_xint = xintercept;
        old_yint = yintercept;
        tx = (int)(xintercept >> TILESHIFT);
        ty = ytile - ytilestep;
        if (opt_edge_control && tx >= 0 && tx < mapwidth && ytile >= 0 && ytile < mapheight &&
            tileheight[tx][ytile].special == CELL_PILLAR)
        {
                long ox, oy;
                if (PillarRayTest(tx, ytile, xintercept, yintercept, &ox, &oy))
                {
                        xintercept = ox;
                        yintercept = oy;
                        ApplyPillarTex(tx, ytile, ox, oy, &wallpic, &pillar_other_pic, &texture);
                }
        }
        else if (opt_edge_control)
                ApplyEdgeControlHoriz(tx, ty, tx, ytile);

        wh = CalcHeight();
        adj_xint = xintercept;
        adj_yint = yintercept;
        xintercept = old_xint;
        yintercept = old_yint;
        if (!hit_door_arch)
                wallheight[pixx] = wh;

        {
                short wall_top = cur_ceilz;
                boolean is_niche_back = false;
                boolean is_door_jamb = ((tilehit & 0x40) && (tilemap[xtile][ytile - ytilestep] & 0x80));
                int other_pic = (pillar_other_pic >= 0) ? pillar_other_pic : vertwall[tilehit & ~0x40];
                if (!is_door_jamb)
                        ApplyBisectorWallTex(tx, ty, adj_xint, adj_yint, false, &wallpic, &other_pic, &texture);
                if (!is_door_jamb && tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight)
                {
                        byte sp = tileheight[tx][ty].special;
                        if (sp == CELL_NICCHIA || sp == CELL_FILL180)
                        {
                                int opp_y = ty - ytilestep;
                                if (opp_y >= 0 && opp_y < mapheight &&
                                    (tilemap[tx][opp_y] == 0 || (tilemap[tx][opp_y] & 0x80)))
                                        is_niche_back = true;
                                else if (sp == CELL_FILL180 && tilefillet[tx][ty])
                                {
                                        byte ff = tilefillet[tx][ty];
                                        long rx = adj_xint - ((long)tx << TILESHIFT);
                                        long ry = adj_yint - ((long)ty << TILESHIFT);
                                        if ((ff == (FILLET_NW | FILLET_NE) && ry < 0x8000L) ||
                                            (ff == (FILLET_SW | FILLET_SE) && ry >= 0x8000L) ||
                                            (ff == (FILLET_NW | FILLET_SW) && rx < 0x8000L) ||
                                            (ff == (FILLET_NE | FILLET_SE) && rx >= 0x8000L))
                                                is_niche_back = true;
                                }
                        }
                }
                if (opt_arc && opt_high_ceil && (is_niche_back || (!(tilehit & 0x40) && arch_niche_dir == 2 && arch_niche_ceilz > cur_ceilz)))
                {
                        int arch_u = (texture >> 6) & 63;
                        if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                            tileheight[tx][ty].special == CELL_FILL180)
                        {
                                byte ff = tilefillet[tx][ty];
                                arch_u = (ff == (FILLET_NW | FILLET_NE) || ff == (FILLET_SW | FILLET_SE))
                                         ? (int)((adj_xint >> 10) & 63)
                                         : (int)((adj_yint >> 10) & 63);
                        }
                        wall_top = cur_ceilz + arch_offset[arch_u];
                        if (arch_niche_ceilz > cur_ceilz && wall_top > arch_niche_ceilz)
                                wall_top = arch_niche_ceilz;
                }
                col_shade_level = CalcCornerShadeLevel(
                        tx, ty, old_xint & 0xffffL, adj_xint & 0xffffL,
                        (ytilestep == -1) ? FILLET_NW : FILLET_SW,
                        (ytilestep == -1) ? FILLET_NE : FILLET_SE,
                        false);
                if (!is_door_jamb)
                {
                        if (col_blend_level == 0)
                                col_blend_level = CalcFilletBlendLevel(
                                        tx, ty, adj_xint & 0xffffL,
                                        (ytilestep == -1) ? FILLET_NW : FILLET_SW,
                                        (ytilestep == -1) ? FILLET_NE : FILLET_SE);
                        if (col_blend_level == 0 &&
                            IsBevel90Hit(tx, ytile, old_xint & 0xffffL,
                                         (ytilestep == -1) ? FILLET_SW : FILLET_NW,
                                         (ytilestep == -1) ? FILLET_SE : FILLET_NE))
                                col_blend_level = 4;
                        if (col_blend_level > 0)
                        {
                                if (tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                                    (tileheight[tx][ty].special == CELL_FILL90 ||
                                     tileheight[tx][ty].special == CELL_FULL90))
                                {
                                        int tc = (texture >> 6) & 63;
                                        if (tc < 3) tc = 3;
                                        else if (tc > 60) tc = 60;
                                        texture = tc << 6;
                                }
                                col_blend_tex = Pages + (other_pic << 12) + texture;
                        }
                }
                col_dark_room = IsCellDark(tx, ty);
                if (is_door_jamb && wall_top > cur_floorz + TILE_UNIT_HEIGHT && wallpic >= DOORWALL)
                {
                        short split_z = (short)(cur_floorz + TILE_UNIT_HEIGHT);
                        int up_idx = PlainWallTile(tilehit & ~0x40);
                        int up_wp = (up_idx > 0) ? horizwall[up_idx] : wallpic;
                        DrawWallSlice(pixx, split_z, wall_top, wh, Pages + (up_wp << 12) + texture, col_ytop, col_ybot);
                        DrawWallSlice(pixx, cur_floorz, split_z, wh, Pages + (wallpic << 12) + texture, col_ytop, col_ybot);
                }
                else
                        DrawWallSliceWithUpper(pixx, cur_floorz, wall_top, wh, wallpic, texture,
                                               (col_blend_level > 0) ? other_pic : -1, col_ytop, col_ybot);
                if (sr_cur_probe != NULL && !sr_ray_dirty && !is_door_jamb && !is_niche_back &&
                    !hit_door_arch && !(tilehit & 0x40) &&
                    !(opt_edge_control && tx >= 0 && tx < mapwidth && ty >= 0 && ty < mapheight &&
                      tileheight[tx][ty].special != CELL_NORMAL) &&
                    !(opt_edge_control && tx >= 0 && tx < mapwidth && ytile >= 0 && ytile < mapheight &&
                      tileheight[tx][ytile].special != CELL_NORMAL) &&
                    !(opt_arc && opt_high_ceil && arch_niche_dir == 2 && arch_niche_ceilz > cur_ceilz) &&
                    col_shade_level < 0 && col_blend_level == 0 &&
                    col_ytop == 0 && col_ybot == viewheight - 1 &&
                    col_ceil_cnt[pixx] == 0 && col_vocc_cnt[pixx] == 0 &&
                    col_topdoor_wh[pixx] == 0 && col_botdoor_wh[pixx] == 0 &&
                    wall_top == cur_ceilz && texdelta == 0)
                {
                        sr_cur_probe->mergeable = true;
                        sr_cur_probe->side = 1;
                        sr_cur_probe->step_sign = (signed char)ytilestep;
                        sr_cur_probe->hit_tile = (byte)tilehit;
                        sr_cur_probe->plane_coord = (short)ytile;
                        sr_cur_probe->u_cont = old_xint >> 10;
                        sr_cur_probe->wh = wh;
                        sr_cur_probe->wallpic = wallpic;
                        sr_cur_probe->floorz = cur_floorz;
                        sr_cur_probe->ceilz = cur_ceilz;
                        sr_cur_probe->dark = col_dark_room ? 1 : 0;
                }
                col_dark_room = false;
                col_shade_level = -1;
                col_blend_level = 0;
                col_blend_tex = NULL;
        }
}

//==========================================================================

static boolean DoorSwingRayTestDir (int cur_tx, int cur_ty, int doornum, long entry_x, long entry_y,
                                    double rx, double ry,
                                    long *out_x, long *out_y, int *out_tex_u, boolean *out_use_vert_shade)
{
        int dtx = doorobjlist[doornum].tilex;
        int dty = doorobjlist[doornum].tiley;
        byte edge = dooredge[doornum];
        int sdir = doorswingdir[doornum] ? (int)doorswingdir[doornum] : ((edge == 0) ? -1 : 1);
        double edge_ofs = (edge == 0) ? 1024.0 : 64512.0;
        double theta, cs, sn, hx, hy, lx, ly, px, py, denom, t, u;
        long hit_x, hit_y;
        theta = ((double)doorposition[doornum] / 65535.0) * (3.14159265358979323846 * 0.5);
        cs = cos(theta);
        sn = sin(theta);
        if (doorobjlist[doornum].vertical)
        {
                hx = (double)((long)dtx << TILESHIFT) + edge_ofs;
                hy = (double)((long)dty << TILESHIFT) + 64512.0;
                lx = (double)sdir * 63488.0 * sn;
                ly = -63488.0 * cs;
                *out_use_vert_shade = (cs >= sn);
        }
        else
        {
                hx = (double)((long)dtx << TILESHIFT) + 64512.0;
                hy = (double)((long)dty << TILESHIFT) + edge_ofs;
                lx = -63488.0 * cs;
                ly = (double)sdir * 63488.0 * sn;
                *out_use_vert_shade = (sn > cs);
        }
        px = (double)entry_x;
        py = (double)entry_y;
        denom = rx * ly - ry * lx;
        if (denom > -1e-3 && denom < 1e-3)
                return false;
        t = ((hx - px) * ly - (hy - py) * lx) / denom;
        u = ((hx - px) * ry - (hy - py) * rx) / denom;
        if (t < -0.001 || u < 0.0 || u > 1.0)
                return false;
        hit_x = (long)(hx + u * lx + 0.5);
        hit_y = (long)(hy + u * ly + 0.5);
        if ((int)(hit_x >> TILESHIFT) != cur_tx || (int)(hit_y >> TILESHIFT) != cur_ty)
                return false;
        *out_x = hit_x;
        *out_y = hit_y;
        *out_tex_u = (int)(u * 63.999);
        return true;
}

static boolean DoorSwingRayTest (int cur_tx, int cur_ty, int doornum, long entry_x, long entry_y,
                                 long *out_x, long *out_y, int *out_tex_u, boolean *out_use_vert_shade)
{
        double rx = (double)(entry_x - viewx);
        double ry = (double)(entry_y - viewy);
        if (rx == 0.0 && ry == 0.0)
        {
                rx = (double)xtilestep * 65536.0;
                ry = (double)ystep;
        }
        return DoorSwingRayTestDir(cur_tx, cur_ty, doornum, entry_x, entry_y, rx, ry,
                                   out_x, out_y, out_tex_u, out_use_vert_shade);
}

static boolean DrawSwingDoorSlice (int doornum, int prev_x, int prev_y,
                                   long hit_x, long hit_y, int tex_u, boolean use_vert_shade)
{
        long old_x = xintercept, old_y = yintercept;
        int wh, wood_pic, texture, y_top_door;
        int dtx = doorobjlist[doornum].tilex;
        int dty = doorobjlist[doornum].tiley;
        short d_floorz = tileheight[dtx][dty].floorz;
        short d_top = opt_high_ceil ? tileheight[dtx][dty].ceilz : TILE_UNIT_HEIGHT;
        sr_ray_dirty = true;
        xintercept = hit_x;
        yintercept = hit_y;
        wh = CalcHeight();
        xintercept = old_x;
        yintercept = old_y;
        if (opt_arc && opt_high_ceil && (tileheight[dtx][dty].flags & TH_ARCH_CUTOUT))
                d_top += arch_offset[tex_u & 63];
        else if (d_top > cur_ceilz)
                d_top = cur_ceilz;
        wood_pic = use_vert_shade ? vertwall[12] : horizwall[12];
        texture = (tex_u & 63) << 6;
        col_dark_room = IsCellDark(prev_x, prev_y);
        col_z_tex_double = true;
        col_skip_ceil_span = (d_top < cur_ceilz);
        DrawWallSlice(pixx, d_floorz, d_top, wh, Pages + (wood_pic << 12) + texture, col_ytop, col_ybot);
        col_skip_ceil_span = false;
        col_z_tex_double = false;
        col_dark_room = false;
        y_top_door = viewheight / 2 - (int)(((long)(d_top - cur_viewz) * (long)wh) / 256L);
        if (y_top_door <= col_ytop)
        {
                wallheight[pixx] = wh;
                return true;
        }
        if (y_top_door - 1 < col_ybot)
                col_ybot = y_top_door - 1;
        col_botdoor_wh[pixx] = wh;
        col_botdoor_y[pixx] = (short)((y_top_door > viewheight) ? viewheight : y_top_door);
        return (col_ytop > col_ybot);
}

static byte doortop_rot_tex[8][4096];
static byte doortop_rot_valid[8];

static byte *GetRotatedDoorTex (int doorpage, int tex_col_u)
{
        int idx = doorpage - DOORWALL;
        if (idx < 0 || idx >= 8)
                return Pages + (doorpage << 12) + ((tex_col_u & 63) << 6);
        if (!doortop_rot_valid[idx])
        {
                byte *src = Pages + (doorpage << 12);
                int u, r;
                for (u = 0; u < 64; u++)
                        for (r = 0; r < 64; r++)
                                doortop_rot_tex[idx][(u << 6) + r] = src[((63 - r) << 6) + u];
                doortop_rot_valid[idx] = 1;
        }
        return &doortop_rot_tex[idx][(tex_col_u & 63) << 6];
}

static void DrawDoorLeafSlice (byte dsp, int doorpage, int texture,
                               int door_bot, int door_top, int wh, int lift)
{
        if (dsp == CELL_ARCHWAY && door_top > TILE_UNIT_HEIGHT)
        {
                col_z_tex_shift = 0;
                col_mirror_top = true;
                DrawWallSlice(pixx, TILE_UNIT_HEIGHT, door_top, wh,
                              GetRotatedDoorTex(doorpage, (texture >> 6) & 63), col_ytop, col_ybot);
                col_mirror_top = false;
                if (door_bot < TILE_UNIT_HEIGHT)
                        DrawWallSlice(pixx, door_bot, TILE_UNIT_HEIGHT, wh,
                                      Pages + (doorpage << 12) + texture, col_ytop, col_ybot);
        }
        else
        {
                byte *slice_tex = (dsp == CELL_DOOR_TOP)
                                  ? GetRotatedDoorTex(doorpage, (texture >> 6) & 63)
                                  : (Pages + (doorpage << 12) + texture);
                col_z_tex_shift = lift;
                col_mirror_top = (dsp == CELL_DOOR_TOP || dsp == CELL_DOOR_SPLIT);
                DrawWallSlice(pixx, door_bot, door_top, wh, slice_tex, col_ytop, col_ybot);
                col_mirror_top = false;
                col_z_tex_shift = 0;
        }
}

/*
====================
=
= HitHorizDoor
=
====================
*/

int HitHorizDoor (void)
{
        int doorpage;
        int doornum;
        int texture;
        int wh;
        int dtx = (int)(xintercept >> TILESHIFT);
        byte dsp = (dtx >= 0 && dtx < mapwidth && ytile >= 0 && ytile < mapheight)
                   ? tileheight[dtx][ytile].special : (byte)CELL_ARCHWAY;

        doornum = tilehit&0x7f;
        if (dsp == CELL_DOOR_SPLIT)
        {
                word half_open = doorposition[doornum] >> 1;
                word u = (word)xintercept;
                word u_tex = (u < 0x8000u) ? (word)(u + half_open) : (word)(u - half_open);
                u_tex = (word)(u_tex + 0x8000u);
                texture = (u_tex >> 4) & 0xfc0;
        }
        else if (dsp == CELL_DOOR_TOP || dsp == CELL_DOOR_SWING)
                texture = (xintercept >> 4) & 0xfc0;
        else
                texture = ((xintercept-doorposition[doornum])>>4)&0xfc0;
        wh = CalcHeight();
        if (!hit_door_arch && !(dsp == CELL_DOOR_TOP && doorposition[doornum] > 0))
                wallheight[pixx] = wh;

        if (dsp == CELL_DOOR_SWING)
                doorpage = horizwall[12];
        else switch(doorobjlist[doornum].lock)
        {
                case dr_normal:
                        doorpage = DOORWALL;
                        break;
                case dr_lock1:
                case dr_lock2:
                case dr_lock3:
                case dr_lock4:
                        doorpage = DOORWALL+6;
                        break;
                case dr_elevator:
                        doorpage = DOORWALL+4;
                        break;
                default:
                        doorpage = DOORWALL;
                        break;
        }

        {
                int door_top = cur_ceilz;
                int door_bot = cur_floorz;
                int lift = 0;
                if (opt_arc && opt_high_ceil && dtx >= 0 && dtx < mapwidth && ytile >= 0 && ytile < mapheight &&
                    (tileheight[dtx][ytile].flags & TH_ARCH_CUTOUT))
                {
                        int u = (int)((xintercept >> 10) & 63);
                        door_top = cur_ceilz + arch_offset[u];
                }
                if (dsp == CELL_DOOR_TOP)
                {
                        int max_lift = ((door_top > cur_ceilz) ? (cur_ceilz + 32) : cur_ceilz) - cur_floorz;
                        lift = (int)(((long)(doorposition[doornum] + 1L) * (long)max_lift) >> 16);
                        door_bot = cur_floorz + lift;
                }
                col_dark_room = IsCellDark(dtx, ytile - ytilestep);
                DrawDoorLeafSlice(dsp, doorpage, texture, door_bot, door_top, wh, lift);
                col_dark_room = false;
                if (lift > 0)
                {
                        int y_bot_door = viewheight / 2 - (int)(((long)(door_bot - cur_viewz) * (long)wh) / 256L);
                        if (y_bot_door > col_ytop)
                                col_ytop = y_bot_door;
                        col_topdoor_wh[pixx] = wh;
                        col_topdoor_y[pixx] = (short)((y_bot_door < 0) ? 0 : y_bot_door);
                }
        }
        return wh;
}

//==========================================================================

/*
====================
=
= HitVertDoor
=
====================
*/

int HitVertDoor (void)
{
        int doorpage;
        int doornum;
        int texture;
        int wh;
        int dty = (int)(yintercept >> TILESHIFT);
        byte dsp = (xtile >= 0 && xtile < mapwidth && dty >= 0 && dty < mapheight)
                   ? tileheight[xtile][dty].special : (byte)CELL_ARCHWAY;

        doornum = tilehit&0x7f;
        if (dsp == CELL_DOOR_SPLIT)
        {
                word half_open = doorposition[doornum] >> 1;
                word u = (word)yintercept;
                word u_tex = (u < 0x8000u) ? (word)(u + half_open) : (word)(u - half_open);
                u_tex = (word)(u_tex + 0x8000u);
                texture = (u_tex >> 4) & 0xfc0;
        }
        else if (dsp == CELL_DOOR_TOP || dsp == CELL_DOOR_SWING)
                texture = (yintercept >> 4) & 0xfc0;
        else
                texture = ((yintercept-doorposition[doornum])>>4)&0xfc0;
        wh = CalcHeight();
        if (!hit_door_arch && !(dsp == CELL_DOOR_TOP && doorposition[doornum] > 0))
                wallheight[pixx] = wh;

        if (dsp == CELL_DOOR_SWING)
                doorpage = vertwall[12];
        else switch(doorobjlist[doornum].lock)
        {
                case dr_normal:
                        doorpage = DOORWALL+1;
                        break;
                case dr_lock1:
                case dr_lock2:
                case dr_lock3:
                case dr_lock4:
                        doorpage = DOORWALL+7;
                        break;
                case dr_elevator:
                        doorpage = DOORWALL+5;
                        break;
                default:
                        doorpage = DOORWALL+1;
                        break;
        }

        {
                int door_top = cur_ceilz;
                int door_bot = cur_floorz;
                int lift = 0;
                if (opt_arc && opt_high_ceil && xtile >= 0 && xtile < mapwidth && dty >= 0 && dty < mapheight &&
                    (tileheight[xtile][dty].flags & TH_ARCH_CUTOUT))
                {
                        int u = (int)((yintercept >> 10) & 63);
                        door_top = cur_ceilz + arch_offset[u];
                }
                if (dsp == CELL_DOOR_TOP)
                {
                        int max_lift = ((door_top > cur_ceilz) ? (cur_ceilz + 32) : cur_ceilz) - cur_floorz;
                        lift = (int)(((long)(doorposition[doornum] + 1L) * (long)max_lift) >> 16);
                        door_bot = cur_floorz + lift;
                }
                col_dark_room = IsCellDark(xtile - xtilestep, dty);
                DrawDoorLeafSlice(dsp, doorpage, texture, door_bot, door_top, wh, lift);
                col_dark_room = false;
                if (lift > 0)
                {
                        int y_bot_door = viewheight / 2 - (int)(((long)(door_bot - cur_viewz) * (long)wh) / 256L);
                        if (y_bot_door > col_ytop)
                                col_ytop = y_bot_door;
                        col_topdoor_wh[pixx] = wh;
                        col_topdoor_y[pixx] = (short)((y_bot_door < 0) ? 0 : y_bot_door);
                }
        }
        return wh;
}

//==========================================================================


/*
====================
=
= HitHorizPWall
=
= A pushable wall in action has been hit
=
====================
*/

void HitHorizPWall (void)
{
        int wallpic;
        int texture,offset,wh;

        texture = (xintercept>>4)&0xfc0;
        offset = pwallpos<<10;
        if (ytilestep == -1)
                yintercept += TILEGLOBAL-offset;
        else
        {
                texture = 0xfc0-texture;
                yintercept += offset;
        }
        
        wh = CalcHeight();
        if (!hit_door_arch)
                wallheight[pixx] = wh;
        wallpic = horizwall[pwalltile&63];
        {
                short wall_top = cur_ceilz;
                if (arch_niche_dir == 2 && arch_niche_ceilz > cur_ceilz)
                {
                        wall_top = cur_ceilz + arch_offset[(texture >> 6) & 63];
                        if (wall_top > arch_niche_ceilz)
                                wall_top = arch_niche_ceilz;
                }
                col_dark_room = IsCellDark((int)(xintercept >> TILESHIFT), ytile - ytilestep);
                DrawWallSliceWithUpper(pixx, cur_floorz, wall_top, wh, wallpic, texture, -1, col_ytop, col_ybot);
                col_dark_room = false;
        }
}

/*
====================
=
= HitVertPWall
=
= A pushable wall in action has been hit
=
====================
*/

void HitVertPWall (void)
{
        int wallpic;
        int texture,offset,wh;

        texture = (yintercept>>4)&0xfc0;
        offset = pwallpos<<10;
        if (xtilestep == -1)
        {
                xintercept += TILEGLOBAL-offset;
                texture = 0xfc0-texture;
        }
        else
                xintercept += offset;
                
        wh = CalcHeight();
        if (!hit_door_arch)
                wallheight[pixx] = wh;
        wallpic = vertwall[pwalltile&63];
        {
                short wall_top = cur_ceilz;
                if (arch_niche_dir == 1 && arch_niche_ceilz > cur_ceilz)
                {
                        wall_top = cur_ceilz + arch_offset[(texture >> 6) & 63];
                        if (wall_top > arch_niche_ceilz)
                                wall_top = arch_niche_ceilz;
                }
                col_dark_room = IsCellDark(xtile - xtilestep, (int)(yintercept >> TILESHIFT));
                DrawWallSliceWithUpper(pixx, cur_floorz, wall_top, wh, wallpic, texture, -1, col_ytop, col_ybot);
                col_dark_room = false;
        }
}

#define HitHorizBorder HitHorizWall
#define HitVertBorder HitVertWall

//==========================================================================

unsigned vgaCeiling[]=
{
#ifndef SPEAR
 0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0xbfbf,
 0x4e4e,0x4e4e,0x4e4e,0x1d1d,0x8d8d,0x4e4e,0x1d1d,0x2d2d,0x1d1d,0x8d8d,
 0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x1d1d,0x2d2d,0xdddd,0x1d1d,0x1d1d,0x9898,

 0x1d1d,0x9d9d,0x2d2d,0xdddd,0xdddd,0x9d9d,0x2d2d,0x4d4d,0x1d1d,0xdddd,
 0x7d7d,0x1d1d,0x2d2d,0x2d2d,0xdddd,0xd7d7,0x1d1d,0x1d1d,0x1d1d,0x2d2d,
 0x1d1d,0x1d1d,0x1d1d,0x1d1d,0xdddd,0xdddd,0x7d7d,0xdddd,0xdddd,0xdddd
#else
 0x6f6f,0x4f4f,0x1d1d,0xdede,0xdfdf,0x2e2e,0x7f7f,0x9e9e,0xaeae,0x7f7f,
 0x1d1d,0xdede,0xdfdf,0xdede,0xdfdf,0xdede,0xe1e1,0xdcdc,0x2e2e,0x1d1d,0xdcdc
#endif
};

/*
=====================
=
= VGAClearScreen
=
=====================
*/

extern unsigned char gamepal[];

static byte ceil_row_col[MAXSCANLINES];
static byte floor_row_col[MAXSCANLINES];
static int  shade_cached_ceil = -1;
static int  shade_cached_vh   = -1;
static boolean shade_cached_dark = false;

static byte FindClosestPaletteColor(int r, int g, int b)
{
        int i, dr, dg, db, dist;
        int best_dist = 0x7fffffff;
        byte best = 0;

        for (i = 0; i < 256; i++)
        {
                dr = r - (int)gamepal[i * 3];
                dg = g - (int)gamepal[i * 3 + 1];
                db = b - (int)gamepal[i * 3 + 2];
                dist = dr * dr + dg * dg + db * db;
                if (dist < best_dist)
                {
                        best_dist = dist;
                        best = (byte)i;
                }
        }
        return best;
}

static void BuildWallShadeLUT(void)
{
        int s, i;
        for (s = 0; s < 8; s++)
        {
                double factor = 1.0 - ((double)(s + 1) / 8.0) * 0.55;
                for (i = 0; i < 256; i++)
                {
                        int r = (int)((double)gamepal[i * 3] * factor);
                        int g = (int)((double)gamepal[i * 3 + 1] * factor);
                        int b = (int)((double)gamepal[i * 3 + 2] * factor);
                        wall_shade_lut[s][i] = FindClosestPaletteColor(r, g, b);
                }
        }
        for (i = 0; i < 256; i++)
        {
                half_bright_lut[i] = FindClosestPaletteColor(
                        ((int)gamepal[i * 3] * 3) >> 2,
                        ((int)gamepal[i * 3 + 1] * 3) >> 2,
                        ((int)gamepal[i * 3 + 2] * 3) >> 2);
        }
        for (s = 0; s < 8; s++)
        {
                for (i = 0; i < 256; i++)
                        dark_wall_shade_lut[s][i] = half_bright_lut[wall_shade_lut[s][i]];
        }
        for (i = 0; i < 256; i++)
                ident_lut[i] = (byte)i;
        wall_shade_built = true;
}

static byte Blend50(byte c1, byte c2)
{
        byte res;
        PROF_SCOPE(PROF_BLEND50);
        if (c1 == c2)
                return c1;
        if (blend50_valid[c1][c2 >> 3] & (1 << (c2 & 7)))
                return blend50_lut[c1][c2];
        res = FindClosestPaletteColor(
                ((int)gamepal[c1 * 3]     + (int)gamepal[c2 * 3])     >> 1,
                ((int)gamepal[c1 * 3 + 1] + (int)gamepal[c2 * 3 + 1]) >> 1,
                ((int)gamepal[c1 * 3 + 2] + (int)gamepal[c2 * 3 + 2]) >> 1);
        blend50_lut[c1][c2] = res;
        blend50_lut[c2][c1] = res;
        blend50_valid[c1][c2 >> 3] |= (1 << (c2 & 7));
        blend50_valid[c2][c1 >> 3] |= (1 << (c1 & 7));
        return res;
}

static void BuildPlaneShadeTables(byte ceil_col, byte floor_col, boolean dark_room)
{
        int half_h = viewheight / 2;
        int y, dy;
        double room_scale = dark_room ? 0.75 : 1.0;
        int cr = gamepal[ceil_col * 3];
        int cg = gamepal[ceil_col * 3 + 1];
        int cb = gamepal[ceil_col * 3 + 2];
        int fr = gamepal[floor_col * 3];
        int fg = gamepal[floor_col * 3 + 1];
        int fb = gamepal[floor_col * 3 + 2];

        for (y = 0; y < half_h; y++)
        {
                double t, dither;
                dy = half_h - 1 - y;
                t = (double)(dy + 1) / (double)half_h;
                // Smooth perspective falloff with subtle row dither
                t = sqrt(t);
                dither = (y & 1) ? 0.03 : -0.03;
                t += dither;
                if (t < 0.0) t = 0.0;
                if (t > 1.0) t = 1.0;
                t *= room_scale;

                ceil_row_col[y] = FindClosestPaletteColor(
                        (int)(cr * t), (int)(cg * t), (int)(cb * t));
        }

        for (y = half_h; y < viewheight; y++)
        {
                double t, dither;
                dy = y - half_h;
                t = (double)(dy + 1) / (double)half_h;
                t = sqrt(t);
                dither = (y & 1) ? 0.03 : -0.03;
                t += dither;
                if (t < 0.0) t = 0.0;
                if (t > 1.0) t = 1.0;
                t *= room_scale;

                floor_row_col[y] = FindClosestPaletteColor(
                        (int)(fr * t), (int)(fg * t), (int)(fb * t));
        }

        shade_cached_ceil = ceil_col;
        shade_cached_vh = viewheight;
        shade_cached_dark = dark_room;
}

void VGAClearScreen (void)
{
        byte ceiling = (byte)(vgaCeiling[gamestate.episode*10+mapon] & 0xff);
        byte floor_col = 0x19;
        int row_bytes = viewwidth >> 2;
        int half_h = viewheight >> 1;
        int y;
        byte *dst = vbuf;
        boolean dark_room = false;
        PROF_SCOPE(PROF_VGACLEAR);

        if (player && player->areanumber < NUMAREAS)
                dark_room = opt_room_light && !area_has_lamp[player->areanumber];

        VGAMAPMASK(15);

        if (!opt_planes)
        {
                if (!opt_floors)
                {
                        if (dark_room)
                        {
                                if (!wall_shade_built)
                                        BuildWallShadeLUT();
                                ceiling = half_bright_lut[ceiling];
                                floor_col = half_bright_lut[floor_col];
                        }
                        for (y = 0; y < half_h; y++)
                        {
                                memset(dst, ceiling, row_bytes);
                                dst += 80;
                        }
                        for (y = half_h; y < viewheight; y++)
                        {
                                memset(dst, floor_col, row_bytes);
                                dst += 80;
                        }
                }
                return;
        }

        if (!opt_floors)
        {
                if (shade_cached_ceil != (int)ceiling || shade_cached_vh != viewheight || shade_cached_dark != dark_room)
                        BuildPlaneShadeTables(ceiling, floor_col, dark_room);

                for (y = 0; y < half_h; y++)
                {
                        memset(dst, ceil_row_col[y], row_bytes);
                        dst += 80;
                }
                for (y = half_h; y < viewheight; y++)
                {
                        memset(dst, floor_row_col[y], row_bytes);
                        dst += 80;
                }
        }
}

static long plane_row_dist[3][MAXSCANLINES];
static long plane_row_step256[3][MAXSCANLINES];
static byte *plane_ceil_lit[3][MAXSCANLINES];
static byte *plane_ceil_dark[3][MAXSCANLINES];
static long floor_row_dist[MAXSCANLINES];
static long floor_row_step256[MAXSCANLINES];
static byte *floor_lit_lut[MAXSCANLINES];
static byte *floor_dark_lut[MAXSCANLINES];
static int plane_lut_vh = -1, plane_lut_vw = -1;
static long plane_lut_hn = -1, plane_lut_sc = -1;
static boolean plane_lut_opt = false;

static void BuildPlaneRowLUT(void)
{
        int half_h = viewheight >> 1;
        int shade_h = (half_h * 3) / 4;
        double dscale = (double)scale;
        int ci, y;
        static const double cdz_vals[3] = { 32.0, 64.0, 96.0 };

        if (!wall_shade_built)
                BuildWallShadeLUT();

        for (ci = 0; ci < 3; ci++)
        {
                double ceil_dz = cdz_vals[ci];
                double dz_scale = 32.0 / ceil_dz;
                for (y = 0; y < half_h; y++)
                {
                        double row_dy = (double)(half_h - y) - 0.5;
                        double row_dist = (ceil_dz * (double)heightnumerator) / row_dy;
                        int dy = half_h - 1 - y;
                        int dy_eq = (int)((double)dy * dz_scale);
                        plane_row_dist[ci][y] = (long)row_dist;
                        plane_row_step256[ci][y] = (long)((row_dist / dscale) * 256.0);
                        plane_ceil_lit[ci][y] = wall_shade_lut[1];
                        plane_ceil_dark[ci][y] = dark_wall_shade_lut[1];
                        if (opt_planes && shade_h > 0 && dy_eq < shade_h)
                        {
                                int s = (7 - (dy_eq * 8) / shade_h) + 2;
                                if (s < 1) s = 1;
                                if (s > 7) s = 7;
                                plane_ceil_lit[ci][y] = wall_shade_lut[s];
                                plane_ceil_dark[ci][y] = dark_wall_shade_lut[s];
                        }
                }
        }
        for (y = half_h; y < viewheight; y++)
        {
                double row_dy = (double)(y - half_h) + 0.5;
                double row_dist = (32.0 * (double)heightnumerator) / row_dy;
                int dy = y - half_h;
                floor_row_dist[y] = (long)row_dist;
                floor_row_step256[y] = (long)((row_dist / dscale) * 256.0);
                floor_lit_lut[y] = NULL;
                floor_dark_lut[y] = half_bright_lut;
                if (opt_planes && shade_h > 0 && dy < shade_h)
                {
                        int s = 7 - (dy * 8) / shade_h;
                        if (s < 0) s = 0;
                        if (s > 7) s = 7;
                        floor_lit_lut[y] = wall_shade_lut[s];
                        floor_dark_lut[y] = dark_wall_shade_lut[s];
                }
        }

        plane_lut_vh = viewheight;
        plane_lut_vw = viewwidth;
        plane_lut_hn = heightnumerator;
        plane_lut_sc = scale;
        plane_lut_opt = opt_planes;
}

static int IsCeilSpanUncov(int x, int y, int ci_req)
{
        int cnt = col_ceil_cnt[x];
        int k;
        for (k = 0; k < cnt; k++)
                if ((ci_req < 0 || col_ceil_ci[x][k] == (byte)ci_req) &&
                    y >= col_ceil_y0[x][k] && y <= col_ceil_y1[x][k])
                        return 1;
        return 0;
}

#ifndef USE_ASM
static void DrawPlaneSpanC(byte *dst, int count, long wx, long wy,
                           long step4_x, long step4_y,
                           byte **area_ftex, const byte *area_dark,
                           byte *lit_slut, byte *dark_slut,
                           byte *cur_ftex, byte *cur_slut)
{
        int prev_tx = -1, prev_ty = -1;
        int xb;
        for (xb = 0; xb < count; xb++)
        {
                int tx = (int)(wx >> 16);
                int ty = (int)(wy >> 16);
                byte col;

                if (tx != prev_tx || ty != prev_ty)
                {
                        prev_tx = tx;
                        prev_ty = ty;
                        if ((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight)
                        {
                                word atile = *(mapsegs[0] + (ty << mapshift) + tx);
                                if (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                                {
                                        int a = atile - AREATILE;
                                        cur_ftex = area_ftex[a];
                                        cur_slut = area_dark[a] ? dark_slut : lit_slut;
                                }
                        }
                }

                col = cur_ftex[((wx >> 4) & 0xfc0) + ((wy >> 10) & 63)];
                if (cur_slut)
                        col = cur_slut[col];
                *dst++ = col;
                wx += step4_x;
                wy += step4_y;
        }
}
#endif

static void SetupPlaneScanlines(const long *dist_tbl, const long *step256_tbl,
                                int y_beg, int y_end, long base_x_off_fp,
                                long *out_wx0, long *out_wy0,
                                long *out_sx, long *out_sy,
                                long *out_s4x, long *out_s4y)
{
        int y;
        for (y = y_beg; y <= y_end; y++)
        {
                long rdist = dist_tbl[y];
                long s256 = step256_tbl[y];
                long sx = FixedMul(s256, viewsin) >> 8;
                long sy = FixedMul(s256, viewcos) >> 8;
                out_sx[y] = sx;
                out_sy[y] = sy;
                out_s4x[y] = sx << 2;
                out_s4y[y] = sy << 2;
                out_wx0[y] = viewx + FixedMul(rdist, viewcos) + FixedMul(base_x_off_fp, sx);
                out_wy0[y] = viewy - FixedMul(rdist, viewsin) + FixedMul(base_x_off_fp, sy);
        }
}

#define MAX_PLANE_MIP_CACHE 64
static byte *plane_mip_src[MAX_PLANE_MIP_CACHE];
static byte  plane_tex64[MAX_PLANE_MIP_CACHE][4096];
static byte  plane_mip16[MAX_PLANE_MIP_CACHE][256];
static byte  plane_mip8[MAX_PLANE_MIP_CACHE][64];
static int   plane_mip_cnt = 0;
static byte *plane_mip_pages = NULL;
static byte  rgb444_pal_lut[4096];
static boolean rgb444_lut_built = false;

static void BuildRgb444PalLUT(void)
{
   int r, g, b;
   if(rgb444_lut_built) return;
   for(r = 0; r < 16; r++)
      for(g = 0; g < 16; g++)
         for(b = 0; b < 16; b++)
            rgb444_pal_lut[(r << 8) | (g << 4) | b] =
               FindClosestPaletteColor((r << 2) | (r >> 2), (g << 2) | (g >> 2), (b << 2) | (b >> 2));
   rgb444_lut_built = true;
}

static void GetOrBuildPlaneMip(byte *src64, byte **out64, byte **out16, byte **out8)
{
   int i, x, y, dx, dy;
   byte *t64, *m16, *m8;
   if(plane_mip_pages != Pages)
   {
      plane_mip_cnt = 0;
      plane_mip_pages = Pages;
   }
   for(i = 0; i < plane_mip_cnt; i++)
   {
      if(plane_mip_src[i] == src64)
      {
         *out64 = plane_tex64[i];
         *out16 = plane_mip16[i];
         *out8 = plane_mip8[i];
         return;
      }
   }
   if(plane_mip_cnt >= MAX_PLANE_MIP_CACHE)
   {
      *out64 = plane_tex64[0];
      *out16 = plane_mip16[0];
      *out8 = plane_mip8[0];
      return;
   }
   BuildRgb444PalLUT();
   i = plane_mip_cnt++;
   plane_mip_src[i] = src64;
   t64 = plane_tex64[i];
   m16 = plane_mip16[i];
   m8 = plane_mip8[i];
   /* Strip VSWAP wall-block edge bevel lines so tiled floors/ceilings have no 1-texel seams */
   memcpy(t64, src64, 4096);
   for(x = 0; x < 64; x++)
   {
      int base = x << 6;
      t64[base + 0]  = t64[base + 2];
      t64[base + 1]  = t64[base + 2];
      t64[base + 62] = t64[base + 60];
      t64[base + 63] = t64[base + 60];
   }
   for(y = 0; y < 64; y++)
   {
      t64[(0 << 6) + y]  = t64[(1 << 6) + y];
      t64[(63 << 6) + y] = t64[(62 << 6) + y];
   }
   for(x = 0; x < 16; x++)
   {
      for(y = 0; y < 16; y++)
      {
         int sr = 0, sg = 0, sb = 0;
         for(dx = 0; dx < 4; dx++)
         {
            const byte *colp = t64 + (((x << 2) + dx) << 6) + (y << 2);
            for(dy = 0; dy < 4; dy++)
            {
               byte c = colp[dy];
               sr += gamepal[c * 3];
               sg += gamepal[c * 3 + 1];
               sb += gamepal[c * 3 + 2];
            }
         }
         m16[(x << 4) | y] = rgb444_pal_lut[((sr >> 6) << 8) | ((sg >> 6) << 4) | (sb >> 6)];
      }
   }
   for(x = 0; x < 8; x++)
   {
      for(y = 0; y < 8; y++)
      {
         int sr = 0, sg = 0, sb = 0;
         for(dx = 0; dx < 2; dx++)
         {
            for(dy = 0; dy < 2; dy++)
            {
               byte c = m16[(((x << 1) + dx) << 4) | ((y << 1) + dy)];
               sr += gamepal[c * 3];
               sg += gamepal[c * 3 + 1];
               sb += gamepal[c * 3 + 2];
            }
         }
         m8[(x << 3) | y] = rgb444_pal_lut[((sr >> 4) << 8) | ((sg >> 4) << 4) | (sb >> 4)];
      }
   }
   *out64 = t64;
   *out16 = m16;
   *out8 = m8;
}

#ifndef USE_ASM
static void DrawPlaneSpanMipC(byte *dst, int count, long wx, long wy,
                              long step4_x, long step4_y,
                              byte **area_ftex, const byte *area_dark,
                              byte *lit_slut, byte *dark_slut,
                              byte *cur_ftex, byte *cur_slut, int mip_lvl)
{
   int prev_tx = -1, prev_ty = -1;
   int xb;
   for(xb = 0; xb < count; xb++)
   {
      int tx = (int)(wx >> 16);
      int ty = (int)(wy >> 16);
      byte col;
      if(tx != prev_tx || ty != prev_ty)
      {
         prev_tx = tx; prev_ty = ty;
         if((unsigned)tx < (unsigned)mapwidth && (unsigned)ty < (unsigned)mapheight)
         {
            word atile = *(mapsegs[0] + (ty << mapshift) + tx);
            if(atile >= AREATILE && atile < AREATILE + NUMAREAS)
            {
               int a = atile - AREATILE;
               cur_ftex = area_ftex[a];
               cur_slut = area_dark[a] ? dark_slut : lit_slut;
            }
         }
      }
      if(mip_lvl == 1)
         col = cur_ftex[((wx >> 8) & 0xf0) | ((wy >> 12) & 15)];
      else
         col = cur_ftex[((wx >> 10) & 0x38) | ((wy >> 13) & 7)];
      if(cur_slut) col = cur_slut[col];
      *dst++ = col;
      wx += step4_x; wy += step4_y;
   }
}
#endif

#ifdef USE_ASM
#define EMIT_PLANE_SPAN(dst_ptr, span_len, wx_val, wy_val) \
        ((mip_lvl == 2) \
         ? AsmDrawPlaneRowMip8((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, mapsegs[0], \
                               row_ftex, area_dark, lit_slut ? lit_slut : ident_lut, dark_slut, \
                               cur_ftex, cur_slut ? cur_slut : ident_lut) \
         : ((mip_lvl == 1) \
            ? AsmDrawPlaneRowMip16((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, mapsegs[0], \
                                   row_ftex, area_dark, lit_slut ? lit_slut : ident_lut, dark_slut, \
                                   cur_ftex, cur_slut ? cur_slut : ident_lut) \
            : AsmDrawPlaneRow((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, mapsegs[0], \
                              row_ftex, area_dark, lit_slut ? lit_slut : ident_lut, dark_slut, \
                              cur_ftex, cur_slut ? cur_slut : ident_lut)))
#else
#define EMIT_PLANE_SPAN(dst_ptr, span_len, wx_val, wy_val) \
        ((mip_lvl > 0) \
         ? DrawPlaneSpanMipC((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, \
                             row_ftex, area_dark, lit_slut, dark_slut, cur_ftex, cur_slut, mip_lvl) \
         : DrawPlaneSpanC((dst_ptr), (span_len), (wx_val), (wy_val), step4_x, step4_y, \
                          row_ftex, area_dark, lit_slut, dark_slut, cur_ftex, cur_slut))
#endif

static void DrawTexturedFloor(void)
{
        int half_h = viewheight >> 1;
        int row_bytes = viewwidth >> 2;
        int half_w = viewwidth >> 1;
        int ceil_end_y = (span_max_ceil_y < half_h) ? span_max_ceil_y : (half_h - 1);
        int floor_beg_y = (span_min_floor_y >= half_h) ? span_min_floor_y : half_h;
        int y, p, a;
        int def_area = 0;
        int ci = 0;
        byte *area_ftex[NUMAREAS];
        byte *area_ftex16[NUMAREAS];
        byte *area_ftex8[NUMAREAS];
        byte area_dark[NUMAREAS];
        long base_x_off_fp;
        PROF_SCOPE(PROF_TEX_PLANES);

        if (!opt_floors)
                return;
        if (ceil_end_y < 0 && floor_beg_y >= viewheight)
                return;

        if (plane_lut_vh != viewheight || plane_lut_vw != viewwidth ||
            plane_lut_hn != heightnumerator || plane_lut_sc != scale ||
            plane_lut_opt != opt_planes)
                BuildPlaneRowLUT();

        if (player && player->areanumber < NUMAREAS)
                def_area = player->areanumber;

        if (opt_high_ceil)
        {
                int ctx = focaltx, cty = focalty;
                if (ctx < 0 || ctx >= mapwidth || cty < 0 || cty >= mapheight ||
                    (tilemap[ctx][cty] != 0 && !(tilemap[ctx][cty] & 0x80)))
                {
                        ctx = player ? (int)player->tilex : -1;
                        cty = player ? (int)player->tiley : -1;
                }
                if (ctx >= 0 && ctx < mapwidth && cty >= 0 && cty < mapheight &&
                    tileheight[ctx][cty].ceilz > TILE_UNIT_HEIGHT)
                {
                        int dz = tileheight[ctx][cty].ceilz - 32;
                        if (dz >= 96) ci = 2;
                        else if (dz >= 64) ci = 1;
                }
        }

        for (a = 0; a < NUMAREAS; a++)
        {
                GetOrBuildPlaneMip(Pages + (area_floor_tex[a] << 12), &area_ftex[a], &area_ftex16[a], &area_ftex8[a]);
                area_dark[a] = opt_room_light && !area_has_lamp[a];
        }

        base_x_off_fp = ((long)(-half_w) << 16) + 0x8000L;
        {
                static long row_cwx0[3][MAXSCANLINES], row_cwy0[3][MAXSCANLINES];
                static long row_csx[3][MAXSCANLINES], row_csy[3][MAXSCANLINES];
                static long row_cs4x[3][MAXSCANLINES], row_cs4y[3][MAXSCANLINES];
                static long row_fwx0[MAXSCANLINES], row_fwy0[MAXSCANLINES];
                static long row_fsx[MAXSCANLINES], row_fsy[MAXSCANLINES];
                static long row_fs4x[MAXSCANLINES], row_fs4y[MAXSCANLINES];
                boolean multi_ci = (span_ceil_ci_mask & (span_ceil_ci_mask - 1)) != 0;
                int c_idx;
                int row_max_cy[3];

                if (ceil_end_y >= 0)
                {
                        if (!multi_ci)
                        {
                                if (span_ceil_ci_mask == 4) ci = 2;
                                else if (span_ceil_ci_mask == 2) ci = 1;
                                else if (span_ceil_ci_mask == 1) ci = 0;
                                row_max_cy[ci] = ceil_end_y;
                                SetupPlaneScanlines(plane_row_dist[ci], plane_row_step256[ci],
                                                    0, ceil_end_y, base_x_off_fp,
                                                    row_cwx0[ci], row_cwy0[ci],
                                                    row_csx[ci], row_csy[ci],
                                                    row_cs4x[ci], row_cs4y[ci]);
                        }
                        else
                        {
                                for (c_idx = 0; c_idx < 3; c_idx++)
                                {
                                        int max_cy;
                                        if (!(span_ceil_ci_mask & (1 << c_idx)))
                                                continue;
                                        max_cy = (span_ceil_max_y[c_idx] < half_h) ? span_ceil_max_y[c_idx] : (half_h - 1);
                                        row_max_cy[c_idx] = max_cy;
                                        SetupPlaneScanlines(plane_row_dist[c_idx], plane_row_step256[c_idx],
                                                            0, max_cy, base_x_off_fp,
                                                            row_cwx0[c_idx], row_cwy0[c_idx],
                                                            row_csx[c_idx], row_csy[c_idx],
                                                            row_cs4x[c_idx], row_cs4y[c_idx]);
                                }
                        }
                }
                if (floor_beg_y < viewheight)
                        SetupPlaneScanlines(floor_row_dist, floor_row_step256,
                                            floor_beg_y, viewheight - 1, base_x_off_fp,
                                            row_fwx0, row_fwy0,
                                            row_fsx, row_fsy,
                                            row_fs4x, row_fs4y);

        for (p = 0; p < 4; p++)
        {
                VGAMAPMASK(1 << p);
                if (ceil_end_y >= 0)
                {
                PROF_SCOPE(PROF_TEX_CEIL);
                for (c_idx = 0; c_idx < 3; c_idx++)
                {
                        int max_cy, ci_req;
                        if (multi_ci)
                        {
                                if (!(span_ceil_ci_mask & (1 << c_idx)))
                                        continue;
                                ci_req = c_idx;
                        }
                        else
                        {
                                if (c_idx != ci)
                                        continue;
                                ci_req = -1;
                        }
                        max_cy = row_max_cy[c_idx];
                for (y = 0; y <= max_cy; y++)
                {
                        long wx = row_cwx0[c_idx][y];
                        long wy = row_cwy0[c_idx][y];
                        long step4_x = row_cs4x[c_idx][y];
                        long step4_y = row_cs4y[c_idx][y];
                        long step_mag = labs(row_csx[c_idx][y]) + labs(row_csy[c_idx][y]);
                        int mip_lvl = (step_mag >= 8192L) ? 2 : ((step_mag >= 4096L) ? 1 : 0);
                        byte **row_ftex = (mip_lvl == 2) ? area_ftex8 : ((mip_lvl == 1) ? area_ftex16 : area_ftex);
                        byte *dst = vbuf + y * 80;
                        byte *lit_slut = plane_ceil_lit[c_idx][y];
                        byte *dark_slut = plane_ceil_dark[c_idx][y];
                        byte *cur_ftex = row_ftex[def_area];
                        byte *cur_slut = area_dark[def_area] ? dark_slut : lit_slut;

                        if (!multi_ci && y < span_min_ceil_cov_y)
                        {
                                EMIT_PLANE_SPAN(dst, row_bytes, wx, wy);
                        }
                        else
                        {
                                int xcur = 0;
                                int px = p;
                                int x0, len;
                                while (xcur < row_bytes)
                                {
                                        while (xcur < row_bytes && !IsCeilSpanUncov(px, y, ci_req))
                                        {
                                                xcur++;
                                                px += 4;
                                        }
                                        if (xcur >= row_bytes)
                                                break;
                                        x0 = xcur;
                                        while (xcur < row_bytes && IsCeilSpanUncov(px, y, ci_req))
                                        {
                                                xcur++;
                                                px += 4;
                                        }
                                        len = xcur - x0;
                                        EMIT_PLANE_SPAN(dst + x0, len,
                                                        wx + (long)x0 * step4_x, wy + (long)x0 * step4_y);
                                }
                        }
                        row_cwx0[c_idx][y] += row_csx[c_idx][y];
                        row_cwy0[c_idx][y] += row_csy[c_idx][y];
                }
                }
                }
                if (floor_beg_y < viewheight)
                {
                PROF_SCOPE(PROF_TEX_FLOOR);
                for (y = floor_beg_y; y < viewheight; y++)
                {
                        long wx = row_fwx0[y];
                        long wy = row_fwy0[y];
                        long step4_x = row_fs4x[y];
                        long step4_y = row_fs4y[y];
                        long step_mag = labs(row_fsx[y]) + labs(row_fsy[y]);
                        int mip_lvl = (step_mag >= 8192L) ? 2 : ((step_mag >= 4096L) ? 1 : 0);
                        byte **row_ftex = (mip_lvl == 2) ? area_ftex8 : ((mip_lvl == 1) ? area_ftex16 : area_ftex);
                        byte *dst = vbuf + y * 80;
                        byte *lit_slut = floor_lit_lut[y];
                        byte *dark_slut = floor_dark_lut[y];
                        byte *cur_ftex = row_ftex[def_area];
                        byte *cur_slut = area_dark[def_area] ? dark_slut : lit_slut;

                        if (y >= span_max_floor_y && y < span_min_floor_cap)
                        {
                                EMIT_PLANE_SPAN(dst, row_bytes, wx, wy);
                        }
                        else
                        {
                                int xcur = 0;
                                int px = p;
                                int x0, len;
                                while (xcur < row_bytes)
                                {
                                        while (xcur < row_bytes && (col_floor_y0[px] > y || y >= col_floor_cap[px]))
                                        {
                                                xcur++;
                                                px += 4;
                                        }
                                        if (xcur >= row_bytes)
                                                break;
                                        x0 = xcur;
                                        while (xcur < row_bytes && col_floor_y0[px] <= y && y < col_floor_cap[px])
                                        {
                                                xcur++;
                                                px += 4;
                                        }
                                        len = xcur - x0;
                                        EMIT_PLANE_SPAN(dst + x0, len,
                                                        wx + (long)x0 * step4_x, wy + (long)x0 * step4_y);
                                }
                        }
                        row_fwx0[y] += row_fsx[y];
                        row_fwy0[y] += row_fsy[y];
                }
                }
        }
        }
}
#undef EMIT_PLANE_SPAN

//==========================================================================

/*
=====================
=
= CalcRotate
=
=====================
*/

int     CalcRotate (objtype *ob)
{
        int     angle,viewangle;

        // this isn't exactly correct, as it should vary by a trig value,
        // but it is close enough with only eight rotations

        viewangle = player->angle + (centerx - ob->viewx)/8;

        if (ob->obclass == rocketobj || ob->obclass == hrocketobj)
                angle =  (viewangle-180)- ob->angle;
        else
                angle =  (viewangle-180)- dirangle[ob->dir];

        angle+=ANGLES/16;
        while (angle>=ANGLES)
                angle-=ANGLES;
        while (angle<0)
                angle+=ANGLES;

        if (ob->state->rotate == 2)             // 2 rotation pain frame
                return 0;               // pain with shooting frame bugfix

        return angle/(ANGLES/8);
}


#define COL_SPR_TOP_H   12
#define COL_SPR_MID_Y0  20
#define COL_SPR_MID_H   13
#define COL_SPR_BOT_Y0  52
#define COL_SPR_BOT_H   12

static void DecodeSpriteColumn64 (const t_compshape *shape, const word *cline, short col_tex[64])
{
        const word *line = cline;
        int y;
        for (y = 0; y < 64; y++)
                col_tex[y] = -1;
        while (*line)
        {
                unsigned starty = (*(line + 2)) >> 1;
                unsigned endy = (*line) >> 1;
                short newstart = (short)(*(line + 1));
                unsigned j;
                if (endy > 64) endy = 64;
                for (j = starty; j < endy; j++)
                        col_tex[j] = (short)((const byte *)shape)[newstart + (int)j];
                line += 3;
        }
}

static void EmitTallColumnSlice (int lpix, const short col_tex[64],
                                 int col_h, int top_y, int bot_y,
                                 int pclip_top, int pclip_bot, const byte *curshades)
{
        int span_y = bot_y - top_y;
        int k_start, k_end, k, prev_y;
        int bot_start_k = col_h - COL_SPR_BOT_H;

        if (col_h <= 0 || span_y <= 0 || bot_y <= pclip_top || top_y >= pclip_bot)
                return;

        k_start = 0;
        if (top_y < pclip_top)
        {
                k_start = (int)(((long)(pclip_top - top_y) * (long)col_h) / (long)span_y);
                if (k_start > 0) k_start--;
        }
        k_end = col_h;
        if (bot_y > pclip_bot)
        {
                k_end = (int)(((long)(pclip_bot - top_y) * (long)col_h) / (long)span_y) + 2;
                if (k_end > col_h) k_end = col_h;
        }
        if (k_start >= k_end)
                return;

        prev_y = top_y + (int)(((long)k_start * (long)span_y) / (long)col_h);
        for (k = k_start; k < k_end; k++)
        {
                int scrstarty = prev_y;
                int screndy = top_y + (int)(((long)(k + 1) * (long)span_y) / (long)col_h);
                int src_j;
                short rawcol;
                prev_y = screndy;
                if (screndy <= pclip_top) continue;
                if (scrstarty >= pclip_bot) break;
                if (scrstarty < pclip_top) scrstarty = pclip_top;
                if (screndy > pclip_bot) screndy = pclip_bot;
                if (scrstarty >= screndy) continue;

                if (k < COL_SPR_TOP_H)
                        src_j = k;
                else if (k >= bot_start_k)
                        src_j = COL_SPR_BOT_Y0 + (k - bot_start_k);
                else
                        src_j = COL_SPR_MID_Y0 + ((k - COL_SPR_TOP_H) % COL_SPR_MID_H);

                rawcol = col_tex[src_j];
                if (rawcol >= 0)
                {
                        byte *vmem = vbuf + scrstarty * 80 + (lpix >> 2);
#ifdef SHADE_COUNT
                        byte col = curshades[rawcol];
#else
                        byte col = (byte)rawcol;
                        (void)curshades;
#endif
                        while (scrstarty < screndy)
                        {
                                *vmem = col;
                                vmem += 80;
                                scrstarty++;
                        }
                }
        }
}

#define SPR_CLS_NONE        0
#define SPR_CLS_COLUMN      1
#define SPR_CLS_SPLIT_CEIL  2
#define SPR_CLS_HANG_CEIL   3

static int spr_clip_ymin = 0;
static int spr_clip_ymax = 64;
static short cur_sprite_z = 0;
static signed char spr_class_cache[1024];
static byte spr_split_cache[1024];
static boolean spr_class_cache_init = false;

static byte ClassifyStaticSprite (int shapenum, boolean is_blocking, byte *out_split_y)
{
        t_compshape *shape;
        word *cmdptr, *line;
        byte row_w[64];
        int i, y, first_on = -1, last_on = -1;
        int best_gap_start = -1, best_gap_end = -1, best_gap_len = 0;
        int cur_gs = -1, mid_w = 0;
        byte cls = SPR_CLS_NONE;
        byte spy = 0;

        if (out_split_y) *out_split_y = 0;
        if (shapenum < 0 || shapenum >= 1024)
                return SPR_CLS_NONE;
        if (!spr_class_cache_init)
        {
                memset(spr_class_cache, -1, sizeof(spr_class_cache));
                memset(spr_split_cache, 0, sizeof(spr_split_cache));
                spr_class_cache_init = true;
        }
        if (spr_class_cache[shapenum] >= 0)
        {
                if (out_split_y) *out_split_y = spr_split_cache[shapenum];
                return (byte)spr_class_cache[shapenum];
        }

        shape = (t_compshape *)(Pages + ((PMSpriteStart + shapenum) << 12));
        if (shape->leftpix > shape->rightpix || shape->rightpix >= 64)
        {
                spr_class_cache[shapenum] = SPR_CLS_NONE;
                return SPR_CLS_NONE;
        }

        memset(row_w, 0, sizeof(row_w));
        cmdptr = (word *)shape->dataofs;
        for (i = shape->leftpix; i <= shape->rightpix; i++, cmdptr++)
        {
                int guard = 0;
                line = (word *)((byte *)shape + *cmdptr);
                while (*line && guard++ < 32)
                {
                        int sy = (*(line + 2)) >> 1;
                        int ey = (*line) >> 1;
                        if (sy < 0) sy = 0;
                        if (ey > 64) ey = 64;
                        for (y = sy; y < ey; y++)
                                row_w[y]++;
                        line += 3;
                }
        }

        for (y = 0; y < 64; y++)
        {
                if (row_w[y] > 0)
                {
                        if (first_on < 0) first_on = y;
                        last_on = y;
                }
                if (y >= 20 && y < 36 && (int)row_w[y] > mid_w)
                        mid_w = (int)row_w[y];
        }

        if (first_on >= 0 && last_on > first_on + 8)
        {
                for (y = first_on; y <= last_on; y++)
                {
                        if (row_w[y] == 0)
                        {
                                if (cur_gs < 0)
                                        cur_gs = y;
                        }
                        else if (cur_gs >= 0)
                        {
                                int glen = y - cur_gs;
                                if (glen > best_gap_len)
                                {
                                        best_gap_len = glen;
                                        best_gap_start = cur_gs;
                                        best_gap_end = y;
                                }
                                cur_gs = -1;
                        }
                }
        }

        /* Explicit known official columns (Wolf3D WL6/WL1 & Spear of Destiny SOD)
           plus geometric auto-detection for custom VSWAP / Mission Pack columns */
        if (shapenum == SPR_STAT_7
#ifdef SPEAR
            || shapenum == SPR_STAT_48
#endif
            || (is_blocking && first_on == 0 && last_on >= 62 &&
                best_gap_len == 0 && row_w[0] >= 16 &&
                (row_w[62] >= 16 || row_w[63] >= 16) &&
                mid_w >= 14 && mid_w <= 44))
        {
                cls = SPR_CLS_COLUMN;
        }
        /* Explicit ceiling lamps (Chandelier, Ceiling Light, SOD Red Light)
           plus geometric auto-detection for non-blocking ceiling fixtures with floor glow/shadow */
        else if (shapenum == SPR_STAT_4 || shapenum == SPR_STAT_14
#ifdef SPEAR
                 || shapenum == SPR_STAT_40
#endif
                 || (!is_blocking && first_on == 0 && best_gap_len >= 8 &&
                     best_gap_start > first_on && best_gap_end <= last_on))
        {
                if (best_gap_len >= 8 && best_gap_start > first_on && best_gap_end <= last_on)
                {
                        cls = SPR_CLS_SPLIT_CEIL;
                        spy = (byte)best_gap_end;
                }
                else
                {
                        cls = SPR_CLS_HANG_CEIL;
                }
        }
        /* Pure non-blocking ceiling-hanging fixtures (e.g., hanging utensils with no floor shadow) */
        else if (!is_blocking && first_on == 0 && last_on <= 40)
        {
                cls = SPR_CLS_HANG_CEIL;
        }

        spr_class_cache[shapenum] = (signed char)cls;
        spr_split_cache[shapenum] = spy;
        if (out_split_y) *out_split_y = spy;
        return cls;
}

void ScaleShape (int xcenter, int shapenum, unsigned height)
{
        t_compshape   *shape;
        unsigned scale,pixheight;
        unsigned starty,endy;
        word *cmdptr;
        word *cline;
        word *line;
        byte *vmem;
        int actx,i,upperedge;
        short newstart;
        int scrstarty,screndy,j,lpix,rpix,pixcnt,ycnt;
        byte col;
#ifdef SHADE_COUNT
        byte shade;
        byte *curshades;
#endif

        shape=(t_compshape *)(Pages+((PMSpriteStart+shapenum)<<12));

        scale=height>>3;                 // low three bits are fractional
        if(!scale/* || scale>maxscale*/) return;   // too close or far away

#ifdef SHADE_COUNT
        switch(shapenum)
        {
                case 5:
                case 6:
                case 16:
                case 437:
                        shade=0;   // let lamps "shine" in the dark
                        break;
                default:
                        shade=(scale<<2)/((maxscaleshl2>>8)+1+LSHADE_flag);
                        if(shade>32) shade=32;
                        else if(shade<1) shade=1;
                        shade=32-shade;
                        break;
        }
        curshades=shadetable[shade];
#endif

        pixheight=scale*2;
        actx=xcenter-scale;
        upperedge = viewheight / 2 - (int)(((long)(cur_sprite_z + TILE_UNIT_HEIGHT - cur_viewz) * (long)height) / 256L);

        cmdptr=(word *) shape->dataofs;

        for(i=shape->leftpix,pixcnt=i*pixheight,rpix=(pixcnt>>6)+actx;i<=shape->rightpix;i++,cmdptr++)
        {
                lpix=rpix;
                if(lpix>=viewwidth) break;
                pixcnt+=pixheight;
                rpix=(pixcnt>>6)+actx;
                if(lpix!=rpix && rpix>0)
                {
                        if(lpix<0) lpix=0;
                        if(rpix>viewwidth) rpix=viewwidth,i=shape->rightpix+1;
                        cline=(word *)((byte *)shape + *cmdptr);
                        while(lpix<rpix)
                        {
                                if(wallheight[lpix]<=height)
                                {
                                        VGAMAPMASK(1<<(lpix&3));
                                        line=cline;
                                        while(*line)
                                        {
                                                starty=(*(line+2))>>1;
                                                endy=(*line)>>1;
                                                newstart=(*(line+1));
                                                if((int)starty < spr_clip_ymin) starty = (unsigned)spr_clip_ymin;
                                                if((int)endy > spr_clip_ymax) endy = (unsigned)spr_clip_ymax;
                                                if(starty >= endy)
                                                {
                                                        line+=3;
                                                        continue;
                                                }
                                                j=starty;
                                                ycnt=j*pixheight;
                                                screndy=(ycnt>>6)+upperedge;
                                                if(screndy<0) vmem=vbuf+(lpix>>2);
                                                else vmem=vbuf+screndy*80+(lpix>>2);
                                                for(;j<endy;j++)
                                                {
                                                        scrstarty=screndy;
                                                        ycnt+=pixheight;
                                                        screndy=(ycnt>>6)+upperedge;
                                                        if(scrstarty!=screndy && screndy>0)
                                                        {
#ifdef SHADE_COUNT
                                                                col=curshades[((byte _seg *)shape)[newstart+j]];
#else
                                                                col=((byte *)shape)[newstart+j];
#endif
                                                                if(scrstarty<0) scrstarty=0;
                                                                if(screndy>viewheight) screndy=viewheight,j=endy;
                                                                {
                                                                        int draw_end = screndy;
                                                                        if(col_botdoor_wh[lpix]>(int)height && draw_end > col_botdoor_y[lpix])
                                                                                draw_end = col_botdoor_y[lpix];
                                                                        if(col_topdoor_wh[lpix]>(int)height)
                                                                        {
                                                                                int clip_y = col_topdoor_y[lpix];
                                                                                int y_skip_to = (draw_end < clip_y) ? draw_end : clip_y;
                                                                                if(scrstarty < y_skip_to)
                                                                                {
                                                                                        vmem += (y_skip_to - scrstarty) * 80;
                                                                                        scrstarty = y_skip_to;
                                                                                }
                                                                        }
                                                                        while(scrstarty<draw_end)
                                                                        {
                                                                                *vmem=col;
                                                                                vmem+=80;
                                                                                scrstarty++;
                                                                        }
                                                                        if(scrstarty < screndy)
                                                                                vmem += (screndy - scrstarty) * 80;
                                                                }
                                                        }
                                                }
                                                line+=3;
                                        }
                                }
                                lpix++;
                        }
                }
        }
}

static void ScaleTallColumnShape (int xcenter, int shapenum, unsigned height, short base_z, short top_z)
{
        t_compshape *shape;
        unsigned scale, pixheight;
        word *cmdptr;
        word *cline;
        int actx, i, lpix, rpix, pixcnt;
        int top_y, bot_y, col_h, half_vh;
        short col_tex[64];
#ifdef SHADE_COUNT
        byte shade;
        byte *curshades;
#else
        const byte *curshades = NULL;
#endif

        col_h = (int)(top_z - base_z);
        if (col_h <= TILE_UNIT_HEIGHT)
        {
                ScaleShape(xcenter, shapenum, height);
                return;
        }

        shape = (t_compshape *)(Pages + ((PMSpriteStart + shapenum) << 12));
        scale = height >> 3;
        if (!scale) return;

#ifdef SHADE_COUNT
        shade = (byte)((scale << 2) / ((maxscaleshl2 >> 8) + 1 + LSHADE_flag));
        if (shade > 32) shade = 32;
        else if (shade < 1) shade = 1;
        shade = (byte)(32 - shade);
        curshades = shadetable[shade];
#endif

        pixheight = scale * 2;
        actx = xcenter - (int)scale;
        half_vh = viewheight / 2;
        top_y = half_vh - (int)(((long)(top_z - cur_viewz) * (long)height) / 256L);
        bot_y = half_vh - (int)(((long)(base_z - cur_viewz) * (long)height) / 256L);
        if (bot_y <= top_y || bot_y <= 0 || top_y >= viewheight)
                return;

        cmdptr = (word *)shape->dataofs;
        for (i = shape->leftpix, pixcnt = i * (int)pixheight, rpix = (pixcnt >> 6) + actx;
             i <= shape->rightpix; i++, cmdptr++)
        {
                lpix = rpix;
                if (lpix >= viewwidth) break;
                pixcnt += (int)pixheight;
                rpix = (pixcnt >> 6) + actx;
                if (lpix != rpix && rpix > 0)
                {
                        boolean decoded = false;
                        if (lpix < 0) lpix = 0;
                        if (rpix > viewwidth) { rpix = viewwidth; i = shape->rightpix + 1; }
                        cline = (word *)((byte *)shape + *cmdptr);
                        while (lpix < rpix)
                        {
                                if (wallheight[lpix] <= height)
                                {
                                        int pclip_top = 0, pclip_bot = viewheight;
                                        if (col_topdoor_wh[lpix] > (int)height && col_topdoor_y[lpix] > pclip_top)
                                                pclip_top = col_topdoor_y[lpix];
                                        if (col_botdoor_wh[lpix] > (int)height && col_botdoor_y[lpix] < pclip_bot)
                                                pclip_bot = col_botdoor_y[lpix];
                                        if (!decoded)
                                        {
                                                DecodeSpriteColumn64(shape, cline, col_tex);
                                                decoded = true;
                                        }
                                        VGAMAPMASK(1 << (lpix & 3));
                                        EmitTallColumnSlice(lpix, col_tex, col_h,
                                                            top_y, bot_y, pclip_top, pclip_bot, curshades);
                                }
                                lpix++;
                        }
                }
        }
}

void SimpleScaleShape (int xcenter, int shapenum, unsigned height)
{
        t_compshape   *shape;
        unsigned scale,pixheight;
        unsigned starty,endy;
        word *cmdptr;
        word *cline;
        word *line;
        int actx,i,upperedge;
        short newstart;
        int scrstarty,screndy,j,lpix,rpix,pixcnt,ycnt;
        byte mask,col;
        byte *vmem;

        shape=(t_compshape *)(Pages+((PMSpriteStart+shapenum)<<12));

        scale=height>>1;                 // low three bits are fractional
        if(!scale/* || scale>maxscale*/) return;   // too close or far away

        pixheight=scale*2;
        actx=xcenter-scale;
        upperedge = viewheight / 2 - scale;

        cmdptr=shape->dataofs;

        for(i=shape->leftpix,pixcnt=i*pixheight,rpix=(pixcnt>>6)+actx;i<=shape->rightpix;i++,cmdptr++)
        {
                lpix=rpix;
                if(lpix>=viewwidth) break;
                pixcnt+=pixheight;
                rpix=(pixcnt>>6)+actx;
                if(lpix!=rpix && rpix>0)
                {
                        if(lpix<0) lpix=0;
                        if(rpix>viewwidth) rpix=viewwidth,i=shape->rightpix+1;
                        cline=(word *)((byte *)shape + *cmdptr);
                        while(lpix<rpix)
                        {
                                mask=1<<(lpix&3);
                                VGAMAPMASK(mask);
                                line=cline;
                                while(*line)
                                {
                                        starty=(*(line+2))>>1;
                                        endy=(*line)>>1;
                                        newstart=(*(line+1));
                                        j=starty;
                                        ycnt=j*pixheight;
                                        screndy=(ycnt>>6)+upperedge;
                                        if(screndy<0) vmem=vbuf+(lpix>>2);
                                        else vmem=vbuf+screndy*80+(lpix>>2);
                                        for(;j<endy;j++)
                                        {
                                                scrstarty=screndy;
                                                ycnt+=pixheight;
                                                screndy=(ycnt>>6)+upperedge;
                                                if(scrstarty!=screndy && screndy>0)
                                                {
                                                        col=((byte *)shape)[newstart+j];
                                                        if(scrstarty<0) scrstarty=0;
                                                        if(screndy>viewheight) screndy=viewheight,j=endy;

                                                        while(scrstarty<screndy)
                                                        {
                                                                *vmem=col;
                                                                vmem+=80;
                                                                scrstarty++;
                                                        }
                                                }
                                        }
                                        line+=3;
                                }
                                lpix++;
                        }
                }
        }
}

/*
=====================
=
= DrawScaleds
=
= Draws all objects that are visable
=
=====================
*/

#define MAXVISABLE      50

typedef struct
{
        short   viewx,
                viewheight,
                shapenum,
                ent_z,
                col_base_z,
                col_top_z,
                split_fz;
        byte    split_y;
} visobj_t;

visobj_t        vislist[MAXVISABLE];
visobj_t *visptr,*visstep,*farthest;

static boolean IsSpriteSpanVisible(int vx, unsigned vh)
{
        int sc, x0, x1, x;
        if (vh == 0)
                return false;
        sc = (int)(vh >> 3);
        if (sc < 1) sc = 1;
        x0 = vx - sc - 2;
        x1 = vx + sc + 2;
        if (x1 < 0 || x0 >= viewwidth)
                return false;
        if (x0 < 0) x0 = 0;
        if (x1 >= viewwidth) x1 = viewwidth - 1;
        for (x = x0; x <= x1; x++)
                if (wallheight[x] <= (int)vh)
                        return true;
        return false;
}

void DrawScaleds (void)
{
        int             i,least,numvisable,height;

        statobj_t       *statptr;
        objtype         *obj;
        PROF_SCOPE(PROF_DRAW_SCALEDS);

        visptr = &vislist[0];

//
// place static objects (reverse projection: vis_area -> frustum -> wallheight)
//
        for (statptr = &statobjlist[0] ; statptr !=laststatobj ; statptr++)
        {
                if ((visptr->shapenum = statptr->shapenum) == -1)
                        continue;                                               // object has been deleted

                if (!IsTileVisAreaConnected(statptr->tilex, statptr->tiley))
                        continue;

                if (TransformTile (statptr->tilex,statptr->tiley
                        ,&visptr->viewx,&visptr->viewheight) && statptr->flags & FL_BONUS)
                {
                        GetBonus (statptr);
                        continue;
                }

                if (!visptr->viewheight)
                        continue;                                               // too close or behind camera

                if (!IsSpriteSpanVisible(visptr->viewx, (unsigned)visptr->viewheight))
                        continue;                                               // outside FOV or behind closer walls

                visptr->ent_z = 0;
                visptr->col_base_z = 0;
                visptr->col_top_z = 0;
                visptr->split_y = 0;
                visptr->split_fz = 0;
                if (opt_high_ceil && !(statptr->flags & FL_BONUS) &&
                    statptr->tilex < (byte)mapwidth && statptr->tiley < (byte)mapheight)
                {
                        short fz = tileheight[statptr->tilex][statptr->tiley].floorz;
                        short cz = tileheight[statptr->tilex][statptr->tiley].ceilz;
                        if (cz > fz + TILE_UNIT_HEIGHT)
                        {
                                boolean is_blk = (actorat[statptr->tilex][statptr->tiley] == (objtype *)64);
                                byte spy = 0;
                                byte scls = ClassifyStaticSprite(statptr->shapenum, is_blk, &spy);
                                if (scls == SPR_CLS_COLUMN)
                                {
                                        visptr->col_base_z = fz;
                                        visptr->col_top_z = cz;
                                }
                                else if (scls == SPR_CLS_SPLIT_CEIL && spy > 0)
                                {
                                        visptr->ent_z = (short)(cz - TILE_UNIT_HEIGHT);
                                        visptr->split_y = spy;
                                        visptr->split_fz = fz;
                                }
                                else if (scls == SPR_CLS_HANG_CEIL)
                                {
                                        visptr->ent_z = (short)(cz - TILE_UNIT_HEIGHT);
                                }
                        }
                }

                if (visptr < &vislist[MAXVISABLE-1])    // don't let it overflow
                        visptr++;
        }

//
// place active objects (reverse projection: vis_area -> frustum -> wallheight)
//
        for (obj = player->next;obj;obj=obj->next)
        {
                boolean area_ok;
                if ((visptr->shapenum = obj->state->shapenum)==0)
                        continue;                                               // no shape

                area_ok = (obj->areanumber < NUMAREAS)
                        ? (vis_area[obj->areanumber] != 0)
                        : IsTileVisAreaConnected(obj->tilex, obj->tiley);
                if (!area_ok)
                {
                        obj->flags &= ~FL_VISABLE;
                        continue;
                }

                TransformActor (obj);
                if (!obj->viewheight)
                {
                        if (!(obj->transx > 0 && obj->transx < mindist))
                                obj->flags &= ~FL_VISABLE;
                        continue;
                }

                if (IsSpriteSpanVisible(obj->viewx, (unsigned)obj->viewheight))
                {
                        obj->active = ac_yes;
                        visptr->viewx = obj->viewx;
                        visptr->viewheight = obj->viewheight;
                        visptr->ent_z = 0;
                        visptr->col_base_z = 0;
                        visptr->col_top_z = 0;
                        visptr->split_y = 0;
                        visptr->split_fz = 0;
                        if (visptr->shapenum == -1)
                                visptr->shapenum = obj->temp1;  // special shape

                        if (obj->state->rotate)
                                visptr->shapenum += CalcRotate (obj);

                        if (visptr < &vislist[MAXVISABLE-1])    // don't let it overflow
                                visptr++;
                        obj->flags |= FL_VISABLE;
                }
                else
                        obj->flags &= ~FL_VISABLE;
        }

//
// draw from back to front
//
        numvisable = visptr-&vislist[0];

        if (!numvisable)
                return;                                                                 // no visable objects

        for (i = 0; i<numvisable; i++)
        {
                least = 32000;
                for (visstep=&vislist[0] ; visstep<visptr ; visstep++)
                {
                        height = visstep->viewheight;
                        if (height < least)
                        {
                                least = height;
                                farthest = visstep;
                        }
                }
                //
                // draw farthest
                //
                if (farthest->col_top_z > farthest->col_base_z + TILE_UNIT_HEIGHT)
                {
                        ScaleTallColumnShape(farthest->viewx, farthest->shapenum, farthest->viewheight,
                                             farthest->col_base_z, farthest->col_top_z);
                }
                else if (farthest->split_y > 0)
                {
                        spr_clip_ymin = 0;
                        spr_clip_ymax = (int)farthest->split_y;
                        cur_sprite_z = farthest->ent_z;
                        ScaleShape(farthest->viewx, farthest->shapenum, farthest->viewheight);

                        spr_clip_ymin = (int)farthest->split_y;
                        spr_clip_ymax = 64;
                        cur_sprite_z = farthest->split_fz;
                        ScaleShape(farthest->viewx, farthest->shapenum, farthest->viewheight);

                        spr_clip_ymin = 0;
                        spr_clip_ymax = 64;
                        cur_sprite_z = 0;
                }
                else
                {
                        cur_sprite_z = farthest->ent_z;
                        ScaleShape(farthest->viewx, farthest->shapenum, farthest->viewheight);
                        cur_sprite_z = 0;
                }

                farthest->viewheight = 32000;
        }

}

//==========================================================================

/*
==============
=
= DrawPlayerWeapon
=
= Draw the player's hands
=
==============
*/

int     weaponscale[NUMWEAPONS] = {SPR_KNIFEREADY,SPR_PISTOLREADY
        ,SPR_MACHINEGUNREADY,SPR_CHAINREADY};

void DrawPlayerWeapon (void)
{
        int     shapenum;

#ifndef SPEAR
        if (gamestate.victoryflag)
        {
                if (player->state == &s_deathcam && (TimeCount&32) )
                        SimpleScaleShape(viewwidth/2,SPR_DEATHCAM,viewheight+1);
                return;
        }
#endif

        if (gamestate.weapon != -1)
        {
                shapenum = weaponscale[gamestate.weapon]+gamestate.weaponframe;
                SimpleScaleShape(viewwidth/2,shapenum,viewheight+1);
        }

        if (demorecord || demoplayback)
                SimpleScaleShape(viewwidth/2,SPR_DEMO,viewheight+1);
}


//==========================================================================


/*
=====================
=
= CalcTics
=
=====================
*/

void CalcTics (void)
{
        long    newtime;

//
// calculate tics since last refresh for adaptive timing
//
        if (lasttimecount > TimeCount)
                TimeCount = lasttimecount;              // if the game was paused a LONG time

        do
        {
                newtime = TimeCount;
                tics = newtime-lasttimecount;
        } while (!tics);                        // make sure at least one tic passes

        lasttimecount = newtime;

        if (tics>MAXTICS)
        {
                TimeCount -= (tics-MAXTICS);
                tics = MAXTICS;
        }
}


//==========================================================================


/*
========================
=
= FixOfs
=
========================
*/

void    FixOfs (void)
{
        VW_ScreenToScreen (vdisp,vbuf,viewwidth/8,viewheight);
}


//==========================================================================

//#define DEBUGRAYTRACER

#ifdef DEBUGRAYTRACER
#define LOGF if(dolog) fprintf
#define MARKPIX(y,col) VGAMAPMASK(1<<(pixx&3)); \
	vbuf[(pixx>>2)+(y)*80]=(col);
#else
#define LOGF 0 &&
#define MARKPIX(y,col)
#endif

static void TraceAndRenderColumn(int col_x, sr_probe_t *out_probe)
{
    long xstep, ystep;
    longword xpartial, ypartial;

#ifdef DEBUGRAYTRACER
    static int logpressed=0;
    int dolog=0;
    FILE *log=NULL;
#endif

    pixx = col_x;
    sr_cur_probe = out_probe;
    if (out_probe)
        out_probe->mergeable = false;
    sr_ray_dirty = false;

    {
        short angl=midangle+pixelangle[pixx];
        long ray_x = viewx, ray_y = viewy;
        int ray_tx = focaltx, ray_ty = focalty;

        col_uncov_top = 0;
        col_ceil_cnt[pixx] = 0;
        col_vocc_cnt[pixx] = 0;
        col_prev_p2_vault = false;
        col_ceil_enter_wh = 32000;
        col_floor_y0[pixx] = (short)span_half_h;
        col_floor_cap[pixx] = (short)viewheight;
        col_ceil_cap[pixx] = (short)span_half_h;
        col_solid_y0[pixx] = (short)viewheight;
        col_solid_y1[pixx] = -1;
        wallheight[pixx] = 0;
        cv_active = false;
        cv_mode = 0;
        cv_run_tiles = 0;

        if (focaltx >= 0 && focaltx < mapwidth && focalty >= 0 && focalty < mapheight &&
            (tilemap[focaltx][focalty] == 0 || (tilemap[focaltx][focalty] & 0x80)))
        {
            cur_floorz = tileheight[focaltx][focalty].floorz;
            cur_ceilz  = opt_high_ceil ? tileheight[focaltx][focalty].ceilz : TILE_UNIT_HEIGHT;
        }
        else
        {
            cur_floorz = tileheight[viewtx][viewty].floorz;
            cur_ceilz  = opt_high_ceil ? tileheight[viewtx][viewty].ceilz : TILE_UNIT_HEIGHT;
        }
        cur_viewz  = tileheight[viewtx][viewty].floorz + 32;
        arch_niche_ceilz = 0;
        arch_niche_dir = 0;
        col_ytop   = 0;
        col_ybot   = viewheight - 1;
        hit_door_arch = 0;
        col_topdoor_wh[pixx] = 0;
        col_topdoor_y[pixx] = 0;
        col_botdoor_wh[pixx] = 0;
        col_botdoor_y[pixx] = viewheight;
        if(angl<0) angl+=FINEANGLES;
        if(angl>=3600) angl-=FINEANGLES;
        if(angl<900)
        {
            xtilestep=1;
            ytilestep=-1;
            xstep=finetangent[900-1-angl];
            ystep=-finetangent[angl];
            xpartial=xpartialup;
            ypartial=ypartialdown;
        }
        else if(angl<1800)
        {
            xtilestep=-1;
            ytilestep=-1;
            xstep=-finetangent[angl-900];
            ystep=-finetangent[1800-1-angl];
            xpartial=xpartialdown;
            ypartial=ypartialdown;
        }
        else if(angl<2700)
        {
            xtilestep=-1;
            ytilestep=1;
            xstep=-finetangent[2700-1-angl];
            ystep=finetangent[angl-1800];
            xpartial=xpartialdown;
            ypartial=ypartialup;
        }
        else if(angl<3600)
        {
            xtilestep=1;
            ytilestep=1;
            xstep=finetangent[angl-2700];
            ystep=finetangent[3600-1-angl];
            xpartial=xpartialup;
            ypartial=ypartialup;
        }
        yintercept=FixedMul(ystep,xpartial)+viewy;
        xtile=focaltx+xtilestep;
        xspot=(xtile<<mapshift)+*((word *)&yintercept+1);
        xintercept=FixedMul(xstep,ypartial)+viewx;
        ytile=focalty+ytilestep;
        yspot=(*((word *)&xintercept+1)<<mapshift)+ytile;
		  texdelta=0;

        if(xintercept<0) xintercept=0;
        if(xintercept>mapwidth*65536-1) xintercept=mapwidth*65536-1;
        if(yintercept<0) yintercept=0;
        if(yintercept>mapheight*65536-1) yintercept=mapheight*65536-1;

        VGAMAPMASK(1 << (pixx & 3));

#ifdef DEBUGRAYTRACER
		  if(pixx==93)
		  {
			  VGAMAPMASK(1<<(pixx&3));
			  vbuf[(pixx>>2)+80]=14;
			  if(logpressed)
			  {
				  if(!Keyboard[sc_L]) logpressed=0;
			  }
			  else
			  {
				  if(Keyboard[sc_L])
				  {
					  logpressed=1;
					  dolog=1;
					  log=fopen("draw93.txt","wt");
					  if(!log) return;
					  fprintf(log,"player->x=%.8X  player->y=%.8X  player->angle=%i  pixx=%i\nxintercept=%.8X  xtile=%.4X  xtilestep=%i  xstep=%.8X\nyintercept=%.8X  ytile=%.4X  ytilestep=%i  ystep=%.8X\n",player->x,player->y,player->angle,pixx,xintercept,xtile,xtilestep,xstep,yintercept,ytile,ytilestep,ystep);
				  }
			  }
		  }
#endif

        if (focaltx >= 0 && focaltx < mapwidth && focalty >= 0 && focalty < mapheight)
        {
            int start_d = -1;
            if (swing_adj[focaltx][focalty])
                start_d = swing_adj[focaltx][focalty] - 1;
            else if ((tilemap[focaltx][focalty] & 0x80) &&
                     tileheight[focaltx][focalty].special == CELL_DOOR_SWING &&
                     doorposition[tilemap[focaltx][focalty] & 0x7f] > 0)
                start_d = tilemap[focaltx][focalty] & 0x7f;
            if (start_d >= 0)
            {
                long ox, oy;
                int tex_u;
                boolean use_vert_s;
                long ay = (ystep < 0) ? -ystep : ystep;
                double rdx = (ay <= 65536L) ? (double)xtilestep * 65536.0 : (double)xstep;
                double rdy = (ay <= 65536L) ? (double)ystep : (double)ytilestep * 65536.0;
                if (DoorSwingRayTestDir(focaltx, focalty, start_d, viewx, viewy, rdx, rdy,
                                        &ox, &oy, &tex_u, &use_vert_s))
                {
                    if (DrawSwingDoorSlice(start_d, focaltx, focalty, ox, oy, tex_u, use_vert_s))
                    {
                        FinalizeColSpan(pixx);
                        return;
                    }
                }
            }
        }

        do
        {
            if(ytilestep==-1 && *((short *)&yintercept+1)<=ytile) goto horizentry;
            if(ytilestep==1 && *((short *)&yintercept+1)>=ytile) goto horizentry;
vertentry:
            if((longword)yintercept>mapheight*65536-1 || (word)xtile>=mapwidth)
            {
                if(xtile<0) xintercept=0;
                if(xtile>=mapwidth) xintercept=mapwidth<<TILESHIFT;
                if(yintercept<0) yintercept=0;
                if(yintercept>=(mapheight<<TILESHIFT)) yintercept=mapheight<<TILESHIFT;
                yspot=0xffff;
                if(cv_active) FlushCorrVaultRun();
                sr_ray_dirty = true;
                HitHorizBorder();
                break;
            }
            if(xspot>mapspotend) break;
            tilehit=*((byte *)tilemap+xspot);
            {
                long bnd_x = (xtilestep == -1) ? ((long)(xtile + 1) << TILESHIFT) : ((long)xtile << TILESHIFT);
                long bnd_y = yintercept;
                if(tilehit==0 || (tilehit&0x80))
                {
                    DrawOpenTileArchVault(ray_tx, ray_ty, ray_x, ray_y, bnd_x, bnd_y);
                    ray_x = bnd_x;
                    ray_y = bnd_y;
                    ray_tx = xtile;
                    ray_ty = *((word *)&yintercept+1);
                    CheckHeightTransitionVert(xtile, ray_ty, xtile - xtilestep, ray_ty);
                }
                else if(tilehit != 64)
                {
                    if (opt_edge_control)
                    {
                        int wy = (int)(bnd_y >> TILESHIFT);
                        if (xtile >= 0 && xtile < mapwidth && wy >= 0 && wy < mapheight &&
                            tileheight[xtile][wy].special == CELL_BEVEL90)
                        {
                            byte bf = tilefillet[xtile][wy];
                            long frac = bnd_y & 0xffffL;
                            byte b1 = (xtilestep == -1) ? FILLET_NE : FILLET_NW;
                            byte b2 = (xtilestep == -1) ? FILLET_SE : FILLET_SW;
                            long ox, oy;
                            if ((frac < 0x4000L && (bf & b1) && Bevel90RayTest(xtile, wy, b1, bnd_x, bnd_y, &ox, &oy)) ||
                                (frac >= 0xc000L && (bf & b2) && Bevel90RayTest(xtile, wy, b2, bnd_x, bnd_y, &ox, &oy)))
                            {
                                bnd_x = ox;
                                bnd_y = oy;
                            }
                        }
                    }
                    DrawOpenTileArchVault(ray_tx, ray_ty, ray_x, ray_y, bnd_x, bnd_y);
                    if (cv_active) FlushCorrVaultRun();
                    ray_x = bnd_x;
                    ray_y = bnd_y;
                }
                else
                {
                    int wy = *((word *)&yintercept+1);
                    DrawOpenTileArchVault(ray_tx, ray_ty, ray_x, ray_y, bnd_x, bnd_y);
                    if (cv_active) FlushCorrVaultRun();
                    ray_x = bnd_x;
                    ray_y = bnd_y;
                    ray_tx = xtile;
                    ray_ty = wy;
                    CheckHeightTransitionVert(xtile, wy, xtile - xtilestep, wy);
                }
                if (tilehit == 0 && xtile >= 0 && xtile < mapwidth && ray_ty >= 0 && ray_ty < mapheight &&
                    swing_adj[xtile][ray_ty])
                {
                    long ox, oy;
                    int tex_u;
                    boolean use_vert_s;
                    int sd = swing_adj[xtile][ray_ty] - 1;
                    if (DoorSwingRayTest(xtile, ray_ty, sd, ray_x, ray_y, &ox, &oy, &tex_u, &use_vert_s))
                    {
                        if (cv_active) FlushCorrVaultRun();
                        if (DrawSwingDoorSlice(sd, xtile - xtilestep, ray_ty, ox, oy, tex_u, use_vert_s))
                            break;
                    }
                }
            }
            if(tilehit)
            {
                if(tilehit&0x80)
                {
                    int dnum = tilehit & 0x7f;
                    int dty_hit = *((word *)&yintercept + 1);
                    byte dsp = (xtile >= 0 && xtile < mapwidth && dty_hit >= 0 && dty_hit < mapheight)
                               ? tileheight[xtile][dty_hit].special : (byte)CELL_ARCHWAY;
                    sr_ray_dirty = true;
                    if (dsp == CELL_DOOR_SWING)
                    {
                        long ox, oy;
                        int tex_u;
                        boolean use_vert_s;
                        if (!DoorSwingRayTest(xtile, dty_hit, dnum, ray_x, ray_y, &ox, &oy, &tex_u, &use_vert_s))
                            goto passvert;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, ox, oy);
                        if (!DrawSwingDoorSlice(dnum, xtile - xtilestep, dty_hit, ox, oy, tex_u, use_vert_s))
                            goto passvert;
                    }
                    else if (dsp == CELL_DOOR_TOP)
                    {
                        long yintbuf = yintercept + (ystep >> 1);
                        long old_x = xintercept, old_y = yintercept;
                        if (*((word *)&yintbuf + 1) != *((word *)&yintercept + 1))
                            goto passvert;
                        yintercept = yintbuf;
                        xintercept = (xtile << TILESHIFT) | 0x8000;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        HitVertDoor();
                        if (doorposition[dnum] > 0 && col_ytop <= col_ybot)
                        {
                            xintercept = old_x;
                            yintercept = old_y;
                            goto passvert;
                        }
                    }
                    else if (dsp == CELL_DOOR_SPLIT)
                    {
                        long yintbuf = yintercept + (ystep >> 1);
                        word half_open = doorposition[dnum] >> 1;
                        word u_hit = (word)yintbuf;
                        if (*((word *)&yintbuf + 1) != *((word *)&yintercept + 1))
                            goto passvert;
                        if (half_open > 0 && u_hit >= (word)(0x8000u - half_open) && u_hit < (word)(0x8000u + half_open))
                            goto passvert;
                        yintercept = yintbuf;
                        xintercept = (xtile << TILESHIFT) | 0x8000;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        HitVertDoor();
                    }
                    else
                    {
                        long yintbuf=yintercept+(ystep>>1);
                        if(*((word *)&yintbuf+1)!=*((word *)&yintercept+1))
                            goto passvert;
                        if((word)yintbuf<doorposition[dnum])
                            goto passvert;
                        yintercept=yintbuf;
                        xintercept=(xtile<<TILESHIFT)|0x8000;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        HitVertDoor();
                    }
                }
                else
                {
                    if(tilehit==64)
                    {
							  	sr_ray_dirty = true;
							  	if(pwalldir==di_west || pwalldir==di_east)
								{
	                        long yintbuf;
									int pwallposnorm;
									int pwallposinv;
									if(pwalldir==di_west)
									{
										pwallposnorm = 63-pwallpos;
										pwallposinv = pwallpos;
									}
									else
									{
										pwallposnorm = pwallpos;
										pwallposinv = 63-pwallpos;
									}
									if(pwalldir == di_east && xtile==pwallx && *((word *)&yintercept+1)==pwally
										|| pwalldir == di_west && !(xtile==pwallx && *((word *)&yintercept+1)==pwally))
									{
										yintbuf=yintercept+((ystep*pwallposnorm)>>6);
	   	                     if(*((word *)&yintbuf+1)!=*((word *)&yintercept+1))
   	   	                     goto passvert;
											
									   MARKPIX(4,2);

         		               xintercept=(xtile<<TILESHIFT)+TILEGLOBAL-(pwallposinv<<10);
      	      	            yintercept=yintbuf;
										tilehit=pwalltile;
                                                                           // LOGF(log,"Pushwall hit 1: HitVertWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%i\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	         HitVertWall();
									}
									else
									{
										yintbuf=yintercept+((ystep*pwallposinv)>>6);
	   	                     if(*((word *)&yintbuf+1)!=*((word *)&yintercept+1))
   	   	                     goto passvert;
										
									   MARKPIX(4,1);

         		               xintercept=(xtile<<TILESHIFT)-(pwallposinv<<10);
      	      	            yintercept=yintbuf;
										tilehit=pwalltile;
                                                                           // LOGF(log,"Pushwall hit 2: HitVertWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%i\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	         HitVertWall();
									}
								}
								else
								{
									int pwallposi = pwallpos;
									if(pwalldir==di_north) pwallposi = 63-pwallpos;
									if(pwalldir==di_south && (word)yintercept<(pwallposi<<10)
											|| pwalldir==di_north && (word)yintercept>(pwallposi<<10))
									{
										if(*((word *)&yintercept+1)==pwally && xtile==pwallx)
										{												
										   if(pwalldir==di_south && (long)((word)yintercept)+ystep<(pwallposi<<10)
													|| pwalldir==di_north && (long)((word)yintercept)+ystep>(pwallposi<<10))
											   goto passvert;
												
										   MARKPIX(5,15);

                                                                              // LOGF(log,"Pushwall hit 3: HitHorizWall old values:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X",xintercept,xtile,yintercept,ytile,pwallpos);
											if(pwalldir==di_south)
											   yintercept=(yintercept&0xffff0000)+(pwallposi<<10);
											else
											   yintercept=(yintercept&0xffff0000)-TILEGLOBAL+(pwallposi<<10);
     		      	               xintercept=xintercept-((xstep*(63-pwallpos))>>6);
											tilehit=pwalltile;
                                                                              // LOGF(log,"Pushwall hit 3: HitHorizWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	            HitHorizWall();
										}
										else
										{
										   MARKPIX(3,11);
										
									      texdelta = -(pwallposi<<10);
											xintercept=xtile<<TILESHIFT;
											tilehit=pwalltile;
                                                                              // LOGF(log,"Pushwall hit 4: HitVertWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
											HitVertWall();
										}
									}
									else
									{
										if(*((word *)&yintercept+1)==pwally && xtile==pwallx)
										{
										   MARKPIX(3,12);
										
									      texdelta = -(pwallposi<<10);
											xintercept=xtile<<TILESHIFT;
											tilehit=pwalltile;
                                                                                   // LOGF(log,"Pushwall hit 5: HitVertWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
											HitVertWall();
										}
										else
										{
										   if(pwalldir==di_south && (long)((word)yintercept)+ystep>(pwallposi<<10)
													|| pwalldir==di_north && (long)((word)yintercept)+ystep<(pwallposi<<10))
											   goto passvert;
											
										   MARKPIX(3,3);

											if(pwalldir==di_south)
											   yintercept=(yintercept&0xffff0000)-((63-pwallpos)<<10);
											else
											   yintercept=(yintercept&0xffff0000)+((63-pwallpos)<<10);
     		      	               xintercept=xintercept-((xstep*pwallpos)>>6);
											tilehit=pwalltile;
                                                                                   // LOGF(log,"Pushwall hit 6: HitHorizWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	            HitHorizWall();
										}
									}
								}
                    }
                    else
                    {
                        if (opt_edge_control)
                        {
                                int wy = (int)(yintercept >> TILESHIFT);
                                if (xtile >= 0 && xtile < mapwidth && wy >= 0 && wy < mapheight)
                                {
                                    long hx = (xtilestep == -1) ? (((long)xtile + 1) << TILESHIFT) : ((long)xtile << TILESHIFT);
                                    if (tileheight[xtile][wy].special == CELL_BEVEL90)
                                    {
                                        byte bf = tilefillet[xtile][wy];
                                        long frac = yintercept & 0xffffL;
                                        byte b1 = (xtilestep == -1) ? FILLET_NE : FILLET_NW;
                                        byte b2 = (xtilestep == -1) ? FILLET_SE : FILLET_SW;
                                        long ox, oy;
                                        if ((frac < 0x4000L && (bf & b1) && !Bevel90RayTest(xtile, wy, b1, hx, yintercept, &ox, &oy)) ||
                                            (frac >= 0xc000L && (bf & b2) && !Bevel90RayTest(xtile, wy, b2, hx, yintercept, &ox, &oy)))
                                                goto passvert;
                                    }
                                    else if (tileheight[xtile][wy].special == CELL_PILLAR)
                                    {
                                        long ox, oy;
                                        if (!PillarRayTest(xtile, wy, hx, yintercept, &ox, &oy))
                                                goto passvert;
                                    }
                                }
                        }
                        xintercept=xtile<<TILESHIFT;
                        HitVertWall();
                    }
                }
                break;
            }
passvert:
            *((byte *)spotvis+xspot)=1;
            xtile+=xtilestep;
            yintercept+=ystep;
            xspot=(xtile<<mapshift)+*((word *)&yintercept+1);
                           // LOGF(log,"passvert:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n",xintercept,xtile,yintercept,ytile);
        }
        while(1);
        FinalizeColSpan(pixx);
#ifdef DEBUGRAYTRACER
		  if(dolog)
		  {
			  fclose(log);
			  dolog=0;
			  log=NULL;
		  }
#endif
        return;
        do
        {
            if(xtilestep==-1 && *((short *)&xintercept+1)<=xtile) goto vertentry;
            if(xtilestep==1 && *((short *)&xintercept+1)>=xtile) goto vertentry;
horizentry:
            if((longword)xintercept>mapwidth*65536-1 || (word)ytile>=mapheight)
            {
                if(ytile<0) yintercept=0;
                if(ytile>=mapheight) yintercept=mapheight<<TILESHIFT;
                if(xintercept<0) xintercept=0;
                if(xintercept>=(mapwidth<<TILESHIFT)) xintercept=mapwidth<<TILESHIFT;
                xspot=0xffff;
                if(cv_active) FlushCorrVaultRun();
                sr_ray_dirty = true;
                HitVertBorder();
                break;
            }
            if(yspot>mapspotend) break;
            tilehit=*((byte *)tilemap+yspot);
            {
                long bnd_x = xintercept;
                long bnd_y = (ytilestep == -1) ? ((long)(ytile + 1) << TILESHIFT) : ((long)ytile << TILESHIFT);
                if(tilehit==0 || (tilehit&0x80))
                {
                    DrawOpenTileArchVault(ray_tx, ray_ty, ray_x, ray_y, bnd_x, bnd_y);
                    ray_x = bnd_x;
                    ray_y = bnd_y;
                    ray_tx = *((word *)&xintercept+1);
                    ray_ty = ytile;
                    CheckHeightTransitionHoriz(ray_tx, ytile, ray_tx, ytile - ytilestep);
                }
                else if(tilehit != 64)
                {
                    if (opt_edge_control)
                    {
                        int wx = (int)(bnd_x >> TILESHIFT);
                        if (wx >= 0 && wx < mapwidth && ytile >= 0 && ytile < mapheight &&
                            tileheight[wx][ytile].special == CELL_BEVEL90)
                        {
                            byte bf = tilefillet[wx][ytile];
                            long frac = bnd_x & 0xffffL;
                            byte b1 = (ytilestep == -1) ? FILLET_SW : FILLET_NW;
                            byte b2 = (ytilestep == -1) ? FILLET_SE : FILLET_NE;
                            long ox, oy;
                            if ((frac < 0x4000L && (bf & b1) && Bevel90RayTest(wx, ytile, b1, bnd_x, bnd_y, &ox, &oy)) ||
                                (frac >= 0xc000L && (bf & b2) && Bevel90RayTest(wx, ytile, b2, bnd_x, bnd_y, &ox, &oy)))
                            {
                                bnd_x = ox;
                                bnd_y = oy;
                            }
                        }
                    }
                    DrawOpenTileArchVault(ray_tx, ray_ty, ray_x, ray_y, bnd_x, bnd_y);
                    if (cv_active) FlushCorrVaultRun();
                    ray_x = bnd_x;
                    ray_y = bnd_y;
                }
                else
                {
                    int wx = *((word *)&xintercept+1);
                    DrawOpenTileArchVault(ray_tx, ray_ty, ray_x, ray_y, bnd_x, bnd_y);
                    if (cv_active) FlushCorrVaultRun();
                    ray_x = bnd_x;
                    ray_y = bnd_y;
                    ray_tx = wx;
                    ray_ty = ytile;
                    CheckHeightTransitionHoriz(wx, ytile, wx, ytile - ytilestep);
                }
                if (tilehit == 0 && ray_tx >= 0 && ray_tx < mapwidth && ytile >= 0 && ytile < mapheight &&
                    swing_adj[ray_tx][ytile])
                {
                    long ox, oy;
                    int tex_u;
                    boolean use_vert_s;
                    int sd = swing_adj[ray_tx][ytile] - 1;
                    if (DoorSwingRayTest(ray_tx, ytile, sd, ray_x, ray_y, &ox, &oy, &tex_u, &use_vert_s))
                    {
                        if (cv_active) FlushCorrVaultRun();
                        if (DrawSwingDoorSlice(sd, ray_tx, ytile - ytilestep, ox, oy, tex_u, use_vert_s))
                            break;
                    }
                }
            }
            if(tilehit)
            {
                if(tilehit&0x80)
                {
                    int dnum = tilehit & 0x7f;
                    int dtx_hit = *((word *)&xintercept + 1);
                    byte dsp = (dtx_hit >= 0 && dtx_hit < mapwidth && ytile >= 0 && ytile < mapheight)
                               ? tileheight[dtx_hit][ytile].special : (byte)CELL_ARCHWAY;
                    sr_ray_dirty = true;
                    if (dsp == CELL_DOOR_SWING)
                    {
                        long ox, oy;
                        int tex_u;
                        boolean use_vert_s;
                        if (!DoorSwingRayTest(dtx_hit, ytile, dnum, ray_x, ray_y, &ox, &oy, &tex_u, &use_vert_s))
                            goto passhoriz;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, ox, oy);
                        if (!DrawSwingDoorSlice(dnum, dtx_hit, ytile - ytilestep, ox, oy, tex_u, use_vert_s))
                            goto passhoriz;
                    }
                    else if (dsp == CELL_DOOR_TOP)
                    {
                        long xintbuf = xintercept + (xstep >> 1);
                        long old_x = xintercept, old_y = yintercept;
                        if (*((word *)&xintbuf + 1) != *((word *)&xintercept + 1))
                            goto passhoriz;
                        xintercept = xintbuf;
                        yintercept = (ytile << TILESHIFT) + 0x8000;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        HitHorizDoor();
                        if (doorposition[dnum] > 0 && col_ytop <= col_ybot)
                        {
                            xintercept = old_x;
                            yintercept = old_y;
                            goto passhoriz;
                        }
                    }
                    else if (dsp == CELL_DOOR_SPLIT)
                    {
                        long xintbuf = xintercept + (xstep >> 1);
                        word half_open = doorposition[dnum] >> 1;
                        word u_hit = (word)xintbuf;
                        if (*((word *)&xintbuf + 1) != *((word *)&xintercept + 1))
                            goto passhoriz;
                        if (half_open > 0 && u_hit >= (word)(0x8000u - half_open) && u_hit < (word)(0x8000u + half_open))
                            goto passhoriz;
                        xintercept = xintbuf;
                        yintercept = (ytile << TILESHIFT) + 0x8000;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        HitHorizDoor();
                    }
                    else
                    {
                        long xintbuf=xintercept+(xstep>>1);
                        if(*((word *)&xintbuf+1)!=*((word *)&xintercept+1))
                            goto passhoriz;
                        if((word)xintbuf<doorposition[dnum])
                            goto passhoriz;
                        xintercept=xintbuf;
                        yintercept=(ytile<<TILESHIFT)+0x8000;
                        DrawArchVault(ray_tx, ray_ty, ray_x, ray_y, xintercept, yintercept);
                        ray_x = xintercept;
                        ray_y = yintercept;
                        HitHorizDoor();
                    }
                }
                else
                {
                    if(tilehit==64)
                    {
							   sr_ray_dirty = true;
							   if(pwalldir==di_north || pwalldir==di_south)
								{
	                        long xintbuf;
									int pwallposnorm;
									int pwallposinv;
									if(pwalldir==di_north)
									{
										pwallposnorm = 63-pwallpos;
										pwallposinv = pwallpos;
									}
									else
									{
										pwallposnorm = pwallpos;
										pwallposinv = 63-pwallpos;
									}
									if(pwalldir == di_south && ytile==pwally && *((word *)&xintercept+1)==pwallx
										|| pwalldir == di_north && !(ytile==pwally && *((word *)&xintercept+1)==pwallx))
									{
										xintbuf=xintercept+((xstep*pwallposnorm)>>6);
	   	                     if(*((word *)&xintbuf+1)!=*((word *)&xintercept+1))
   	   	                     goto passhoriz;
											
									   MARKPIX(4,2);

         		               yintercept=(ytile<<TILESHIFT)+TILEGLOBAL-(pwallposinv<<10);
      	      	            xintercept=xintbuf;
										tilehit=pwalltile;
                                                                           // LOGF(log,"Pushwall hit 7: HitHorizWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%i\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	         HitHorizWall();
									}
									else
									{
										xintbuf=xintercept+((xstep*pwallposinv)>>6);
	   	                     if(*((word *)&xintbuf+1)!=*((word *)&xintercept+1))
   	   	                     goto passhoriz;
										
									   MARKPIX(4,1);

         		               yintercept=(ytile<<TILESHIFT)-(pwallposinv<<10);
      	      	            xintercept=xintbuf;
										tilehit=pwalltile;
                                                                           // LOGF(log,"Pushwall hit 8: HitHorizWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%i\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	         HitHorizWall();
									}
								}
								else
								{
									int pwallposi = pwallpos;
									if(pwalldir==di_west) pwallposi = 63-pwallpos;
									if(pwalldir==di_east && (word)xintercept<(pwallposi<<10)
											|| pwalldir==di_west && (word)xintercept>(pwallposi<<10))
									{
										if(*((word *)&xintercept+1)==pwallx && ytile==pwally)
										{												
										   if(pwalldir==di_east && (long)((word)xintercept)+xstep<(pwallposi<<10)
													|| pwalldir==di_west && (long)((word)xintercept)+xstep>(pwallposi<<10))
											   goto passhoriz;
												
										   MARKPIX(3,15);

                                                                              // LOGF(log,"Pushwall hit 9: HitVertWall old values:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X",xintercept,xtile,yintercept,ytile,pwallpos);

											if(pwalldir==di_east)
											   xintercept=(xintercept&0xffff0000)+(pwallposi<<10);
											else
											   xintercept=(xintercept&0xffff0000)-TILEGLOBAL+(pwallposi<<10);
     		      	               yintercept=yintercept-((ystep*(63-pwallpos))>>6);
											tilehit=pwalltile;
                                                                              // LOGF(log,"Pushwall hit 9: HitVertWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	            HitVertWall();
										}
										else
										{
										   MARKPIX(3,11);
											
									      texdelta = -(pwallposi<<10);
											yintercept=ytile<<TILESHIFT;
											tilehit=pwalltile;
                                                                                   // LOGF(log,"Pushwall hit 10: HitHorizWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
											HitHorizWall();
										}
									}
									else
									{
										if(*((word *)&xintercept+1)==pwallx && ytile==pwally)
										{
										   MARKPIX(3,12);
										
									      texdelta = -(pwallposi<<10);
											yintercept=ytile<<TILESHIFT;
											tilehit=pwalltile;
                                                                                   // LOGF(log,"Pushwall hit 11: HitHorizWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
											HitHorizWall();
										}
										else
										{
										   if(pwalldir==di_east && (long)((word)xintercept)+xstep>(pwallposi<<10)
													|| pwalldir==di_west && (long)((word)xintercept)+xstep<(pwallposi<<10))
											   goto passhoriz;
												
										   MARKPIX(3,3);

											if(pwalldir==di_east)
											   xintercept=(xintercept&0xffff0000)-((63-pwallpos)<<10);
											else
											   xintercept=(xintercept&0xffff0000)+((63-pwallpos)<<10);
     		      	               yintercept=yintercept-((ystep*pwallpos)>>6);
											tilehit=pwalltile;
                                                                                   // LOGF(log,"Pushwall hit 12: HitVertWall:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n  pwallpos=%.4X\n",xintercept,xtile,yintercept,ytile,pwallpos);
	               	            HitVertWall();
										}
									}
								}
                    }
                    else
                    {
                        if (opt_edge_control)
                        {
                                int wx = (int)(xintercept >> TILESHIFT);
                                if (wx >= 0 && wx < mapwidth && ytile >= 0 && ytile < mapheight)
                                {
                                    long hy = (ytilestep == -1) ? (((long)ytile + 1) << TILESHIFT) : ((long)ytile << TILESHIFT);
                                    if (tileheight[wx][ytile].special == CELL_BEVEL90)
                                    {
                                        byte bf = tilefillet[wx][ytile];
                                        long frac = xintercept & 0xffffL;
                                        byte b1 = (ytilestep == -1) ? FILLET_SW : FILLET_NW;
                                        byte b2 = (ytilestep == -1) ? FILLET_SE : FILLET_NE;
                                        long ox, oy;
                                        if ((frac < 0x4000L && (bf & b1) && !Bevel90RayTest(wx, ytile, b1, xintercept, hy, &ox, &oy)) ||
                                            (frac >= 0xc000L && (bf & b2) && !Bevel90RayTest(wx, ytile, b2, xintercept, hy, &ox, &oy)))
                                                goto passhoriz;
                                    }
                                    else if (tileheight[wx][ytile].special == CELL_PILLAR)
                                    {
                                        long ox, oy;
                                        if (!PillarRayTest(wx, ytile, xintercept, hy, &ox, &oy))
                                                goto passhoriz;
                                    }
                                }
                        }
                        yintercept=ytile<<TILESHIFT;
                        HitHorizWall();
                    }
                }
                break;
            }
passhoriz:
            *((byte *)spotvis+yspot)=1;
            ytile+=ytilestep;
            xintercept+=xstep;
            yspot=(*((word *)&xintercept+1)<<mapshift)+ytile;
                           // LOGF(log,"passhoriz:\n  xintercept=%.8X  xtile=%.4X\n  yintercept=%.8X  ytile=%.4X\n",xintercept,xtile,yintercept,ytile);
        }
        while(1);
        FinalizeColSpan(pixx);
#ifdef DEBUGRAYTRACER
		  if(dolog)
		  {
			  fclose(log);
			  dolog=0;
			  log=NULL;
		  }
#endif
    }
}

static void ProjectBlockNoMerge(fixed cx, fixed cy, fixed rad)
{
    fixed gx = cx - viewx;
    fixed gy = cy - viewy;
    fixed nx = FixedMul(gx, viewcos) - FixedMul(gy, viewsin);
    fixed ny, nx_near, nx_l, nx_r;
    long dl, dr;
    int sx0, sx1, x;

    if (nx + rad < mindist)
        return;
    ny = FixedMul(gx, viewsin) + FixedMul(gy, viewcos);
    nx_near = nx - rad;
    if (nx_near <= mindist)
    {
        sx0 = 0;
        sx1 = viewwidth - 1;
    }
    else
    {
        nx_l = (ny - rad < 0) ? nx_near : (nx + rad);
        nx_r = (ny + rad > 0) ? nx_near : (nx + rad);
        dl = (nx_l >> 8);
        dr = (nx_r >> 8);
        if (dl < 1L) dl = 1L;
        if (dr < 1L) dr = 1L;
        sx0 = centerx + (int)((((ny - rad) >> 8) * (long)scale) / dl) - 2;
        sx1 = centerx + (int)((((ny + rad) >> 8) * (long)scale) / dr) + 2;
        if (sx1 < 0 || sx0 >= viewwidth)
            return;
        if (sx0 < 0) sx0 = 0;
        if (sx1 >= viewwidth) sx1 = viewwidth - 1;
    }
    for (x = sx0; x <= sx1; x++)
        col_no_merge[x] = 1;
}

static void BuildColNoMergePref(void)
{
    int i, acc = 0;
    boolean need = ((opt_edge_control && p2_pillar_cnt > 0) || pwallstate);

    if (!need)
    {
        col_no_merge_active = false;
        return;
    }
    memset(col_no_merge, 0, viewwidth);
    if (opt_edge_control)
    {
        for (i = 0; i < p2_pillar_cnt; i++)
        {
            const p2_pillar_t *pl = &p2_pillar_list[i];
            if (pl->area < NUMAREAS && !vis_area[pl->area])
                continue;
            ProjectBlockNoMerge(pl->cx, pl->cy, 36000L);
        }
    }
    if (pwallstate)
    {
        ProjectBlockNoMerge(((long)pwallx << TILESHIFT) + 0x8000L,
                            ((long)pwally << TILESHIFT) + 0x8000L, 72000L);
    }
    for (i = 0; i < viewwidth; i++)
    {
        acc += col_no_merge[i];
        col_no_merge_pref[i] = (short)acc;
    }
    col_no_merge_active = (acc > 0);
}

static boolean CanMergeThreeProbes(int x_L, int x_R, const sr_probe_t *pL, const sr_probe_t *pM, const sr_probe_t *pR)
{
    int wh_pred, wh_diff, wh_tol;
    long u_num, u_den, u_pred, u_diff, du;
    int t0, t1, t, plane, open_p;

    if (!pL->mergeable || !pM->mergeable || !pR->mergeable) return false;
    if (col_no_merge_active && x_R > x_L + 1 &&
        col_no_merge_pref[x_R - 1] > col_no_merge_pref[x_L])
        return false;
    if (pL->side != pM->side || pL->side != pR->side) return false;
    if (pL->step_sign != pM->step_sign || pL->step_sign != pR->step_sign) return false;
    if (pL->plane_coord != pM->plane_coord || pL->plane_coord != pR->plane_coord) return false;
    if (pL->wallpic != pM->wallpic || pL->wallpic != pR->wallpic) return false;
    if (pL->hit_tile != pM->hit_tile || pL->hit_tile != pR->hit_tile) return false;
    if (pL->floorz != pM->floorz || pL->floorz != pR->floorz) return false;
    if (pL->ceilz != pM->ceilz || pL->ceilz != pR->ceilz) return false;
    if (pL->dark != pM->dark || pL->dark != pR->dark) return false;

    du = pR->u_cont - pL->u_cont;
    if (du < 0L) du = -du;
    if (du > 512L) return false;

    wh_pred = (pL->wh + pR->wh) >> 1;
    wh_diff = pM->wh - wh_pred;
    if (wh_diff < 0) wh_diff = -wh_diff;
    wh_tol = (wh_pred >> 5) + 4;
    if (wh_diff > wh_tol) return false;

    u_den = (long)pL->wh + (long)pR->wh;
    if (u_den <= 0L) return false;
    u_num = pL->u_cont * (long)pL->wh + pR->u_cont * (long)pR->wh;
    u_pred = u_num / u_den;
    u_diff = pM->u_cont - u_pred;
    if (u_diff < 0L) u_diff = -u_diff;
    if (u_diff > 3L) return false;

    /* Verify every wall tile & adjacent open tile along [t0..t1] is homogeneous */
    t0 = (int)((pL->u_cont < pR->u_cont ? pL->u_cont : pR->u_cont) >> 6);
    t1 = (int)((pL->u_cont > pR->u_cont ? pL->u_cont : pR->u_cont) >> 6);
    plane = (int)pL->plane_coord;
    open_p = plane - (int)pL->step_sign;
    if (t0 < 0 || t1 >= ((pL->side == 0) ? mapheight : mapwidth)) return false;
    if (open_p < 0 || open_p >= ((pL->side == 0) ? mapwidth : mapheight)) return false;

    for (t = t0; t <= t1; t++)
    {
        int wx = (pL->side == 0) ? plane : t;
        int wy = (pL->side == 0) ? t : plane;
        int ox = (pL->side == 0) ? open_p : t;
        int oy = (pL->side == 0) ? t : open_p;
        if (tilemap[wx][wy] != pL->hit_tile || tileheight[wx][wy].special != CELL_NORMAL)
            return false;
        if (tilemap[ox][oy] != 0 || tileheight[ox][oy].special != CELL_NORMAL ||
            swing_adj[ox][oy] != 0 ||
            tileheight[ox][oy].floorz != pL->floorz ||
            (opt_high_ceil ? tileheight[ox][oy].ceilz : TILE_UNIT_HEIGHT) != pL->ceilz ||
            (tileheight[ox][oy].flags & TH_ARCH_CUTOUT))
            return false;
    }
    return true;
}

static void RasterizeMergedWallSpan(int x_L, int x_R, const sr_probe_t *pL, const sr_probe_t *pR)
{
    static const double k_inv_n[9] = {
        0.0, 1.0, 0.5, 0.3333333333, 0.25, 0.2, 0.1666666667, 0.1428571429, 0.125
    };
    int dx = x_R - x_L;
    int col = x_L + 1, x_end = x_R - 1;
    double inv_dx, wL, wR, uwL, uwR, dw, duw, w, uw;
    boolean flip_u = (pL->side == 0) ? (pL->step_sign == -1) : (pL->step_sign != -1);

    if (col > x_end || dx <= 1)
        return;

    inv_dx = 1.0 / (double)dx;
    wL = (double)pL->wh;
    wR = (double)pR->wh;
    uwL = (double)pL->u_cont * wL;
    uwR = (double)pR->u_cont * wR;
    dw = (wR - wL) * inv_dx;
    duw = (uwR - uwL) * inv_dx;
    w = wL + dw;
    uw = uwL + duw;

    cur_floorz = pL->floorz;
    cur_ceilz = pL->ceilz;
    cur_viewz = tileheight[viewtx][viewty].floorz + 32;
    col_dark_room = (pL->dark != 0);
    col_shade_level = -1;
    col_blend_level = 0;
    col_blend_tex = NULL;
    col_z_tex_shift = 0;
    col_z_tex_double = false;
    col_mirror_top = false;
    col_skip_ceil_span = false;

    while (col <= x_end)
    {
        int rem = x_end - col + 1;
        int n_sub = (rem > 8) ? 8 : rem;
        double w1 = w + (double)n_sub * dw;
        double w_abs_diff = w1 - w;
        if (w_abs_diff < 0.0) w_abs_diff = -w_abs_diff;

        if (n_sub >= 4 && w > 1.0 && w1 > 1.0 && w_abs_diff < w * 0.04)
        {
            double inv_n = k_inv_n[n_sub];
            double u0 = uw / w;
            double u1 = (uw + (double)n_sub * duw) / w1;
            long u_fp = (long)(u0 * 65536.0);
            long du_fp = (long)(((u1 - u0) * inv_n) * 65536.0);
            long wh_fp = (long)(w * 65536.0) + 0x8000L;
            long dwh_fp = (long)(dw * 65536.0);
            int c_end = col + n_sub;
            while (col < c_end)
            {
                int wh_c = (int)(wh_fp >> 16);
                int tc = ((int)(u_fp >> 16)) & 63;
                boolean do_pair = (half_active_now && ((col & 1) == 0) && (col + 1 < c_end));
                if (wh_c <= 0) wh_c = 1;
                if (flip_u) tc = 63 - tc;

                VGAMAPMASK(do_pair ? (((col & 3) == 0) ? 0x03 : 0x0C) : (1 << (col & 3)));
                pixx = col;
                wallheight[col] = wh_c;
                col_uncov_top = 0;
                col_ceil_cnt[col] = 0;
                col_vocc_cnt[col] = 0;
                col_prev_p2_vault = false;
                col_ceil_enter_wh = 32000;
                col_floor_y0[col] = (short)span_half_h;
                col_floor_cap[col] = (short)viewheight;
                col_ceil_cap[col] = (short)span_half_h;
                col_solid_y0[col] = (short)viewheight;
                col_solid_y1[col] = -1;
                col_topdoor_wh[col] = 0;
                col_topdoor_y[col] = 0;
                col_botdoor_wh[col] = 0;
                col_botdoor_y[col] = viewheight;
                cv_active = false;
                cv_mode = 0;
                cv_run_tiles = 0;

                DrawWallSliceWithUpper(col, pL->floorz, pL->ceilz, wh_c, pL->wallpic,
                                       tc << 6, -1, 0, viewheight - 1);
                FinalizeColSpan(col);

                if (do_pair)
                {
                    int c2 = col + 1;
                    int k_c;
                    wallheight[c2] = wh_c;
                    col_ceil_cnt[c2] = col_ceil_cnt[col];
                    for (k_c = 0; k_c < (int)col_ceil_cnt[col]; k_c++)
                    {
                        col_ceil_y0[c2][k_c] = col_ceil_y0[col][k_c];
                        col_ceil_y1[c2][k_c] = col_ceil_y1[col][k_c];
                        col_ceil_ci[c2][k_c] = col_ceil_ci[col][k_c];
                    }
                    col_vocc_cnt[c2] = 0;
                    col_floor_y0[c2] = col_floor_y0[col];
                    col_floor_cap[c2] = col_floor_cap[col];
                    col_ceil_cap[c2] = col_ceil_cap[col];
                    col_solid_y0[c2] = col_solid_y0[col];
                    col_solid_y1[c2] = col_solid_y1[col];
                    col_topdoor_wh[c2] = 0;
                    col_topdoor_y[c2] = 0;
                    col_botdoor_wh[c2] = 0;
                    col_botdoor_y[c2] = viewheight;
                    u_fp += du_fp * 2;
                    wh_fp += dwh_fp * 2;
                    col += 2;
                }
                else
                {
                    u_fp += du_fp;
                    wh_fp += dwh_fp;
                    col++;
                }
            }
            w = w1;
            uw += (double)n_sub * duw;
        }
        else
        {
            int wh_c = (int)(w + 0.5);
            int tc = ((int)((w > 1e-4) ? (uw / w) : (double)pL->u_cont)) & 63;
            boolean do_pair = (half_active_now && ((col & 1) == 0) && (col + 1 <= x_end));
            if (wh_c <= 0) wh_c = 1;
            if (flip_u) tc = 63 - tc;

            VGAMAPMASK(do_pair ? (((col & 3) == 0) ? 0x03 : 0x0C) : (1 << (col & 3)));
            pixx = col;
            wallheight[col] = wh_c;
            col_uncov_top = 0;
            col_ceil_cnt[col] = 0;
            col_vocc_cnt[col] = 0;
            col_prev_p2_vault = false;
            col_ceil_enter_wh = 32000;
            col_floor_y0[col] = (short)span_half_h;
            col_floor_cap[col] = (short)viewheight;
            col_ceil_cap[col] = (short)span_half_h;
            col_solid_y0[col] = (short)viewheight;
            col_solid_y1[col] = -1;
            col_topdoor_wh[col] = 0;
            col_topdoor_y[col] = 0;
            col_botdoor_wh[col] = 0;
            col_botdoor_y[col] = viewheight;
            cv_active = false;
            cv_mode = 0;
            cv_run_tiles = 0;

            DrawWallSliceWithUpper(col, pL->floorz, pL->ceilz, wh_c, pL->wallpic,
                                   tc << 6, -1, 0, viewheight - 1);
            FinalizeColSpan(col);

            if (do_pair)
            {
                int c2 = col + 1;
                int k_c;
                wallheight[c2] = wh_c;
                col_ceil_cnt[c2] = col_ceil_cnt[col];
                for (k_c = 0; k_c < (int)col_ceil_cnt[col]; k_c++)
                {
                    col_ceil_y0[c2][k_c] = col_ceil_y0[col][k_c];
                    col_ceil_y1[c2][k_c] = col_ceil_y1[col][k_c];
                    col_ceil_ci[c2][k_c] = col_ceil_ci[col][k_c];
                }
                col_vocc_cnt[c2] = 0;
                col_floor_y0[c2] = col_floor_y0[col];
                col_floor_cap[c2] = col_floor_cap[col];
                col_ceil_cap[c2] = col_ceil_cap[col];
                col_solid_y0[c2] = col_solid_y0[col];
                col_solid_y1[c2] = col_solid_y1[col];
                col_topdoor_wh[c2] = 0;
                col_topdoor_y[c2] = 0;
                col_botdoor_wh[c2] = 0;
                col_botdoor_y[c2] = viewheight;
                w += dw * 2.0;
                uw += duw * 2.0;
                col += 2;
            }
            else
            {
                w += dw;
                uw += duw;
                col++;
            }
        }
    }

    col_dark_room = false;

    {
        int t0 = (int)((pL->u_cont < pR->u_cont ? pL->u_cont : pR->u_cont) >> 6);
        int t1 = (int)((pL->u_cont > pR->u_cont ? pL->u_cont : pR->u_cont) >> 6);
        int plane = (int)pL->plane_coord;
        int open_p = plane - (int)pL->step_sign;
        int t;
        for (t = t0; t <= t1; t++)
        {
            if (pL->side == 0)
                spotvis[open_p][t] = 1;
            else
                spotvis[t][open_p] = 1;
        }
    }
}

static void ProcessSparseInterval(int x_L, int x_R, const sr_probe_t *pL, const sr_probe_t *pR)
{
    int x_M;
    sr_probe_t pM;

    if (x_R - x_L <= 1)
        return;

    if (!pL->mergeable && !pR->mergeable && (x_R - x_L) <= 6)
    {
        int c;
        for (c = x_L + 1; c < x_R; c++)
            TraceAndRenderColumn(c, NULL);
        return;
    }

    x_M = (x_L + x_R) >> 1;
    TraceAndRenderColumn(x_M, &pM);

    if (CanMergeThreeProbes(x_L, x_R, pL, &pM, pR))
    {
        RasterizeMergedWallSpan(x_L, x_M, pL, &pM);
        RasterizeMergedWallSpan(x_M, x_R, &pM, pR);
        return;
    }

    ProcessSparseInterval(x_L, x_M, pL, &pM);
    ProcessSparseInterval(x_M, x_R, &pM, pR);
}

#define SR_COARSE_DIVS 24

static void AsmRefreshRange(int x_lo, int x_hi)
{
    static int xs[SR_COARSE_DIVS + 1];
    static sr_probe_t probes[SR_COARSE_DIVS + 1];
    int i;

    span_half_h = viewheight >> 1;
    span_max_ceil_y = -1;
    span_min_ceil_cov_y = span_half_h;
    span_min_floor_y = viewheight;
    span_max_floor_y = span_half_h;
    span_min_floor_cap = viewheight;
    span_ceil_ci_mask = 0;
    span_ceil_max_y[0] = -1;
    span_ceil_max_y[1] = -1;
    span_ceil_max_y[2] = -1;

    if (x_lo > 0 || x_hi < viewwidth - 1)
    {
        for (i = 0; i < viewwidth; i++)
        {
            if (i < x_lo || i > x_hi)
            {
                col_floor_y0[i] = (short)viewheight;
                col_floor_cap[i] = (short)viewheight;
                col_ceil_cap[i] = 0;
                col_ceil_cnt[i] = 0;
            }
        }
    }

    BuildColNoMergePref();

    if (x_hi - x_lo <= SR_COARSE_DIVS + 2)
    {
        for (i = x_lo; i <= x_hi; i++)
            TraceAndRenderColumn(i, NULL);
        sr_cur_probe = NULL;
        return;
    }

    for (i = 0; i <= SR_COARSE_DIVS; i++)
    {
        xs[i] = x_lo + (i * (x_hi - x_lo)) / SR_COARSE_DIVS;
        TraceAndRenderColumn(xs[i], &probes[i]);
    }

    i = 0;
    while (i < SR_COARSE_DIVS)
    {
        if (i + 2 <= SR_COARSE_DIVS &&
            CanMergeThreeProbes(xs[i], xs[i + 2], &probes[i], &probes[i + 1], &probes[i + 2]))
        {
            int j = i + 2;
            int k;
            while (j + 1 <= SR_COARSE_DIVS &&
                   CanMergeThreeProbes(xs[j - 1], xs[j + 1], &probes[j - 1], &probes[j], &probes[j + 1]))
                j++;
            for (k = i; k < j; k++)
                RasterizeMergedWallSpan(xs[k], xs[k + 1], &probes[k], &probes[k + 1]);
            i = j;
        }
        else
        {
            ProcessSparseInterval(xs[i], xs[i + 1], &probes[i], &probes[i + 1]);
            i++;
        }
    }
    sr_cur_probe = NULL;
}

void AsmRefresh()
{
    AsmRefreshRange(0, viewwidth - 1);
}

#define PANO_COLS (MAXVIEWWIDTH * 3 / 2)
#define PANO_H    200
static byte pano_pix[PANO_COLS * PANO_H];
static word pano_angle[PANO_COLS];
static short pano_drawn_x[PANO_COLS];
static short pano_wh[PANO_COLS];
static short pano_wall_y0[PANO_COLS];
static short pano_wall_y1[PANO_COLS];
static int pano_topdoor_wh[PANO_COLS];
static short pano_topdoor_y[PANO_COLS];
static int pano_botdoor_wh[PANO_COLS];
static short pano_botdoor_y[PANO_COLS];
static byte pano_top_plane[PANO_COLS];
static byte pano_bot_plane[PANO_COLS];
static byte pano_top_p2[PANO_COLS];
static byte pano_top_ci[PANO_COLS];
static int pano_first = 0, pano_count = 0, pano_limit = 0;
static int pano_vw = -1, pano_vh = -1;
static long pano_px = -1, pano_py = -1;
static short pano_vz = -1;
static int pano_va = -1;
static int pano_idle_tics = 0;
static boolean pano_dirty_exact = false;
static word pano_turn[MAXVIEWWIDTH];
static long pano_cos[MAXVIEWWIDTH];

static void PanoReset(void)
{
    int x;
    if (pano_vw == viewwidth && pano_vh == viewheight)
        return;
    pano_first = pano_count = 0;
    pano_vw = viewwidth;
    pano_vh = viewheight;
    pano_limit = (viewwidth * 3) >> 1;
    if (pano_limit > PANO_COLS) pano_limit = PANO_COLS;
    for (x = 0; x < viewwidth; x++)
    {
        double ang_rad = (double)pixelangle[x] * (6.2831853071795865 / (double)FINEANGLES);
        double ang = -(double)pixelangle[x] * (65536.0 / (double)FINEANGLES);
        long turn_v = (long)((ang >= 0.0) ? (ang + 0.5) : (ang - 0.5));
        pano_turn[x] = (word)(turn_v & 0xFFFFL);
        pano_cos[x] = (long)(16384.0 * cos(ang_rad) + 0.5);
    }
}

static int PanoSlot(int k)
{
    k += pano_first;
    return (k >= pano_limit) ? (k - pano_limit) : k;
}

static int PanoBeyond(word a, word b)
{
    return (int)(short)(word)(a - b);
}

static word PanoAngleOf(int x)
{
    word base = (word)(((long)(ANGLES - 1 - viewangle) * 65536L) / ANGLES);
    return (word)(base + pano_turn[x]);
}

static void PanoMissing(int *left, int *right)
{
    int l = 0, r = viewwidth;
    if (pano_count > 0)
    {
        word lo = pano_angle[PanoSlot(0)];
        word hi = pano_angle[PanoSlot(pano_count - 1)];
        while (l < viewwidth && PanoBeyond(PanoAngleOf(l), lo) < 0) l++;
        while (r > 0 && PanoBeyond(PanoAngleOf(r - 1), hi) > 0) r--;
    }
    if (!pano_count || l >= r) { pano_first = pano_count = 0; l = r = 0; }
    *left = l;
    *right = r;
}

static int PanoClampWH(int wh)
{
    if (wh < 0) return 0;
    if (wh > 0x7FFFL) return 0x7FFFL;
    return wh;
}

static int PanoScaleWH(int wh_src, long there, long here)
{
    long nw = ((long)wh_src * there + (here >> 1)) / here;
    if (nw < 0) return 0;
    if (nw > 0x7FFFL) return 0x7FFFL;
    return (int)nw;
}

static int PanoScaleY(int y_src, int half_h, long there, long here)
{
    int y = half_h + (int)(((long)(y_src - half_h) * there) / here);
    if (y < 0) return 0;
    if (y > viewheight) return viewheight;
    return y;
}

static void PanoApplySlotDoorOcc(int x, int slot, boolean scale_it, int half_h, long there, long here)
{
    if (pano_topdoor_wh[slot] > 0)
    {
        col_topdoor_wh[x] = scale_it ? PanoScaleWH(pano_topdoor_wh[slot], there, here) : pano_topdoor_wh[slot];
        col_topdoor_y[x] = (short)(scale_it ? PanoScaleY(pano_topdoor_y[slot], half_h, there, here) : pano_topdoor_y[slot]);
    }
    else
    {
        col_topdoor_wh[x] = 0;
        col_topdoor_y[x] = 0;
    }
    if (pano_botdoor_wh[slot] > 0)
    {
        col_botdoor_wh[x] = scale_it ? PanoScaleWH(pano_botdoor_wh[slot], there, here) : pano_botdoor_wh[slot];
        col_botdoor_y[x] = (short)(scale_it ? PanoScaleY(pano_botdoor_y[slot], half_h, there, here) : pano_botdoor_y[slot]);
    }
    else
    {
        col_botdoor_wh[x] = 0;
        col_botdoor_y[x] = (short)viewheight;
    }
}

static void PanoCaptureRange(int x0, int x1, boolean to_left)
{
    while (x0 < x1)
    {
        int n = x1 - x0;
        int extra, at, i, p, cur_x0 = x0;
        if (pano_limit <= 0) return;
        extra = pano_count + n - pano_limit;
        if (extra > 0)
        {
            pano_count -= extra;
            if (!to_left) pano_first = PanoSlot(extra);
        }
        if (to_left)
        {
            if (pano_first == 0) pano_first = pano_limit;
            if (n > pano_first) n = pano_first;
            pano_first -= n;
            at = pano_first;
            cur_x0 = x1 - n;
            x1 -= n;
        }
        else
        {
            at = PanoSlot(pano_count);
            if (n > pano_limit - at) n = pano_limit - at;
            x0 += n;
        }
        pano_count += n;
        for (i = 0; i < n; i++)
        {
            int sx = cur_x0 + i;
            int wy0 = (int)col_solid_y0[sx];
            int wy1 = (int)col_solid_y1[sx];
            if ((int)col_p2_ceil_min[sx] < wy0)
                wy0 = (int)col_p2_ceil_min[sx];
            if (wy0 < 0) wy0 = 0;
            if (wy1 >= viewheight) wy1 = viewheight - 1;
            pano_angle[at + i] = PanoAngleOf(sx);
            pano_drawn_x[at + i] = (short)sx;
            pano_wh[at + i] = (short)PanoClampWH(wallheight[sx]);
            pano_wall_y0[at + i] = (short)wy0;
            pano_wall_y1[at + i] = (short)wy1;
            pano_topdoor_wh[at + i] = PanoClampWH(col_topdoor_wh[sx]);
            pano_topdoor_y[at + i] = col_topdoor_y[sx];
            pano_botdoor_wh[at + i] = PanoClampWH(col_botdoor_wh[sx]);
            pano_botdoor_y[at + i] = col_botdoor_y[sx];
            if (opt_floors && col_ceil_cnt[sx] > 0 && col_ceil_y0[sx][0] == 0 && col_p2_ceil_min[sx] > 0)
            {
                pano_top_plane[at + i] = 1;
                pano_top_p2[at + i] = 0;
                pano_top_ci[at + i] = col_ceil_ci[sx][0];
            }
            else if (opt_vault && col_p2_ceil_min[sx] == 0)
            {
                pano_top_plane[at + i] = 0;
                pano_top_p2[at + i] = 1;
                pano_top_ci[at + i] = (col_ceil_cnt[sx] > 0) ? col_ceil_ci[sx][0] : 0;
            }
            else
            {
                pano_top_plane[at + i] = 0;
                pano_top_p2[at + i] = 0;
                pano_top_ci[at + i] = 0;
            }
            pano_bot_plane[at + i] = (byte)(opt_floors && col_floor_y0[sx] < viewheight && col_floor_cap[sx] >= viewheight);
        }
        for (p = 0; p < 4; p++)
        {
            VGAREADMAP((byte)p);
            for (i = 0; i < n; i++)
            {
                int sx = cur_x0 + i;
                byte *src, *dst;
                int y;
                if ((sx & 3) != p) continue;
                src = vbuf + (sx >> 2);
                dst = pano_pix + (long)(at + i) * PANO_H;
                for (y = 0; y < viewheight; y++, src += 80)
                    dst[y] = *src;
            }
        }
    }
}

static void PanoShowRange(int x_lo, int x_hi)
{
    static short col_at[MAXVIEWWIDTH];
    int k = 0, x, p;
    int at = PanoSlot(0);
    int after = (pano_count > 1) ? PanoSlot(1) : at;
    int half_h = viewheight >> 1;
    int max_miss_top = -1;
    int min_miss_bot = viewheight;
    int miss_p2_x0 = viewwidth, miss_p2_x1 = -1;
    int miss_ci_mask = 0;
    int miss_ci_max[3];
    miss_ci_max[0] = -1;
    miss_ci_max[1] = -1;
    miss_ci_max[2] = -1;

    if (opt_floors || opt_vault)
    {
        for (x = 0; x < viewwidth; x++)
        {
            col_ceil_cnt[x] = 0;
            col_floor_y0[x] = (short)viewheight;
            col_floor_cap[x] = (short)viewheight;
            p2_clip_y_bot[x] = -1;
        }
    }

    for (x = x_lo; x < x_hi; x++)
    {
        word a = PanoAngleOf(x);
        while (k + 1 < pano_count && PanoBeyond(a, pano_angle[at]) > PanoBeyond(pano_angle[after], a))
        {
            k++;
            at = after;
            after = (at + 1 == pano_limit) ? 0 : (at + 1);
        }
        col_at[x] = (short)at;
    }

    for (p = 0; p < 4; p++)
    {
        int x_start = x_lo + ((p - (x_lo & 3)) & 3);
        VGAMAPMASK((byte)(1 << p));
        for (x = x_start; x < x_hi; x += 4)
        {
            int slot = col_at[x];
            const byte *from = pano_pix + (long)slot * PANO_H;
            byte *to = vbuf + (x >> 2);
            long here = pano_cos[x];
            long there = pano_cos[pano_drawn_x[slot]];
            int y;

            if (pano_drawn_x[slot] == x || here == there)
            {
                wallheight[x] = pano_wh[slot];
                PanoApplySlotDoorOcc(x, slot, false, half_h, there, here);
                if (!opt_floors)
                {
                    int wy0 = (int)pano_wall_y0[slot];
                    int wy1 = (int)pano_wall_y1[slot];
                    if (wy0 <= wy1)
                    {
                        byte *wp = to + wy0 * 80;
                        for (y = wy0; y <= wy1; y++, wp += 80)
                            *wp = from[y];
                    }
                }
                else
                {
                    for (y = 0; y < viewheight; y++, to += 80)
                        *to = from[y];
                }
            }
            else
            {
                long step_fp = (here << 16) / there;
                long src_fp, src_fp0;
                byte *col_ptr;
                int y_bot_lim, y_top_lim;

                wallheight[x] = (short)PanoScaleWH(pano_wh[slot], there, here);
                PanoApplySlotDoorOcc(x, slot, true, half_h, there, here);

                y_bot_lim = viewheight;
                src_fp0 = ((long)half_h << 16) + (step_fp >> 1);
                if (step_fp > 0x10000L)
                {
                    long rem = ((long)viewheight << 16) - 1 - src_fp0;
                    if (rem < 0)
                        y_bot_lim = half_h;
                    else
                    {
                        y_bot_lim = half_h + (int)(rem / step_fp) + 1;
                        if (y_bot_lim > viewheight) y_bot_lim = viewheight;
                    }
                }
                if (!opt_floors)
                {
                    int wy0 = (int)pano_wall_y0[slot];
                    int wy1 = (int)pano_wall_y1[slot];
                    int bot_end = y_bot_lim;
                    if (wy0 <= wy1)
                    {
                        if (wy1 >= half_h)
                        {
                            if (wy1 < viewheight - 1)
                            {
                                long rem_w = (((long)(wy1 + 1)) << 16) - 1 - src_fp0;
                                bot_end = (rem_w < 0) ? half_h : (half_h + (int)(rem_w / step_fp) + 1);
                                if (bot_end > y_bot_lim) bot_end = y_bot_lim;
                            }
                            src_fp = src_fp0;
                            col_ptr = to + half_h * 80;
                            for (y = half_h; y < bot_end; y++, col_ptr += 80)
                            {
                                *col_ptr = from[src_fp >> 16];
                                src_fp += step_fp;
                            }
                            if (y_bot_lim < viewheight && wy1 >= viewheight - 1)
                            {
                                byte c = from[viewheight - 1];
                                for (y = y_bot_lim; y < viewheight; y++, col_ptr += 80)
                                    *col_ptr = c;
                            }
                        }
                    }
                }
                else
                {
                    src_fp = src_fp0;
                    col_ptr = to + half_h * 80;
                    for (y = half_h; y < y_bot_lim; y++, col_ptr += 80)
                    {
                        *col_ptr = from[src_fp >> 16];
                        src_fp += step_fp;
                    }
                    if (y_bot_lim < viewheight)
                    {
                        if (pano_bot_plane[slot])
                        {
                            col_floor_y0[x] = (short)y_bot_lim;
                            col_floor_cap[x] = (short)viewheight;
                            if (y_bot_lim < min_miss_bot) min_miss_bot = y_bot_lim;
                        }
                        else
                        {
                            byte c = from[viewheight - 1];
                            for (y = y_bot_lim; y < viewheight; y++, col_ptr += 80)
                                *col_ptr = c;
                        }
                    }
                }

                y_top_lim = 0;
                src_fp0 = ((long)half_h << 16) - (step_fp >> 1);
                if (step_fp > 0x10000L)
                {
                    if (src_fp0 < 0)
                        y_top_lim = half_h;
                    else
                    {
                        y_top_lim = half_h - 1 - (int)(src_fp0 / step_fp);
                        if (y_top_lim < 0) y_top_lim = 0;
                    }
                }
                if (!opt_floors)
                {
                    int wy0 = (int)pano_wall_y0[slot];
                    int wy1 = (int)pano_wall_y1[slot];
                    int top_end = y_top_lim;
                    if (wy0 <= wy1 && wy0 < half_h)
                    {
                        if (wy0 > 0)
                        {
                            long rem_w = src_fp0 - ((long)wy0 << 16);
                            top_end = (rem_w < 0) ? half_h : (half_h - 1 - (int)(rem_w / step_fp));
                            if (top_end < y_top_lim) top_end = y_top_lim;
                        }
                        src_fp = src_fp0;
                        col_ptr = to + (half_h - 1) * 80;
                        for (y = half_h - 1; y >= top_end; y--, col_ptr -= 80)
                        {
                            *col_ptr = from[src_fp >> 16];
                            src_fp -= step_fp;
                        }
                        if (y_top_lim > 0 && wy0 <= 0)
                        {
                            byte c = from[0];
                            for (y = y_top_lim - 1; y >= 0; y--, col_ptr -= 80)
                                *col_ptr = c;
                        }
                    }
                }
                else
                {
                    src_fp = src_fp0;
                    col_ptr = to + (half_h - 1) * 80;
                    for (y = half_h - 1; y >= y_top_lim; y--, col_ptr -= 80)
                    {
                        *col_ptr = from[src_fp >> 16];
                        src_fp -= step_fp;
                    }
                    if (y_top_lim > 0)
                    {
                        int miss_y = y_top_lim - 1;
                        if (pano_top_plane[slot])
                        {
                            byte ci_use = pano_top_ci[slot];
                            if (ci_use > 2) ci_use = 0;
                            col_ceil_cnt[x] = 1;
                            col_ceil_ci[x][0] = ci_use;
                            col_ceil_y0[x][0] = 0;
                            col_ceil_y1[x][0] = (short)miss_y;
                            miss_ci_mask |= (1 << ci_use);
                            if (miss_y > miss_ci_max[ci_use]) miss_ci_max[ci_use] = miss_y;
                            if (miss_y > max_miss_top) max_miss_top = miss_y;
                        }
                        else if (opt_vault && pano_top_p2[slot])
                        {
                            byte ci_use = pano_top_ci[slot];
                            if (ci_use > 2) ci_use = 0;
                            col_ceil_cnt[x] = 1;
                            col_ceil_ci[x][0] = ci_use;
                            col_ceil_y0[x][0] = 0;
                            col_ceil_y1[x][0] = (short)miss_y;
                            miss_ci_mask |= (1 << ci_use);
                            if (miss_y > miss_ci_max[ci_use]) miss_ci_max[ci_use] = miss_y;
                            if (miss_y > max_miss_top) max_miss_top = miss_y;
                            p2_clip_y_bot[x] = (short)miss_y;
                            if (x < miss_p2_x0) miss_p2_x0 = x;
                            if (x > miss_p2_x1) miss_p2_x1 = x;
                        }
                        else
                        {
                            byte c = from[0];
                            for (y = miss_y; y >= 0; y--, col_ptr -= 80)
                                *col_ptr = c;
                        }
                    }
                }
            }
        }
    }

    if (opt_floors && (max_miss_top >= 0 || min_miss_bot < viewheight))
    {
        span_half_h = half_h;
        span_max_ceil_y = max_miss_top;
        span_min_ceil_cov_y = 0;
        span_ceil_ci_mask = (miss_ci_mask != 0) ? miss_ci_mask : 1;
        span_ceil_max_y[0] = miss_ci_max[0];
        span_ceil_max_y[1] = miss_ci_max[1];
        span_ceil_max_y[2] = miss_ci_max[2];
        span_min_floor_y = min_miss_bot;
        span_max_floor_y = viewheight;
        span_min_floor_cap = viewheight;
        DrawTexturedFloor();
    }
    if (opt_vault && miss_p2_x0 <= miss_p2_x1)
    {
        int old_x0 = p2_clip_x0, old_x1 = p2_clip_x1;
        p2_clip_x0 = miss_p2_x0;
        p2_clip_x1 = miss_p2_x1;
        p2_clip_y_active = true;
        RenderPass2VaultQuads();
        p2_clip_y_active = false;
        p2_clip_x0 = old_x0;
        p2_clip_x1 = old_x1;
    }
}

static boolean PanoAnyDoorMoving(void)
{
    int i;
    for (i = 0; i < MAXDOORS; i++)
    {
        if (doorobjlist[i].ticcount && doorobjlist[i].action != dr_open && doorobjlist[i].action != dr_closed)
            return true;
    }
    return false;
}

static void WallRefreshRange (int x_lo, int x_hi)
{
        boolean moved, turned;
        viewangle = player->angle;
        midangle = viewangle*(FINEANGLES/ANGLES);
        viewsin = sintable[viewangle];
        viewcos = costable[viewangle];
        if (opt_pano)
        {
                viewx = player->x;
                viewy = player->y;
        }
        else
        {
                viewx = player->x - FixedMul(focallength,viewcos);
                viewy = player->y + FixedMul(focallength,viewsin);
        }

        moved = (player->x != prev_half_vx || player->y != prev_half_vy);
        turned = (viewangle != prev_half_va);
        prev_half_vx = player->x;
        prev_half_vy = player->y;
        prev_half_va = viewangle;
        if (moved || turned)
                half_idle_tics = 0;
        else if (half_idle_tics < 100)
                half_idle_tics += tics;
        half_active_now = (opt_half_cols == 1) ||
                          (opt_half_cols == 2 && (turned || half_idle_tics < 7)) ||
                          (opt_half_cols == 3 && (moved || turned || half_idle_tics < 7));

        focaltx = (short)(viewx>>TILESHIFT);
        focalty = (short)(viewy>>TILESHIFT);

        viewtx = (short)(player->x >> TILESHIFT);
        viewty = (short)(player->y >> TILESHIFT);

        xpartialdown = viewx&(TILEGLOBAL-1);
        xpartialup = TILEGLOBAL-xpartialdown;
        ypartialdown = viewy&(TILEGLOBAL-1);
        ypartialup = TILEGLOBAL-ypartialdown;

        lastside = -1;
        p2_clip_x0 = x_lo;
        p2_clip_x1 = x_hi;
        {
                PROF_SCOPE(PROF_WALLREFRESH);
                EnsurePass2VaultCatalog ();
                UpdateVisAreas ();
                AsmRefreshRange (x_lo, x_hi);
        }
        {
                int px;
                for (px = x_lo; px <= x_hi; px++)
                        col_p2_ceil_min[px] = (short)viewheight;
        }
        DrawTexturedFloor ();
        RenderPass2VaultQuads ();
        p2_clip_x0 = 0;
        p2_clip_x1 = viewwidth - 1;
}

void WallRefresh (void)
{
        WallRefreshRange(0, viewwidth - 1);
}

//==========================================================================

/*
========================
=
= ThreeDRefresh
=
========================
*/

void    ThreeDRefresh (void)
{
        {
        PROF_SCOPE(PROF_THREED);
//
// clear out the traced array
//
        memset(spotvis,0,maparea);
        spotvis[player->tilex][player->tiley] = 1;       // Detect all sprites over player fix

        vbuf+=screenofs;

//
// follow the walls from there to the right, drawwing as we go
//
        if (!opt_floors)
                VGAClearScreen ();

        {
        boolean pano_used = false;
        short cz_now;
        PanoReset();
        viewangle = player->angle;
        cz_now = tileheight[player->tilex][player->tiley].floorz + 32;
        if (opt_pano && !fizzlein && !pwallstate && !PanoAnyDoorMoving() &&
            player->x == pano_px && player->y == pano_py && cz_now == pano_vz)
        {
                if (viewangle != pano_va)
                {
                        pano_idle_tics = 0;
                        if (pano_count == 0)
                        {
                                WallRefresh();
                                PanoCaptureRange(0, viewwidth, false);
                                pano_dirty_exact = true;
                        }
                        else
                        {
                                int left = 0, right = 0;
                                PanoMissing(&left, &right);
                                if (left == 0 && right == 0)
                                {
                                        WallRefresh();
                                        PanoCaptureRange(0, viewwidth, false);
                                }
                                else
                                {
                                        if (left > 0)
                                        {
                                                WallRefreshRange(0, left - 1);
                                                PanoCaptureRange(0, left, true);
                                        }
                                        if (right < viewwidth)
                                        {
                                                WallRefreshRange(right, viewwidth - 1);
                                                PanoCaptureRange(right, viewwidth, false);
                                        }
                                        PanoShowRange(left, right);
                                }
                                pano_dirty_exact = true;
                        }
                        pano_va = viewangle;
                        pano_used = true;
                }
                else if (pano_dirty_exact && pano_idle_tics < 7)
                {
                        pano_idle_tics += tics;
                        if (pano_idle_tics < 7 && pano_count > 0)
                        {
                                midangle = viewangle*(FINEANGLES/ANGLES);
                                viewsin = sintable[viewangle];
                                viewcos = costable[viewangle];
                                viewx = player->x;
                                viewy = player->y;
                                focaltx = (short)(viewx>>TILESHIFT);
                                focalty = (short)(viewy>>TILESHIFT);
                                viewtx = (short)(player->x>>TILESHIFT);
                                viewty = (short)(player->y>>TILESHIFT);
                                PanoShowRange(0, viewwidth);
                                pano_used = true;
                        }
                        else
                        {
                                pano_dirty_exact = false;
                                pano_count = 0;
                        }
                }
        }
        else
        {
                pano_count = 0;
                pano_dirty_exact = false;
                pano_idle_tics = 0;
                pano_px = player->x;
                pano_py = player->y;
                pano_vz = cz_now;
                pano_va = viewangle;
        }
        if (!pano_used)
                WallRefresh ();
        }

//
// draw all the scaled images
//
        DrawScaleds();                  // draw scaled stuff
        DrawPlayerWeapon ();    // draw player's hands

//
// show screen and time last cycle
//

        if (fizzlein)
        {
                FizzleFade((long)vbuf-0xa0000,(long)vdisp-0xa0000+screenofs,viewwidth,viewheight,20,false);
                fizzlein = false;

                lasttimecount = TimeCount = 0;          // don't make a big tic count
        }
        
        vbuf-=screenofs;
        vdisp=vbuf;

        _asm {
                cli
                mov     edx,0x3d4
                mov     al,0x0c
                out     dx,al
                inc     edx
                mov     al,byte ptr vdisp+1
                out     dx,al
                sti
        }

        vbuf+=SCREENSIZE;

        if((long)vbuf > 0xa0000+PAGE3START)
                vbuf=(byte *) 0xa0000;
        }
#if PROFILE_WOLF
        prof_frames++;
        if ((prof_frames % 70) == 0)
                ProfDumpToFile();
#endif

#ifndef REMDEBUG
        if (fpscounter)
        {
                fps_frames++;
                fps_time+=tics;

                if(fps_time>35)
                {
                        fps_time-=35;
                        fps=fps_frames<<1;
                        fps_frames=0;
                }
                fontnumber = 0;
                SETFONTCOLOR(7,127);
                PrintX=4; PrintY=190;
                VWB_Bar(2,189,86,10,bordercol);
                US_PrintSigned(fps);
                US_Print("fps ");
                US_PrintSigned((fps > 0) ? (1000 / fps) : 0);
                US_Print("ms");
        }
#endif

                
}


//===========================================================================

