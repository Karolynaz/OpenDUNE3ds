/** @file src/balance_3ds.c Enhanced gameplay balance, superweapons, stealth, and QoL state for 3DS & DSi. */

#include <string.h>
#include <stdlib.h>
#include "types.h"
#include "balance_3ds.h"
#include "config.h"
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
#include "gui/gui.h"
#include "gui/gui_3ds.h"

#define BALANCE_SAVE_MAGIC   0x44334453u /* 'D3DS' */
#define BALANCE_SAVE_VERSION 3u

UnitExt g_unitExt[UNIT_INDEX_MAX];
HouseExt g_houseExt[HOUSE_MAX];
PendingWormCall g_pendingWorms[MAX_PENDING_WORMS];
PendingFremenDrop g_pendingFremen[HOUSE_MAX];
WallDragState g_wallDrag;
bool g_fremenTargetMode = false;
uint8 g_activeDevastatorFuses = 0;

static uint16 s_spiceBloomTimer = 2400;
static uint8  s_stealthRefreshTick = 0;
static uint32 s_lastBalanceTick = 0;
static uint8  s_dangerGrid[64 * 64];
static uint8  s_dangerCacheHouse = 0xFF;
static uint32 s_dangerCacheTick  = 0;
static uint32 s_fremenCacheTick  = 0xFFFFFFFFu;
static uint8  s_fremenAliveMask  = 0;

static void Balance_InvalidateCaches(void)
{
	s_dangerCacheHouse = 0xFF;
	s_fremenCacheTick = 0xFFFFFFFFu;
}

static void Balance_Toast(const char *en, const char *lt, uint32 duration)
{
	(void)duration;
	GUI_DisplayText("%s", 2, GUI_3DS_IsLithuanian() ? lt : en);
}

static bool Balance_IsInfantryType(uint8 unitType)
{
	switch (unitType) {
		case UNIT_INFANTRY:
		case UNIT_TROOPERS:
		case UNIT_SOLDIER:
		case UNIT_TROOPER:
		case UNIT_SABOTEUR:
			return true;
		default:
			return false;
	}
}

static bool Balance_IsLightVehicleType(uint8 unitType)
{
	return (unitType == UNIT_TRIKE || unitType == UNIT_RAIDER_TRIKE || unitType == UNIT_QUAD);
}

static bool Balance_IsHeavyTankType(uint8 unitType)
{
	return (unitType == UNIT_TANK || unitType == UNIT_SIEGE_TANK || unitType == UNIT_DEVASTATOR);
}

static bool Balance_IsSupportVehicleType(uint8 unitType)
{
	switch (unitType) {
		case UNIT_LAUNCHER:
		case UNIT_DEVIATOR:
		case UNIT_HARVESTER:
		case UNIT_MCV:
		case UNIT_SONIC_TANK:
			return true;
		default:
			return false;
	}
}

static bool Balance_IsRockCoverLandscape(uint16 lst)
{
	return (lst == LST_ENTIRELY_ROCK || lst == LST_MOSTLY_ROCK ||
	        lst == LST_PARTIAL_ROCK || lst == LST_PARTIAL_MOUNTAIN ||
	        lst == LST_DESTROYED_WALL);
}

bool Balance_IsEnabled(void)
{
	return (g_gameConfig.enhancedBalance != 0);
}

void Balance_ApplyTables(bool enabled)
{
	/* Structures */
	g_table_structureInfo[STRUCTURE_WALL].o.hitpoints           = enabled ? 150  : 50;
	g_table_structureInfo[STRUCTURE_TURRET].o.buildCredits      = enabled ? 100  : 125;
	g_table_structureInfo[STRUCTURE_TURRET].o.buildTime         = enabled ? 50   : 64;
	g_table_structureInfo[STRUCTURE_SILO].o.hitpoints           = enabled ? 220  : 150;
	g_table_structureInfo[STRUCTURE_SILO].creditsStorage        = enabled ? 2000 : 1000;

	/* Units */
	g_table_unitInfo[UNIT_ORNITHOPTER].o.hitpoints              = enabled ? 45   : 25;
	g_table_unitInfo[UNIT_ORNITHOPTER].movingSpeedFactor        = enabled ? 200  : 150;
	g_table_unitInfo[UNIT_INFANTRY].movingSpeedFactor           = enabled ? 15   : 5;
	g_table_unitInfo[UNIT_SOLDIER].movingSpeedFactor            = enabled ? 18   : 8;
	g_table_unitInfo[UNIT_TROOPERS].movingSpeedFactor           = enabled ? 12   : 10;
	g_table_unitInfo[UNIT_TROOPERS].damage                      = enabled ? 8    : 5;
	g_table_unitInfo[UNIT_TROOPER].movingSpeedFactor            = enabled ? 15   : 15;
	g_table_unitInfo[UNIT_TROOPER].damage                       = enabled ? 8    : 5;
	g_table_unitInfo[UNIT_TANK].movingSpeedFactor               = enabled ? 28   : 25;
	g_table_unitInfo[UNIT_TANK].damage                          = enabled ? 30   : 25;
	g_table_unitInfo[UNIT_SIEGE_TANK].fireDistance              = enabled ? 6    : 5;
	g_table_unitInfo[UNIT_SIEGE_TANK].fireDelay                 = enabled ? 105  : 90;
	g_table_unitInfo[UNIT_SONIC_TANK].o.hitpoints               = enabled ? 140  : 110;
	g_table_unitInfo[UNIT_DEVIATOR].o.buildCredits              = enabled ? 550  : 750;
	g_table_unitInfo[UNIT_DEVIATOR].o.hitpoints                 = enabled ? 140  : 120;
	g_table_unitInfo[UNIT_DEVASTATOR].movingSpeedFactor         = enabled ? 17   : 10;
	g_table_unitInfo[UNIT_MCV].o.buildCredits                   = enabled ? 550  : 900;

	if (!enabled) {
		g_fremenTargetMode = false;
		Balance_WallDragCancel();
	}
}

uint16 Balance_GetSpecialCountDown(uint8 houseID)
{
	if (houseID >= HOUSE_MAX) return 300;
	if (Balance_IsEnabled() && houseID == HOUSE_HARKONNEN) return 780;
	return g_table_houseInfo[houseID].specialCountDown;
}

uint16 Balance_GetStarportDeliveryTime(uint8 houseID)
{
	if (houseID >= HOUSE_MAX) return 10;
	uint16 base = g_table_houseInfo[houseID].starportDeliveryTime;
	if (Balance_IsEnabled() && base > 0) return 20;
	return base;
}

void Balance_Init(void)
{
	memset(g_unitExt, 0, sizeof(g_unitExt));
	memset(g_houseExt, 0, sizeof(g_houseExt));
	memset(g_pendingWorms, 0, sizeof(g_pendingWorms));
	memset(g_pendingFremen, 0, sizeof(g_pendingFremen));
	memset(&g_wallDrag, 0, sizeof(g_wallDrag));
	g_fremenTargetMode = false;
	g_activeDevastatorFuses = 0;
	s_spiceBloomTimer = 2400;
	s_stealthRefreshTick = 0;
	s_lastBalanceTick = 0;
	Balance_InvalidateCaches();
	Balance_ApplyTables(Balance_IsEnabled());
}

void Balance_ResetUnit(uint16 unitIndex, uint8 unitType)
{
	if (unitIndex >= UNIT_INDEX_MAX) return;
	memset(&g_unitExt[unitIndex], 0, sizeof(UnitExt));
	if (unitType == UNIT_ORNITHOPTER) {
		g_unitExt[unitIndex].ammo = ORNITHOPTER_MAX_AMMO;
	}
	if (Balance_IsEnabled() && unitType == UNIT_SABOTEUR) {
		g_unitExt[unitIndex].isStealthed = 1;
	}
	Balance_InvalidateCaches();
}

void Balance_OnUnitFreed(uint16 unitIndex)
{
	if (unitIndex >= UNIT_INDEX_MAX) return;
	if (g_unitExt[unitIndex].destructTimer > 0 && g_activeDevastatorFuses > 0) {
		g_activeDevastatorFuses--;
	}
	memset(&g_unitExt[unitIndex], 0, sizeof(UnitExt));
	Balance_InvalidateCaches();
}

/* --- Save / Load --- */

typedef struct BalanceSaveBlob {
	uint32 magic;
	uint32 version;
	uint32 spiceBloomTimer;
	UnitExt unitExt[UNIT_INDEX_MAX];
	HouseExt houseExt[HOUSE_MAX];
	PendingWormCall pendingWorms[MAX_PENDING_WORMS];
	PendingFremenDrop pendingFremen[HOUSE_MAX];
} BalanceSaveBlob;

