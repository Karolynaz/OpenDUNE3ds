/** @file src/balance_3ds.h Enhanced gameplay balance, superweapons, stealth, and QoL state for 3DS & DSi. */

#ifndef BALANCE_3DS_H
#define BALANCE_3DS_H

#include <stdio.h>
#include "types.h"
#include "unit.h"
#include "structure.h"
#include "house.h"
#include "pool/unit.h"

#define MAX_PENDING_WORMS  8
#define ORNITHOPTER_MAX_AMMO 6
#define WORM_WARN_TICKS    300  /* 5 seconds at 60 Hz */
#define WORM_CALL_TICKS    600  /* 10 seconds at 60 Hz */
#define FREMEN_DROP_TICKS  90   /* 1.5 seconds sand vibration */
#define DEVASTATOR_FUSE_TICKS 300 /* 5 seconds self-destruct timer */
#define DEVIATOR_LOCK_TICKS 1800  /* 30 seconds minimum takeover */
#define HARVESTER_LOAN_TICKS 1800 /* 30 seconds loan timer */

typedef struct UnitExt {
	uint8  attackMoveActive;      /* 1 if unit is executing Attack-Move */
	uint16 attackMoveTile;        /* Final packed destination tile for Attack-Move */
	uint8  stuckCounter;          /* Blocked ticks for Harvester anti-deadlock */
	uint16 lastTilePacked;        /* Last packed tile for stuck tracking */
	uint8  repairRequested;       /* 1 if player requested Carryall/Repair pickup */

	uint16 wormWarnTicks;         /* Sandworm one-time 5s radar alert ping (300..0) */
	uint16 wormWarnTile;          /* Packed tile where Sandworm first appeared */
	uint16 wormWarnTarget;        /* 1 if player was already warned once about this Sandworm */

	uint8  isFremen;              /* 1 if Atreides Palace Fremen squad */
	uint8  isStealthed;           /* 1 if cloaked (Fremen before firing / Saboteur) */
	uint8  fremenWormUsed;        /* 1 if Fremen squad already called a worm */
	uint8  stealthDetectedMask;   /* Bitmask of houses detecting this unit */

	uint16 destructTimer;         /* Devastator 5s fuse countdown; 0 = inactive */
	uint16 deviationLockTicks;    /* Minimum 30s lock before hit can revert deviation */
	uint8  ammo;                  /* Ornithopter remaining rockets */
	uint8  rearming;              /* 1 if Ornithopter is returning to High Tech Factory */
	uint16 rearmTimer;            /* Hover ticks at High Tech Factory */
	uint16 stationaryTicks;       /* Consecutive stationary ticks (heavy tank accuracy) */
} UnitExt;

typedef struct HouseExt {
	uint16 harvesterLoanTimer;    /* Countdown before free loan Harvester */
	uint8  harvesterLoanDebt;     /* 0 = none, 1 = next load repays debt, 2 = repaying now */
	uint8  harvesterLoanNotified; /* Avoid toast spam during unload */
	uint8  hadHarvester;          /* 1 once house has owned at least one Harvester this mission */
	uint8  harvesterLoanUsed;     /* 1 once the one-time-per-mission loan Harvester was delivered */
	uint8  radarBlackout;         /* 1 if Saboteur destroyed Outpost -> disabled until new Outpost */
	uint16 enemyRevealTicks;      /* >0 when Saboteur destroyed enemy Outpost -> reveals all enemy units */
	uint8  fremenWaveWormUsed;    /* 1 once any Fremen squad in the current wave summoned a worm */
} HouseExt;

typedef struct PendingWormCall {
	uint8  active;
	uint8  houseID;
	uint16 targetTile;
	uint16 ticksLeft;
} PendingWormCall;

typedef struct PendingFremenDrop {
	uint8  active;
	uint8  houseID;
	uint16 targetTile;
	uint16 ticksLeft;
} PendingFremenDrop;

typedef struct WallDragState {
	uint8  active;
	uint16 startTile;
	uint16 endTile;
} WallDragState;

