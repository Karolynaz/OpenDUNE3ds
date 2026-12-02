/* Host ASan+UBSan tests for the 3DS tilted-tabletop & grounded stereoscopic 3D compositor.
 * Built by scripts/test_3ds.sh with -DTEST_3DS_STEREO.
 */
#define TEST_3DS_STEREO

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/gui/stereo_3ds.c"

/* Minimal host stubs for engine globals & helpers linked by stereo_3ds.c */
Tile g_map[64 * 64];
uint16 g_mapTileID[64 * 64];
uint16 g_viewportPosition = 0;
uint16 g_minimapPosition = 0;
uint16 g_selectionRectanglePosition = 0;
uint16 g_selectionType = 0;
uint16 g_selectionWidth = 1;
uint16 g_selectionHeight = 1;
int16  g_selectionState = 0;
uint16 g_veiledTileID = 0;
bool g_debugScenario = false;
GameMode g_gameMode = GM_NORMAL;
HouseType g_playerHouseID = HOUSE_ATREIDES;
Unit *g_unitSelected = NULL;
UnitInfo g_table_unitInfo[UNIT_MAX];
StructureInfo g_table_structureInfo[STRUCTURE_MAX];
const XYSize g_table_structure_layoutSize[STRUCTURE_LAYOUT_MAX] = {
	{1, 1}, {2, 1}, {1, 2}, {2, 2}, {2, 3}, {3, 2}, {3, 3}
};
const tile32 g_table_tilediff[34][8] = {{{0}}};
static uint8 *s_dummySprites[512];
static uint8 s_dummyRTBL[512];
static uint8 s_dummyRPAL[512 * 16];
static uint8 s_dummyMap[256];
uint8 **g_sprites = s_dummySprites;
uint8 *g_iconRTBL = s_dummyRTBL;
uint8 *g_iconRPAL = s_dummyRPAL;
uint8 *g_paletteMapping1 = s_dummyMap;
uint8 *g_paletteMapping2 = s_dummyMap;
UnitExt g_unitExt[UNIT_INDEX_MAX];

void *GFX_Screen_SetStereoOverride(void *buf) { return buf; }
void GFX_DrawTile(uint16 spriteID, uint16 x, uint16 y, uint8 houseID) { (void)spriteID; (void)x; (void)y; (void)houseID; }
uint16 Widget_SetCurrentWidget(uint16 index) { return index; }
uint16 Map_GetLandscapeType(uint16 packed) { (void)packed; return LST_NORMAL_SAND; }
bool Map_IsPositionInViewport(tile32 position, uint16 *retX, uint16 *retY) { (void)position; (void)retX; (void)retY; return false; }
Unit *Unit_Find(struct PoolFindStruct *find) { (void)find; return NULL; }
Unit *Unit_Get_ByPackedTile(uint16 packed) { (void)packed; return NULL; }
Structure *Structure_Get_ByPackedTile(uint16 packed) { (void)packed; return NULL; }
uint8 Unit_GetHouseID(Unit *u) { (void)u; return HOUSE_ATREIDES; }
bool Balance_IsEnabled(void) { return true; }
bool Balance_IsUnitVisibleToHouse(const Unit *u, uint8 viewerHouseID) { (void)u; (void)viewerHouseID; return true; }
bool House_AreAllied(uint8 houseID1, uint8 houseID2) { return houseID1 == houseID2; }
Explosion *Explosion_Get_ByIndex(int i) { (void)i; return NULL; }
void GUI_DrawSprite(Screen screenID, const uint8 *sprite, int16 posX, int16 posY, uint16 windowID, int flags, ...) { (void)screenID; (void)sprite; (void)posX; (void)posY; (void)windowID; (void)flags; }
void GUI_DrawWiredRectangle(uint16 left, uint16 top, uint16 right, uint16 bottom, uint8 colour) { (void)left; (void)top; (void)right; (void)bottom; (void)colour; }
void GUI_DrawLine(int16 x1, int16 y1, int16 x2, int16 y2, uint8 color) { (void)x1; (void)y1; (void)x2; (void)y2; (void)color; }
void GUI_SetClippingArea(uint16 left, uint16 top, uint16 right, uint16 bottom) { (void)left; (void)top; (void)right; (void)bottom; }
uint16 GUI_3DS_ScreenPosToTile(int16 screenX, int16 screenY) { (void)screenX; (void)screenY; return 0; }
uint8 Orientation_Orientation256ToOrientation8(uint8 orientation) { return (uint8)(orientation >> 5); }
uint8 Orientation_Orientation256ToOrientation16(uint8 orientation) { return (uint8)(orientation >> 4); }

