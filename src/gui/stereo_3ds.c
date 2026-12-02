/** @file src/gui/stereo_3ds.c Stereoscopic 3D tilted-tabletop & grounded-relief renderer for Nintendo 3DS. */

#if (defined(__3DS__) && !defined(__NDS__)) || defined(TEST_3DS_STEREO)

#include <math.h>
#include <string.h>
#include "types.h"
#include "stereo_3ds.h"
#include "gui.h"
#include "gui_3ds.h"
#include "widget.h"
#include "../gfx.h"
#include "../house.h"
#include "../map.h"
#include "../opendune.h"
#include "../explosion.h"
#include "../pool/pool.h"
#include "../pool/structure.h"
#include "../pool/unit.h"
#include "../sprites.h"
#include "../structure.h"
#include "../tile.h"
#include "../tools.h"
#include "../unit.h"
#include "../balance_3ds.h"

#define STEREO_PAD_3DS        27
#define STEREO_GROUND_W       (TOP_WIDTH + 2 * STEREO_PAD_3DS) /* 454 */
#define STEREO_OVERSCAN_DOS_W 272 /* 17 tiles * 16 px: dosX=0..271, visible dosX=16..255 */

static uint8 s_dosBuf[SCREEN_WIDTH * SCREEN_HEIGHT];
static int8  s_dispBuf[SCREEN_WIDTH * SCREEN_HEIGHT];
static uint8 s_ground454[STEREO_GROUND_W * TOP_HEIGHT];

static bool  s_lutReady = false;
static int16 s_dosXTo3dsX[STEREO_OVERSCAN_DOS_W];
static uint8 s_dosXTo3dsW[STEREO_OVERSCAN_DOS_W];

static float s_cursorDisp = 0.0f;

static inline int ClampInt(int v, int lo, int hi)
{
	return (v < lo) ? lo : ((v > hi) ? hi : v);
}

static inline float GroundDispFloatAtY(int y3ds, float slider)
{
	if (slider <= 0.01f) return 0.0f;
	y3ds = ClampInt(y3ds, 0, TOP_HEIGHT - 1);
	return slider * (12.0f - 10.0f * ((float)y3ds / 239.0f));
}

void Stereo3DS_SplitDisparity(int totalDisp, int *outLeftSub, int *outRightAdd)
{
	int rightAdd = (totalDisp >= 0) ? ((totalDisp + 1) >> 1) : (totalDisp / 2);
	int leftSub  = totalDisp - rightAdd;
	if (outLeftSub != NULL)  *outLeftSub  = leftSub;
	if (outRightAdd != NULL) *outRightAdd = rightAdd;
}

int Stereo3DS_GroundDispAtY(int y3ds, float slider)
{
	if (slider <= 0.01f) return 0;
	return (int)roundf(GroundDispFloatAtY(y3ds, slider));
}

int Stereo3DS_GetUnitDispAtY(int y3ds, float slider)
{
	if (slider <= 0.01f) return 0;
	return Stereo3DS_GroundDispAtY(y3ds, slider) - (int)roundf(slider * 1.0f);
}

void Stereo3DS_InitScaleLUT(void)
{
	if (s_lutReady) return;
	for (int dosX = 0; dosX < STEREO_OVERSCAN_DOS_W; dosX++) {
		int vx = dosX - 16;
		int shifted = vx + 18; /* Always >= 2 for dosX >= 0 */
		int q = shifted / 3;
		int r = shifted % 3;
		int wx = (q - 6) * 5 + (r == 0 ? 0 : (r == 1 ? 2 : 4));
		uint8 w = (r == 2) ? 1 : 2;
		s_dosXTo3dsX[dosX] = (int16)wx;
		s_dosXTo3dsW[dosX] = w;
	}
	s_lutReady = true;
}

void Stereo3DS_MapDosX(int dosX, int *outWx, int *outW)
{
	Stereo3DS_InitScaleLUT();
	if (dosX < 0 || dosX >= STEREO_OVERSCAN_DOS_W) {
		if (outWx != NULL) *outWx = 0;
		if (outW != NULL) *outW = 0;
		return;
	}
	if (outWx != NULL) *outWx = s_dosXTo3dsX[dosX];
	if (outW != NULL) *outW = s_dosXTo3dsW[dosX];
}

static bool Stereo_GetSpriteHousePalette(const uint8 *sprite, uint8 houseID, uint8 *paletteHouse)
{
	if (sprite == NULL) return false;
	if ((sprite[0] & 0x1) == 0) return false;

	if (houseID == 0) {
		memcpy(paletteHouse, sprite + 10, 16);
	} else {
		for (int i = 0; i < 16; i++) {
			uint8 v = sprite[10 + i];
			if (v >= 0x90 && v <= 0x98) {
				v += houseID << 4;
			}
			paletteHouse[i] = v;
		}
	}
	return true;
}

static void Stereo_UpscaleGroundTo454(const uint8 *dosBuf, uint8 *dst454)
{
	int lastSrcY = -1;
	for (int y = 0; y < TOP_HEIGHT; y++) {
		int srcY = 40 + (y * 2) / 3;
		uint8 *dstRow = dst454 + y * STEREO_GROUND_W;
		if (srcY == lastSrcY) {
			memcpy(dstRow, dstRow - STEREO_GROUND_W, STEREO_GROUND_W);
			continue;
		}
		lastSrcY = srcY;
		const uint8 *sRow = dosBuf + srcY * SCREEN_WIDTH;
		dstRow[0] = 12; /* Extra left guard pixel */
		for (int dosX = 0; dosX < STEREO_OVERSCAN_DOS_W; dosX++) {
			uint8 px = sRow[dosX];
			int gx = STEREO_PAD_3DS + s_dosXTo3dsX[dosX];
			dstRow[gx] = px;
			if (s_dosXTo3dsW[dosX] == 2) {
				dstRow[gx + 1] = px;
			}
		}
	}
}