bool Balance_Save(FILE *fp)
{
	BalanceSaveBlob blob;
	memset(&blob, 0, sizeof(blob));
	blob.magic = BALANCE_SAVE_MAGIC;
	blob.version = BALANCE_SAVE_VERSION;
	blob.spiceBloomTimer = s_spiceBloomTimer;
	memcpy(blob.unitExt, g_unitExt, sizeof(g_unitExt));
	memcpy(blob.houseExt, g_houseExt, sizeof(g_houseExt));
	memcpy(blob.pendingWorms, g_pendingWorms, sizeof(g_pendingWorms));
	memcpy(blob.pendingFremen, g_pendingFremen, sizeof(g_pendingFremen));

	return (fwrite(&blob, sizeof(blob), 1, fp) == 1);
}

bool Balance_Load(FILE *fp, uint32 length)
{
	Balance_Init();

	if (length != sizeof(BalanceSaveBlob)) {
		if (fseek(fp, (long)length, SEEK_CUR) != 0) return false;
		return true;
	}

	BalanceSaveBlob blob;
	if (fread(&blob, sizeof(blob), 1, fp) != 1) return false;
	if (blob.magic != BALANCE_SAVE_MAGIC || blob.version != BALANCE_SAVE_VERSION) {
		return true;
	}

	s_spiceBloomTimer = (uint16)blob.spiceBloomTimer;
	memcpy(g_unitExt, blob.unitExt, sizeof(g_unitExt));
	memcpy(g_houseExt, blob.houseExt, sizeof(g_houseExt));
	memcpy(g_pendingWorms, blob.pendingWorms, sizeof(g_pendingWorms));
	memcpy(g_pendingFremen, blob.pendingFremen, sizeof(g_pendingFremen));
	g_activeDevastatorFuses = 0;
	for (uint16 i = 0; i < UNIT_INDEX_MAX; i++) {
		if (g_unitExt[i].destructTimer > 0 && g_activeDevastatorFuses < 255) {
			g_activeDevastatorFuses++;
		}
	}
	Balance_InvalidateCaches();
	return true;
}

/* --- House Perks & Stat Modifiers --- */

bool Balance_IsTank(uint8 unitType)
{
	return (unitType == UNIT_TANK ||
	        unitType == UNIT_SIEGE_TANK ||
	        unitType == UNIT_DEVASTATOR ||
	        unitType == UNIT_SONIC_TANK);
}

uint16 Balance_GetUnitMaxHPForHouse(uint8 unitType, uint8 houseID)
{
	if (unitType >= UNIT_MAX) return 1;
	uint16 hp = g_table_unitInfo[unitType].o.hitpoints;
	if (Balance_IsEnabled() && houseID == HOUSE_HARKONNEN && Balance_IsTank(unitType)) {
		hp = (uint16)((hp * 118u + 50u) / 100u);
	}
	return hp;
}

uint16 Balance_GetUnitMaxHP(const Unit *u)
{
	if (u == NULL) return 1;
	return Balance_GetUnitMaxHPForHouse(u->o.type, u->o.houseID);
}

uint16 Balance_GetUnitBuildCredits(uint8 unitType, uint8 houseID)
{
	if (unitType >= UNIT_MAX) return 0;
	uint16 cost = g_table_unitInfo[unitType].o.buildCredits;
	if (Balance_IsEnabled() && houseID == HOUSE_HARKONNEN && Balance_IsTank(unitType) && unitType != UNIT_DEVASTATOR) {
		cost = (uint16)((cost * 115u + 50u) / 100u);
	}
	return cost;
}

uint16 Balance_AdjustSightRadius(uint16 baseRadius, uint8 houseID)
{
	if (Balance_IsEnabled() && houseID == HOUSE_ATREIDES && baseRadius > 0) {
		uint16 boosted = (uint16)((baseRadius * 120u + 50u) / 100u);
		if (boosted == baseRadius && baseRadius >= 2) boosted = baseRadius + 1;
		return boosted;
	}
	return baseRadius;
}

uint16 Balance_AdjustUnitSpeed(const Unit *u, uint16 speed)
{
	if (!Balance_IsEnabled() || u == NULL || speed == 0) return speed;
	const UnitInfo *ui = &g_table_unitInfo[u->o.type];
	if (!ui->flags.isNormalUnit) return speed;

	uint8 houseID = Unit_GetHouseID((Unit *)u);
	if (houseID == HOUSE_ORDOS) {
		uint32 s = ((uint32)speed * 120u + 50u) / 100u;
		return (s > 255u) ? 255u : (uint16)s;
	}
	if (houseID == HOUSE_HARKONNEN && Balance_IsTank(u->o.type) && u->o.type != UNIT_DEVASTATOR) {
		uint32 s = ((uint32)speed * 85u + 50u) / 100u;
		return (s < 1u) ? 1u : (uint16)s;
	}
	return speed;
}

uint16 Balance_AdjustUnitFireDamage(const Unit *attacker, uint16 damage)
{
	if (!Balance_IsEnabled() || attacker == NULL || damage == 0) return damage;
	uint8 houseID = Unit_GetHouseID((Unit *)attacker);
	if (houseID == HOUSE_HARKONNEN && Balance_IsTank(attacker->o.type)) {
		damage = (uint16)(((uint32)damage * 118u + 50u) / 100u);
	}
	return damage;
}

uint16 Balance_AdjustDamageVsUnit(uint16 baseDamage, uint16 originEncoded, const Unit *target)
{
	if (!Balance_IsEnabled() || baseDamage == 0 || target == NULL) return baseDamage;

	IndexType origType = Tools_Index_GetType(originEncoded);
	uint32 dmg = baseDamage;
	bool targetInfantry  = Balance_IsInfantryType(target->o.type);
	bool targetLight     = Balance_IsLightVehicleType(target->o.type);
	bool targetHeavyTank = Balance_IsHeavyTankType(target->o.type);
	bool targetSupport   = Balance_IsSupportVehicleType(target->o.type);
	bool targetArmor     = (targetHeavyTank || targetSupport);
	bool targetOrni      = (target->o.type == UNIT_ORNITHOPTER);

	if (origType == IT_UNIT) {
		Unit *attacker = Tools_Index_GetUnit(originEncoded);
		if (attacker != NULL) {
			uint8 at = attacker->o.type;
			if (at == UNIT_INFANTRY || at == UNIT_SOLDIER) {
				/* Light Infantry rifles counter foot soldiers/Saboteurs, ricochet off tank armor */
				if (targetInfantry) dmg = (dmg * 140u + 50u) / 100u;
				else if (targetHeavyTank) dmg = (dmg * 55u + 50u) / 100u;
				else if (targetSupport) dmg = (dmg * 75u + 50u) / 100u;
				else if (targetOrni) dmg = (dmg * 50u + 50u) / 100u;
			} else if (at == UNIT_TROOPERS || at == UNIT_TROOPER) {
				bool isFremen = (attacker->o.index < UNIT_INDEX_MAX && g_unitExt[attacker->o.index].isFremen);
				bool firedRocket = isFremen || targetOrni || (Tile_GetDistance(attacker->o.position, target->o.position) > 480);
				if (firedRocket) {
					/* Anti-tank / anti-air rockets (>2 tiles) */
					if (targetArmor) dmg = (dmg * 135u + 50u) / 100u;
					else if (targetOrni) dmg = (dmg * 145u + 50u) / 100u;
					else if (targetInfantry) dmg = (dmg * 85u + 50u) / 100u;
				} else {
					/* Close-range SMG bullets (<=2 tiles): lose anti-tank rocket bonus */
					if (targetInfantry) dmg = (dmg * 110u + 50u) / 100u;
					else if (targetHeavyTank) dmg = (dmg * 55u + 50u) / 100u;
					else if (targetSupport) dmg = (dmg * 75u + 50u) / 100u;
					else if (targetOrni) dmg = (dmg * 50u + 50u) / 100u;
				}
			} else if (at == UNIT_TRIKE || at == UNIT_RAIDER_TRIKE) {
				/* Heavy machine guns shred infantry, bounce off heavy tank plating */
				if (targetInfantry) dmg = (dmg * 165u + 50u) / 100u;
				else if (targetHeavyTank) dmg = (dmg * 55u + 50u) / 100u;
				else if (targetOrni) dmg = (dmg * 50u + 50u) / 100u;
			} else if (at == UNIT_QUAD) {
				/* Light AP pods hunt Trikes, Launchers & Harvesters while countering infantry */
				if (targetInfantry) dmg = (dmg * 135u + 50u) / 100u;
				else if (targetLight || targetSupport) dmg = (dmg * 125u + 50u) / 100u;
				else if (targetHeavyTank) dmg = (dmg * 80u + 50u) / 100u;
				else if (targetOrni) dmg = (dmg * 50u + 50u) / 100u;
			} else if (at == UNIT_TANK) {
				/* Combat Tank: agile brawler that punishes light vehicles & Launchers/Deviators */
				if (targetLight || target->o.type == UNIT_LAUNCHER || target->o.type == UNIT_DEVIATOR) {
					dmg = (dmg * 125u + 50u) / 100u;
				} else if (targetOrni) {
					dmg = (dmg * 50u + 50u) / 100u;
				}
			} else if (at == UNIT_SIEGE_TANK) {
				/* Siege Tank HE artillery excels vs infantry & buildings, weaker vs fast light & heavy AP duels */
				if (targetInfantry) dmg = (dmg * 135u + 50u) / 100u;
				else if (targetLight) dmg = (dmg * 80u + 50u) / 100u;
				else if (targetHeavyTank) dmg = (dmg * 90u + 50u) / 100u;
				else if (targetOrni) dmg = (dmg * 50u + 50u) / 100u;
			} else if (at == UNIT_LAUNCHER) {
				/* Unguided rocket salvo: heavy vs armor/bases, scatters vs dispersed foot soldiers */
				if (targetInfantry) dmg = (dmg * 80u + 50u) / 100u;
				else if (targetHeavyTank) dmg = (dmg * 110u + 50u) / 100u;
			} else if (at == UNIT_DEVASTATOR) {
				/* Dual plasma cannons dominate heavy tank duels */
				if (targetHeavyTank) dmg = (dmg * 120u + 50u) / 100u;
				else if (targetOrni) dmg = (dmg * 50u + 50u) / 100u;
			}
		}
	} else if (origType == IT_STRUCTURE) {
		Structure *s = Tools_Index_GetStructure(originEncoded);
		if (s != NULL) {
			if (s->o.type == STRUCTURE_TURRET) {
				/* Gun Turret counters infantry, Saboteurs, and fast light vehicles */
				if (targetInfantry || targetLight) dmg = (dmg * 140u + 50u) / 100u;
				else if (targetOrni) dmg = (dmg * 50u + 50u) / 100u;
			} else if (s->o.type == STRUCTURE_ROCKET_TURRET) {
				/* Rocket Turret counters Ornithopters */
				if (targetOrni) dmg = (dmg * 150u + 50u) / 100u;
			}
		}
	}

	/* Terrain cover: Infantry positioned on Rock / mountain edges / wall rubble take 25% less projectile damage */
	if (targetInfantry) {
		uint16 tPacked = Tile_PackTile(target->o.position);
		if (Map_IsValidPosition(tPacked) && Balance_IsRockCoverLandscape(Map_GetLandscapeType(tPacked))) {
			dmg = (dmg * 75u + 50u) / 100u;
		}
	}

	if (dmg < 1u) dmg = 1u;
	if (dmg > 65000u) dmg = 65000u;
	return (uint16)dmg;
}