int main(void)
{
	/* 1. Asymmetric 1-px total disparity split */
	for (int disp = -8; disp <= 12; disp++) {
		int lSub = 0, rAdd = 0;
		Stereo3DS_SplitDisparity(disp, &lSub, &rAdd);
		assert(lSub + rAdd == disp);
		assert(abs(lSub - rAdd) <= 1);
	}

	/* 2. Tilted tabletop ground disparity (y=0 -> +12, y=239 -> +2, monotonic, slider=0 -> 0) */
	assert(Stereo3DS_GroundDispAtY(0, 0.0f) == 0);
	assert(Stereo3DS_GroundDispAtY(239, 0.005f) == 0);
	assert(Stereo3DS_GroundDispAtY(0, 1.0f) == 12);
	assert(Stereo3DS_GroundDispAtY(239, 1.0f) == 2);
	int prev = 100;
	for (int y = 0; y < TOP_HEIGHT; y++) {
		int gd = Stereo3DS_GroundDispAtY(y, 1.0f);
		assert(gd <= prev);
		assert(gd >= 2 && gd <= 12);
		prev = gd;
	}
	assert(Stereo3DS_GetUnitDispAtY(120, 1.0f) == Stereo3DS_GroundDispAtY(120, 1.0f) - 1);

	/* 3. Exact 5:3 DOS-to-3DS horizontal LUT: zero gaps, zero overlaps on visible dosX=16..255 */
	{
		int wx, w;
		Stereo3DS_MapDosX(16, &wx, &w);
		assert(wx == 0 && w == 2);
		Stereo3DS_MapDosX(255, &wx, &w);
		assert(wx == 399 && w == 1);
		Stereo3DS_MapDosX(0, &wx, &w);
		assert(wx == -26 && w == 1);
		Stereo3DS_MapDosX(271, &wx, &w);
		assert(wx == 425 && w == 2);

		uint8 covered[TOP_WIDTH];
		memset(covered, 0, sizeof(covered));
		for (int dosX = 16; dosX <= 255; dosX++) {
			Stereo3DS_MapDosX(dosX, &wx, &w);
			for (int k = 0; k < w; k++) {
				assert(wx + k >= 0 && wx + k < TOP_WIDTH);
				assert(covered[wx + k] == 0);
				covered[wx + k] = 1;
			}
		}
		for (int x = 0; x < TOP_WIDTH; x++) assert(covered[x] == 1);
	}

	/* 4. Per-pixel grounded extrusion + 3:2 vertical cadence + per-row air layer */
	{
		static uint8 dosBuf[SCREEN_WIDTH * SCREEN_HEIGHT];
		static int8  dispDos[SCREEN_WIDTH * SCREEN_HEIGHT];
		static uint8 bufL[TOP_WIDTH * TOP_HEIGHT];
		static uint8 bufR[TOP_WIDTH * TOP_HEIGHT];

		/* Grounded building test at dosX = 136 (wx = 200, w = 2):
		 * Roof row dy=0 (dosY=40 -> y3ds=0,1) extruded to disp=9 (lSub=4, rAdd=5),
		 * Foundation row dy=1 (dosY=41 -> y3ds=2) matches tilted ground disp=12 (lSub=6, rAdd=6). */
		memset(dosBuf, 0, sizeof(dosBuf));
		memset(dispDos, 0, sizeof(dispDos));
		memset(bufL, 0, sizeof(bufL));
		memset(bufR, 0, sizeof(bufR));

		dosBuf[40 * SCREEN_WIDTH + 136] = 77;
		dispDos[40 * SCREEN_WIDTH + 136] = 9;
		dosBuf[41 * SCREEN_WIDTH + 136] = 88;
		dispDos[41 * SCREEN_WIDTH + 136] = 12;

		Stereo3DS_CompositePerPixelDisp(dosBuf, dispDos, bufL, bufR);

		/* Roof row at y=0,1: lSub=4 -> 196..197, rAdd=5 -> 205..206 */
		assert(bufL[0 * TOP_WIDTH + 196] == 77 && bufL[0 * TOP_WIDTH + 197] == 77);
		assert(bufL[1 * TOP_WIDTH + 196] == 77 && bufL[1 * TOP_WIDTH + 197] == 77);
		assert(bufR[0 * TOP_WIDTH + 205] == 77 && bufR[0 * TOP_WIDTH + 206] == 77);
		assert(bufR[1 * TOP_WIDTH + 205] == 77 && bufR[1 * TOP_WIDTH + 206] == 77);

		/* Foundation row at y=2: lSub=6 -> 194..195, rAdd=6 -> 206..207 (0 px gap vs ground!) */
		assert(bufL[2 * TOP_WIDTH + 194] == 88 && bufL[2 * TOP_WIDTH + 195] == 88);
		assert(bufR[2 * TOP_WIDTH + 206] == 88 && bufR[2 * TOP_WIDTH + 207] == 88);

		/* Per-row air unit layer: disp = -2 (lSub=-1 -> +1, rAdd=-1 -> -1) */
		static int8 dispPerRow[TOP_HEIGHT];
		memset(dosBuf, 0, sizeof(dosBuf));
		memset(bufL, 0, sizeof(bufL));
		memset(bufR, 0, sizeof(bufR));
		for (int y = 0; y < TOP_HEIGHT; y++) dispPerRow[y] = -2;
		dosBuf[40 * SCREEN_WIDTH + 136] = 99;
		Stereo3DS_CompositeSparseLayerPerRow(dosBuf, dispPerRow, bufL, bufR);
		assert(bufL[0 * TOP_WIDTH + 201] == 99 && bufL[0 * TOP_WIDTH + 202] == 99);
		assert(bufR[0 * TOP_WIDTH + 199] == 99 && bufR[0 * TOP_WIDTH + 200] == 99);

		/* Boundary stress test under ASan+UBSan */
		static const int edgeX[4] = {0, 16, 255, 271};
		static const int edgeY[2] = {40, 199};
		memset(dosBuf, 0, sizeof(dosBuf));
		memset(dispDos, 0, sizeof(dispDos));
		for (int i = 0; i < 4; i++) {
			for (int j = 0; j < 2; j++) {
				dosBuf[edgeY[j] * SCREEN_WIDTH + edgeX[i]] = (uint8)(10 + i);
				dispDos[edgeY[j] * SCREEN_WIDTH + edgeX[i]] = (int8)((i & 1) ? 12 : -4);
			}
		}
		Stereo3DS_CompositePerPixelDisp(dosBuf, dispDos, bufL, bufR);
		Stereo3DS_CompositeSparseLayerPerRow(dosBuf, dispPerRow, bufL, bufR);
	}

	puts("3DS tilted tabletop stereoscopic 3D checks passed");
	return 0;
}
