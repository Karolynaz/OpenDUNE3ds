/* Unit tests for Phases 1-4 balance, superweapons, stealth, wall drag, and D3DS save/load. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "types.h"
#include "config.h"
#include "balance_3ds.h"
#include "opendune.h"
#include "scenario.h"
#include "map.h"
#include "tile.h"
#include "tools.h"
#include "timer.h"
#include "sprites.h"
#include "explosion.h"
#include "audio/sound.h"
#include "pool/pool.h"
#include "pool/unit.h"
#include "pool/structure.h"
#include "pool/house.h"
#include "unit_3ds.h"
#include "gui/gui_3ds.h"

#include "../src/table/unitinfo.c"
#include "../src/table/structureinfo.c"
#include "../src/table/houseinfo.c"

/* Minimal world harness */
GameCfg g_gameConfig = { .music = 1, .sounds = 1, .gameSpeed = 4, .hints = 1, .cursorSpeed = 2, .scrollSpeed = 2, .enhancedBalance = 1 };
Tile g_map[64 * 64];
const MapInfo g_mapInfos[3] = {{1, 1, 62, 62}, {16, 16, 32, 32}, {21, 21, 21, 21}};
Scenario g_scenario;
uint16 g_campaignID = 4;
bool g_debugScenario = false;
volatile uint32 g_timerGame = 100;
uint16 g_bloomTileID = 208;
HouseType g_playerHouseID = HOUSE_ATREIDES;
House *g_playerHouse = NULL;
Unit *g_unitSelected = NULL;
Unit *g_selectedUnits[MAX_SELECTED_UNITS];
uint16 g_selectedUnitsCount = 0;

static House s_houses[HOUSE_MAX];
static Unit s_units[UNIT_INDEX_MAX];
static Structure s_structs[STRUCTURE_INDEX_MAX_HARD];
static int s_toastCount = 0;
static int s_carryallCalls = 0;
static int s_radarUpdates = 0;
static int s_unitRemoves = 0;

