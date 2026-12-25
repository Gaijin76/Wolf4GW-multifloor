// WL_GAME.C

#include <math.h>
#include "WL_DEF.H"
#pragma hdrstop

#ifdef MYPROFILE
#include <time.h>
#endif


/*
=============================================================================

                                                 LOCAL CONSTANTS

=============================================================================
*/


/*
=============================================================================

                                                 GLOBAL VARIABLES

=============================================================================
*/

boolean         ingame,fizzlein;
unsigned latchpics[NUMLATCHPICS];
gametype        gamestate;
byte            bordercol=VIEWCOLOR;        // color of the Change View/Ingame border

#ifdef SPEAR
long            spearx,speary;
unsigned spearangle;
boolean         spearflag;
#endif

//
// ELEVATOR BACK MAPS - REMEMBER (-1)!!
//
int ElevatorBackTo[]={1,1,7,3,5,3};

void ScanInfoPlane (void);
void SetupGameLevel (void);
void DrawPlayScreen (void);
void LoadLatchMem (void);
void GameLoop (void);

tileheight_t tileheight[MAPSIZE][MAPSIZE];
byte tilefillet[MAPSIZE][MAPSIZE];
boolean area_has_lamp[NUMAREAS];
int area_floor_tex[NUMAREAS];
int area_dom_wall[NUMAREAS];

static boolean IsWallSolidForHeight (int x, int y)
{
        byte t;
        if (x < 0 || x >= mapwidth || y < 0 || y >= mapheight)
                return true;
        t = tilemap[x][y];
        return (t != 0 && !(t & 0x80));
}

static boolean IsCorridorSideForDoor (int tx, int ty)
{
        if (tx < 0 || tx >= mapwidth || ty < 0 || ty >= mapheight)
                return true;
        if (tilemap[tx][ty] != 0)
                return true;
        return ((IsWallSolidForHeight(tx - 1, ty) && IsWallSolidForHeight(tx + 1, ty)) ||
                (IsWallSolidForHeight(tx, ty - 1) && IsWallSolidForHeight(tx, ty + 1)));
}

static boolean IsSwingOpenSideSafe (int x, int y, boolean vertical, int dir)
{
        int sx = vertical ? (x + dir) : x;
        int sy = vertical ? y : (y + dir);
        int tx, ty;
        if (sx < 1 || sx >= mapwidth - 1 || sy < 1 || sy >= mapheight - 1)
                return false;
        if (tilemap[sx][sy] != 0)
                return false;
        for (tx = sx - 1; tx <= sx + 1; tx++)
        {
                for (ty = sy - 1; ty <= sy + 1; ty++)
                {
                        if (tx == x && ty == y)
                                continue;
                        if (tilemap[tx][ty] & 0x80)
                                return false;
                }
        }
        return true;
}

static boolean DoorCanSwingAt (int x, int y, boolean vertical)
{
        if (vertical)
                return !(IsCorridorSideForDoor(x - 1, y) || IsCorridorSideForDoor(x + 1, y));
        return !(IsCorridorSideForDoor(x, y - 1) || IsCorridorSideForDoor(x, y + 1));
}

static word GetAreaAtTile (int x, int y)
{
        word a;
        if (x < 0 || x >= mapwidth || y < 0 || y >= mapheight)
                return 0;
        a = MAPSPOT(x, y, 0);
        return (a >= AREATILE && a < AREATILE + NUMAREAS) ? a : 0;
}

static void UnifyWallLineDoors (boolean vertical)
{
        int line_max = vertical ? mapwidth : mapheight;
        int pos_max = vertical ? mapheight : mapwidth;
        int line;

        for (line = 0; line < line_max; line++)
        {
                int pos = 0;
                while (pos < pos_max)
                {
                        int dx[64], dy[64];
                        word a1[64], a2[64];
                        byte used[64];
                        int cnt = 0;
                        int i, j;

                        while (pos < pos_max)
                        {
                                int tx = vertical ? line : pos;
                                int ty = vertical ? pos : line;
                                byte t = tilemap[tx][ty];
                                if (t != 0)
                                        break;
                                pos++;
                        }
                        while (pos < pos_max)
                        {
                                int tx = vertical ? line : pos;
                                int ty = vertical ? pos : line;
                                byte t = tilemap[tx][ty];
                                if (t == 0)
                                        break;
                                if ((t & 0x80) && cnt < 64)
                                {
                                        int dnum = t & 0x7f;
                                        if (doorobjlist[dnum].vertical == vertical &&
                                            doorobjlist[dnum].lock != dr_elevator)
                                        {
                                                dx[cnt] = tx;
                                                dy[cnt] = ty;
                                                a1[cnt] = vertical ? GetAreaAtTile(tx - 1, ty) : GetAreaAtTile(tx, ty - 1);
                                                a2[cnt] = vertical ? GetAreaAtTile(tx + 1, ty) : GetAreaAtTile(tx, ty + 1);
                                                used[cnt] = 0;
                                                cnt++;
                                        }
                                }
                                pos++;
                        }
                        for (i = 0; i < cnt; i++)
                        {
                                byte chosen;
                                boolean can_swing;
                                if (used[i])
                                        continue;
                                chosen = tileheight[dx[i]][dy[i]].special;
                                can_swing = DoorCanSwingAt(dx[i], dy[i], vertical);
                                used[i] = 1;
                                for (j = i + 1; j < cnt; j++)
                                {
                                        boolean share_area;
                                        if (used[j])
                                                continue;
                                        share_area =
                                                (a1[i] && (a1[j] == a1[i] || a2[j] == a1[i])) ||
                                                (a2[i] && (a1[j] == a2[i] || a2[j] == a2[i]));
                                        if (share_area)
                                        {
                                                used[j] = 1;
                                                if (!DoorCanSwingAt(dx[j], dy[j], vertical))
                                                        can_swing = false;
                                        }
                                }
                                if (chosen == CELL_DOOR_SWING && !can_swing)
                                        chosen = CELL_DOOR_SPLIT;
                                tileheight[dx[i]][dy[i]].special = chosen;
                                for (j = i + 1; j < cnt; j++)
                                {
                                        boolean share_area =
                                                (a1[i] && (a1[j] == a1[i] || a2[j] == a1[i])) ||
                                                (a2[i] && (a1[j] == a2[i] || a2[j] == a2[i]));
                                        if (share_area)
                                                tileheight[dx[j]][dy[j]].special = chosen;
                                }
                        }
                }
        }
}

byte PlainWallTile (byte wt)
{
        switch (wt & 63)
        {
#ifdef SPEAR
        case 3:  case 6:           return 1;
        case 4:                    return 2;
        case 5:  case 7:           return 8;
        case 9:                    return 8;
        case 10: case 11: case 23: return 12;
        case 14:                   return 15;
        case 18: case 20:          return 17;
        case 21:                   return 13;
        case 25:                   return 19;
        case 24: case 26: case 28: return 27;
        case 30: case 31: case 32: return 29;
        case 34: case 36:          return 41;
        case 37: case 39: case 43: case 49: return 35;
        case 47:                   return 42;
        default:                   return (wt & 63);
#else
        case 3:  case 6:           return 1;
        case 4:                    return 2;
        case 5:  case 7:  case 9:  case 41: return 8;
        case 10: case 11: case 23: return 12;
        case 14:                   return 15;
        case 18: case 20: case 38: return 17;
        case 21:                   return 13;
        case 25:                   return 19;
        case 24: case 26: case 28: return 27;
        case 30: case 31: case 32: return 29;
        case 36: case 40:          return 34;
        case 37: case 39: case 43: case 49: return 35;
        case 47:                   return 42;
        case 52:                   return 13;
        default:                   return (wt & 63);
#endif
        }
}