uint16 Balance_AdjustDamageVsStructure(uint16 baseDamage, uint16 originEncoded, const Structure *target)
{
	if (!Balance_IsEnabled() || baseDamage == 0 || target == NULL) return baseDamage;

	uint32 dmg = baseDamage;
	if (Tools_Index_GetType(originEncoded) == IT_UNIT) {
		Unit *attacker = Tools_Index_GetUnit(originEncoded);
		if (attacker != NULL) {
			switch (attacker->o.type) {
				case UNIT_SIEGE_TANK:
					dmg = (dmg * 135u + 50u) / 100u;
					break;
				case UNIT_LAUNCHER:
				case UNIT_DEVASTATOR:
					dmg = (dmg * 120u + 50u) / 100u;
					break;
				case UNIT_QUAD:
					dmg = (dmg * 75u + 50u) / 100u;
					break;
				case UNIT_INFANTRY:
				case UNIT_SOLDIER:
				case UNIT_TRIKE:
				case UNIT_RAIDER_TRIKE:
					/* Small-arms bullets deal reduced damage to concrete buildings */
					dmg = (dmg * 55u + 50u) / 100u;
					break;
				default:
					break;
			}
		}
	}

	if (dmg < 1u) dmg = 1u;
	if (dmg > 65000u) dmg = 65000u;
	return (uint16)dmg;
}

/* --- Phase 1: Attack-Move, Harvester Danger, Carryall Repair --- */

bool Balance_CanAttackMove(const Unit *u)
{
	if (!Balance_IsEnabled()) return false;
	if (u == NULL || u->o.index >= UNIT_INDEX_MAX) return false;
	const UnitInfo *ui = &g_table_unitInfo[u->o.type];
	if (!ui->flags.isNormalUnit || !ui->flags.isGroundUnit) return false;

	switch (u->o.type) {
		case UNIT_HARVESTER:
		case UNIT_MCV:
		case UNIT_SABOTEUR:
			return false;
		default:
			break;
	}

	/* Stealthed Fremen hold fire until explicitly ordered to attack */
	if (g_unitExt[u->o.index].isFremen && g_unitExt[u->o.index].isStealthed) {
		return false;
	}
	return true;
}

void Balance_SetAttackMove(Unit *u, uint16 packedTile)
{
	if (u == NULL || u->o.index >= UNIT_INDEX_MAX) return;
	g_unitExt[u->o.index].attackMoveActive = 1;
	g_unitExt[u->o.index].attackMoveTile = packedTile;
}

void Balance_ClearAttackMove(Unit *u)
{
	if (u == NULL || u->o.index >= UNIT_INDEX_MAX) return;
	g_unitExt[u->o.index].attackMoveActive = 0;
	g_unitExt[u->o.index].attackMoveTile = 0;
}

uint16 Balance_GetTileDanger(uint16 packed, uint8 houseID)
{
	if (!Balance_IsEnabled() || houseID >= HOUSE_MAX || packed >= 64 * 64) return 0;

	if (s_dangerCacheHouse != houseID || (uint32)(g_timerGame - s_dangerCacheTick) >= 12u) {
		memset(s_dangerGrid, 0, sizeof(s_dangerGrid));
		s_dangerCacheHouse = houseID;
		s_dangerCacheTick  = g_timerGame;

		/* Stamp enemy structures into cached 64x64 danger grid */
		PoolFindStruct find;
		find.houseID = HOUSE_INVALID;
		find.index   = 0xFFFF;
		find.type    = 0xFFFF;
		while (true) {
			Structure *s = Structure_Find(&find);
			if (s == NULL) break;
			if (House_AreAllied(s->o.houseID, houseID)) continue;
			if (s->o.type == STRUCTURE_SLAB_1x1 || s->o.type == STRUCTURE_SLAB_2x2 || s->o.type == STRUCTURE_WALL) continue;

			uint16 sPacked = Tile_PackTile(s->o.position);
			int sx = Tile_GetPackedX(sPacked);
			int sy = Tile_GetPackedY(sPacked);
			int maxDist = 6;
			uint16 weight = 6u;
			if (s->o.type == STRUCTURE_ROCKET_TURRET) { maxDist = 9; weight = 18u; }
			else if (s->o.type == STRUCTURE_TURRET)   { maxDist = 7; weight = 14u; }

			int x0 = (sx > maxDist) ? (sx - maxDist) : 1;
			int x1 = (sx + maxDist < 62) ? (sx + maxDist) : 62;
			int y0 = (sy > maxDist) ? (sy - maxDist) : 1;
			int y1 = (sy + maxDist < 62) ? (sy + maxDist) : 62;
			for (int y = y0; y <= y1; y++) {
				for (int x = x0; x <= x1; x++) {
					uint16 p = Tile_PackXY((uint16)x, (uint16)y);
					uint16 dist = Tile_GetDistancePacked(p, sPacked);
					if (dist <= (uint16)maxDist) {
						uint32 add = (uint32)((maxDist + 1) - (int)dist) * weight;
						uint32 cur = (uint32)s_dangerGrid[p] + add;
						s_dangerGrid[p] = (cur > 250u) ? 250u : (uint8)cur;
					}
				}
			}
		}

		/* Stamp nearby visible enemy combat units into cached 64x64 danger grid */
		find.houseID = HOUSE_INVALID;
		find.index   = 0xFFFF;
		find.type    = 0xFFFF;
		while (true) {
			Unit *u = Unit_Find(&find);
			if (u == NULL) break;
			if (!g_table_unitInfo[u->o.type].flags.isNormalUnit) continue;
			if (u->o.type == UNIT_HARVESTER || u->o.type == UNIT_CARRYALL || u->o.type == UNIT_MCV) continue;
			if (House_AreAllied(Unit_GetHouseID(u), houseID)) continue;
			if (!Balance_IsUnitVisibleToHouse(u, houseID)) continue;

			uint16 uPacked = Tile_PackTile(u->o.position);
			int ux = Tile_GetPackedX(uPacked);
			int uy = Tile_GetPackedY(uPacked);
			int x0 = (ux > 5) ? (ux - 5) : 1;
			int x1 = (ux + 5 < 62) ? (ux + 5) : 62;
			int y0 = (uy > 5) ? (uy - 5) : 1;
			int y1 = (uy + 5 < 62) ? (uy + 5) : 62;
			for (int y = y0; y <= y1; y++) {
				for (int x = x0; x <= x1; x++) {
					uint16 p = Tile_PackXY((uint16)x, (uint16)y);
					uint16 dist = Tile_GetDistancePacked(p, uPacked);
					if (dist <= 5u) {
						uint32 add = (uint32)(6u - dist) * 10u;
						uint32 cur = (uint32)s_dangerGrid[p] + add;
						s_dangerGrid[p] = (cur > 250u) ? 250u : (uint8)cur;
					}
				}
			}
		}
	}

	return s_dangerGrid[packed];
}