bool GUI_3DS_IsLithuanian(void) { return false; }
void GUI_3DS_ShowTopToast(const char *text, uint32 dur) { (void)text; (void)dur; s_toastCount++; }
void GUI_DisplayText(const char *str, int importance, ...) { (void)str; (void)importance; s_toastCount++; }
void Explosion_Start(uint16 type, tile32 pos) { (void)type; (void)pos; }
void Voice_PlayAtTile(int16 id, tile32 pos) { (void)id; (void)pos; }
void Voice_Play(int16 id) { (void)id; }
void Sound_Output_Feedback(uint16 id) { (void)id; }
void Map_Update(uint16 p, uint16 t, bool ign) { (void)p; (void)t; (void)ign; }
void Map_UpdateMinimapPosition(uint16 p, bool f) { (void)p; (void)f; }
bool Map_IsValidPosition(uint16 p) { int x = Tile_GetPackedX(p), y = Tile_GetPackedY(p); return x >= 1 && x < 63 && y >= 1 && y < 63; }
bool Map_IsPositionUnveiled(uint16 p) { return g_map[p].isUnveiled; }
uint16 Map_GetLandscapeType(uint16 p) {
	if (g_map[p].groundTileID == LST_ENTIRELY_ROCK) return LST_ENTIRELY_ROCK;
	return LST_NORMAL_SAND;
}
void Tile_RemoveFogInRadius(tile32 pos, uint16 r) { (void)pos; (void)r; }
tile32 Tile_UnpackTile(uint16 p) { tile32 t = { (uint16)((p & 0x3F) << 8), (uint16)(((p >> 6) & 0x3F) << 8) }; return t; }
tile32 Tile_Center(tile32 t) { t.x = (t.x & 0xFF00) | 0x80; t.y = (t.y & 0xFF00) | 0x80; return t; }
uint16 Tile_GetDistancePacked(uint16 a, uint16 b) {
	int dx = abs((int)Tile_GetPackedX(a) - (int)Tile_GetPackedX(b));
	int dy = abs((int)Tile_GetPackedY(a) - (int)Tile_GetPackedY(b));
	return (uint16)((dx > dy) ? (dx + dy / 2) : (dy + dx / 2));
}
uint16 Tile_GetDistance(tile32 a, tile32 b) {
	int dx = abs((int)a.x - (int)b.x);
	int dy = abs((int)a.y - (int)b.y);
	return (uint16)((dx > dy) ? (dx + dy / 2) : (dy + dx / 2));
}
uint8 Tools_Random_256(void) { return 7; }
IndexType Tools_Index_GetType(uint16 enc) { return (IndexType)(enc >> 14); }
uint16 Tools_Index_Decode(uint16 enc) { return enc & 0x3FFF; }
uint16 Tools_Index_Encode(uint16 idx, IndexType t) { return (uint16)(((uint16)t << 14) | (idx & 0x3FFF)); }
Unit *Tools_Index_GetUnit(uint16 enc) {
	if (Tools_Index_GetType(enc) != IT_UNIT) return NULL;
	uint16 idx = Tools_Index_Decode(enc);
	return (idx < UNIT_INDEX_MAX && s_units[idx].o.flags.s.allocated) ? &s_units[idx] : NULL;
}
Structure *Tools_Index_GetStructure(uint16 enc) {
	if (Tools_Index_GetType(enc) != IT_STRUCTURE) return NULL;
	uint16 idx = Tools_Index_Decode(enc);
	return (idx < STRUCTURE_INDEX_MAX_HARD && s_structs[idx].o.flags.s.allocated) ? &s_structs[idx] : NULL;
}
tile32 Tools_Index_GetTile(uint16 enc) {
	if (Tools_Index_GetType(enc) == IT_UNIT) {
		Unit *u = Tools_Index_GetUnit(enc);
		if (u) return u->o.position;
	}
	return Tile_UnpackTile(Tools_Index_Decode(enc));
}
House *House_Get_ByIndex(uint8 idx) { return (idx < HOUSE_MAX) ? &s_houses[idx] : NULL; }
bool House_AreAllied(uint8 a, uint8 b) { return a == b; }
bool House_UpdateRadarState(House *h) { (void)h; s_radarUpdates++; return false; }
uint8 Unit_GetHouseID(Unit *u) { return u->deviated ? u->deviatedHouse : u->o.houseID; }
void Unit_SetAction(Unit *u, ActionType a) { u->actionID = a; }
void Unit_SetDestination(Unit *u, uint16 d) { u->targetMove = d; }
void Unit_UpdateMap(uint16 type, Unit *u) { (void)type; (void)u; }
bool Unit_SetPosition(Unit *u, tile32 pos) { u->o.position = pos; return true; }
void Unit_Remove(Unit *u) { if (u) { u->o.flags.s.allocated = false; s_unitRemoves++; } }
bool Unit_Damage(Unit *u, uint16 dmg, uint16 r) {
	(void)r;
	if (!u || !u->o.flags.s.allocated) return false;
	if (u->o.hitpoints <= dmg) { u->o.hitpoints = 0; u->o.flags.s.allocated = false; return true; }
	u->o.hitpoints -= dmg;
	return false;
}
bool Structure_Damage(Structure *s, uint16 dmg, uint16 r) {
	(void)r;
	if (!s || !s->o.flags.s.allocated) return false;
	if (s->o.hitpoints <= dmg) { s->o.hitpoints = 0; s->o.flags.s.allocated = false; return true; }
	s->o.hitpoints -= dmg;
	return false;
}
uint16 Structure_FindFreePosition(Structure *s, bool check) { (void)check; return Tile_PackTile(s->o.position) + 1; }
Unit *Unit_Create(uint16 index, uint8 typeID, uint8 houseID, tile32 position, int8 orientation) {
	(void)orientation;
	uint16 idx = (index == UNIT_INDEX_INVALID) ? 22 : index;
	while (idx < UNIT_INDEX_MAX && s_units[idx].o.flags.s.allocated) idx++;
	if (idx >= UNIT_INDEX_MAX) return NULL;
	Unit *u = &s_units[idx];
	memset(u, 0, sizeof(*u));
	u->o.index = idx; u->o.type = typeID; u->o.houseID = houseID;
	u->o.position = position; u->o.flags.s.used = true; u->o.flags.s.allocated = true;
	u->o.linkedID = 0xFF;
	u->o.hitpoints = Balance_GetUnitMaxHPForHouse(typeID, houseID);
	Balance_ResetUnit(idx, typeID);
	return u;
}
Unit *Unit_Get_ByIndex(uint16 index) { return (index < UNIT_INDEX_MAX) ? &s_units[index] : NULL; }
Unit *Unit_CallUnitByType(UnitType t, uint8 h, uint16 target, bool create) {
	(void)t; (void)h; (void)target; (void)create;
	s_carryallCalls++;
	return &s_units[0];
}
Unit *Unit_Find(PoolFindStruct *find) {
	uint16 i = (find->index == 0xFFFF) ? 0 : find->index + 1;
	for (; i < UNIT_INDEX_MAX; i++) {
		Unit *u = &s_units[i];
		if (!u->o.flags.s.allocated || u->o.flags.s.isNotOnMap) continue;
		if (find->houseID != HOUSE_INVALID && find->houseID != Unit_GetHouseID(u)) continue;
		if (find->type != 0xFFFF && find->type != u->o.type) continue;
		find->index = i;
		return u;
	}
	return NULL;
}
Structure *Structure_Find(PoolFindStruct *find) {
	uint16 i = (find->index == 0xFFFF) ? 0 : find->index + 1;
	for (; i < STRUCTURE_INDEX_MAX_HARD; i++) {
		Structure *s = &s_structs[i];
		if (!s->o.flags.s.allocated) continue;
		if (find->houseID != HOUSE_INVALID && find->houseID != s->o.houseID) continue;
		if (find->type != 0xFFFF && find->type != s->o.type) continue;
		find->index = i;
		return s;
	}
	return NULL;
}