void InitTileHeights (void)
{
        int x, y;
        int niche_idx = 0;
        boolean is_corridor;
        statobj_t *stat;
        struct {
                word area;
                byte back_tex;
                byte smin;
                byte smax;
                byte special;
        } niche_groups[128];
        int num_niche_groups = 0;

        for (x = 0; x < NUMAREAS; x++)
                area_has_lamp[x] = false;

        for (stat = &statobjlist[0]; stat < laststatobj; stat++)
        {
                if (stat->shapenum == SPR_STAT_3 ||
                    stat->shapenum == SPR_STAT_4 ||
                    stat->shapenum == SPR_STAT_14
#ifdef SPEAR
                    || stat->shapenum == SPR_STAT_40
#endif
                   )
                {
                        word atile = MAPSPOT(stat->tilex, stat->tiley, 0);
                        if (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                                area_has_lamp[atile - AREATILE] = true;
                }
        }

        for (x = 0; x < mapwidth; x++)
        {
                for (y = 0; y < mapheight; y++)
                {
                        tileheight[x][y].floorz = 0;
                        tileheight[x][y].flags = 0;
                        tileheight[x][y].archtex = 0;
                        tileheight[x][y].special = CELL_NORMAL;
                        tilefillet[x][y] = 0;

                        if (tilemap[x][y] & 0x80)
                        {
                                int dnum = tilemap[x][y] & 0x7f;
                                tileheight[x][y].ceilz = TILE_UNIT_HEIGHT;
                                if (doorobjlist[dnum].lock == dr_elevator)
                                {
                                        tileheight[x][y].flags = TH_ARCH_CUTOUT;
                                        tileheight[x][y].special = CELL_ARCHWAY;
                                }
                                else
                                {
                                        switch (dnum & 3)
                                        {
                                        case 0:
                                                tileheight[x][y].flags = TH_ARCH_CUTOUT;
                                                tileheight[x][y].special = CELL_DOOR_TOP;
                                                break;
                                        case 1:
                                                tileheight[x][y].flags = TH_ARCH_CUTOUT;
                                                tileheight[x][y].special = CELL_DOOR_SPLIT;
                                                break;
                                        case 2:
                                                tileheight[x][y].flags = TH_ARCH_CUTOUT;
                                                tileheight[x][y].special = DoorCanSwingAt(x, y, doorobjlist[dnum].vertical)
                                                                           ? CELL_DOOR_SWING : CELL_DOOR_SPLIT;
                                                break;
                                        default:
                                                tileheight[x][y].flags = TH_ARCH_CUTOUT;
                                                tileheight[x][y].special = CELL_ARCHWAY;
                                                break;
                                        }
                                }
                        }
                        else if (tilemap[x][y] == 0)
                        {
                                boolean w_sol = IsWallSolidForHeight(x - 1, y);
                                boolean e_sol = IsWallSolidForHeight(x + 1, y);
                                boolean n_sol = IsWallSolidForHeight(x, y - 1);
                                boolean s_sol = IsWallSolidForHeight(x, y + 1);
                                int n_solid = (w_sol ? 1 : 0) + (e_sol ? 1 : 0) + (n_sol ? 1 : 0) + (s_sol ? 1 : 0);
                                boolean is_elbow = false;

                                // 1-tile-wide straight corridor and 90-degree tunnel elbows -> 1 tile tall;
                                // intersections and wider rooms -> 2 tiles tall.
                                is_corridor = ((w_sol && e_sol) || (n_sol && s_sol));
                                if (!is_corridor && n_solid == 2)
                                {
                                        if (w_sol && n_sol && IsWallSolidForHeight(x + 1, y + 1) &&
                                            IsWallSolidForHeight(x + 1, y - 1) && IsWallSolidForHeight(x - 1, y + 1))
                                                is_elbow = true;
                                        else if (e_sol && n_sol && IsWallSolidForHeight(x - 1, y + 1) &&
                                                 IsWallSolidForHeight(x - 1, y - 1) && IsWallSolidForHeight(x + 1, y + 1))
                                                is_elbow = true;
                                        else if (w_sol && s_sol && IsWallSolidForHeight(x + 1, y - 1) &&
                                                 IsWallSolidForHeight(x + 1, y + 1) && IsWallSolidForHeight(x - 1, y - 1))
                                                is_elbow = true;
                                        else if (e_sol && s_sol && IsWallSolidForHeight(x - 1, y - 1) &&
                                                 IsWallSolidForHeight(x - 1, y + 1) && IsWallSolidForHeight(x + 1, y - 1))
                                                is_elbow = true;
                                }

                                tileheight[x][y].ceilz = (is_corridor || is_elbow) ? TILE_UNIT_HEIGHT : (TILE_UNIT_HEIGHT * 2);
                                if (is_corridor)
                                {
                                        tileheight[x][y].flags = TH_ARCH_CUTOUT;
                                        if (n_solid == 3)
                                        {
                                                word area = MAPSPOT(x, y, 0);
                                                byte back_tex = 0, s1 = 0, s2 = 0, smin, smax;
                                                byte ntype = 0;
                                                int g;

                                                if (!s_sol)
                                                {
                                                        if (y > 0) back_tex = tilemap[x][y - 1] & 63;
                                                        if (x > 0) s1 = tilemap[x - 1][y] & 63;
                                                        if (x < mapwidth - 1) s2 = tilemap[x + 1][y] & 63;
                                                }
                                                else if (!n_sol)
                                                {
                                                        if (y < mapheight - 1) back_tex = tilemap[x][y + 1] & 63;
                                                        if (x > 0) s1 = tilemap[x - 1][y] & 63;
                                                        if (x < mapwidth - 1) s2 = tilemap[x + 1][y] & 63;
                                                }
                                                else if (!e_sol)
                                                {
                                                        if (x > 0) back_tex = tilemap[x - 1][y] & 63;
                                                        if (y > 0) s1 = tilemap[x][y - 1] & 63;
                                                        if (y < mapheight - 1) s2 = tilemap[x][y + 1] & 63;
                                                }
                                                else
                                                {
                                                        if (x < mapwidth - 1) back_tex = tilemap[x + 1][y] & 63;
                                                        if (y > 0) s1 = tilemap[x][y - 1] & 63;
                                                        if (y < mapheight - 1) s2 = tilemap[x][y + 1] & 63;
                                                }

                                                smin = (s1 < s2) ? s1 : s2;
                                                smax = (s1 < s2) ? s2 : s1;

                                                for (g = 0; g < num_niche_groups; g++)
                                                {
                                                        if (niche_groups[g].area == area &&
                                                            niche_groups[g].back_tex == back_tex &&
                                                            niche_groups[g].smin == smin &&
                                                            niche_groups[g].smax == smax)
                                                        {
                                                                ntype = niche_groups[g].special;
                                                                break;
                                                        }
                                                }

                                                if (!ntype)
                                                {
                                                        ntype = ((niche_idx & 1) == 0) ? CELL_FILL180 : CELL_NICCHIA;
                                                        niche_idx++;
                                                        if (num_niche_groups < 128)
                                                        {
                                                                niche_groups[num_niche_groups].area = area;
                                                                niche_groups[num_niche_groups].back_tex = back_tex;
                                                                niche_groups[num_niche_groups].smin = smin;
                                                                niche_groups[num_niche_groups].smax = smax;
                                                                niche_groups[num_niche_groups].special = ntype;
                                                                num_niche_groups++;
                                                        }
                                                }

                                                tileheight[x][y].special = ntype;
                                                if (ntype == CELL_FILL180)
                                                {
                                                        if (!s_sol)      tilefillet[x][y] = FILLET_NW | FILLET_NE;
                                                        else if (!n_sol) tilefillet[x][y] = FILLET_SW | FILLET_SE;
                                                        else if (!e_sol) tilefillet[x][y] = FILLET_NW | FILLET_SW;
                                                        else             tilefillet[x][y] = FILLET_NE | FILLET_SE;
                                                }
                                        }
                                        else
                                        {
                                                tileheight[x][y].special = CELL_ARCHWAY;
                                        }
                                }
                        }
                        else
                        {
                                // Solid wall tile
                                tileheight[x][y].ceilz = TILE_UNIT_HEIGHT * 2;
                        }

                        if (tilemap[x][y] == 0 && !(tileheight[x][y].flags & TH_ARCH_CUTOUT) &&
                            tileheight[x][y].special == CELL_NORMAL)
                        {
                                byte full_f = 0;
                                byte fill_f = 0;
                                byte qcol_f = 0;
                                boolean w_sol = IsWallSolidForHeight(x - 1, y);
                                boolean e_sol = IsWallSolidForHeight(x + 1, y);
                                boolean n_sol = IsWallSolidForHeight(x, y - 1);
                                boolean s_sol = IsWallSolidForHeight(x, y + 1);
                                boolean e1, e2, w1, w2, n1, n2, s1, s2;

                                // NW concave corner: W and N solid
                                if (w_sol && n_sol)
                                {
                                        e1 = !e_sol && IsWallSolidForHeight(x + 1, y - 1);
                                        e2 = e1 && !IsWallSolidForHeight(x + 2, y) && IsWallSolidForHeight(x + 2, y - 1);
                                        s1 = !s_sol && IsWallSolidForHeight(x - 1, y + 1);
                                        s2 = s1 && !IsWallSolidForHeight(x, y + 2) && IsWallSolidForHeight(x - 1, y + 2);
                                        if (e2 && s2)
                                                full_f |= FILLET_NW;
                                        else if (e1 || s1)
                                                fill_f |= FILLET_NW;
                                        else if (!e_sol && !s_sol)
                                                qcol_f |= FILLET_NW;
                                }
                                // NE concave corner: E and N solid
                                if (e_sol && n_sol)
                                {
                                        w1 = !w_sol && IsWallSolidForHeight(x - 1, y - 1);
                                        w2 = w1 && !IsWallSolidForHeight(x - 2, y) && IsWallSolidForHeight(x - 2, y - 1);
                                        s1 = !s_sol && IsWallSolidForHeight(x + 1, y + 1);
                                        s2 = s1 && !IsWallSolidForHeight(x, y + 2) && IsWallSolidForHeight(x + 1, y + 2);
                                        if (w2 && s2)
                                                full_f |= FILLET_NE;
                                        else if (w1 || s1)
                                                fill_f |= FILLET_NE;
                                        else if (!w_sol && !s_sol)
                                                qcol_f |= FILLET_NE;
                                }
                                // SW concave corner: W and S solid
                                if (w_sol && s_sol)
                                {
                                        e1 = !e_sol && IsWallSolidForHeight(x + 1, y + 1);
                                        e2 = e1 && !IsWallSolidForHeight(x + 2, y) && IsWallSolidForHeight(x + 2, y + 1);
                                        n1 = !n_sol && IsWallSolidForHeight(x - 1, y - 1);
                                        n2 = n1 && !IsWallSolidForHeight(x, y - 2) && IsWallSolidForHeight(x - 1, y - 2);
                                        if (e2 && n2)
                                                full_f |= FILLET_SW;
                                        else if (e1 || n1)
                                                fill_f |= FILLET_SW;
                                        else if (!e_sol && !n_sol)
                                                qcol_f |= FILLET_SW;
                                }
                                // SE concave corner: E and S solid
                                if (e_sol && s_sol)
                                {
                                        w1 = !w_sol && IsWallSolidForHeight(x - 1, y + 1);
                                        w2 = w1 && !IsWallSolidForHeight(x - 2, y) && IsWallSolidForHeight(x - 2, y + 1);
                                        n1 = !n_sol && IsWallSolidForHeight(x + 1, y - 1);
                                        n2 = n1 && !IsWallSolidForHeight(x, y - 2) && IsWallSolidForHeight(x + 1, y - 2);
                                        if (w2 && n2)
                                                full_f |= FILLET_SE;
                                        else if (w1 || n1)
                                                fill_f |= FILLET_SE;
                                        else if (!w_sol && !n_sol)
                                                qcol_f |= FILLET_SE;
                                }

                                if (full_f != 0)
                                {
                                        tilefillet[x][y] = full_f;
                                        tileheight[x][y].special = CELL_FULL90;
                                        if (tileheight[x][y].ceilz == TILE_UNIT_HEIGHT)
                                                tileheight[x][y].flags |= TH_ARCH_CUTOUT;
                                }
                                else if (fill_f != 0)
                                {
                                        tilefillet[x][y] = fill_f;
                                        tileheight[x][y].special = CELL_FILL90;
                                }
                                else if (qcol_f != 0)
                                {
                                        tilefillet[x][y] = qcol_f;
                                        tileheight[x][y].special = CELL_QUARTERCOL;
                                }
                        }
                }
        }

        // Second pass: detect convex staircase wall corners (CELL_BEVEL90)
        for (x = 1; x < mapwidth - 1; x++)
        {
                for (y = 1; y < mapheight - 1; y++)
                {
                        byte bf = 0;
                        boolean w_sol, e_sol, n_sol, s_sol;

                        if (!IsWallSolidForHeight(x, y))
                                continue;

                        w_sol = IsWallSolidForHeight(x - 1, y);
                        e_sol = IsWallSolidForHeight(x + 1, y);
                        n_sol = IsWallSolidForHeight(x, y - 1);
                        s_sol = IsWallSolidForHeight(x, y + 1);

                        // NE convex corner
                        if (!n_sol && !e_sol && w_sol && s_sol &&
                            tileheight[x][y - 1].ceilz > TILE_UNIT_HEIGHT &&
                            tileheight[x + 1][y].ceilz > TILE_UNIT_HEIGHT &&
                            !IsWallSolidForHeight(x + 1, y - 1) &&
                            (IsWallSolidForHeight(x - 1, y - 1) || IsWallSolidForHeight(x + 1, y + 1)))
                                bf |= FILLET_NE;

                        // NW convex corner
                        if (!n_sol && !w_sol && e_sol && s_sol &&
                            tileheight[x][y - 1].ceilz > TILE_UNIT_HEIGHT &&
                            tileheight[x - 1][y].ceilz > TILE_UNIT_HEIGHT &&
                            !IsWallSolidForHeight(x - 1, y - 1) &&
                            (IsWallSolidForHeight(x + 1, y - 1) || IsWallSolidForHeight(x - 1, y + 1)))
                                bf |= FILLET_NW;

                        // SE convex corner
                        if (!s_sol && !e_sol && w_sol && n_sol &&
                            tileheight[x][y + 1].ceilz > TILE_UNIT_HEIGHT &&
                            tileheight[x + 1][y].ceilz > TILE_UNIT_HEIGHT &&
                            !IsWallSolidForHeight(x + 1, y + 1) &&
                            (IsWallSolidForHeight(x - 1, y + 1) || IsWallSolidForHeight(x + 1, y - 1)))
                                bf |= FILLET_SE;

                        // SW convex corner
                        if (!s_sol && !w_sol && e_sol && n_sol &&
                            tileheight[x][y + 1].ceilz > TILE_UNIT_HEIGHT &&
                            tileheight[x - 1][y].ceilz > TILE_UNIT_HEIGHT &&
                            !IsWallSolidForHeight(x - 1, y + 1) &&
                            (IsWallSolidForHeight(x + 1, y + 1) || IsWallSolidForHeight(x - 1, y - 1)))
                                bf |= FILLET_SW;

                        if (bf != 0)
                        {
                                tilefillet[x][y] = bf;
                                tileheight[x][y].special = CELL_BEVEL90;
                        }
                        else if (!w_sol && !e_sol && !n_sol && !s_sol &&
                                 tilemap[x - 1][y] == 0 && tilemap[x + 1][y] == 0 &&
                                 tilemap[x][y - 1] == 0 && tilemap[x][y + 1] == 0 &&
                                 tilemap[x][y] != ELEVATORTILE &&
                                 MAPSPOT(x, y, 1) != PUSHABLETILE)
                        {
                                tileheight[x][y].special = CELL_PILLAR;
                        }
                }
        }

        // Unify door types on the same continuous wall of a room, then init DoorSwing edges
        UnifyWallLineDoors(true);
        UnifyWallLineDoors(false);
        for (x = 0; x < mapwidth; x++)
        {
                for (y = 0; y < mapheight; y++)
                {
                        if ((tilemap[x][y] & 0x80) && tileheight[x][y].special == CELL_DOOR_SWING)
                        {
                                int dnum = tilemap[x][y] & 0x7f;
                                if (doorobjlist[dnum].vertical)
                                {
                                        byte pref = (player && player->x < ((long)x << TILESHIFT)) ? 1 : 0;
                                        int pref_dir = (pref == 0) ? -1 : 1;
                                        if (!IsSwingOpenSideSafe(x, y, true, pref_dir))
                                        {
                                                if (IsSwingOpenSideSafe(x, y, true, -pref_dir))
                                                        pref = 1 - pref;
                                                else
                                                        tileheight[x][y].special = CELL_DOOR_SPLIT;
                                        }
                                        if (tileheight[x][y].special == CELL_DOOR_SWING)
                                        {
                                                int open_x;
                                                dooredge[dnum] = pref;
                                                open_x = x + ((dooredge[dnum] == 0) ? -1 : 1);
                                                if (open_x >= 0 && open_x < mapwidth)
                                                {
                                                        word oa = MAPSPOT(open_x, y, 0);
                                                        if (oa >= AREATILE && oa < AREATILE + NUMAREAS)
                                                                MAPSPOT(x, y, 0) = oa;
                                                }
                                        }
                                }
                                else
                                {
                                        byte pref = (player && player->y < ((long)y << TILESHIFT)) ? 1 : 0;
                                        int pref_dir = (pref == 0) ? -1 : 1;
                                        if (!IsSwingOpenSideSafe(x, y, false, pref_dir))
                                        {
                                                if (IsSwingOpenSideSafe(x, y, false, -pref_dir))
                                                        pref = 1 - pref;
                                                else
                                                        tileheight[x][y].special = CELL_DOOR_SPLIT;
                                        }
                                        if (tileheight[x][y].special == CELL_DOOR_SWING)
                                        {
                                                int open_y;
                                                dooredge[dnum] = pref;
                                                open_y = y + ((dooredge[dnum] == 0) ? -1 : 1);
                                                if (open_y >= 0 && open_y < mapheight)
                                                {
                                                        word oa = MAPSPOT(x, open_y, 0);
                                                        if (oa >= AREATILE && oa < AREATILE + NUMAREAS)
                                                                MAPSPOT(x, y, 0) = oa;
                                                }
                                        }
                                }
                        }
                }
        }

        // Openings adjacent to a cylindrical pillar: flat 1.5-cell architrave (no arch cutout)
        for (x = 0; x < mapwidth; x++)
        {
                for (y = 0; y < mapheight; y++)
                {
                        if (tilemap[x][y] == 0 && tileheight[x][y].ceilz == TILE_UNIT_HEIGHT)
                        {
                                boolean adj_pillar =
                                        (x > 0 && tileheight[x - 1][y].special == CELL_PILLAR) ||
                                        (x < mapwidth - 1 && tileheight[x + 1][y].special == CELL_PILLAR) ||
                                        (y > 0 && tileheight[x][y - 1].special == CELL_PILLAR) ||
                                        (y < mapheight - 1 && tileheight[x][y + 1].special == CELL_PILLAR);
                                if (adj_pillar)
                                {
                                        tileheight[x][y].ceilz = TILE_UNIT_HEIGHT + (TILE_UNIT_HEIGHT / 2);
                                        tileheight[x][y].flags &= ~TH_ARCH_CUTOUT;
                                        tileheight[x][y].special = CELL_NORMAL;
                                }
                        }
                }
        }

        // Third pass: find dominant wall texture per area for floor texturing
        {
                static short wall_counts[NUMAREAS][64];
                int a, w;
                memset(wall_counts, 0, sizeof(wall_counts));

                for (x = 0; x < mapwidth; x++)
                {
                        for (y = 0; y < mapheight; y++)
                        {
                                word atile;
                                int area;
                                int dx[4] = {-1, 1, 0, 0};
                                int dy[4] = {0, 0, -1, 1};
                                int d;

                                if (tilemap[x][y] != 0)
                                        continue;
                                atile = MAPSPOT(x, y, 0);
                                if (atile < AREATILE || atile >= AREATILE + NUMAREAS)
                                        continue;
                                area = atile - AREATILE;

                                for (d = 0; d < 4; d++)
                                {
                                        int nx = x + dx[d];
                                        int ny = y + dy[d];
                                        if (nx >= 0 && nx < mapwidth && ny >= 0 && ny < mapheight)
                                        {
                                                byte wt = tilemap[nx][ny];
                                                if (wt != 0 && !(wt & 0x80) && wt != 64 && (wt & 63) > 0)
                                                        wall_counts[area][PlainWallTile(wt & 63)]++;
                                        }
                                }
                        }
                }

                for (a = 0; a < NUMAREAS; a++)
                {
                        int best_w = 1;
                        short best_c = 0;
                        for (w = 1; w < 64; w++)
                        {
                                if (wall_counts[a][w] > best_c)
                                {
                                        best_c = wall_counts[a][w];
                                        best_w = w;
                                }
                        }
                        area_dom_wall[a] = best_w;
                        area_floor_tex[a] = horizwall[best_w];
                }
        }

        // Fix doorway jamb / arch texture once per DoorSwing tile using undecorated flanking wall
        for (x = 0; x < mapwidth; x++)
        {
                for (y = 0; y < mapheight; y++)
                {
                        if ((tilemap[x][y] & 0x80) && tileheight[x][y].special == CELL_DOOR_SWING)
                        {
                                int dnum = tilemap[x][y] & 0x7f;
                                boolean vert = doorobjlist[dnum].vertical;
                                int ax = vert ? (x + ((dooredge[dnum] == 0) ? -1 : 1)) : x;
                                int ay = vert ? y : (y + ((dooredge[dnum] == 0) ? -1 : 1));
                                int dw_area = 0;
                                int s1 = 0, s2 = 0, dw = 1;
                                if (ax >= 0 && ax < mapwidth && ay >= 0 && ay < mapheight)
                                {
                                        word atile = MAPSPOT(ax, ay, 0);
                                        if (atile >= AREATILE && atile < AREATILE + NUMAREAS)
                                                dw_area = area_dom_wall[atile - AREATILE];
                                }
                                if (vert)
                                {
                                        if (y > 0 && tilemap[x][y - 1] != 0 && !(tilemap[x][y - 1] & 0x80) && tilemap[x][y - 1] != 64)
                                                s1 = PlainWallTile(tilemap[x][y - 1] & 63);
                                        if (y < mapheight - 1 && tilemap[x][y + 1] != 0 && !(tilemap[x][y + 1] & 0x80) && tilemap[x][y + 1] != 64)
                                                s2 = PlainWallTile(tilemap[x][y + 1] & 63);
                                }
                                else
                                {
                                        if (x > 0 && tilemap[x - 1][y] != 0 && !(tilemap[x - 1][y] & 0x80) && tilemap[x - 1][y] != 64)
                                                s1 = PlainWallTile(tilemap[x - 1][y] & 63);
                                        if (x < mapwidth - 1 && tilemap[x + 1][y] != 0 && !(tilemap[x + 1][y] & 0x80) && tilemap[x + 1][y] != 64)
                                                s2 = PlainWallTile(tilemap[x + 1][y] & 63);
                                }
                                if (s1 > 0 && s1 == dw_area) dw = s1;
                                else if (s2 > 0 && s2 == dw_area) dw = s2;
                                else if (s1 > 0) dw = s1;
                                else if (s2 > 0) dw = s2;
                                else if (dw_area > 0) dw = dw_area;
                                tileheight[x][y].archtex = (byte)dw;
                        }
                }
        }
}

/*
=============================================================================

                                                 LOCAL VARIABLES

=============================================================================
*/



//===========================================================================
//===========================================================================


/*
==========================
=
= SetSoundLoc - Given the location of an object (in terms of global
=       coordinates, held in globalsoundx and globalsoundy), munges the values
=       for an approximate distance from the left and right ear, and puts
=       those values into leftchannel and rightchannel.
=
= JAB
=
==========================
*/

        fixed   globalsoundx,globalsoundy;
        int             leftchannel,rightchannel;
#define ATABLEMAX 15
byte righttable[ATABLEMAX][ATABLEMAX * 2] = {
{ 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 7, 7, 7, 6, 0, 0, 0, 0, 0, 1, 3, 5, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 7, 7, 6, 4, 0, 0, 0, 0, 0, 2, 4, 6, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 7, 6, 6, 4, 1, 0, 0, 0, 1, 2, 4, 6, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 7, 6, 5, 4, 2, 1, 0, 1, 2, 3, 5, 7, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 6, 5, 4, 3, 2, 2, 3, 3, 5, 6, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 6, 6, 5, 4, 4, 4, 4, 5, 6, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 6, 6, 5, 5, 5, 6, 6, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 7, 7, 7, 6, 6, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8}
};
byte lefttable[ATABLEMAX][ATABLEMAX * 2] = {
{ 8, 8, 8, 8, 8, 8, 8, 8, 5, 3, 1, 0, 0, 0, 0, 0, 6, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 6, 4, 2, 0, 0, 0, 0, 0, 4, 6, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 6, 4, 2, 1, 0, 0, 0, 1, 4, 6, 6, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 7, 5, 3, 2, 1, 0, 1, 2, 4, 5, 6, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 6, 5, 3, 3, 2, 2, 3, 4, 5, 6, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 7, 6, 5, 4, 4, 4, 4, 5, 6, 6, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 7, 6, 6, 5, 5, 5, 6, 6, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 7, 7, 6, 6, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8},
{ 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8}
};

void
SetSoundLoc(fixed gx,fixed gy)
{
        fixed   xt,yt;
        int             x,y;

//
// translate point to view centered coordinates
//
        gx -= viewx;
        gy -= viewy;

//
// calculate newx
//
        xt = FixedMul(gx,viewcos);
        yt = FixedMul(gy,viewsin);
        x = (xt - yt) >> TILESHIFT;

//
// calculate newy
//
        xt = FixedMul(gx,viewsin);
        yt = FixedMul(gy,viewcos);
        y = (yt + xt) >> TILESHIFT;

        if (y >= ATABLEMAX)
                y = ATABLEMAX - 1;
        else if (y <= -ATABLEMAX)
                y = -ATABLEMAX;
        if (x < 0)
                x = -x;
        if (x >= ATABLEMAX)
                x = ATABLEMAX - 1;
        leftchannel  =  lefttable[x][y + ATABLEMAX];
        rightchannel = righttable[x][y + ATABLEMAX];

#if 0
        CenterWindow(8,1);
        US_PrintSigned(leftchannel);
        US_Print(",");
        US_PrintSigned(rightchannel);
        VW_UpdateScreen();
#endif
}

/*
==========================
=
= SetSoundLocGlobal - Sets up globalsoundx & globalsoundy and then calls
=       UpdateSoundLoc() to transform that into relative channel volumes. Those
=       values are then passed to the Sound Manager so that they'll be used for
=       the next sound played (if possible).
=
= JAB
=
==========================
*/
void PlaySoundLocGlobal(word s,fixed gx,fixed gy)
{
        SetSoundLoc(gx,gy);
        SD_PositionSound(leftchannel,rightchannel);
        if (SD_PlaySound((soundnames) s))
        {
                globalsoundx = gx;
                globalsoundy = gy;
        }
}

void UpdateSoundLoc(void)
{
        if (SoundPositioned)
        {
                SetSoundLoc(globalsoundx,globalsoundy);
                SD_SetPosition(leftchannel,rightchannel);
        }
}

/*
**      JAB End
*/

/*
==========================
=
= ScanInfoPlane
=
= Spawn all actors and mark down special places
=
==========================
*/

void ScanInfoPlane (void)
{
        unsigned x,y;
        int                     tile;
        word *start;

        start = mapsegs[1];
        for (y=0;y<mapheight;y++)
                for (x=0;x<mapwidth;x++)
                {
                        tile = *start++;
                        if (!tile)
                                continue;

                        switch (tile)
                        {
                        case 19:
                        case 20:
                        case 21:
                        case 22:
                                SpawnPlayer(x,y,NORTH+tile-19);
                                break;

                        case 23:
                        case 24:
                        case 25:
                        case 26:
                        case 27:
                        case 28:
                        case 29:
                        case 30:

                        case 31:
                        case 32:
                        case 33:
                        case 34:
                        case 35:
                        case 36:
                        case 37:
                        case 38:

                        case 39:
                        case 40:
                        case 41:
                        case 42:
                        case 43:
                        case 44:
                        case 45:
                        case 46:

                        case 47:
                        case 48:
                        case 49:
                        case 50:
                        case 51:
                        case 52:
                        case 53:
                        case 54:

                        case 55:
                        case 56:
                        case 57:
                        case 58:
                        case 59:
                        case 60:
                        case 61:
                        case 62:

                        case 63:
                        case 64:
                        case 65:
                        case 66:
                        case 67:
                        case 68:
                        case 69:
                        case 70:
                        case 71:
                        case 72:
#ifdef SPEAR
                        case 73:                                                // TRUCK AND SPEAR!
                        case 74:
#endif
                                SpawnStatic(x,y,tile-23);
                                break;

//
// P wall
//
                        case 98:
                                if (!loadedgame)
                                  gamestate.secrettotal++;
                                break;

//
// guard
//
                        case 180:
                        case 181:
                        case 182:
                        case 183:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 144:
                        case 145:
                        case 146:
                        case 147:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 108:
                        case 109:
                        case 110:
                        case 111:
                                SpawnStand(en_guard,x,y,tile-108);
                                break;


                        case 184:
                        case 185:
                        case 186:
                        case 187:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 148:
                        case 149:
                        case 150:
                        case 151:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 112:
                        case 113:
                        case 114:
                        case 115:
                                SpawnPatrol(en_guard,x,y,tile-112);
                                break;

                        case 124:
                                SpawnDeadGuard (x,y);
                                break;
//
// officer
//
                        case 188:
                        case 189:
                        case 190:
                        case 191:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 152:
                        case 153:
                        case 154:
                        case 155:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 116:
                        case 117:
                        case 118:
                        case 119:
                                SpawnStand(en_officer,x,y,tile-116);
                                break;


                        case 192:
                        case 193:
                        case 194:
                        case 195:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 156:
                        case 157:
                        case 158:
                        case 159:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 120:
                        case 121:
                        case 122:
                        case 123:
                                SpawnPatrol(en_officer,x,y,tile-120);
                                break;


//
// ss
//
                        case 198:
                        case 199:
                        case 200:
                        case 201:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 162:
                        case 163:
                        case 164:
                        case 165:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 126:
                        case 127:
                        case 128:
                        case 129:
                                SpawnStand(en_ss,x,y,tile-126);
                                break;


                        case 202:
                        case 203:
                        case 204:
                        case 205:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 166:
                        case 167:
                        case 168:
                        case 169:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 130:
                        case 131:
                        case 132:
                        case 133:
                                SpawnPatrol(en_ss,x,y,tile-130);
                                break;

//
// dogs
//
                        case 206:
                        case 207:
                        case 208:
                        case 209:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 170:
                        case 171:
                        case 172:
                        case 173:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 134:
                        case 135:
                        case 136:
                        case 137:
                                SpawnStand(en_dog,x,y,tile-134);
                                break;


                        case 210:
                        case 211:
                        case 212:
                        case 213:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 36;
                        case 174:
                        case 175:
                        case 176:
                        case 177:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 36;
                        case 138:
                        case 139:
                        case 140:
                        case 141:
                                SpawnPatrol(en_dog,x,y,tile-138);
                                break;

//
// boss
//
#ifndef SPEAR
                        case 214:
                                SpawnBoss (x,y);
                                break;
                        case 197:
                                SpawnGretel (x,y);
                                break;
                        case 215:
                                SpawnGift (x,y);
                                break;
                        case 179:
                                SpawnFat (x,y);
                                break;
                        case 196:
                                SpawnSchabbs (x,y);
                                break;
                        case 160:
                                SpawnFakeHitler (x,y);
                                break;
                        case 178:
                                SpawnHitler (x,y);
                                break;
#else
                        case 106:
                                SpawnSpectre (x,y);
                                break;
                        case 107:
                                SpawnAngel (x,y);
                                break;
                        case 125:
                                SpawnTrans (x,y);
                                break;
                        case 142:
                                SpawnUber (x,y);
                                break;
                        case 143:
                                SpawnWill (x,y);
                                break;
                        case 161:
                                SpawnDeath (x,y);
                                break;

#endif

//
// mutants
//
                        case 252:
                        case 253:
                        case 254:
                        case 255:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 18;
                        case 234:
                        case 235:
                        case 236:
                        case 237:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 18;
                        case 216:
                        case 217:
                        case 218:
                        case 219:
                                SpawnStand(en_mutant,x,y,tile-216);
                                break;

                        case 256:
                        case 257:
                        case 258:
                        case 259:
                                if (gamestate.difficulty<gd_hard)
                                        break;
                                tile -= 18;
                        case 238:
                        case 239:
                        case 240:
                        case 241:
                                if (gamestate.difficulty<gd_medium)
                                        break;
                                tile -= 18;
                        case 220:
                        case 221:
                        case 222:
                        case 223:
                                SpawnPatrol(en_mutant,x,y,tile-220);
                                break;

//
// ghosts
//
#ifndef SPEAR
                        case 224:
                                SpawnGhosts (en_blinky,x,y);
                                break;
                        case 225:
                                SpawnGhosts (en_clyde,x,y);
                                break;
                        case 226:
                                SpawnGhosts (en_pinky,x,y);
                                break;
                        case 227:
                                SpawnGhosts (en_inky,x,y);
                                break;
#endif
                        }

                }
}

//==========================================================================

/*
==================
=
= SetupGameLevel
=
==================
*/

void SetupGameLevel (void)
{
        int     x,y;
        word *map;
        word tile;


        if (!loadedgame)
        {
         gamestate.TimeCount=
         gamestate.secrettotal=
         gamestate.killtotal=
         gamestate.treasuretotal=
         gamestate.secretcount=
         gamestate.killcount=
         gamestate.treasurecount=
         pwallstate = pwallpos = 0;
        }

        if (demoplayback || demorecord)
                US_InitRndT (false);
        else
                US_InitRndT (true);

//
// load the level
//
        CA_CacheMap (gamestate.mapon+10*gamestate.episode);
        mapon-=gamestate.episode*10;

/*      mapwidth = mapheaderseg[mapon]->width;
        mapheight = mapheaderseg[mapon]->height;

        if (mapwidth != 64 || mapheight != 64)
                Quit ("Map not 64*64!");*/

//
// copy the wall data to a data segment array
//
        memset (tilemap,0,sizeof(tilemap));
        memset (actorat,0,sizeof(actorat));
        map = mapsegs[0];
        for (y=0;y<mapheight;y++)
                for (x=0;x<mapwidth;x++)
                {
                        tile = *map++;
                        if (tile<AREATILE)
                        {
                        // solid wall
                                tilemap[x][y] = (byte) tile;
                                actorat[x][y] = (objtype *) tile;
                        }
                        else
                        {
                        // area floor
                                tilemap[x][y] = 0;
                                actorat[x][y] = 0;
                        }
                }

//
// spawn doors
//
        InitActorList ();                       // start spawning things with a clean slate
        InitDoorList ();
        InitStaticList ();

        map = mapsegs[0];
        for (y=0;y<mapheight;y++)
                for (x=0;x<mapwidth;x++)
                {
                        tile = *map++;
                        if (tile >= 90 && tile <= 101)
                        {
                        // door
                                switch (tile)
                                {
                                case 90:
                                case 92:
                                case 94:
                                case 96:
                                case 98:
                                case 100:
                                        SpawnDoor (x,y,1,(tile-90)/2);
                                        break;
                                case 91:
                                case 93:
                                case 95:
                                case 97:
                                case 99:
                                case 101:
                                        SpawnDoor (x,y,0,(tile-91)/2);
                                        break;
                                }
                        }
                }

//
// spawn actors
//
        ScanInfoPlane ();
                
        
//
// take out the ambush markers
//
        map = mapsegs[0];
        for (y=0;y<mapheight;y++)
                for (x=0;x<mapwidth;x++)
                {
                        tile = *map++;
                        if (tile == AMBUSHTILE)
                        {
                                tilemap[x][y] = 0;
                                if ( (unsigned)actorat[x][y] == AMBUSHTILE)
                                        actorat[x][y] = NULL;

                                if (*map >= AREATILE)
                                        tile = *map;
                                if (*(map-1-mapwidth) >= AREATILE)
                                        tile = *(map-1-mapwidth);
                                if (*(map-1+mapwidth) >= AREATILE)
                                        tile = *(map-1+mapwidth);
                                if ( *(map-2) >= AREATILE)
                                        tile = *(map-2);

                                *(map-1) = tile;
                        }
                }

//
// compute per-tile floor/ceiling heights after ambush markers are cleared
//
        InitTileHeights ();


//
// have the caching manager load and purge stuff to make sure all marks
// are in memory
//
        CA_LoadAllSounds ();
}


//==========================================================================


/*
===================
=
= DrawPlayBorderSides
=
= To fix window overwrites
=
===================
*/

void DrawPlayBorderSides (void)
{
        int     xl,yl;

        xl = 160-viewwidth/2;
        yl = (200-STATUSLINES-viewheight)/2;

        VWB_Bar (0,0,xl-1,200-STATUSLINES,bordercol);
        VWB_Bar (xl+viewwidth+1,0,xl-2,200-STATUSLINES,bordercol);

        VWB_Bar (0,0,320,yl-1,bordercol);
        VWB_Bar (0,yl+viewheight+1,320,yl-1,bordercol);

        VWB_Vlin (yl-1,yl+viewheight,xl-1,0);
        VWB_Vlin (yl-1,yl+viewheight,xl+viewwidth,bordercol-2);

        VWB_Hlin (xl-1,xl+viewwidth,yl-1,0);
        VWB_Hlin (xl-1,xl+viewwidth,yl+viewheight,bordercol-2);
        VWB_Plot (xl-1,yl+viewheight,bordercol-3);
}


/*
===================
=
= DrawAllPlayBorderSides
=
===================
*/

void DrawAllPlayBorderSides (void)
{
        int i;
        byte *temp;

        temp = vbuf;
        for (i=0;i<3;i++)
        {
                vbuf = (byte *)(0xa0000+screenloc[i]);
                DrawPlayBorderSides ();
        }
        vbuf = temp;
}


/*
===================
=
= DrawStatusBorder
=
===================
*/

void DrawStatusBorder (byte color)
{
        VWB_Bar (0,0,320,163,color);
        VWB_Bar (0,163,8,36,color);
        VWB_Bar (0,198,320,2,color);
        VWB_Bar (312,163,8,36,color);
                                        
        VWB_Bar (9,197,97,1,color-1);
        VWB_Bar (106,197,161,1,color-2);
        VWB_Bar (267,197,44,1,color-3);
        VWB_Bar (311,164,1,20,color-2);
        VWB_Bar (311,184,1,14,color-3);
}


/*
===================
=
= DrawAllStatusBorder
=
===================
*/
void DrawAllStatusBorder (byte color)
{
        int i;
        byte *temp;

        temp = vbuf;
        for (i=0;i<3;i++)
        {
                vbuf = (byte *)(0xa0000+screenloc[i]);
                DrawStatusBorder (color);
        }
        vbuf = temp;
}


/*
===================
=
= DrawPlayBorder
=
===================
*/

void DrawPlayBorder (void)
{
        int     xl,yl;

        if (bordercol != VIEWCOLOR)
                DrawStatusBorder(bordercol);

        VWB_Bar (0,0,320,200-STATUSLINES,bordercol);

        xl = 160-viewwidth/2;
        yl = (200-STATUSLINES-viewheight)/2;
        VWB_Bar (xl,yl,viewwidth,viewheight,0);

        VWB_Hlin (xl-1,xl+viewwidth,yl-1,0);
        VWB_Hlin (xl-1,xl+viewwidth,yl+viewheight,bordercol-2);
        VWB_Vlin (yl-1,yl+viewheight,xl-1,0);
        VWB_Vlin (yl-1,yl+viewheight,xl+viewwidth,bordercol-2);
        VWB_Plot (xl-1,yl+viewheight,bordercol-3);

}

/*
===================
=
= DrawAllPlayBorder
=
===================
*/
void DrawAllPlayBorder (void)
{
        int i;
        byte *temp;

        temp = vbuf;
        for (i=0;i<3;i++)
        {
                vbuf = (byte *)(0xa0000+screenloc[i]);
                DrawPlayBorder ();
        }
        vbuf = temp;
}


/*
===================
=
= DrawPlayScreen
=
===================
*/

void DrawPlayScreen (void)
{
        int     i;
        byte *temp;

        VW_FadeOut ();

        temp = vbuf;

        CA_CacheGrChunk (STATUSBARPIC);

        for (i=0;i<3;i++)
        {
                vbuf = (byte *)(0xa0000+screenloc[i]);
                VWB_DrawPic (0,200-STATUSLINES,STATUSBARPIC);
                DrawPlayBorder ();
        }

        vbuf = temp;

        UNCACHEGRCHUNK (STATUSBARPIC);

        DrawFace ();
        DrawHealth ();
        DrawLives ();
        DrawLevel ();
        DrawAmmo ();
        DrawKeys ();
        DrawWeapon ();
        DrawScore ();
}



//==========================================================================

/*
==================
=
= StartDemoRecord
=
==================
*/

char    demoname[13] = "DEMO?.";

#ifndef REMDEBUG
#define MAXDEMOSIZE     8192

void StartDemoRecord (int levelnumber)
{
        demobuffer=malloc(MAXDEMOSIZE);
        demoptr = (char *) demobuffer;
        lastdemoptr = demoptr+MAXDEMOSIZE;

        *demoptr = levelnumber;
        demoptr += 4;                           // leave space for length
        demorecord = true;
}


/*
==================
=
= FinishDemoRecord
=
==================
*/

void FinishDemoRecord (void)
{
        long    length,level;

        demorecord = false;

        length = demoptr - (char *)demobuffer;

        demoptr = ((char *)demobuffer)+1;
        *(word *)demoptr = (word) length;

        VW_FadeIn();
        CenterWindow(24,3);
        PrintY+=6;
        fontnumber=0;
        SETFONTCOLOR(0,15);
        US_Print(" Demo number (0-9): ");
        VW_UpdateScreen();

        if (US_LineInput (px,py,str,NULL,true,1,0))
        {
                level = atoi (str);
                if (level>=0 && level<=9)
                {
                        demoname[4] = (char)('0'+level);
                        CA_WriteFile (demoname,demobuffer,length);
                }
        }

        free(demobuffer);
}

//==========================================================================

/*
==================
=
= RecordDemo
=
= Fades the screen out, then starts a demo.  Exits with the screen faded
=
==================
*/

void RecordDemo (void)
{
        int level,esc,maps;

        CenterWindow(26,3);
        PrintY+=6;
        CA_CacheGrChunk(STARTFONT);
        fontnumber=0;
        SETFONTCOLOR(0,15);
#ifndef SPEAR
#ifdef UPLOAD
        US_Print("  Demo which level(1-10): "); maps = 10;
#else
        US_Print("  Demo which level(1-60): "); maps = 60;
#endif
#else
        US_Print("  Demo which level(1-21): "); maps = 21;
#endif
        VW_UpdateScreen();
        VW_FadeIn ();
        esc = !US_LineInput (px,py,str,NULL,true,2,0);
        if (esc)
                return;

        level = atoi (str);
        level--;

        if (level >= maps || level < 0)
                return;

        VW_FadeOut ();

#ifndef SPEAR
        NewGame (gd_hard,level/10);
        gamestate.mapon = level%10;
#else
        NewGame (gd_hard,0);
        gamestate.mapon = level;
#endif

        StartDemoRecord (level);

        DrawPlayScreen ();
        VW_FadeIn ();

        startgame = false;
        demorecord = true;

        SetupGameLevel ();
        StartMusic ();
        
        fizzlein = true;

        PlayLoop ();

        demoplayback = false;

        StopMusic ();
        VW_FadeOut ();
        ClearMemory ();

        FinishDemoRecord ();
}
#else
void FinishDemoRecord (void) {return;}
void RecordDemo (void) {return;}
#endif



//==========================================================================

/*
==================
=
= PlayDemo
=
= Fades the screen out, then starts a demo.  Exits with the screen faded
=
==================
*/

void PlayDemo (int demonumber)
{
        int length;

#ifdef DEMOSEXTERN
// debug: load chunk
#ifndef SPEARDEMO
        int dems[4]={T_DEMO0,T_DEMO1,T_DEMO2,T_DEMO3};
#else
        int dems[1]={T_DEMO0};
#endif

        CA_CacheGrChunk(dems[demonumber]);
        demoptr = (char *) grsegs[dems[demonumber]];
#else
        demoname[4] = '0'+demonumber;
        CA_LoadFile (demoname,&demobuffer);
        MM_SetLock (&demobuffer,true);
        demoptr = (char far *)demobuffer;
#endif

        NewGame (1,0);
        gamestate.mapon = *demoptr++;
        gamestate.difficulty = gd_hard;
        length = *((word *)demoptr);
        demoptr+=2;
        demoptr++;
        lastdemoptr = demoptr-4+length;

        VW_FadeOut ();

        SETFONTCOLOR(0,15);
        DrawPlayScreen ();
        VW_FadeIn ();

        startgame = false;
        demoplayback = true;

        SetupGameLevel ();
        StartMusic ();
        
        fizzlein = true;

        PlayLoop ();

#ifdef DEMOSEXTERN
        UNCACHEGRCHUNK(dems[demonumber]);
#else
        MM_FreePtr (&demobuffer);
#endif

        demoplayback = false;

        StopMusic ();
        VW_FadeOut ();
        ClearMemory ();
}

//==========================================================================

/*
==================
=
= Died
=
==================
*/

#define DEATHROTATE 2

void Died (void)
{
        float fangle;
        long    dx,dy;
        int             iangle,curangle,clockwise,counter,change;

        if (screenfaded)
                VW_FadeIn ();

        gamestate.weapon = (weapontype) -1;                     // take away weapon
        SD_PlaySound (PLAYERDEATHSND);

//
// swing around to face attacker
//
        dx = killerobj->x - player->x;
        dy = player->y - killerobj->y;

        fangle = atan2(dy,dx);                  // returns -pi to pi
        if (fangle<0)
                fangle = M_PI*2+fangle;

        iangle = fangle/(M_PI*2)*ANGLES;

        if (player->angle > iangle)
        {
                counter = player->angle - iangle;
                clockwise = ANGLES-player->angle + iangle;
        }
        else
        {
                clockwise = iangle - player->angle;
                counter = player->angle + ANGLES-iangle;
        }

        curangle = player->angle;

        if (clockwise<counter)
        {
        //
        // rotate clockwise
        //
                if (curangle>iangle)
                        curangle -= ANGLES;
                do
                {
                        change = tics*DEATHROTATE;
                        if (curangle + change > iangle)
                                change = iangle-curangle;

                        curangle += change;
                        player->angle += change;
                        if (player->angle >= ANGLES)
                                player->angle -= ANGLES;

                        ThreeDRefresh ();
                        CalcTics ();
                } while (curangle != iangle);
        }
        else
        {
        //
        // rotate counterclockwise
        //
                if (curangle<iangle)
                        curangle += ANGLES;
                do
                {
                        change = -tics*DEATHROTATE;
                        if (curangle + change < iangle)
                                change = iangle-curangle;

                        curangle += change;
                        player->angle += change;
                        if (player->angle < 0)
                                player->angle += ANGLES;

                        ThreeDRefresh ();
                        CalcTics ();
                } while (curangle != iangle);
        }

//
// fade to red
//
        FinishPaletteShifts ();

        vbuf += screenofs;
        VW_Bar (0,0,viewwidth,viewheight,4);

        IN_ClearKeysDown ();

        FizzleFade((long)vbuf-0xa0000,(long)vdisp-0xa0000+screenofs,viewwidth,viewheight,70,false);
        
        vbuf -= screenofs;
        IN_UserInput(100);
        SD_WaitSoundDone ();
        ClearMemory();                  // Tricob's "Out of Memory" fix

        if (tedlevel == false)  // SO'S YA DON'T GET KILLED WHILE LAUNCHING!
          gamestate.lives--;

        if (gamestate.lives > -1)
        {
                gamestate.health = 100;
                gamestate.weapon = gamestate.bestweapon
                        = gamestate.chosenweapon = wp_pistol;
                gamestate.ammo = STARTAMMO;
                gamestate.keys = 0;
                pwallstate = pwallpos = 0;
                gamestate.attackframe = gamestate.attackcount =
                gamestate.weaponframe = 0;

                DrawKeys ();
                DrawWeapon ();
                DrawAmmo ();
                DrawHealth ();
                DrawFace ();
                DrawLives ();
        }

}

//==========================================================================

/*
===================
=
= GameLoop
=
===================
*/

void GameLoop (void)
{
        boolean died;
#ifdef MYPROFILE
        clock_t start,end;
#endif

restartgame:
        ClearMemory ();
        SETFONTCOLOR(0,15);
        DrawPlayScreen ();
        died = false;
        do
        {
                if (!loadedgame)
                  gamestate.score = gamestate.oldscore;
                DrawScore();

                startgame = false;
                if (!loadedgame)
                        SetupGameLevel ();

#ifdef SPEAR
                if (gamestate.mapon == 20)      // give them the key allways
                {
                        gamestate.keys |= 1;
                        DrawKeys ();
                }
#endif

                ingame = true;
                if(loadedgame)
                {
                        ContinueMusic(lastgamemusicoffset);
                        loadedgame = false;
                }
                else StartMusic ();
                
                if (!died)
                        PreloadGraphics ();             // TODO: Let this do something useful!
                else
                        died = false;

                fizzlein = true;

                DrawLevel ();

//              VW_FadeIn();

#ifdef SPEAR
startplayloop:
#endif
                PlayLoop ();

#ifdef SPEAR
                if (spearflag)
                {
                        SD_StopSound();
                        SD_PlaySound(GETSPEARSND);
                        if (DigiMode != sds_Off)
                        {
                                long lasttimecount = TimeCount;

                                while(TimeCount < lasttimecount+150)
                                //while(DigiPlaying!=false)
                                        SD_Poll();
                        }
                        else
                                SD_WaitSoundDone();

                        ClearMemory ();
                        gamestate.oldscore = gamestate.score;
                        gamestate.mapon = 20;
                        SetupGameLevel ();
                        StartMusic ();
//                      PM_CheckMainMem ();
                        player->x = spearx;
                        player->y = speary;
                        player->angle = (short)spearangle;
                        spearflag = false;
                        Thrust (0,0);
                        goto startplayloop;
                }
#endif

                StopMusic ();
                ingame = false;

                if (demorecord && playstate != ex_warped)
                        FinishDemoRecord ();

                if (startgame || loadedgame)
                        goto restartgame;

                switch (playstate)
                {
                case ex_completed:
                case ex_secretlevel:
                        gamestate.keys = 0;
                        DrawKeys ();
                        VW_FadeOut ();

                        ClearMemory ();

                        LevelCompleted ();              // do the intermission

#ifdef SPEARDEMO
                        if (gamestate.mapon == 1)
                        {
                                died = true;                    // don't "get psyched!"

                                VW_FadeOut ();

                                ClearMemory ();

                                CheckHighScore (gamestate.score,gamestate.mapon+1);

                                #pragma warn -sus
                                #ifndef JAPAN
                                _fstrcpy(MainMenu[viewscores].string,STR_VS);
                                #endif
                                MainMenu[viewscores].routine = CP_ViewScores;
                                #pragma warn +sus

                                return;
                        }
#endif

#ifdef JAPDEMO
                        if (gamestate.mapon == 3)
                        {
                                died = true;                    // don't "get psyched!"

                                VW_FadeOut ();

                                ClearMemory ();

                                CheckHighScore (gamestate.score,gamestate.mapon+1);

                                #pragma warn -sus
                                #ifndef JAPAN
                                _fstrcpy(MainMenu[viewscores].string,STR_VS);
                                #endif
                                MainMenu[viewscores].routine = CP_ViewScores;
                                #pragma warn +sus

                                return;
                        }
#endif

                        gamestate.oldscore = gamestate.score;

#ifndef SPEAR
                        //
                        // COMING BACK FROM SECRET LEVEL
                        //
                        if (gamestate.mapon == 9)
                                gamestate.mapon = ElevatorBackTo[gamestate.episode];    // back from secret
                        else
                        //
                        // GOING TO SECRET LEVEL
                        //
                        if (playstate == ex_secretlevel)
                                gamestate.mapon = 9;
#else

#define FROMSECRET1             3
#define FROMSECRET2             11

                        //
                        // GOING TO SECRET LEVEL
                        //
                        if (playstate == ex_secretlevel)
                                switch(gamestate.mapon)
                                {
                                 case FROMSECRET1: gamestate.mapon = 18; break;
                                 case FROMSECRET2: gamestate.mapon = 19; break;
                                }
                        else
                        //
                        // COMING BACK FROM SECRET LEVEL
                        //
                        if (gamestate.mapon == 18 || gamestate.mapon == 19)
                                switch(gamestate.mapon)
                                {
                                 case 18: gamestate.mapon = FROMSECRET1+1; break;
                                 case 19: gamestate.mapon = FROMSECRET2+1; break;
                                }
#endif
                        else
                        //
                        // GOING TO NEXT LEVEL
                        //
                                gamestate.mapon++;


                        break;

                case ex_died:
                        Died ();
                        died = true;                    // don't "get psyched!"

                        if (gamestate.lives > -1)
                                break;                          // more lives left

                        VW_FadeOut ();

                        ClearMemory ();

                        CheckHighScore (gamestate.score,gamestate.mapon+1);

                        #pragma warn -sus
                        #ifndef JAPAN
                        _fstrcpy(MainMenu[viewscores].string,STR_VS);
                        #endif
                        MainMenu[viewscores].routine = CP_ViewScores;
                        #pragma warn +sus

                        return;

                case ex_victorious:

#ifndef SPEAR
                        VW_FadeOut ();
#else
                        VL_FadeOut (0,255,0,17,17,300);
#endif
                        ClearMemory ();

                        Victory ();

                        ClearMemory ();

                        CheckHighScore (gamestate.score,gamestate.mapon+1);

                        #pragma warn -sus
                        #ifndef JAPAN
                        strcpy(MainMenu[viewscores].string,STR_VS);
                        #endif
                        MainMenu[viewscores].routine = CP_ViewScores;
                        #pragma warn +sus

                        return;

                default:
                        ClearMemory ();
                        break;
                }

        } while (1);

}