void Stereo3DS_CompositeSparseLayerPerRow(const uint8 *dosBuf, const int8 *dispPerRowY3ds, uint8 *bufL, uint8 *bufR)
{
	Stereo3DS_InitScaleLUT();

	for (int dosY = 40; dosY < 200; dosY++) {
		int dy = dosY - 40;
		int y0 = (dy * 3 + 1) / 2;
		bool doubleRow = ((dy & 1) == 0) && (y0 + 1 < TOP_HEIGHT);

		int lSub0, rAdd0;
		int lSub1 = 0, rAdd1 = 0;
		Stereo3DS_SplitDisparity((int)dispPerRowY3ds[y0], &lSub0, &rAdd0);
		if (doubleRow) {
			Stereo3DS_SplitDisparity((int)dispPerRowY3ds[y0 + 1], &lSub1, &rAdd1);
		}

		const uint8 *sRow = dosBuf + dosY * SCREEN_WIDTH;
		const uint32 *wRow = (const uint32 *)sRow;
		uint8 *rowL0 = bufL + y0 * TOP_WIDTH;
		uint8 *rowR0 = bufR + y0 * TOP_WIDTH;
		uint8 *rowL1 = doubleRow ? (rowL0 + TOP_WIDTH) : NULL;
		uint8 *rowR1 = doubleRow ? (rowR0 + TOP_WIDTH) : NULL;

		for (int wg = 0; wg < STEREO_OVERSCAN_DOS_W / 4; wg++) {
			uint32 w32 = wRow[wg];
			if (w32 == 0) continue;

			int baseX = wg * 4;
			for (int k = 0; k < 4; k++, w32 >>= 8) {
				uint8 px = (uint8)w32;
				if (px == 0) continue;

				int dosX = baseX + k;
				int wx = s_dosXTo3dsX[dosX];
				int w  = s_dosXTo3dsW[dosX];

				int lx0 = wx - lSub0;
				if (lx0 >= 0 && lx0 < TOP_WIDTH) rowL0[lx0] = px;
				if (w == 2 && lx0 + 1 >= 0 && lx0 + 1 < TOP_WIDTH) rowL0[lx0 + 1] = px;

				int rx0 = wx + rAdd0;
				if (rx0 >= 0 && rx0 < TOP_WIDTH) rowR0[rx0] = px;
				if (w == 2 && rx0 + 1 >= 0 && rx0 + 1 < TOP_WIDTH) rowR0[rx0 + 1] = px;

				if (rowL1 != NULL) {
					int lx1 = wx - lSub1;
					if (lx1 >= 0 && lx1 < TOP_WIDTH) rowL1[lx1] = px;
					if (w == 2 && lx1 + 1 >= 0 && lx1 + 1 < TOP_WIDTH) rowL1[lx1 + 1] = px;

					int rx1 = wx + rAdd1;
					if (rx1 >= 0 && rx1 < TOP_WIDTH) rowR1[rx1] = px;
					if (w == 2 && rx1 + 1 >= 0 && rx1 + 1 < TOP_WIDTH) rowR1[rx1 + 1] = px;
				}
			}
		}
	}
}

void Stereo3DS_CompositePerPixelDisp(const uint8 *dosBuf, const int8 *dispBufDos, uint8 *bufL, uint8 *bufR)
{
	Stereo3DS_InitScaleLUT();

	for (int dosY = 40; dosY < 200; dosY++) {
		int dy = dosY - 40;
		int y0 = (dy * 3 + 1) / 2;
		bool doubleRow = ((dy & 1) == 0) && (y0 + 1 < TOP_HEIGHT);
		const uint8 *sRow = dosBuf + dosY * SCREEN_WIDTH;
		const int8  *dRow = dispBufDos + dosY * SCREEN_WIDTH;
		const uint32 *wRow = (const uint32 *)sRow;
		uint8 *rowL0 = bufL + y0 * TOP_WIDTH;
		uint8 *rowR0 = bufR + y0 * TOP_WIDTH;
		uint8 *rowL1 = doubleRow ? (rowL0 + TOP_WIDTH) : NULL;
		uint8 *rowR1 = doubleRow ? (rowR0 + TOP_WIDTH) : NULL;

		for (int wg = 0; wg < STEREO_OVERSCAN_DOS_W / 4; wg++) {
			uint32 w32 = wRow[wg];
			if (w32 == 0) continue;

			int baseX = wg * 4;
			for (int k = 0; k < 4; k++, w32 >>= 8) {
				uint8 px = (uint8)w32;
				if (px == 0) continue;

				int dosX = baseX + k;
				int wx = s_dosXTo3dsX[dosX];
				int w  = s_dosXTo3dsW[dosX];
				int lSub, rAdd;
				Stereo3DS_SplitDisparity((int)dRow[dosX], &lSub, &rAdd);

				int lx = wx - lSub;
				if (lx >= 0 && lx < TOP_WIDTH) {
					rowL0[lx] = px;
					if (rowL1) rowL1[lx] = px;
				}
				if (w == 2 && lx + 1 >= 0 && lx + 1 < TOP_WIDTH) {
					rowL0[lx + 1] = px;
					if (rowL1) rowL1[lx + 1] = px;
				}

				int rx = wx + rAdd;
				if (rx >= 0 && rx < TOP_WIDTH) {
					rowR0[rx] = px;
					if (rowR1) rowR1[rx] = px;
				}
				if (w == 2 && rx + 1 >= 0 && rx + 1 < TOP_WIDTH) {
					rowR0[rx + 1] = px;
					if (rowR1) rowR1[rx + 1] = px;
				}
			}
		}
	}
}

static void ClearDosBattleArea(uint8 fillColor)
{
	memset(s_dosBuf + 40 * SCREEN_WIDTH, fillColor, 160 * SCREEN_WIDTH);
}