static bool Balance_IsUnitRepairableVehicle(const Unit *u)
{
	if (u == NULL || !u->o.flags.s.allocated || u->o.flags.s.isNotOnMap) return false;
	if (Unit_GetHouseID((Unit *)u) != g_playerHouseID) return false;
	const UnitInfo *ui = &g_table_unitInfo[u->o.type];
	if (!ui->flags.isNormalUnit || !ui->flags.isGroundUnit) return false;
	if (ui->movementType == MOVEMENT_FOOT) return false;
	return (u->o.hitpoints < Balance_GetUnitMaxHP(u));
}

static Structure *Balance_FindBestRepairFacility(uint8 houseID, tile32 fromPos)
{
	PoolFindStruct find;
	Structure *bestIdle = NULL;
	uint16 bestIdleDist = 0xFFFF;
	Structure *bestAny = NULL;
	uint16 bestAnyDist = 0xFFFF;

	find.houseID = houseID;
	find.index   = 0xFFFF;
	find.type    = STRUCTURE_REPAIR;
	while (true) {
		Structure *s = Structure_Find(&find);
		if (s == NULL) break;
		uint16 dist = Tile_GetDistance(fromPos, s->o.position);
		if (s->o.linkedID == 0xFF && s->state == STRUCTURE_STATE_IDLE) {
			if (dist < bestIdleDist) {
				bestIdleDist = dist;
				bestIdle = s;
			}
		}
		if (dist < bestAnyDist) {
			bestAnyDist = dist;
			bestAny = s;
		}
	}
	return (bestIdle != NULL) ? bestIdle : bestAny;
}

bool Balance_HasRepairableSelection(void)
{
	if (!Balance_IsEnabled()) return false;
	if (g_playerHouse == NULL) return false;
	if ((g_playerHouse->structuresBuilt & FLAG_STRUCTURE_REPAIR) == 0) return false;

	if (g_selectedUnitsCount > 0) {
		for (uint16 i = 0; i < g_selectedUnitsCount; i++) {
			if (Balance_IsUnitRepairableVehicle(g_selectedUnits[i])) return true;
		}
	} else if (g_unitSelected != NULL) {
		if (Balance_IsUnitRepairableVehicle(g_unitSelected)) return true;
	}
	return false;
}

bool Balance_RequestCarryallRepair(void)
{
	if (!Balance_IsEnabled()) return false;
	if (g_playerHouse == NULL || (g_playerHouse->structuresBuilt & FLAG_STRUCTURE_REPAIR) == 0) {
		return false;
	}

	Unit *units[MAX_SELECTED_UNITS];
	uint16 count = 0;
	if (g_selectedUnitsCount > 0) {
		for (uint16 i = 0; i < g_selectedUnitsCount; i++) {
			if (Balance_IsUnitRepairableVehicle(g_selectedUnits[i])) {
				units[count++] = g_selectedUnits[i];
			}
		}
	} else if (Balance_IsUnitRepairableVehicle(g_unitSelected)) {
		units[count++] = g_unitSelected;
	}

	if (count == 0) return false;

	bool carryallDispatched = false;
	for (uint16 i = 0; i < count; i++) {
		Unit *u = units[i];
		Structure *repair = Balance_FindBestRepairFacility(g_playerHouseID, u->o.position);
		if (repair == NULL) continue;

		Balance_ClearAttackMove(u);
		if (u->o.index < UNIT_INDEX_MAX) {
			g_unitExt[u->o.index].repairRequested = 1;
		}

		uint16 repairEncoded = Tools_Index_Encode(repair->o.index, IT_STRUCTURE);
		Unit_SetAction(u, ACTION_MOVE);
		Unit_SetDestination(u, repairEncoded);

		Unit *carryall = Unit_CallUnitByType(UNIT_CARRYALL, g_playerHouseID, Tools_Index_Encode(u->o.index, IT_UNIT), false);
		if (carryall != NULL) {
			carryallDispatched = true;
		}
	}

	if (carryallDispatched) {
		Balance_Toast("Carryall dispatched for repair.", "Carryall iškviestas remontui.", 120);
	} else {
		Balance_Toast("Moving to Repair (no free Carryall).", "Važiuoja į remontą (nėra Carryall).", 120);
	}
	return true;
}

/* --- Phase 2: Sandworm one-time appearance warning & Harvester loan --- */

bool Balance_OnSandwormSpotted(Unit *worm)
{
	if (!Balance_IsEnabled()) return false;
	if (worm == NULL || worm->o.type != UNIT_SANDWORM || worm->o.index >= UNIT_INDEX_MAX) return false;
	if (!worm->o.flags.s.allocated || worm->o.flags.s.isNotOnMap) return false;

	UnitExt *ext = &g_unitExt[worm->o.index];
	/* Warn once per Sandworm appearance */
	if (ext->wormWarnTarget != 0) return false;

	uint16 packed = Tile_PackTile(worm->o.position);
	if (!Map_IsValidPosition(packed)) return false;

	ext->wormWarnTarget = 1;
	ext->wormWarnTicks  = WORM_WARN_TICKS;
	ext->wormWarnTile   = packed;

	Explosion_Start(EXPLOSION_SAND_BURST, Tile_Center(worm->o.position));
	Sound_Output_Feedback(37); /* Wormsign! */
	Balance_Toast("Wormsign! Sandworm detected!", "Kirmėlė! Pastebėta žemėlapyje!", 180);
	return true;
}

bool Balance_RefineSpiceCheckLoan(Structure *refinery, Unit *harvester, uint16 creditsStep)
{
	(void)creditsStep;
	if (!Balance_IsEnabled()) return false;
	if (refinery == NULL || harvester == NULL) return false;
	if (refinery->o.houseID >= HOUSE_MAX) return false;

	HouseExt *he = &g_houseExt[refinery->o.houseID];
	if (he->harvesterLoanDebt == 0) return false;

	if (he->harvesterLoanDebt == 1) {
		he->harvesterLoanDebt = 2;
		if (refinery->o.houseID == g_playerHouseID && !he->harvesterLoanNotified) {
			he->harvesterLoanNotified = 1;
			Balance_Toast("Loan Harvester: first load repays debt.",
			              "Paskolintas Harvesteris: krovinys skolai.", 180);
		}
	}

	/* When harvester finishes unloading this first spice load, debt is cleared */
	if (harvester->amount == 0) {
		he->harvesterLoanDebt = 0;
		he->harvesterLoanNotified = 0;
		if (refinery->o.houseID == g_playerHouseID) {
			Balance_Toast("Harvester loan repaid!", "Harvesterio skola grąžinta!", 150);
		}
	}
	return true; /* Intercept credits for debt repayment */
}

/* --- Phase 3: Stealth, Fremen, Saboteur --- */