#include "../src/balance_3ds.c"

static void ResetWorld(void)
{
	memset(g_map, 0, sizeof(g_map));
	memset(s_houses, 0, sizeof(s_houses));
	memset(s_units, 0, sizeof(s_units));
	memset(s_structs, 0, sizeof(s_structs));
	for (int i = 0; i < HOUSE_MAX; i++) {
		s_houses[i].index = (uint8)i;
		s_houses[i].flags.used = true;
		s_houses[i].starportLinkedID = 0xFFFF;
	}
	for (int i = 0; i < STRUCTURE_INDEX_MAX_HARD; i++) s_structs[i].o.linkedID = 0xFF;
	s_houses[HOUSE_ATREIDES].flags.human = true;
	g_playerHouseID = HOUSE_ATREIDES;
	g_playerHouse = &s_houses[HOUSE_ATREIDES];
	g_unitSelected = NULL;
	g_selectedUnitsCount = 0;
	s_toastCount = s_carryallCalls = s_radarUpdates = s_unitRemoves = 0;
	g_timerGame = 100;
	Balance_Init();
}

int main(void)
{
	/* 1. Table balance & Classic/Enhanced toggle checks */
	g_gameConfig.enhancedBalance = 1;
	Balance_ApplyTables(true);
	assert(g_table_structureInfo[STRUCTURE_SILO].creditsStorage == 2000);
	assert(g_table_structureInfo[STRUCTURE_WALL].o.hitpoints == 150);
	assert(g_table_structureInfo[STRUCTURE_TURRET].o.buildCredits == 100);
	assert(Balance_GetSpecialCountDown(HOUSE_HARKONNEN) == 780);
	assert(Balance_GetSpecialCountDown(HOUSE_HARKONNEN) > Balance_GetSpecialCountDown(HOUSE_ATREIDES));
	assert(Balance_GetStarportDeliveryTime(HOUSE_ATREIDES) == 20);
	assert(g_table_unitInfo[UNIT_MCV].o.buildCredits == 550);
	assert(g_table_unitInfo[UNIT_INFANTRY].movingSpeedFactor == 15);
	assert(g_table_unitInfo[UNIT_TROOPERS].movingSpeedFactor == 12);
	assert(g_table_unitInfo[UNIT_TROOPERS].damage == 8);
	assert(g_table_unitInfo[UNIT_TANK].damage == 30);
	assert(g_table_unitInfo[UNIT_TANK].movingSpeedFactor == 28);
	assert(g_table_unitInfo[UNIT_SIEGE_TANK].fireDistance == 6);
	assert(g_table_unitInfo[UNIT_SIEGE_TANK].fireDelay == 105);
	assert(g_table_unitInfo[UNIT_SONIC_TANK].o.hitpoints == 140);
	assert(g_table_unitInfo[UNIT_DEVIATOR].o.buildCredits == 550);
	assert(g_table_unitInfo[UNIT_DEVASTATOR].movingSpeedFactor == 17);
	assert(g_table_unitInfo[UNIT_ORNITHOPTER].movingSpeedFactor == 200);

	/* Classic mode restores original values */
	g_gameConfig.enhancedBalance = 0;
	Balance_ApplyTables(false);
	assert(g_table_structureInfo[STRUCTURE_SILO].creditsStorage == 1000);
	assert(g_table_structureInfo[STRUCTURE_WALL].o.hitpoints == 50);
	assert(Balance_GetSpecialCountDown(HOUSE_HARKONNEN) == 600);
	assert(Balance_GetStarportDeliveryTime(HOUSE_ATREIDES) == 10);
	assert(g_table_unitInfo[UNIT_MCV].o.buildCredits == 900);
	assert(g_table_unitInfo[UNIT_TROOPERS].damage == 5);
	assert(g_table_unitInfo[UNIT_TANK].damage == 25);
	assert(g_table_unitInfo[UNIT_SIEGE_TANK].fireDistance == 5);
	assert(g_table_unitInfo[UNIT_DEVIATOR].o.buildCredits == 750);
	g_gameConfig.enhancedBalance = 1;
	Balance_ApplyTables(true);

	/* 2. House perks */
	ResetWorld();
	assert(Balance_AdjustSightRadius(4, HOUSE_ATREIDES) == 5);
	assert(Balance_AdjustSightRadius(4, HOUSE_HARKONNEN) == 4);
	assert(Balance_GetUnitMaxHPForHouse(UNIT_TANK, HOUSE_HARKONNEN) > Balance_GetUnitMaxHPForHouse(UNIT_TANK, HOUSE_ATREIDES));
	assert(Balance_GetUnitBuildCredits(UNIT_TANK, HOUSE_HARKONNEN) > Balance_GetUnitBuildCredits(UNIT_TANK, HOUSE_ATREIDES));
	assert(Balance_GetUnitBuildCredits(UNIT_DEVASTATOR, HOUSE_HARKONNEN) == 800); /* Devastator exempt from +15% surcharge */
	Unit *ordHarv = Unit_Create(UNIT_INDEX_INVALID, UNIT_HARVESTER, HOUSE_ORDOS, Tile_UnpackTile(Tile_PackXY(10, 10)), 0);
	Unit *harkTank = Unit_Create(UNIT_INDEX_INVALID, UNIT_TANK, HOUSE_HARKONNEN, Tile_UnpackTile(Tile_PackXY(12, 10)), 0);
	Unit *harkDev = Unit_Create(UNIT_INDEX_INVALID, UNIT_DEVASTATOR, HOUSE_HARKONNEN, Tile_UnpackTile(Tile_PackXY(14, 10)), 0);
	assert(Balance_AdjustUnitSpeed(ordHarv, 100) == 120);
	assert(Balance_AdjustUnitSpeed(harkTank, 100) == 85);
	assert(Balance_AdjustUnitSpeed(harkDev, 100) == 100); /* Devastator not slowed */
	assert(Balance_AdjustUnitFireDamage(harkTank, 100) == 118);

	/* 3. Realistic + Rock-Paper-Scissors damage matrix & Rock cover */
	Unit *trike = Unit_Create(UNIT_INDEX_INVALID, UNIT_TRIKE, HOUSE_ATREIDES, Tile_UnpackTile(Tile_PackXY(15, 15)), 0);
	Unit *quad = Unit_Create(UNIT_INDEX_INVALID, UNIT_QUAD, HOUSE_ATREIDES, Tile_UnpackTile(Tile_PackXY(15, 16)), 0);
	Unit *inf = Unit_Create(UNIT_INDEX_INVALID, UNIT_INFANTRY, HOUSE_HARKONNEN, Tile_UnpackTile(Tile_PackXY(16, 15)), 0);
	Unit *troopers = Unit_Create(UNIT_INDEX_INVALID, UNIT_TROOPERS, HOUSE_ATREIDES, Tile_UnpackTile(Tile_PackXY(17, 15)), 0);
	Unit *closeTroop = Unit_Create(UNIT_INDEX_INVALID, UNIT_TROOPERS, HOUSE_ATREIDES, Tile_UnpackTile(Tile_PackXY(12, 11)), 0);
	Unit *siege = Unit_Create(UNIT_INDEX_INVALID, UNIT_SIEGE_TANK, HOUSE_ATREIDES, Tile_UnpackTile(Tile_PackXY(18, 15)), 0);
	Unit *orni = Unit_Create(UNIT_INDEX_INVALID, UNIT_ORNITHOPTER, HOUSE_ATREIDES, Tile_UnpackTile(Tile_PackXY(19, 15)), 0);
	assert(g_unitExt[orni->o.index].ammo == ORNITHOPTER_MAX_AMMO);
	assert(Balance_AdjustDamageVsUnit(10, Tools_Index_Encode(trike->o.index, IT_UNIT), inf) == 17);          /* Trike shreds infantry */
	assert(Balance_AdjustDamageVsUnit(10, Tools_Index_Encode(trike->o.index, IT_UNIT), harkTank) == 6);      /* Trike bullets bounce off tank */
	assert(Balance_AdjustDamageVsUnit(10, Tools_Index_Encode(inf->o.index, IT_UNIT), troopers) == 14);       /* Light Infantry counters Troopers */
	assert(Balance_AdjustDamageVsUnit(10, Tools_Index_Encode(inf->o.index, IT_UNIT), harkTank) == 6);        /* Rifle bullets bounce off tank */
	assert(Balance_AdjustDamageVsUnit(10, Tools_Index_Encode(quad->o.index, IT_UNIT), trike) == 13);         /* Quad hunts Trikes */
	assert(Balance_AdjustDamageVsUnit(20, Tools_Index_Encode(harkTank->o.index, IT_UNIT), trike) == 25);     /* Combat Tank counters light vehicles */
	assert(Balance_AdjustDamageVsUnit(10, Tools_Index_Encode(troopers->o.index, IT_UNIT), harkTank) == 14);  /* Troopers rockets (>2 tiles) +35% vs armor */
	assert(Balance_AdjustDamageVsUnit(10, Tools_Index_Encode(closeTroop->o.index, IT_UNIT), harkTank) == 6); /* Troopers SMG (<=2 tiles) loses anti-armor */
	{
		/* Troopers still fire anti-air rockets even at close range overhead */
		tile32 savedPos = orni->o.position;
		orni->o.position = Tile_UnpackTile(Tile_PackXY(13, 11));
		assert(Balance_AdjustDamageVsUnit(10, Tools_Index_Encode(closeTroop->o.index, IT_UNIT), orni) == 15);
		orni->o.position = savedPos;
	}
	assert(Balance_AdjustDamageVsUnit(10, Tools_Index_Encode(harkDev->o.index, IT_UNIT), siege) == 12);      /* Devastator +20% vs heavy tanks */
	assert(Balance_AdjustDamageVsUnit(10, Tools_Index_Encode(trike->o.index, IT_UNIT), orni) == 5);
	assert(Balance_AdjustDamageVsUnit(10, Tools_Index_Encode(troopers->o.index, IT_UNIT), orni) == 15);
	assert(Balance_AdjustDamageVsUnit(10, Tools_Index_Encode(siege->o.index, IT_UNIT), inf) == 14);
	assert(Balance_AdjustDamageVsUnit(10, Tools_Index_Encode(siege->o.index, IT_UNIT), trike) == 8);
	/* Infantry on Rock gain -25% cover damage reduction */
	g_map[Tile_PackXY(16, 15)].groundTileID = LST_ENTIRELY_ROCK;
	assert(Balance_AdjustDamageVsUnit(30, Tools_Index_Encode(harkTank->o.index, IT_UNIT), inf) == 23);
	g_map[Tile_PackXY(16, 15)].groundTileID = 0;
	s_structs[0].o.index = 0; s_structs[0].o.type = STRUCTURE_TURRET; s_structs[0].o.houseID = HOUSE_HARKONNEN;
	s_structs[0].o.flags.s.allocated = true; s_structs[0].o.position = Tile_UnpackTile(Tile_PackXY(30, 30));
	assert(Balance_AdjustDamageVsStructure(100, Tools_Index_Encode(siege->o.index, IT_UNIT), &s_structs[0]) == 135);
	assert(Balance_AdjustDamageVsStructure(100, Tools_Index_Encode(trike->o.index, IT_UNIT), &s_structs[0]) == 55);
	assert(Balance_AdjustDamageVsUnit(20, Tools_Index_Encode(0, IT_STRUCTURE), inf) == 28);

	/* 4. Phase 1: Attack-Move, Harvester Danger, Carryall Repair */
	assert(Balance_CanAttackMove(siege));
	assert(!Balance_CanAttackMove(ordHarv));
	Balance_SetAttackMove(siege, Tile_PackXY(40, 40));
	assert(g_unitExt[siege->o.index].attackMoveActive == 1);
	Balance_ClearAttackMove(siege);
	assert(g_unitExt[siege->o.index].attackMoveActive == 0);
	assert(Balance_GetTileDanger(Tile_PackXY(31, 30), HOUSE_ATREIDES) > 0);
	assert(Balance_GetTileDanger(Tile_PackXY(5, 5), HOUSE_ATREIDES) == 0);

	s_structs[1].o.index = 1; s_structs[1].o.type = STRUCTURE_REPAIR; s_structs[1].o.houseID = HOUSE_ATREIDES;
	s_structs[1].o.flags.s.allocated = true; s_structs[1].o.linkedID = 0xFF; s_structs[1].state = STRUCTURE_STATE_IDLE;
	s_structs[1].o.position = Tile_UnpackTile(Tile_PackXY(10, 10));
	g_playerHouse->structuresBuilt |= FLAG_STRUCTURE_REPAIR;
	siege->o.hitpoints = 100;
	g_selectedUnits[0] = siege; g_selectedUnitsCount = 1;
	assert(Balance_HasRepairableSelection());
	assert(Balance_RequestCarryallRepair());
	assert(s_carryallCalls == 1 && g_unitExt[siege->o.index].repairRequested == 1);

	/* 5. Phase 2: Sandworm one-time appearance warning & Harvester loan debt repayment */
	Unit *worm = Unit_Create(UNIT_INDEX_INVALID, UNIT_SANDWORM, HOUSE_FREMEN, Tile_UnpackTile(Tile_PackXY(20, 20)), 0);
	assert(Balance_OnSandwormSpotted(worm) == true);
	assert(g_unitExt[worm->o.index].wormWarnTicks == WORM_WARN_TICKS);
	assert(g_unitExt[worm->o.index].wormWarnTarget == 1);
	assert(Balance_OnSandwormSpotted(worm) == false); /* Never repeats for the same Sandworm */

	Structure ref = {0}; ref.o.houseID = HOUSE_ATREIDES; ref.o.type = STRUCTURE_REFINERY;
	Unit harvLoan = {0}; harvLoan.o.type = UNIT_HARVESTER; harvLoan.amount = 10;
	g_houseExt[HOUSE_ATREIDES].harvesterLoanDebt = 1;
	assert(Balance_RefineSpiceCheckLoan(&ref, &harvLoan, 70) == true);
	assert(g_houseExt[HOUSE_ATREIDES].harvesterLoanDebt == 2);
	harvLoan.amount = 0;
	assert(Balance_RefineSpiceCheckLoan(&ref, &harvLoan, 70) == true);
	assert(g_houseExt[HOUSE_ATREIDES].harvesterLoanDebt == 0);

	/* 5b. Harvester loan lifecycle: requires prior Harvester, counts unloading/carried, checks factory+credits, once per mission */
	ResetWorld();
	s_structs[0].o.index = 0; s_structs[0].o.type = STRUCTURE_REFINERY; s_structs[0].o.houseID = HOUSE_ATREIDES;
	s_structs[0].o.flags.s.allocated = true; s_structs[0].o.linkedID = 0xFF;
	s_structs[0].o.position = Tile_UnpackTile(Tile_PackXY(15, 15));
	g_playerHouse->credits = 0;
	/* Never had a Harvester yet -> must NOT trigger loan */
	g_timerGame++; Balance_Tick();
	assert(g_houseExt[HOUSE_ATREIDES].hadHarvester == 0);
	assert(g_houseExt[HOUSE_ATREIDES].harvesterLoanTimer == 0);
	/* Harvester enters Refinery to unload (isNotOnMap = true, linked to Refinery) -> counted as 1, sets hadHarvester, NO loan */
	Unit *hUnload = Unit_Create(UNIT_INDEX_INVALID, UNIT_HARVESTER, HOUSE_ATREIDES, Tile_UnpackTile(Tile_PackXY(15, 15)), 0);
	hUnload->o.flags.s.isNotOnMap = true;
	s_structs[0].o.linkedID = (uint8)hUnload->o.index;
	assert(Balance_CountHouseHarvesters(HOUSE_ATREIDES) == 1);
	g_timerGame++; Balance_Tick();
	assert(g_houseExt[HOUSE_ATREIDES].hadHarvester == 1);
	assert(g_houseExt[HOUSE_ATREIDES].harvesterLoanTimer == 0);
	/* Harvester picked up by Carryall (isNotOnMap = true, linked to Carryall) -> still counted as 1, NO loan */
	s_structs[0].o.linkedID = 0xFF;
	Unit *carry = Unit_Create(UNIT_INDEX_INVALID, UNIT_CARRYALL, HOUSE_ATREIDES, Tile_UnpackTile(Tile_PackXY(16, 15)), 0);
	carry->o.linkedID = (uint8)hUnload->o.index;
	assert(Balance_CountHouseHarvesters(HOUSE_ATREIDES) == 1);
	g_timerGame++; Balance_Tick();
	assert(g_houseExt[HOUSE_ATREIDES].harvesterLoanTimer == 0);
	/* Harvester lost, but player HAS Heavy Factory + 300 credits -> can buy one, NO loan */
	carry->o.linkedID = 0xFF;
	Unit_Remove(hUnload);
	assert(Balance_CountHouseHarvesters(HOUSE_ATREIDES) == 0);
	s_structs[1].o.index = 1; s_structs[1].o.type = STRUCTURE_HEAVY_VEHICLE; s_structs[1].o.houseID = HOUSE_ATREIDES;
	s_structs[1].o.flags.s.allocated = true; s_structs[1].o.linkedID = 0xFF;
	g_playerHouse->credits = 300;
	g_timerGame++; Balance_Tick();
	assert(g_houseExt[HOUSE_ATREIDES].harvesterLoanTimer == 0);
	/* Credits drop below 300 -> cannot buy Harvester -> loan starts and delivers after 30s */
	g_playerHouse->credits = 100;
	g_timerGame++; Balance_Tick();
	assert(g_houseExt[HOUSE_ATREIDES].harvesterLoanTimer == HARVESTER_LOAN_TICKS);
	for (int t = 0; t < HARVESTER_LOAN_TICKS; t++) { g_timerGame++; Balance_Tick(); }
	assert(g_houseExt[HOUSE_ATREIDES].harvesterLoanUsed == 1);
	assert(g_houseExt[HOUSE_ATREIDES].harvesterLoanDebt == 1);
	assert(Balance_CountHouseHarvesters(HOUSE_ATREIDES) == 1);
	/* Lose the loaned Harvester AND Heavy Factory with 0 credits -> must NOT trigger a 2nd time in the same mission */
	PoolFindStruct hf = { HOUSE_ATREIDES, UNIT_HARVESTER, 0xFFFF };
	Unit *loaned = Unit_Find(&hf);
	assert(loaned != NULL);
	Unit_Remove(loaned);
	s_structs[1].o.flags.s.allocated = false;
	g_playerHouse->credits = 0;
	assert(Balance_CountHouseHarvesters(HOUSE_ATREIDES) == 0);
	g_timerGame++; Balance_Tick();
	assert(g_houseExt[HOUSE_ATREIDES].harvesterLoanTimer == 0);

	/* 6. Phase 3: Fremen drop, Stealth detection, Call Worm, Saboteur Outpost blackout */
	ResetWorld();
	uint16 dropTile = Tile_PackXY(25, 25);
	g_map[dropTile].isUnveiled = true;
	s_structs[2].o.index = 2; s_structs[2].o.type = STRUCTURE_PALACE; s_structs[2].o.houseID = HOUSE_ATREIDES;
	s_structs[2].o.flags.s.allocated = true; s_structs[2].countDown = 0;
	/* Launching Fremen drop fails if the house owns no Palace */
	assert(!Balance_LaunchFremenDrop(HOUSE_ORDOS, dropTile));
	assert(Balance_LaunchFremenDrop(HOUSE_ATREIDES, dropTile));
	assert(Balance_HasAliveFremen(HOUSE_ATREIDES));
	assert(s_structs[2].countDown == g_table_houseInfo[HOUSE_ATREIDES].specialCountDown);
	/* Advance ticks to complete 1.5s sand vibration drop */
	for (int t = 0; t <= FREMEN_DROP_TICKS + 5; t++) { g_timerGame++; Balance_Tick(); }
	assert(!g_pendingFremen[HOUSE_ATREIDES].active);
	assert(Balance_HasAliveFremen(HOUSE_ATREIDES));
	/* Find all 3 spawned Fremen squads */
	Unit *fremens[3] = {NULL, NULL, NULL};
	PoolFindStruct ff = { HOUSE_ATREIDES, UNIT_TROOPERS, 0xFFFF };
	int fremenCount = 0;
	for (Unit *fu = Unit_Find(&ff); fu != NULL; fu = Unit_Find(&ff)) {
		if (g_unitExt[fu->o.index].isFremen && fremenCount < 3) { fremens[fremenCount++] = fu; }
	}
	Unit *fremen = fremens[0];
	assert(fremenCount == 3 && fremen != NULL && fremens[1] != NULL);
	assert(g_unitExt[fremen->o.index].isStealthed == 1);
	assert(!Balance_CanAttackMove(fremen)); /* Hold fire while stealthed */
	assert(!Balance_IsUnitVisibleToHouse(fremen, HOUSE_HARKONNEN));
	assert(Balance_IsUnitVisibleToHouse(fremen, HOUSE_ATREIDES));
	/* Only 1 Thumper / Sandworm total across all 3 Fremen squads */
	g_selectedUnits[0] = fremen; g_selectedUnitsCount = 1;
	assert(Balance_CanSelectedFremenCallWorm());
	assert(Balance_SelectedFremenCallWorm());
	assert(!Balance_CanSelectedFremenCallWorm());
	/* Switching to the second Fremen squad must also have Call Worm disabled */
	g_selectedUnits[0] = fremens[1]; g_selectedUnitsCount = 1;
	assert(!Balance_CanSelectedFremenCallWorm());
	assert(g_pendingWorms[0].active && g_pendingWorms[0].ticksLeft == WORM_CALL_TICKS);

	/* Enemy unit within 1 tile reveals stealthed Fremen */
	Unit *scout = Unit_Create(UNIT_INDEX_INVALID, UNIT_TRIKE, HOUSE_HARKONNEN, Tile_UnpackTile(Tile_PackTile(fremen->o.position) + 1), 0);
	(void)scout;
	for (int t = 0; t < 10; t++) { g_timerGame++; Balance_Tick(); }
	assert(Balance_IsUnitVisibleToHouse(fremen, HOUSE_HARKONNEN));

	/* Saboteur destroying enemy Outpost blacks out enemy radar & reveals enemy units until rebuilt */
	Unit *sab = Unit_Create(UNIT_INDEX_INVALID, UNIT_SABOTEUR, HOUSE_ORDOS, Tile_UnpackTile(Tile_PackXY(40, 40)), 0);
	assert(g_unitExt[sab->o.index].isStealthed == 1);
	s_structs[3].o.index = 3; s_structs[3].o.type = STRUCTURE_OUTPOST; s_structs[3].o.houseID = HOUSE_HARKONNEN;
	s_structs[3].o.flags.s.allocated = true; s_structs[3].o.hitpoints = 500; s_structs[3].o.position = Tile_UnpackTile(Tile_PackXY(40, 40));
	Balance_SaboteurDetonateOnStructure(sab, &s_structs[3]);
	assert(!s_structs[3].o.flags.s.allocated);
	assert(Balance_IsRadarBlackedOut(HOUSE_HARKONNEN));
	assert(Balance_IsEnemyRevealed(HOUSE_ORDOS, HOUSE_HARKONNEN));
	Structure newOutpost = {0}; newOutpost.o.type = STRUCTURE_OUTPOST; newOutpost.o.houseID = HOUSE_HARKONNEN;
	Balance_OnStructurePlaced(&newOutpost);
	assert(!Balance_IsRadarBlackedOut(HOUSE_HARKONNEN));

	/* 7. Phase 4: Devastator 5s fuse, Wall 5-tile drag, Save/Load round-trip & Danger Grid cache */
	Unit *dev = Unit_Create(UNIT_INDEX_INVALID, UNIT_DEVASTATOR, HOUSE_HARKONNEN, Tile_UnpackTile(Tile_PackXY(20, 20)), 0);
	assert(g_activeDevastatorFuses == 0);
	assert(Balance_StartDevastatorFuse(dev));
	assert(g_activeDevastatorFuses == 1);
	assert(g_unitExt[dev->o.index].destructTimer == DEVASTATOR_FUSE_TICKS);

	g_wallDrag.active = 1;
	g_wallDrag.startTile = Tile_PackXY(10, 10);
	Balance_WallDragUpdate(Tile_PackXY(18, 12)); /* horizontal dominant, clamped to 5 */
	uint16 wTiles[5];
	int wCount = Balance_WallDragGetTiles(wTiles);
	assert(wCount == 5);
	assert(wTiles[0] == Tile_PackXY(10, 10) && wTiles[4] == Tile_PackXY(14, 10));
	Balance_WallDragCancel();
	assert(!g_wallDrag.active);

	/* D3DS chunk save & load round-trip */
	FILE *fp = tmpfile();
	assert(fp != NULL);
	assert(Balance_Save(fp));
	long sz = ftell(fp);
	rewind(fp);
	Balance_Init();
	assert(g_unitExt[dev->o.index].destructTimer == 0 && g_activeDevastatorFuses == 0);
	assert(Balance_Load(fp, (uint32)sz));
	assert(g_unitExt[dev->o.index].destructTimer == DEVASTATOR_FUSE_TICKS);
	assert(g_activeDevastatorFuses == 1);
	Balance_OnUnitFreed(dev->o.index);
	assert(g_activeDevastatorFuses == 0);
	fclose(fp);

	/* O(1) Danger grid cache consistency & invalidation */
	ResetWorld();
	assert(Balance_GetTileDanger(Tile_PackXY(32, 30), HOUSE_ATREIDES) == 0);
	s_structs[0].o.index = 0; s_structs[0].o.type = STRUCTURE_ROCKET_TURRET; s_structs[0].o.houseID = HOUSE_HARKONNEN;
	s_structs[0].o.flags.s.allocated = true; s_structs[0].o.position = Tile_UnpackTile(Tile_PackXY(30, 30));
	Balance_OnStructurePlaced(&s_structs[0]);
	uint16 d1 = Balance_GetTileDanger(Tile_PackXY(32, 30), HOUSE_ATREIDES);
	uint16 d2 = Balance_GetTileDanger(Tile_PackXY(32, 30), HOUSE_ATREIDES);
	assert(d1 > 0 && d1 == d2);
	assert(Balance_GetTileDanger(Tile_PackXY(5, 5), HOUSE_ATREIDES) == 0);

	puts("3DS/DSi Phases 1-4 balance, superweapons, stealth, wall drag and save/load checks passed");
	return 0;
}