static void ClearDispBattleArea(void)
{
	memset(s_dispBuf + 40 * SCREEN_WIDTH, 0, 160 * SCREEN_WIDTH);
}

static void FixupOpaqueTileZeros(uint16 left, uint16 top)
{
	for (int py = 0; py < 16; py++) {
		uint8 *row = s_dosBuf + (top + py) * SCREEN_WIDTH + left;
		for (int px = 0; px < 16; px++) {
			if (row[px] == 0) row[px] = 12;
		}
	}
}

static void FillRowDisparityTable(int8 dispPerRow[TOP_HEIGHT], float slider, float heightOffsetPx)
{
	for (int y = 0; y < TOP_HEIGHT; y++) {
		int d = Stereo3DS_GroundDispAtY(y, slider) - (int)roundf(slider * heightOffsetPx);
		if (d < -2) d = -2;
		dispPerRow[y] = (int8)d;
	}
}

int Stereo3DS_GetSmoothedCursorDisp(int16 cx, int16 cy, bool isGlassPlane, float slider)
{
	if (slider <= 0.01f) {
		s_cursorDisp = 0.0f;
		return 0;
	}

	int target = 0;
	if (!isGlassPlane && g_gameMode == GM_NORMAL) {
		int gd = Stereo3DS_GroundDispAtY(cy, slider);
		target = gd;

		/* Convert cursor to 240x160 viewport space to probe air units, ground units & structures */
		int16 vx = (cx * 240) / TOP_WIDTH;
		int16 vy = (cy * 160) / TOP_HEIGHT;

		bool overAir = false;
		PoolFindStruct find;
		find.type    = 0xFFFF;
		find.index   = 0xFFFF;
		find.houseID = HOUSE_INVALID;
		while (true) {
			Unit *u = Unit_Find(&find);
			if (u == NULL) break;
			if (u->o.index > 15 || u->o.flags.s.isNotOnMap) continue;
			uint16 pos = Tile_PackTile(u->o.position);
			if (!g_map[pos].isUnveiled && !g_debugScenario) continue;
			uint16 ux, uy;
			if (!Map_IsPositionInViewport(u->o.position, &ux, &uy)) continue;
			int dx = (int)vx - (int)(int16)ux;
			int dy = (int)vy - (int)(int16)uy;
			if (dx >= -14 && dx <= 14 && dy >= -14 && dy <= 14) {
				overAir = true;
				break;
			}
		}

		if (overAir) {
			target = gd - (int)roundf(slider * 7.0f);
			if (target < -2) target = -2;
		} else {
			uint16 packed = GUI_3DS_ScreenPosToTile(cx, cy);
			if (g_map[packed].isUnveiled || g_debugScenario) {
				if (Unit_Get_ByPackedTile(packed) != NULL ||
				    Structure_Get_ByPackedTile(packed) != NULL ||
				    Map_GetLandscapeType(packed) == LST_WALL) {
					target = gd - (int)roundf(slider * 1.0f);
				}
			}
		}
	}

	s_cursorDisp += ((float)target - s_cursorDisp) * 0.35f;
	return (int)roundf(s_cursorDisp);
}