static void Balance_RefreshStealthDetection(void)
{
	typedef struct TurretEntry {
		uint16 packed;
		uint8  houseID;
		uint8  detectRange;
	} TurretEntry;
	TurretEntry turrets[64];
	int turretCount = 0;
	bool turretsCollected = false;

	PoolFindStruct find;
	find.houseID = HOUSE_INVALID;
	find.index   = 0xFFFF;
	find.type    = 0xFFFF;

	while (true) {
		Unit *u = Unit_Find(&find);
		if (u == NULL) break;
		if (u->o.index >= UNIT_INDEX_MAX) continue;
		UnitExt *ext = &g_unitExt[u->o.index];
		if (!ext->isStealthed) {
			ext->stealthDetectedMask = 0xFF;
			continue;
		}
		if (u->o.flags.s.isNotOnMap) {
			ext->stealthDetectedMask = (uint8)(1u << Unit_GetHouseID(u));
			continue;
		}

		if (!turretsCollected) {
			turretsCollected = true;
			PoolFindStruct sfind;
			sfind.houseID = HOUSE_INVALID;
			sfind.index   = 0xFFFF;
			sfind.type    = 0xFFFF;
			while (turretCount < 64) {
				Structure *s = Structure_Find(&sfind);
				if (s == NULL) break;
				if (s->o.type != STRUCTURE_TURRET && s->o.type != STRUCTURE_ROCKET_TURRET) continue;
				turrets[turretCount].packed = Tile_PackTile(s->o.position);
				turrets[turretCount].houseID = s->o.houseID;
				turrets[turretCount].detectRange = (s->o.type == STRUCTURE_ROCKET_TURRET) ? 7u : 5u;
				turretCount++;
			}
		}

		uint8 uHouse = Unit_GetHouseID(u);
		uint8 mask = (uint8)(1u << uHouse);
		uint16 uPacked = Tile_PackTile(u->o.position);
		int ux = Tile_GetPackedX(uPacked);
		int uy = Tile_GetPackedY(uPacked);

		for (int ti = 0; ti < turretCount; ti++) {
			if (House_AreAllied(turrets[ti].houseID, uHouse)) continue;
			uint16 dist = Tile_GetDistancePacked(uPacked, turrets[ti].packed);
			if (dist <= turrets[ti].detectRange) {
				mask |= (uint8)(1u << turrets[ti].houseID);
			}
		}

		/* Any enemy normal unit within 1 tile (Chebyshev <= 1) reveals stealthed units */
		PoolFindStruct ufind;
		ufind.houseID = HOUSE_INVALID;
		ufind.index   = 0xFFFF;
		ufind.type    = 0xFFFF;
		while (true) {
			Unit *other = Unit_Find(&ufind);
			if (other == NULL) break;
			if (other == u || other->o.flags.s.isNotOnMap) continue;
			if (!g_table_unitInfo[other->o.type].flags.isNormalUnit) continue;
			uint8 oHouse = Unit_GetHouseID(other);
			if (House_AreAllied(oHouse, uHouse)) continue;

			uint16 oPacked = Tile_PackTile(other->o.position);
			int ox = Tile_GetPackedX(oPacked);
			int oy = Tile_GetPackedY(oPacked);
			int dx = (ux > ox) ? (ux - ox) : (ox - ux);
			int dy = (uy > oy) ? (uy - oy) : (oy - uy);
			if (dx <= 1 && dy <= 1) {
				mask |= (uint8)(1u << oHouse);
			}
		}

		if (ext->stealthDetectedMask != mask) {
			ext->stealthDetectedMask = mask;
			Unit_UpdateMap(2, u);
		}
	}
}

bool Balance_IsUnitVisibleToHouse(const Unit *u, uint8 viewerHouseID)
{
	if (!Balance_IsEnabled()) return true;
	if (u == NULL || u->o.index >= UNIT_INDEX_MAX) return true;
	const UnitExt *ext = &g_unitExt[u->o.index];
	if (!ext->isStealthed) return true;
	if (viewerHouseID >= HOUSE_MAX) return true;
	if (House_AreAllied(Unit_GetHouseID((Unit *)u), viewerHouseID)) return true;
	return ((ext->stealthDetectedMask & (uint8)(1u << viewerHouseID)) != 0);
}

bool Balance_HasAliveFremen(uint8 houseID)
{
	if (!Balance_IsEnabled() || houseID >= HOUSE_MAX) return false;
	if (g_pendingFremen[houseID].active) return true;

	if (s_fremenCacheTick != g_timerGame) {
		uint8 mask = 0;
		PoolFindStruct find;
		find.houseID = HOUSE_INVALID;
		find.index   = 0xFFFF;
		find.type    = 0xFFFF;
		while (true) {
			Unit *u = Unit_Find(&find);
			if (u == NULL) break;
			if (u->o.index < UNIT_INDEX_MAX && g_unitExt[u->o.index].isFremen) {
				uint8 uh = Unit_GetHouseID(u);
				if (uh < HOUSE_MAX) mask |= (uint8)(1u << uh);
			}
		}
		s_fremenAliveMask = mask;
		s_fremenCacheTick = g_timerGame;
	}
	return ((s_fremenAliveMask & (uint8)(1u << houseID)) != 0);
}

static uint16 Balance_FindFreeFootTileNear(uint16 centerPacked)
{
	static const int8 offsets[9][2] = {
		{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1},
		{1, 1}, {-1, 1}, {1, -1}, {-1, -1}
	};
	int cx = Tile_GetPackedX(centerPacked);
	int cy = Tile_GetPackedY(centerPacked);

	for (int i = 0; i < 9; i++) {
		int nx = cx + offsets[i][0];
		int ny = cy + offsets[i][1];
		if (nx < 1 || ny < 1 || nx >= 63 || ny >= 63) continue;
		uint16 p = Tile_PackXY((uint16)nx, (uint16)ny);
		if (!Map_IsValidPosition(p)) continue;
		if (g_map[p].hasStructure || g_map[p].hasUnit) continue;
		uint16 lst = Map_GetLandscapeType(p);
		if (lst == LST_ENTIRELY_MOUNTAIN || lst == LST_WALL) continue;
		return p;
	}
	return centerPacked;
}

bool Balance_LaunchFremenDrop(uint8 houseID, uint16 packedTile)
{
	if (houseID >= HOUSE_MAX) return false;
	if (!Map_IsValidPosition(packedTile)) return false;

	House *h = House_Get_ByIndex(houseID);
	if (h != NULL && h->flags.human && !Map_IsPositionUnveiled(packedTile)) {
		Balance_Toast("Select an unveiled tile for Fremen!", "Pasirinkite atidengtą vietą Fremenams!", 120);
		return false;
	}

	/* Verify house still owns a Palace before activating Fremen drop */
	PoolFindStruct pfind;
	pfind.houseID = houseID;
	pfind.index   = 0xFFFF;
	pfind.type    = STRUCTURE_PALACE;
	Structure *pal = Structure_Find(&pfind);
	if (pal == NULL) return false;

	g_pendingFremen[houseID].active = 1;
	g_pendingFremen[houseID].houseID = houseID;
	g_pendingFremen[houseID].targetTile = packedTile;
	g_pendingFremen[houseID].ticksLeft = FREMEN_DROP_TICKS;
	s_fremenCacheTick = 0xFFFFFFFFu;

	/* Reset this house's Palace countdown (it will pause until all 3 Fremen squads die) */
	uint16 cd = Balance_GetSpecialCountDown(houseID);
	while (pal != NULL) {
		pal->countDown = cd;
		pal = Structure_Find(&pfind);
	}

	tile32 pos = Tile_Center(Tile_UnpackTile(packedTile));
	Explosion_Start(EXPLOSION_SAND_BURST, pos);
	Voice_PlayAtTile(63, pos);

	if (houseID == g_playerHouseID) {
		Balance_Toast("Fremen emerging from the sand!", "Fremenai išlenda iš po smėlio!", 120);
	}
	return true;
}

static bool Balance_QueueWormCall(uint8 houseID, uint16 targetTile)
{
	for (int i = 0; i < MAX_PENDING_WORMS; i++) {
		if (!g_pendingWorms[i].active) {
			g_pendingWorms[i].active = 1;
			g_pendingWorms[i].houseID = houseID;
			g_pendingWorms[i].targetTile = targetTile;
			g_pendingWorms[i].ticksLeft = WORM_CALL_TICKS;

			tile32 pos = Tile_Center(Tile_UnpackTile(targetTile));
			Explosion_Start(EXPLOSION_SAND_BURST, pos);

			if (houseID == g_playerHouseID) {
				Sound_Output_Feedback(37);
				Balance_Toast("Thumper placed! Sandworm in 10s!", "Thumperis padėtas! Kirmėlė po 10 sek.!", 180);
			} else {
				/* Warn player whenever enemy Atreides Fremen place a Thumper */
				Sound_Output_Feedback(37);
				Voice_Play(63);
				Balance_Toast("Warning: Enemy Thumper calling Sandworm!", "Įspėjimas: Priešo Thumperis kviečia kirmėlę!", 240);
			}
			return true;
		}
	}
	return false;
}