extern UnitExt g_unitExt[UNIT_INDEX_MAX];
extern HouseExt g_houseExt[HOUSE_MAX];
extern PendingWormCall g_pendingWorms[MAX_PENDING_WORMS];
extern PendingFremenDrop g_pendingFremen[HOUSE_MAX];
extern WallDragState g_wallDrag;
extern bool g_fremenTargetMode;
extern uint8 g_activeDevastatorFuses;

/* Lifecycle & Toggle */
bool   Balance_IsEnabled(void);
void   Balance_ApplyTables(bool enabled);
uint16 Balance_GetSpecialCountDown(uint8 houseID);
uint16 Balance_GetStarportDeliveryTime(uint8 houseID);
void   Balance_Init(void);
void Balance_ResetUnit(uint16 unitIndex, uint8 unitType);
void Balance_OnUnitFreed(uint16 unitIndex);
void Balance_Tick(void);

/* Save / Load optional D3DS chunk */
bool Balance_Save(FILE *fp);
bool Balance_Load(FILE *fp, uint32 length);

/* House perks & stat modifiers */
bool   Balance_IsTank(uint8 unitType);
uint16 Balance_GetUnitMaxHPForHouse(uint8 unitType, uint8 houseID);
uint16 Balance_GetUnitMaxHP(const Unit *u);
uint16 Balance_GetUnitBuildCredits(uint8 unitType, uint8 houseID);
uint16 Balance_AdjustSightRadius(uint16 baseRadius, uint8 houseID);
uint16 Balance_AdjustUnitSpeed(const Unit *u, uint16 speed);
uint16 Balance_AdjustUnitFireDamage(const Unit *attacker, uint16 damage);
uint16 Balance_AdjustDamageVsUnit(uint16 baseDamage, uint16 originEncoded, const Unit *target);
uint16 Balance_AdjustDamageVsStructure(uint16 baseDamage, uint16 originEncoded, const Structure *target);

/* Phase 1: Attack-Move, Harvester danger/pathing, Carryall repair */
bool   Balance_CanAttackMove(const Unit *u);
void   Balance_SetAttackMove(Unit *u, uint16 packedTile);
void   Balance_ClearAttackMove(Unit *u);
uint16 Balance_GetTileDanger(uint16 packed, uint8 houseID);
bool   Balance_HasRepairableSelection(void);
bool   Balance_RequestCarryallRepair(void);

/* Phase 2: Sandworm appearance warning & Harvester loan */
bool   Balance_OnSandwormSpotted(Unit *worm);
uint16 Balance_CountHouseHarvesters(uint8 houseID);
bool   Balance_RefineSpiceCheckLoan(Structure *refinery, Unit *harvester, uint16 creditsStep);

/* Phase 3: Stealth, Fremen, Saboteur */
bool   Balance_IsUnitVisibleToHouse(const Unit *u, uint8 viewerHouseID);
bool   Balance_HasAliveFremen(uint8 houseID);
bool   Balance_LaunchFremenDrop(uint8 houseID, uint16 packedTile);
bool   Balance_CanSelectedFremenCallWorm(void);
bool   Balance_SelectedFremenCallWorm(void);
void   Balance_SaboteurDetonateOnStructure(Unit *saboteur, Structure *target);
void   Balance_SaboteurSplash(tile32 pos, uint8 houseID, Structure *excludeStruct);
void   Balance_OnStructurePlaced(Structure *s);
bool   Balance_IsRadarBlackedOut(uint8 houseID);
bool   Balance_IsEnemyRevealed(uint8 viewerHouseID, uint8 targetHouseID);

/* Phase 4: Devastator fuse, Wall drag, Ornithopter ammo */
bool   Balance_StartDevastatorFuse(Unit *u);
void   Balance_WallDragUpdate(uint16 cursorTile);
int    Balance_WallDragGetTiles(uint16 outTiles[5]);
void   Balance_WallDragCancel(void);

#endif /* BALANCE_3DS_H */