void Stereo3DS_RenderBattlefield(uint8 *bufL, uint8 *bufR, float slider)
{
	Stereo3DS_InitScaleLUT();
	if (slider < 0.0f) slider = 0.0f;
	if (slider > 1.0f) slider = 1.0f;

	static const uint16 values_32A4[8][2] = {
		{0, 0}, {1, 0}, {2, 0}, {3, 0},
		{4, 0}, {3, 1}, {2, 1}, {1, 1}
	};
	static const uint16 values_32E4[8][2] = {
		{0, 0}, {1, 0}, {2, 0}, {1, 2},
		{0, 2}, {1, 3}, {2, 1}, {1, 1}
	};
	uint8 paletteHouse[16] = {0};

	void *prevOverride = GFX_Screen_SetStereoOverride(s_dosBuf);
	uint16 oldWidgetID = Widget_SetCurrentWidget(10); /* {0, 40, 40(=320px), 160} */

	const int vpX = (int)Tile_GetPackedX(g_viewportPosition);
	const int vpY = (int)Tile_GetPackedY(g_viewportPosition);

	/* =========================================================================
	 * PASS 0: Tilted Tabletop Ground (+1 tile horizontal overscan)
	 *         + Sandworm Ripples + Air Unit Shadows + Placement Wireframe
	 * ========================================================================= */
	uint8 hasStructTile[10][17];
	bool anyStructTiles = false;
	memset(hasStructTile, 0, sizeof(hasStructTile));
	ClearDosBattleArea(12);

	for (int ty = 0; ty < 10; ty++) {
		uint16 top = (uint16)((ty << 4) + 40);
		int mapY = vpY + ty;
		if (mapY < 0 || mapY >= 64) continue;

		for (int tx = -1; tx <= 15; tx++) {
			int mapX = vpX + tx;
			if (mapX < 0 || mapX >= 64) continue;

			uint16 curPos = Tile_PackXY((uint16)mapX, (uint16)mapY);
			Tile *t = &g_map[curPos];
			uint16 left = (uint16)((tx + 1) << 4);

			if (!g_debugScenario && g_veiledTileID == t->overlayTileID) {
				continue; /* Already filled with 12 (shroud black) */
			}

			if (t->hasStructure || Map_GetLandscapeType(curPos) == LST_WALL) {
				hasStructTile[ty][tx + 1] = 1;
				anyStructTiles = true;

				uint16 baseTile = g_mapTileID[curPos] & 0x1FF;
				if (baseTile == 0) baseTile = t->groundTileID;
				GFX_DrawTile(baseTile, left, top, t->houseID);
				if (t->overlayTileID != 0 && !g_debugScenario) {
					GFX_DrawTile(t->overlayTileID, left, top, t->houseID);
				}
			} else {
				GFX_DrawTile(t->groundTileID, left, top, t->houseID);
				if (t->overlayTileID != 0 && !g_debugScenario) {
					GFX_DrawTile(t->overlayTileID, left, top, t->houseID);
				}
			}
		}
	}

	/* Sandworm surface ripples live on the tilted desert sand */
	{
		PoolFindStruct find;
		find.type    = UNIT_SANDWORM;
		find.index   = 0xFFFF;
		find.houseID = HOUSE_INVALID;
		while (true) {
			Unit *u = Unit_Find(&find);
			if (u == NULL) break;
			if (!g_map[Tile_PackTile(u->o.position)].isUnveiled && !g_debugScenario) continue;

			uint8 *sprite = g_sprites[g_table_unitInfo[u->o.type].groundSpriteID];
			uint16 ux, uy;
			if (Map_IsPositionInViewport(u->o.position, &ux, &uy)) {
				GUI_DrawSprite(SCREEN_ACTIVE, sprite, (int16)ux + 16, (int16)uy, 10, DRAWSPRITE_FLAG_BLUR | DRAWSPRITE_FLAG_WIDGETPOS | DRAWSPRITE_FLAG_CENTER);
			}
			if (Map_IsPositionInViewport(u->targetLast, &ux, &uy)) {
				GUI_DrawSprite(SCREEN_ACTIVE, sprite, (int16)ux + 16, (int16)uy, 10, DRAWSPRITE_FLAG_BLUR | DRAWSPRITE_FLAG_WIDGETPOS | DRAWSPRITE_FLAG_CENTER);
			}
			if (Map_IsPositionInViewport(u->targetPreLast, &ux, &uy)) {
				GUI_DrawSprite(SCREEN_ACTIVE, sprite, (int16)ux + 16, (int16)uy, 10, DRAWSPRITE_FLAG_BLUR | DRAWSPRITE_FLAG_WIDGETPOS | DRAWSPRITE_FLAG_CENTER);
			}
		}
	}

	/* Air unit shadows cast flat onto the tilted desert table */
	{
		PoolFindStruct find;
		find.type    = 0xFFFF;
		find.index   = 0xFFFF;
		find.houseID = HOUSE_INVALID;
		while (true) {
			Unit *u = Unit_Find(&find);
			if (u == NULL) break;
			if (u->o.index > 15 || u->o.flags.s.isNotOnMap) continue;
			uint16 curPos = Tile_PackTile(u->o.position);
			if (!g_map[curPos].isUnveiled && !g_debugScenario) continue;

			UnitInfo *ui = &g_table_unitInfo[u->o.type];
			if (!ui->o.flags.hasShadow) continue;

			uint16 ux, uy;
			if (!Map_IsPositionInViewport(u->o.position, &ux, &uy)) continue;

			uint16 index = ui->groundSpriteID;
			uint8 orientation = u->orientation[0].current;
			uint16 spriteFlags = DRAWSPRITE_FLAG_WIDGETPOS | DRAWSPRITE_FLAG_CENTER;

			if (ui->displayMode == DISPLAYMODE_UNIT) {
				orientation = Orientation_Orientation256ToOrientation8(orientation);
				index += values_32E4[orientation][0];
				spriteFlags |= values_32E4[orientation][1];
			} else if (ui->displayMode == DISPLAYMODE_ORNITHOPTER) {
				static const uint16 values_33AE[4] = {2, 1, 0, 1};
				orientation = Orientation_Orientation256ToOrientation8(orientation);
				index += (values_32E4[orientation][0] * 3) + values_33AE[u->spriteOffset & 3];
				spriteFlags |= values_32E4[orientation][1];
			}
			if (ui->flags.hasAnimationSet && u->o.flags.s.animationFlip) index += 5;
			if (u->o.type == UNIT_CARRYALL && u->o.flags.s.inTransport) index += 3;

			GUI_DrawSprite(SCREEN_ACTIVE, g_sprites[index], (int16)ux + 17, (int16)uy + 3, 10,
			               (spriteFlags & ~DRAWSPRITE_FLAG_PAL) | DRAWSPRITE_FLAG_REMAP | DRAWSPRITE_FLAG_BLUR,
			               g_paletteMapping1, 1);
		}
	}

	/* Structure selection / placement wireframe sits on the tilted ground plane */
	if (g_unitSelected == NULL && (Structure_Get_ByPackedTile(g_selectionRectanglePosition) != NULL || g_selectionType == SELECTIONTYPE_PLACE || g_debugScenario)) {
		uint16 x1 = ((Tile_GetPackedX(g_selectionRectanglePosition) - Tile_GetPackedX(g_minimapPosition)) << 4) + 16;
		uint16 y1 = ((Tile_GetPackedY(g_selectionRectanglePosition) - Tile_GetPackedY(g_minimapPosition)) << 4) + 0x28;
		uint16 x2 = x1 + (g_selectionWidth << 4) - 1;
		uint16 y2 = y1 + (g_selectionHeight << 4) - 1;

		GUI_SetClippingArea(0, 40, STEREO_OVERSCAN_DOS_W - 1, SCREEN_HEIGHT - 1);
		GUI_DrawWiredRectangle(x1, y1, x2, y2, 0xFF);
		if (g_selectionState == 0 && g_selectionType == SELECTIONTYPE_PLACE) {
			GUI_DrawLine(x1, y1, x2, y2, 0xFF);
			GUI_DrawLine(x2, y1, x1, y2, 0xFF);
		}
		GUI_SetClippingArea(0, 0, SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1);
	}

	/* Collect ground units once; draw shimmer-only stealth units directly onto the sand */
	Unit *groundUnits[UNIT_INDEX_MAX];
	int groundUnitCount = 0;
	bool stealthOwnHalfArr[UNIT_INDEX_MAX];

	{
		PoolFindStruct find;
		find.type    = 0xFFFF;
		find.index   = 0xFFFF;
		find.houseID = HOUSE_INVALID;
		while (true) {
			Unit *u = Unit_Find(&find);
			if (u == NULL) break;
			if (u->o.index < 20 || u->o.index > 101 || u->o.flags.s.isNotOnMap) continue;
			uint16 packed = Tile_PackTile(u->o.position);
			if (!g_map[packed].isUnveiled && !g_debugScenario) continue;

			bool shimmer = false;
			bool halfTransp = false;
			if (!g_debugScenario && Balance_IsEnabled() && u->o.index < UNIT_INDEX_MAX && g_unitExt[u->o.index].isStealthed) {
				if (House_AreAllied(Unit_GetHouseID(u), g_playerHouseID)) {
					halfTransp = true;
				} else if (!Balance_IsUnitVisibleToHouse(u, g_playerHouseID)) {
					if (u->speed > 0) {
						shimmer = true;
					} else {
						continue;
					}
				}
			}

			uint16 ux, uy;
			if (!Map_IsPositionInViewport(u->o.position, &ux, &uy)) continue;

			if (shimmer) {
				const UnitInfo *ui = &g_table_unitInfo[u->o.type];
				int16 gx = (int16)ux + 16 + g_table_tilediff[0][u->wobbleIndex].x;
				int16 gy = (int16)uy + g_table_tilediff[0][u->wobbleIndex].y;
				uint8 orient = Orientation_Orientation256ToOrientation8(u->orientation[0].current);
				static const uint16 values_32C4[8][2] = {
					{0, 0}, {1, 0}, {1, 0}, {1, 0},
					{2, 0}, {1, 1}, {1, 1}, {1, 1}
				};
				uint16 index = ui->groundSpriteID;
				uint16 spriteFlags = DRAWSPRITE_FLAG_BLUR | DRAWSPRITE_FLAG_WIDGETPOS | DRAWSPRITE_FLAG_CENTER;
				if (ui->displayMode == DISPLAYMODE_INFANTRY_3_FRAMES) {
					static const uint16 values_334A[4] = {0, 1, 0, 2};
					index += values_32C4[orient][0] * 3 + values_334A[u->spriteOffset & 3];
					spriteFlags |= values_32C4[orient][1];
				} else if (ui->displayMode == DISPLAYMODE_INFANTRY_4_FRAMES) {
					index += values_32C4[orient][0] * 4 + (u->spriteOffset & 3);
					spriteFlags |= values_32C4[orient][1];
				} else if (ui->displayMode == DISPLAYMODE_UNIT || ui->displayMode == DISPLAYMODE_ROCKET) {
					index += values_32A4[orient][0];
					spriteFlags |= values_32A4[orient][1];
				}
				GUI_DrawSprite(SCREEN_ACTIVE, g_sprites[index], gx, gy, 10, spriteFlags, g_paletteMapping2, 1);
				continue;
			}

			stealthOwnHalfArr[groundUnitCount] = halfTransp;
			groundUnits[groundUnitCount++] = u;
		}
	}

	/* Sonic blast & other blurTile air projectiles need ground pixels to refract */
	{
		PoolFindStruct find;
		find.type    = 0xFFFF;
		find.index   = 0xFFFF;
		find.houseID = HOUSE_INVALID;
		while (true) {
			Unit *u = Unit_Find(&find);
			if (u == NULL) break;
			if (u->o.index > 15 || u->o.flags.s.isNotOnMap) continue;
			UnitInfo *ui = &g_table_unitInfo[u->o.type];
			if (!ui->o.flags.blurTile) continue;
			uint16 curPos = Tile_PackTile(u->o.position);
			if (!g_map[curPos].isUnveiled && !g_debugScenario) continue;
			uint16 ux, uy;
			if (!Map_IsPositionInViewport(u->o.position, &ux, &uy)) continue;
			GUI_DrawSprite(SCREEN_ACTIVE, g_sprites[ui->groundSpriteID], (int16)ux + 16, (int16)uy, 10,
			               DRAWSPRITE_FLAG_BLUR | DRAWSPRITE_FLAG_WIDGETPOS | DRAWSPRITE_FLAG_CENTER);
		}
	}

	/* Upscale ground once and slice with per-scanline tilted disparity */
	Stereo_UpscaleGroundTo454(s_dosBuf, s_ground454);
	for (int y = 0; y < TOP_HEIGHT; y++) {
		const uint8 *gRow = s_ground454 + y * STEREO_GROUND_W;
		int gd = Stereo3DS_GroundDispAtY(y, slider);
		int lSub, rAdd;
		Stereo3DS_SplitDisparity(gd, &lSub, &rAdd);
		memcpy(bufL + y * TOP_WIDTH, gRow + STEREO_PAD_3DS + lSub, TOP_WIDTH);
		memcpy(bufR + y * TOP_WIDTH, gRow + STEREO_PAD_3DS - rAdd, TOP_WIDTH);
	}

	/* =========================================================================
	 * PASS 1: Grounded Vertically-Extruded Structures & Walls (zero floating gap)
	 * ========================================================================= */
	if (anyStructTiles) {
		ClearDosBattleArea(0);
		ClearDispBattleArea();

		for (int ty = 0; ty < 10; ty++) {
			uint16 top = (uint16)((ty << 4) + 40);
			int mapY = vpY + ty;
			if (mapY < 0 || mapY >= 64) continue;

			for (int tx = -1; tx <= 15; tx++) {
				if (!hasStructTile[ty][tx + 1]) continue;
				int mapX = vpX + tx;
				if (mapX < 0 || mapX >= 64) continue;

				uint16 curPos = Tile_PackXY((uint16)mapX, (uint16)mapY);
				Tile *t = &g_map[curPos];
				uint16 left = (uint16)((tx + 1) << 4);

				GFX_DrawTile(t->groundTileID, left, top, t->houseID);
				const uint8 *iconPal = g_iconRPAL + (g_iconRTBL[t->groundTileID] << 4);
				if (iconPal[0] != 0) {
					FixupOpaqueTileZeros(left, top);
				}
				if (t->overlayTileID != 0 && !g_debugScenario) {
					GFX_DrawTile(t->overlayTileID, left, top, t->houseID);
				}

				int structTopMapY = mapY;
				int structH = 1;
				Structure *s = Structure_Get_ByPackedTile(curPos);
				if (s != NULL && s->o.type < STRUCTURE_MAX) {
					structTopMapY = (int)Tile_GetPackedY(Tile_PackTile(s->o.position));
					structH = ClampInt((int)g_table_structure_layoutSize[g_table_structureInfo[s->o.type].layout].height, 1, 3);
				}

				int baseY3ds = (structTopMapY + structH - vpY) * 24 - 1;
				int topY3ds  = (structTopMapY - vpY) * 24;
				int span = baseY3ds - topY3ds;
				if (span < 1) span = 1;
				float baseGroundDisp = GroundDispFloatAtY(baseY3ds, slider);

				for (int py = 0; py < 16; py++) {
					int dosY = (int)top + py;
					int y3ds = ((dosY - 40) * 3 + 1) / 2;
					float hFrac = (float)(baseY3ds - y3ds) / (float)span;
					if (hFrac < 0.0f) hFrac = 0.0f;
					if (hFrac > 1.0f) hFrac = 1.0f;
					int8 idisp = (int8)roundf(baseGroundDisp - slider * (0.5f * (float)structH) * hFrac);
					memset(s_dispBuf + dosY * SCREEN_WIDTH + left, idisp, 16);
				}
			}
		}

		Stereo3DS_CompositePerPixelDisp(s_dosBuf, s_dispBuf, bufL, bufR);
	}

	/* =========================================================================
	 * PASS 2: Grounded Ground Unit Bodies & Harvester Dust (treads locked to sand)
	 * ========================================================================= */
	bool anyTurret = false;
	bool anySmoke  = false;
	if (groundUnitCount > 0) {
		ClearDosBattleArea(0);
		ClearDispBattleArea();

		for (int i = 0; i < groundUnitCount; i++) {
			Unit *u = groundUnits[i];
			UnitInfo *ui = &g_table_unitInfo[u->o.type];
			uint16 packed = Tile_PackTile(u->o.position);
			uint16 ux, uy;
			if (!Map_IsPositionInViewport(u->o.position, &ux, &uy)) continue;

			int16 x = (int16)ux + 16 + g_table_tilediff[0][u->wobbleIndex].x;
			int16 y = (int16)uy + g_table_tilediff[0][u->wobbleIndex].y;
			uint8 orientation = Orientation_Orientation256ToOrientation8(u->orientation[0].current);
			uint16 index;
			uint16 spriteFlags = 0;

			if (u->spriteOffset >= 0 || ui->destroyedSpriteID == 0) {
				static const uint16 values_32C4[8][2] = {
					{0, 0}, {1, 0}, {1, 0}, {1, 0},
					{2, 0}, {1, 1}, {1, 1}, {1, 1}
				};
				index = ui->groundSpriteID;
				switch (ui->displayMode) {
					case DISPLAYMODE_UNIT:
					case DISPLAYMODE_ROCKET:
						if (ui->movementType == MOVEMENT_SLITHER) break;
						index += values_32A4[orientation][0];
						spriteFlags = values_32A4[orientation][1];
						break;
					case DISPLAYMODE_INFANTRY_3_FRAMES: {
						static const uint16 values_334A[4] = {0, 1, 0, 2};
						index += values_32C4[orientation][0] * 3 + values_334A[u->spriteOffset & 3];
						spriteFlags = values_32C4[orientation][1];
					} break;
					case DISPLAYMODE_INFANTRY_4_FRAMES:
						index += values_32C4[orientation][0] * 4 + (u->spriteOffset & 3);
						spriteFlags = values_32C4[orientation][1];
						break;
					default:
						spriteFlags = 0;
						break;
				}
			} else {
				index = ui->destroyedSpriteID - u->spriteOffset - 1;
				spriteFlags = 0;
			}

			if (u->o.type != UNIT_SANDWORM && u->o.flags.s.isHighlighted) spriteFlags |= DRAWSPRITE_FLAG_REMAP;
			if (stealthOwnHalfArr[i]) spriteFlags |= DRAWSPRITE_FLAG_HALFTRANSP;
			spriteFlags |= DRAWSPRITE_FLAG_WIDGETPOS | DRAWSPRITE_FLAG_CENTER;

			if (Stereo_GetSpriteHousePalette(g_sprites[index], (u->deviated != 0) ? u->deviatedHouse : Unit_GetHouseID(u), paletteHouse)) {
				if (u->o.index < UNIT_INDEX_MAX && g_unitExt[u->o.index].isFremen) {
					static const uint8 fremenDark[9] = { 12, 13, 13, 14, 14, 197, 198, 198, 12 };
					const uint8 *spr = g_sprites[index];
					if (spr != NULL && (spr[0] & 0x1) != 0) {
						for (int pi = 0; pi < 16; pi++) {
							uint8 orig = spr[10 + pi];
							if (orig >= 0x90 && orig <= 0x98) {
								paletteHouse[pi] = fremenDark[orig - 0x90];
							}
						}
					}
				}
				spriteFlags |= DRAWSPRITE_FLAG_PAL;
				GUI_DrawSprite(SCREEN_ACTIVE, g_sprites[index], x, y, 10, spriteFlags, paletteHouse, g_paletteMapping2, 1);
			} else {
				GUI_DrawSprite(SCREEN_ACTIVE, g_sprites[index], x, y, 10, spriteFlags, g_paletteMapping2, 1);
			}

			if (u->o.type == UNIT_HARVESTER && u->actionID == ACTION_HARVEST && u->spriteOffset >= 0) {
				uint16 type = Map_GetLandscapeType(packed);
				if (type == LST_SPICE || type == LST_THICK_SPICE) {
					static const int16 values_334E[8][2] = {
						{0, 7},  {-7,  6}, {-14, 1}, {-9, -6},
						{0, -9}, { 9, -6}, { 14, 1}, { 7,  6}
					};
					GUI_DrawSprite(SCREEN_ACTIVE,
					               g_sprites[(u->spriteOffset % 3) + 0xDF + (values_32A4[orientation][0] * 3)],
					               x + values_334E[orientation][0], y + values_334E[orientation][1],
					               10, values_32A4[orientation][1] | DRAWSPRITE_FLAG_WIDGETPOS | DRAWSPRITE_FLAG_CENTER);
				}
			}

			/* Anchor unit treads/feet to the tilted sand at bottom (+8 DOS px), rising 1.2 px up hull */
			int baseY3ds = ClampInt(((int)y + 8) * 3 / 2, 0, TOP_HEIGHT - 1);
			float baseGroundDisp = GroundDispFloatAtY(baseY3ds, slider);
			int yMin = ClampInt(40 + (int)y - 12, 40, 199);
			int yMax = ClampInt(40 + (int)y + 11, 40, 199);
			int xMin = ClampInt((int)x - 12, 0, STEREO_OVERSCAN_DOS_W - 1);
			int xMax = ClampInt((int)x + 11, 0, STEREO_OVERSCAN_DOS_W - 1);
			int spanX = xMax - xMin + 1;
			if (spanX > 0) {
				for (int ry = yMin; ry <= yMax; ry++) {
					int y3ds = ((ry - 40) * 3 + 1) / 2;
					float hFrac = (float)(baseY3ds - y3ds) / 20.0f;
					if (hFrac < 0.0f) hFrac = 0.0f;
					if (hFrac > 1.0f) hFrac = 1.0f;
					int8 uDisp = (int8)roundf(baseGroundDisp - slider * 1.2f * hFrac);
					memset(s_dispBuf + ry * SCREEN_WIDTH + xMin, uDisp, (size_t)spanX);
				}
			}

			if (u->spriteOffset >= 0 && ui->turretSpriteID != 0xFFFF) anyTurret = true;
			if (u->o.flags.s.isSmoking) anySmoke = true;
		}

		Stereo3DS_CompositePerPixelDisp(s_dosBuf, s_dispBuf, bufL, bufR);
	}

	/* =========================================================================
	 * PASS 3A: Tank Turrets (-2 px above tilted ground)
	 * ========================================================================= */
	if (anyTurret) {
		int8 dispPerRow[TOP_HEIGHT];
		FillRowDisparityTable(dispPerRow, slider, 2.0f);
		ClearDosBattleArea(0);

		for (int i = 0; i < groundUnitCount; i++) {
			Unit *u = groundUnits[i];
			UnitInfo *ui = &g_table_unitInfo[u->o.type];
			if (u->spriteOffset < 0 || ui->turretSpriteID == 0xFFFF) continue;

			uint16 ux, uy;
			if (!Map_IsPositionInViewport(u->o.position, &ux, &uy)) continue;

			int16 x = (int16)ux + 16 + g_table_tilediff[0][u->wobbleIndex].x;
			int16 y = (int16)uy + g_table_tilediff[0][u->wobbleIndex].y;
			int16 offsetX = 0, offsetY = 0;
			uint16 spriteID = ui->turretSpriteID;
			uint8 orientation = Orientation_Orientation256ToOrientation8(u->orientation[ui->o.flags.hasTurret ? 1 : 0].current);

			switch (ui->turretSpriteID) {
				case 0x8D: offsetY = -2; break;
				case 0x92: offsetY = -3; break;
				case 0x7E: {
					static const int16 values_336E[8][2] = {
						{ 0, -5}, { 0, -5}, { 2, -3}, { 2, -1},
						{-1, -3}, {-2, -1}, {-2, -3}, {-1, -5}
					};
					offsetX = values_336E[orientation][0];
					offsetY = values_336E[orientation][1];
				} break;
				case 0x88: {
					static const int16 values_338E[8][2] = {
						{ 0, -4}, {-1, -3}, { 2, -4}, {0, -3},
						{-1, -3}, { 0, -3}, {-2, -4}, {1, -3}
					};
					offsetX = values_338E[orientation][0];
					offsetY = values_338E[orientation][1];
				} break;
				default: break;
			}
			spriteID += values_32A4[orientation][0];

			if (Stereo_GetSpriteHousePalette(g_sprites[spriteID], Unit_GetHouseID(u), paletteHouse)) {
				GUI_DrawSprite(SCREEN_ACTIVE, g_sprites[spriteID], x + offsetX, y + offsetY,
				               10, values_32A4[orientation][1] | DRAWSPRITE_FLAG_WIDGETPOS | DRAWSPRITE_FLAG_CENTER | DRAWSPRITE_FLAG_PAL, paletteHouse);
			} else {
				GUI_DrawSprite(SCREEN_ACTIVE, g_sprites[spriteID], x + offsetX, y + offsetY,
				               10, values_32A4[orientation][1] | DRAWSPRITE_FLAG_WIDGETPOS | DRAWSPRITE_FLAG_CENTER);
			}
		}

		Stereo3DS_CompositeSparseLayerPerRow(s_dosBuf, dispPerRow, bufL, bufR);
	}

	/* =========================================================================
	 * PASS 3B: Rising Vehicle Smoke (-3.5 px above tilted ground)
	 * ========================================================================= */
	if (anySmoke) {
		int8 dispPerRow[TOP_HEIGHT];
		FillRowDisparityTable(dispPerRow, slider, 3.5f);
		ClearDosBattleArea(0);

		for (int i = 0; i < groundUnitCount; i++) {
			Unit *u = groundUnits[i];
			if (!u->o.flags.s.isSmoking) continue;
			uint16 ux, uy;
			if (!Map_IsPositionInViewport(u->o.position, &ux, &uy)) continue;

			int16 x = (int16)ux + 16 + g_table_tilediff[0][u->wobbleIndex].x;
			int16 y = (int16)uy + g_table_tilediff[0][u->wobbleIndex].y;
			uint16 spriteID = 180 + (u->spriteOffset & 3);
			if (spriteID == 183) spriteID = 181;
			GUI_DrawSprite(SCREEN_ACTIVE, g_sprites[spriteID], x, y - 14, 10, DRAWSPRITE_FLAG_WIDGETPOS | DRAWSPRITE_FLAG_CENTER);
		}

		Stereo3DS_CompositeSparseLayerPerRow(s_dosBuf, dispPerRow, bufL, bufR);
	}

	/* =========================================================================
	 * PASS 4: Explosions & Fireballs (-4.0 px above tilted ground)
	 * ========================================================================= */
	{
		bool anyExplosions = false;
		for (int i = 0; i < EXPLOSION_MAX; i++) {
			Explosion *e = Explosion_Get_ByIndex(i);
			if (e->commands == NULL || e->spriteID == 0) continue;
			uint16 curPos = Tile_PackTile(e->position);
			if (!g_map[curPos].isUnveiled && !g_debugScenario) continue;
			uint16 ex, ey;
			if (!Map_IsPositionInViewport(e->position, &ex, &ey)) continue;

			if (!anyExplosions) {
				ClearDosBattleArea(0);
				anyExplosions = true;
			}
			GUI_DrawSprite(SCREEN_ACTIVE, g_sprites[e->spriteID], (int16)ex + 16, (int16)ey, 10, DRAWSPRITE_FLAG_WIDGETPOS | DRAWSPRITE_FLAG_CENTER);
		}
		if (anyExplosions) {
			int8 dispPerRow[TOP_HEIGHT];
			FillRowDisparityTable(dispPerRow, slider, 4.0f);
			Stereo3DS_CompositeSparseLayerPerRow(s_dosBuf, dispPerRow, bufL, bufR);
		}
	}

	/* =========================================================================
	 * PASS 5: High-Flying Air Units & Rockets (-7.5 px above tilted ground!)
	 * ========================================================================= */
	{
		bool anyAir = false;
		PoolFindStruct find;
		find.type    = 0xFFFF;
		find.index   = 0xFFFF;
		find.houseID = HOUSE_INVALID;

		while (true) {
			Unit *u = Unit_Find(&find);
			if (u == NULL) break;
			if (u->o.index > 15 || u->o.flags.s.isNotOnMap) continue;
			uint16 curPos = Tile_PackTile(u->o.position);
			if (!g_map[curPos].isUnveiled && !g_debugScenario) continue;

			UnitInfo *ui = &g_table_unitInfo[u->o.type];
			if (ui->o.flags.blurTile) continue; /* Already drawn on Ground Layer 0 */

			uint16 ux, uy;
			if (!Map_IsPositionInViewport(u->o.position, &ux, &uy)) continue;

			if (!anyAir) {
				ClearDosBattleArea(0);
				anyAir = true;
			}

			uint16 index = ui->groundSpriteID;
			uint8 orientation = u->orientation[0].current;
			uint16 spriteFlags = DRAWSPRITE_FLAG_WIDGETPOS | DRAWSPRITE_FLAG_CENTER;

			switch (ui->displayMode) {
				case DISPLAYMODE_SINGLE_FRAME:
					if (u->o.flags.s.bulletIsBig) index++;
					break;
				case DISPLAYMODE_UNIT:
					orientation = Orientation_Orientation256ToOrientation8(orientation);
					index += values_32E4[orientation][0];
					spriteFlags |= values_32E4[orientation][1];
					break;
				case DISPLAYMODE_ROCKET: {
					static const uint16 values_3304[16][2] = {
						{0, 0}, {1, 0}, {2, 0}, {3, 0},
						{4, 0}, {3, 2}, {2, 2}, {1, 2},
						{0, 2}, {3, 3}, {2, 3}, {3, 3},
						{4, 1}, {3, 1}, {2, 1}, {1, 1}
					};
					orientation = Orientation_Orientation256ToOrientation16(orientation);
					index += values_3304[orientation][0];
					spriteFlags |= values_3304[orientation][1];
				} break;
				case DISPLAYMODE_ORNITHOPTER: {
					static const uint16 values_33AE[4] = {2, 1, 0, 1};
					orientation = Orientation_Orientation256ToOrientation8(orientation);
					index += (values_32E4[orientation][0] * 3) + values_33AE[u->spriteOffset & 3];
					spriteFlags |= values_32E4[orientation][1];
				} break;
				default:
					spriteFlags = 0;
					break;
			}

			if (ui->flags.hasAnimationSet && u->o.flags.s.animationFlip) index += 5;
			if (u->o.type == UNIT_CARRYALL && u->o.flags.s.inTransport) index += 3;

			uint8 *sprite = g_sprites[index];
			if (Stereo_GetSpriteHousePalette(sprite, Unit_GetHouseID(u), paletteHouse)) {
				GUI_DrawSprite(SCREEN_ACTIVE, sprite, (int16)ux + 16, (int16)uy, 10, spriteFlags | DRAWSPRITE_FLAG_PAL, paletteHouse);
			} else {
				GUI_DrawSprite(SCREEN_ACTIVE, sprite, (int16)ux + 16, (int16)uy, 10, spriteFlags);
			}
		}

		if (anyAir) {
			int8 dispPerRow[TOP_HEIGHT];
			FillRowDisparityTable(dispPerRow, slider, 7.5f);
			Stereo3DS_CompositeSparseLayerPerRow(s_dosBuf, dispPerRow, bufL, bufR);
		}
	}

	Widget_SetCurrentWidget(oldWidgetID);
	GFX_Screen_SetStereoOverride(prevOverride);
}

#endif /* (__3DS__ && !__NDS__) || TEST_3DS_STEREO */