static Unit *Balance_FindSelectedStealthedFremenWithWorm(void)
{
	if (!Balance_IsEnabled()) return NULL;
	if (g_playerHouseID < HOUSE_MAX && g_houseExt[g_playerHouseID].fremenWaveWormUsed) return NULL;
	if (g_selectedUnitsCount > 0) {
		for (uint16 i = 0; i < g_selectedUnitsCount; i++) {
			Unit *u = g_selectedUnits[i];
			if (u == NULL || !u->o.flags.s.allocated || u->o.flags.s.isNotOnMap) continue;
			if (Unit_GetHouseID(u) != g_playerHouseID) continue;
			if (u->o.index < UNIT_INDEX_MAX &&
			    g_unitExt[u->o.index].isFremen &&
			    g_unitExt[u->o.index].isStealthed &&
			    !g_unitExt[u->o.index].fremenWormUsed) {
				return u;
			}
		}
	} else if (g_unitSelected != NULL) {
		Unit *u = g_unitSelected;
		if (u->o.flags.s.allocated && !u->o.flags.s.isNotOnMap &&
		    Unit_GetHouseID(u) == g_playerHouseID &&
		    u->o.index < UNIT_INDEX_MAX &&
		    g_unitExt[u->o.index].isFremen &&
		    g_unitExt[u->o.index].isStealthed &&
		    !g_unitExt[u->o.index].fremenWormUsed) {
			return u;
		}
	}
	return NULL;
}

bool Balance_CanSelectedFremenCallWorm(void)
{
	return (Balance_FindSelectedStealthedFremenWithWorm() != NULL);
}

bool Balance_SelectedFremenCallWorm(void)
{
	Unit *u = Balance_FindSelectedStealthedFremenWithWorm();
	if (u == NULL) return false;

	uint16 tile = Tile_PackTile(u->o.position);
	if (!Balance_QueueWormCall(g_playerHouseID, tile)) return false;

	/* Only 1 Thumper / Sandworm total per Fremen wave across all 3 squads */
	if (g_playerHouseID < HOUSE_MAX) g_houseExt[g_playerHouseID].fremenWaveWormUsed = 1;
	PoolFindStruct ffind = { g_playerHouseID, 0xFFFF, 0xFFFF };
	for (Unit *fu = Unit_Find(&ffind); fu != NULL; fu = Unit_Find(&ffind)) {
		if (fu->o.index < UNIT_INDEX_MAX && g_unitExt[fu->o.index].isFremen) {
			g_unitExt[fu->o.index].fremenWormUsed = 1;
		}
	}
	return true;
}

void Balance_SaboteurSplash(tile32 pos, uint8 houseID, Structure *excludeStruct)
{
	uint16 centerPacked = Tile_PackTile(pos);
	PoolFindStruct find;

	/* Damage adjacent structures */
	find.houseID = HOUSE_INVALID;
	find.index   = 0xFFFF;
	find.type    = 0xFFFF;
	while (true) {
		Structure *s = Structure_Find(&find);
		if (s == NULL) break;
		if (s == excludeStruct) continue;
		if (s->o.type == STRUCTURE_SLAB_1x1 || s->o.type == STRUCTURE_SLAB_2x2) continue;
		uint16 sPacked = Tile_PackTile(s->o.position);
		uint16 dist = Tile_GetDistancePacked(centerPacked, sPacked);
		if (dist <= 3) {
			uint16 dmg = (dist <= 1) ? 240u : 150u;
			Structure_Damage(s, dmg, 0);
		}
	}

	/* Damage nearby units */
	find.houseID = HOUSE_INVALID;
	find.index   = 0xFFFF;
	find.type    = 0xFFFF;
	while (true) {
		Unit *u = Unit_Find(&find);
		if (u == NULL) break;
		if (!g_table_unitInfo[u->o.type].flags.isNormalUnit) continue;
		if (u->o.type == UNIT_SABOTEUR && Unit_GetHouseID(u) == houseID) continue;
		uint16 uPacked = Tile_PackTile(u->o.position);
		uint16 dist = Tile_GetDistancePacked(centerPacked, uPacked);
		if (dist <= 2) {
			Unit_Damage(u, 120u, 0);
		}
	}
}

void Balance_SaboteurDetonateOnStructure(Unit *saboteur, Structure *target)
{
	if (target == NULL) return;
	uint8 sabHouse = (saboteur != NULL) ? Unit_GetHouseID(saboteur) : HOUSE_ORDOS;
	uint8 victimHouse = target->o.houseID;
	tile32 blastPos = Tile_Center(target->o.position);

	/* Special Radar Outpost sabotage effect */
	if (target->o.type == STRUCTURE_OUTPOST && victimHouse < HOUSE_MAX && sabHouse < HOUSE_MAX) {
		g_houseExt[victimHouse].radarBlackout = 1;
		g_houseExt[sabHouse].enemyRevealTicks = 18000; /* 5 min reveal + stays while blackout active */

		House *vh = House_Get_ByIndex(victimHouse);
		if (vh != NULL) {
			vh->flags.radarActivated = false;
			House_UpdateRadarState(vh);
		}

		/* Immediately unveil all victim units on the map if player launched the sabotage */
		if (sabHouse == g_playerHouseID) {
			PoolFindStruct ufind;
			ufind.houseID = victimHouse;
			ufind.index   = 0xFFFF;
			ufind.type    = 0xFFFF;
			while (true) {
				Unit *eu = Unit_Find(&ufind);
				if (eu == NULL) break;
				if (!eu->o.flags.s.isNotOnMap && g_table_unitInfo[eu->o.type].flags.isNormalUnit) {
					Tile_RemoveFogInRadius(eu->o.position, 2);
				}
			}
			Balance_Toast("Enemy Radar destroyed! Units revealed!",
			              "Priešo radaras sunaikintas! Priešai matomi!", 240);
		} else if (victimHouse == g_playerHouseID) {
			Balance_Toast("Sabotage! Radar offline until rebuilt!",
			              "Diversija! Radaras išjungtas kol nepastatytas!", 240);
		}
	}

	/* Guaranteed destruction of target structure + splash */
	Explosion_Start(EXPLOSION_STRUCTURE, blastPos);
	Explosion_Start(EXPLOSION_IMPACT_EXPLODE, blastPos);
	Voice_PlayAtTile(54, blastPos);

	Structure_Damage(target, target->o.hitpoints + 2000u, 0);
	Balance_SaboteurSplash(blastPos, sabHouse, target);
}

void Balance_OnStructurePlaced(Structure *s)
{
	Balance_InvalidateCaches();
	if (s == NULL || s->o.houseID >= HOUSE_MAX) return;
	if (s->o.type == STRUCTURE_OUTPOST) {
		if (g_houseExt[s->o.houseID].radarBlackout) {
			g_houseExt[s->o.houseID].radarBlackout = 0;
			House *h = House_Get_ByIndex(s->o.houseID);
			if (h != NULL) House_UpdateRadarState(h);
			if (s->o.houseID == g_playerHouseID) {
				Balance_Toast("New Outpost online: Radar restored!", "Naujas radaras veikia!", 150);
			}
		}
	}
}

bool Balance_IsRadarBlackedOut(uint8 houseID)
{
	if (!Balance_IsEnabled() || houseID >= HOUSE_MAX) return false;
	return (g_houseExt[houseID].radarBlackout != 0);
}

bool Balance_IsEnemyRevealed(uint8 viewerHouseID, uint8 targetHouseID)
{
	if (!Balance_IsEnabled() || viewerHouseID >= HOUSE_MAX || targetHouseID >= HOUSE_MAX) return false;
	if (House_AreAllied(viewerHouseID, targetHouseID)) return false;
	if (g_houseExt[targetHouseID].radarBlackout) return true;
	return (g_houseExt[viewerHouseID].enemyRevealTicks > 0);
}

/* --- Phase 4: Devastator Fuse & Wall 5-tile Drag --- */

bool Balance_StartDevastatorFuse(Unit *u)
{
	if (!Balance_IsEnabled()) return false;
	if (u == NULL || u->o.type != UNIT_DEVASTATOR || u->o.index >= UNIT_INDEX_MAX) return false;
	UnitExt *ext = &g_unitExt[u->o.index];
	if (ext->destructTimer > 0) return true; /* Already ticking */

	ext->destructTimer = DEVASTATOR_FUSE_TICKS;
	if (g_activeDevastatorFuses < 255) g_activeDevastatorFuses++;
	Voice_PlayAtTile(42, u->o.position);
	if (Unit_GetHouseID(u) == g_playerHouseID) {
		Balance_Toast("Devastator self-destruct in 5s!",
		              "Devastator susinaikinimas po 5 sek.!", 180);
	}
	return true;
}

void Balance_WallDragUpdate(uint16 cursorTile)
{
	if (!g_wallDrag.active) return;
	if (!Map_IsValidPosition(cursorTile)) return;
	g_wallDrag.endTile = cursorTile;
}

int Balance_WallDragGetTiles(uint16 outTiles[5])
{
	if (!g_wallDrag.active || outTiles == NULL) return 0;

	int sx = Tile_GetPackedX(g_wallDrag.startTile);
	int sy = Tile_GetPackedY(g_wallDrag.startTile);
	int ex = Tile_GetPackedX(g_wallDrag.endTile);
	int ey = Tile_GetPackedY(g_wallDrag.endTile);

	int dx = ex - sx;
	int dy = ey - sy;
	int adx = (dx < 0) ? -dx : dx;
	int ady = (dy < 0) ? -dy : dy;

	int stepX = 0, stepY = 0, len = 1;
	if (adx >= ady) {
		stepX = (dx > 0) ? 1 : ((dx < 0) ? -1 : 0);
		len = adx + 1;
	} else {
		stepY = (dy > 0) ? 1 : ((dy < 0) ? -1 : 0);
		len = ady + 1;
	}
	if (len > 5) len = 5;
	if (len < 1) len = 1;

	int count = 0;
	for (int i = 0; i < len; i++) {
		int tx = sx + stepX * i;
		int ty = sy + stepY * i;
		if (tx < 1 || ty < 1 || tx >= 63 || ty >= 63) break;
		uint16 p = Tile_PackXY((uint16)tx, (uint16)ty);
		if (!Map_IsValidPosition(p)) break;
		outTiles[count++] = p;
	}
	return count;
}

void Balance_WallDragCancel(void)
{
	g_wallDrag.active = 0;
	g_wallDrag.startTile = 0;
	g_wallDrag.endTile = 0;
}

/* --- Main Per-Tick Update --- */

static void Balance_TickSpiceBlooms(uint16 step)
{
	/* More frequent Spice Blooms after campaign Level 3 */
	if (g_campaignID < 3) return;

	if (s_spiceBloomTimer > step) {
		s_spiceBloomTimer -= step;
		return;
	}
	s_spiceBloomTimer = 3000; /* ~50 seconds */

	const MapInfo *mi = &g_mapInfos[g_scenario.mapScale];
	uint16 bloomCount = 0;
	for (uint16 y = mi->minY; y < mi->minY + mi->sizeY; y++) {
		for (uint16 x = mi->minX; x < mi->minX + mi->sizeX; x++) {
			uint16 p = Tile_PackXY(x, y);
			if (g_map[p].groundTileID == g_bloomTileID || g_map[p].groundTileID == g_bloomTileID + 1) {
				bloomCount++;
			}
		}
	}
	if (bloomCount >= 8) return;

	for (int tries = 0; tries < 40; tries++) {
		uint16 rx = mi->minX + (Tools_Random_256() % mi->sizeX);
		uint16 ry = mi->minY + (Tools_Random_256() % mi->sizeY);
		uint16 p = Tile_PackXY(rx, ry);
		if (!Map_IsValidPosition(p)) continue;
		if (g_map[p].hasUnit || g_map[p].hasStructure) continue;
		if (Map_GetLandscapeType(p) != LST_NORMAL_SAND) continue;

		g_map[p].groundTileID = g_bloomTileID;
		Map_Update(p, 0, false);
		Map_UpdateMinimapPosition(p, false);
		break;
	}
}

static uint16 Balance_CountLinkedHarvesters(uint16 startUnitIndex)
{
	uint16 count = 0;
	uint16 uid = startUnitIndex;
	for (int guard = 0; guard < 16 && uid < UNIT_INDEX_MAX; guard++) {
		Unit *lu = Unit_Get_ByIndex(uid);
		if (lu == NULL || !lu->o.flags.s.allocated) break;
		if (lu->o.type == UNIT_HARVESTER) count++;
		if (lu->o.linkedID == 0xFF || lu->o.linkedID == uid) break;
		uid = lu->o.linkedID;
	}
	return count;
}

uint16 Balance_CountHouseHarvesters(uint8 houseID)
{
	House *h = House_Get_ByIndex(houseID);
	if (h == NULL) return 0;

	uint16 harvCount = h->harvestersIncoming;

	/* 1. Harvesters currently on the map */
	PoolFindStruct find;
	find.houseID = houseID;
	find.index   = 0xFFFF;
	find.type    = UNIT_HARVESTER;
	while (Unit_Find(&find) != NULL) {
		harvCount++;
	}

	/* 2. Harvesters unloading in Refinery, repairing in Repair Facility, or building in Heavy Factory */
	find.houseID = houseID;
	find.index   = 0xFFFF;
	find.type    = 0xFFFF;
	while (true) {
		Structure *s = Structure_Find(&find);
		if (s == NULL) break;
		if (s->o.type == STRUCTURE_CONSTRUCTION_YARD) continue;
		if (s->o.linkedID == 0xFF) continue;
		harvCount += Balance_CountLinkedHarvesters(s->o.linkedID);
	}

	/* 3. Harvesters carried by Carryalls or Starport Frigates */
	find.houseID = houseID;
	find.index   = 0xFFFF;
	find.type    = UNIT_CARRYALL;
	while (true) {
		Unit *c = Unit_Find(&find);
		if (c == NULL) break;
		if (c->o.linkedID == 0xFF) continue;
		harvCount += Balance_CountLinkedHarvesters(c->o.linkedID);
	}

	find.houseID = houseID;
	find.index   = 0xFFFF;
	find.type    = UNIT_FRIGATE;
	while (true) {
		Unit *f = Unit_Find(&find);
		if (f == NULL) break;
		if (f->o.linkedID == 0xFF) continue;
		harvCount += Balance_CountLinkedHarvesters(f->o.linkedID);
	}

	/* 4. Harvesters queued in Starport waiting for Frigate */
	if (h->starportLinkedID != 0xFFFF) {
		harvCount += Balance_CountLinkedHarvesters(h->starportLinkedID);
	}

	return harvCount;
}

static void Balance_TickHarvesterLoans(uint16 step)
{
	if (g_playerHouse == NULL || g_playerHouseID >= HOUSE_MAX) return;
	House *h = g_playerHouse;
	HouseExt *he = &g_houseExt[g_playerHouseID];

	/* Loan system triggers at most once per mission */
	if (he->harvesterLoanUsed) {
		he->harvesterLoanTimer = 0;
		return;
	}

	/* Count all player Harvesters (on map, unloading in Refinery, repairing, in Carryall/Frigate, building, incoming) */
	uint16 harvCount = Balance_CountHouseHarvesters(g_playerHouseID);
	if (harvCount > 0) {
		he->hadHarvester = 1;
		he->harvesterLoanTimer = 0;
		return;
	}

	/* Only activate after the player has already owned a Harvester in this mission */
	if (!he->hadHarvester) {
		he->harvesterLoanTimer = 0;
		return;
	}

	/* Check current Refinery and Heavy Factory presence directly */
	Structure *refinery = NULL;
	bool hasHeavyFactory = false;
	PoolFindStruct find;
	find.houseID = g_playerHouseID;
	find.index   = 0xFFFF;
	find.type    = 0xFFFF;
	while (true) {
		Structure *s = Structure_Find(&find);
		if (s == NULL) break;
		if (s->o.type == STRUCTURE_REFINERY && refinery == NULL) refinery = s;
		if (s->o.type == STRUCTURE_HEAVY_VEHICLE) hasHeavyFactory = true;
	}

	/* Need at least one Refinery to receive and unload a loan Harvester */
	if (refinery == NULL) {
		he->harvesterLoanTimer = 0;
		return;
	}

	/* If player has a Heavy Factory and enough credits to buy a Harvester themselves, do not loan */
	uint16 harvCost = g_table_unitInfo[UNIT_HARVESTER].o.buildCredits;
	if (hasHeavyFactory && h->credits >= harvCost) {
		he->harvesterLoanTimer = 0;
		return;
	}

	if (he->harvesterLoanTimer == 0) {
		he->harvesterLoanTimer = HARVESTER_LOAN_TICKS;
		Balance_Toast("No Harvester! House loan arriving in 30s.",
		              "Nėra Harvesterio! Paskola atvyks po 30 sek.", 180);
		return;
	}

	if (he->harvesterLoanTimer > step) {
		he->harvesterLoanTimer -= step;
		return;
	}
	he->harvesterLoanTimer = 0;

	tile32 spawnPos;
	uint16 freeTile = Structure_FindFreePosition(refinery, false);
	if (freeTile != 0) {
		spawnPos = Tile_Center(Tile_UnpackTile(freeTile));
	} else {
		spawnPos = Tile_Center(refinery->o.position);
	}

	Unit *harv = Unit_Create(UNIT_INDEX_INVALID, UNIT_HARVESTER, g_playerHouseID, spawnPos, 0);
	if (harv != NULL) {
		Unit_SetAction(harv, ACTION_HARVEST);
		he->harvesterLoanUsed = 1;
		he->harvesterLoanDebt = 1;
		he->harvesterLoanNotified = 0;
		Balance_Toast("Loan Harvester arrived! First load repays debt.",
		              "Paskolintas Harvesteris atvyko! Krovinys skolai.", 210);
	} else {
		/* Pool temporarily full; retry in 5s */
		he->harvesterLoanTimer = 300;
	}
}

static void Balance_TickFremenDrops(uint16 step)
{
	for (uint8 houseID = 0; houseID < HOUSE_MAX; houseID++) {
		PendingFremenDrop *drop = &g_pendingFremen[houseID];
		if (!drop->active) continue;

		if (drop->ticksLeft > 0) {
			uint16 next = (drop->ticksLeft > step) ? (drop->ticksLeft - step) : 0;
			if ((drop->ticksLeft / 30u) != (next / 30u)) {
				Explosion_Start(EXPLOSION_SAND_BURST, Tile_Center(Tile_UnpackTile(drop->targetTile)));
			}
			drop->ticksLeft = next;
			continue;
		}

		drop->active = 0;
		g_houseExt[houseID].fremenWaveWormUsed = 0;
		s_fremenCacheTick = 0xFFFFFFFFu;
		House *h = House_Get_ByIndex(houseID);
		bool isHuman = (h != NULL && h->flags.human);

		for (int i = 0; i < 3; i++) {
			uint16 spawnTile = Balance_FindFreeFootTileNear(drop->targetTile);
			tile32 pos = Tile_Center(Tile_UnpackTile(spawnTile));
			Unit *u = Unit_Create(UNIT_INDEX_INVALID, UNIT_TROOPERS, houseID, pos, (int8)(Tools_Random_256() & 0xFF));
			if (u == NULL) continue;

			if (u->o.index < UNIT_INDEX_MAX) {
				g_unitExt[u->o.index].isFremen = 1;
				g_unitExt[u->o.index].isStealthed = 1;
				g_unitExt[u->o.index].fremenWormUsed = 0;
				g_unitExt[u->o.index].stealthDetectedMask = (uint8)(1u << houseID);
			}

			Explosion_Start(EXPLOSION_SAND_BURST, pos);
			if (isHuman) {
				Unit_SetAction(u, ACTION_STOP); /* Hold fire while stealthed */
				Tile_RemoveFogInRadius(pos, 3);
			} else {
				/* AI Fremen: first squad may summon a worm near enemy, others hunt */
				if (i == 0 && !g_unitExt[u->o.index].fremenWormUsed) {
					g_unitExt[u->o.index].fremenWormUsed = 1;
					Balance_QueueWormCall(houseID, spawnTile);
				}
				Unit_SetAction(u, ACTION_HUNT);
			}
		}
	}
}

static void Balance_TickPendingWorms(uint16 step)
{
	for (int i = 0; i < MAX_PENDING_WORMS; i++) {
		PendingWormCall *pw = &g_pendingWorms[i];
		if (!pw->active) continue;

		if (pw->ticksLeft > 0) {
			uint16 next = (pw->ticksLeft > step) ? (pw->ticksLeft - step) : 0;
			if ((pw->ticksLeft >= 300 && next < 300) || (pw->ticksLeft >= 120 && next < 120)) {
				Explosion_Start(EXPLOSION_SAND_BURST, Tile_Center(Tile_UnpackTile(pw->targetTile)));
			}
			pw->ticksLeft = next;
			continue;
		}

		pw->active = 0;
		tile32 pos = Tile_Center(Tile_UnpackTile(pw->targetTile));

		/* Find an existing Sandworm or spawn one near targetTile */
		Unit *worm = NULL;
		PoolFindStruct find;
		find.houseID = HOUSE_INVALID;
		find.index   = 0xFFFF;
		find.type    = UNIT_SANDWORM;
		worm = Unit_Find(&find);

		if (worm == NULL) {
			worm = Unit_Create(UNIT_INDEX_INVALID, UNIT_SANDWORM, HOUSE_FREMEN, pos, 0);
		}
		if (worm != NULL) {
			worm->o.flags.s.isNotOnMap = false;
			Unit_SetPosition(worm, pos);
			worm->amount = 3;
			if (worm->o.index < UNIT_INDEX_MAX) {
				/* Already announced when Fremen summoned it */
				g_unitExt[worm->o.index].wormWarnTarget = 1;
				g_unitExt[worm->o.index].wormWarnTicks  = WORM_WARN_TICKS;
				g_unitExt[worm->o.index].wormWarnTile   = pw->targetTile;
			}
			Unit_SetAction(worm, ACTION_HUNT);
			Unit_SetDestination(worm, Tools_Index_Encode(pw->targetTile, IT_TILE));
			Explosion_Start(EXPLOSION_SANDWORM_SWALLOW, pos);
			Voice_PlayAtTile(63, pos);

			/* Eat closest non-allied ground unit within 2 tiles immediately on arrival */
			Unit *victim = NULL;
			uint16 bestDist = 0xFFFF;
			find.houseID = HOUSE_INVALID;
			find.index   = 0xFFFF;
			find.type    = 0xFFFF;
			while (true) {
				Unit *u = Unit_Find(&find);
				if (u == NULL) break;
				if (u == worm || u->o.flags.s.isNotOnMap) continue;
				if (!g_table_unitInfo[u->o.type].flags.isGroundUnit) continue;
				if (u->o.index < UNIT_INDEX_MAX && g_unitExt[u->o.index].isFremen) continue;
				uint16 d = Tile_GetDistancePacked(pw->targetTile, Tile_PackTile(u->o.position));
				if (d <= 2 && d < bestDist) {
					bestDist = d;
					victim = u;
				}
			}
			if (victim != NULL) {
				Explosion_Start(EXPLOSION_SANDWORM_SWALLOW, victim->o.position);
				Unit_Remove(victim);
			}
		}
	}
}

void Balance_Tick(void)
{
	if (!Balance_IsEnabled() || g_debugScenario) return;

	uint32 delta = 1u;
	if (s_lastBalanceTick != 0) {
		uint32 prevTick = s_lastBalanceTick - 1u;
		if (g_timerGame <= prevTick) {
			if ((prevTick - g_timerGame) < 600u) return;
			delta = 1u;
		} else {
			delta = g_timerGame - prevTick;
			if (delta > 6u) delta = 6u;
		}
	}
	s_lastBalanceTick = g_timerGame + 1u;
	uint16 step = (uint16)delta;

	/* Enemy reveal countdown */
	for (uint8 h = 0; h < HOUSE_MAX; h++) {
		if (g_houseExt[h].enemyRevealTicks > 0) {
			g_houseExt[h].enemyRevealTicks = (g_houseExt[h].enemyRevealTicks > step) ? (g_houseExt[h].enemyRevealTicks - step) : 0;
		}
	}

	/* Refresh stealth detection & check newly unveiled Sandworms every ~6 ticks (10 Hz) */
	s_stealthRefreshTick += (uint8)step;
	if (s_stealthRefreshTick >= 6) {
		s_stealthRefreshTick %= 6;
		Balance_RefreshStealthDetection();

		PoolFindStruct wfind;
		wfind.houseID = HOUSE_INVALID;
		wfind.index   = 0xFFFF;
		wfind.type    = UNIT_SANDWORM;
		while (true) {
			Unit *wu = Unit_Find(&wfind);
			if (wu == NULL) break;
			if (wu->o.flags.s.isNotOnMap) continue;
			uint16 wp = Tile_PackTile(wu->o.position);
			if (Map_IsValidPosition(wp) && Map_IsPositionUnveiled(wp)) {
				Balance_OnSandwormSpotted(wu);
			}
		}
	}

	Balance_TickSpiceBlooms(step);
	Balance_TickHarvesterLoans(step);
	Balance_TickFremenDrops(step);
	Balance_TickPendingWorms(step);
}
