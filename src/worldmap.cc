#include "worldmap.h"
#ifdef FALLOUT_VALIDATE_SAVES
#include "save_validator.h"
#endif
#include "worldmap_layout.h"

#include <assert.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "animation.h"
#include "art.h"
#include "automap.h"
#include "color.h"
#include "combat.h"
#include "combat_ai.h"
#include "content_config.h"
#include "critter.h"
#include "cycle.h"
#include "db.h"
#include "dbox.h"
#include "debug.h"
#include "display_monitor.h"
#include "draw.h"
#include "game.h"
#include "game_config.h"
#include "game_mouse.h"
#include "game_movie.h"
#include "game_sound.h"
#include "game_vars.h"
#include "input.h"
#include "interface.h"
#include "item.h"
#include "kb.h"
#include "map.h"
#include "memory.h"
#include "mouse.h"
#include "object.h"
#include "palette.h"
#include "party_member.h"
#include "perk.h"
#include "proto_instance.h"
#include "queue.h"
#include "random.h"
#include "scheduler.h"
#include "scripts.h"
#include "settings.h"
#include "sfall_global_scripts.h"
#include "sfall_script_hooks.h"
#include "skill.h"
#include "stat.h"
#include "string_parsers.h"
#include "svga.h"
#include "text_font.h"
#include "tile.h"
#include "window_manager.h"

namespace fallout {

static WorldmapLayout worldmapLayout;

#define CITY_NAME_SIZE (40)
#define TILE_WALK_MASK_NAME_SIZE (40)
#define ENTRANCE_LIST_CAPACITY (10)

// Up from 6 to handle `Tartar 3rd Floor 2` and `Livos Living Rooms` sfx
// configuration in Olympus.
#define MAP_AMBIENT_SOUND_EFFECTS_CAPACITY (7)
#define MAP_STARTING_POINTS_CAPACITY (15)

#define SUBTILE_GRID_WIDTH (7)
#define SUBTILE_GRID_HEIGHT (6)

#define WM_WINDOW_DIAL_Y (48)

#define WM_TOWN_LIST_Y (135)
#define WM_TOWN_LIST_WIDTH (119)

#define WM_TOWN_LIST_SCROLL_UP_Y (137)

#define WM_TOWN_LIST_SCROLL_DOWN_Y (152)

#define WM_WINDOW_CAR_FUEL_BAR_HEIGHT (70)

#define WM_TOWN_LIST_SLOT_HEIGHT (27)

#define WM_TILE_WIDTH (350)
#define WM_TILE_HEIGHT (300)

#define WM_SUBTILE_SIZE (50)

#define WM_VIEW_X (22)
#define WM_VIEW_Y (21)

enum EncounterSubInfoFlag : int {
    ENCOUNTER_SUBINFO_NONE = 0x00,
    ENCOUNTER_SUBINFO_DEAD = 0x01
};

inline EncounterSubInfoFlag& operator|=(EncounterSubInfoFlag& lhs, EncounterSubInfoFlag rhs)
{
    lhs = static_cast<EncounterSubInfoFlag>(static_cast<int>(lhs) | static_cast<int>(rhs));
    return lhs;
}

enum EncounterEntryFlag : int {
    ENCOUNTER_ENTRY_NONE = 0x00,
    ENCOUNTER_ENTRY_SPECIAL = 0x01
};

inline EncounterEntryFlag& operator|=(EncounterEntryFlag& lhs, EncounterEntryFlag rhs)
{
    lhs = static_cast<EncounterEntryFlag>(static_cast<int>(lhs) | static_cast<int>(rhs));
    return lhs;
}

enum EncounterFormationType : int {
    ENCOUNTER_FORMATION_TYPE_SURROUNDING,
    ENCOUNTER_FORMATION_TYPE_STRAIGHT_LINE,
    ENCOUNTER_FORMATION_TYPE_DOUBLE_LINE,
    ENCOUNTER_FORMATION_TYPE_WEDGE,
    ENCOUNTER_FORMATION_TYPE_CONE,
    ENCOUNTER_FORMATION_TYPE_HUDDLE,
    ENCOUNTER_FORMATION_TYPE_COUNT,
};

enum EncounterFrequencyType : int {
    ENCOUNTER_FREQUENCY_TYPE_NONE,
    ENCOUNTER_FREQUENCY_TYPE_RARE,
    ENCOUNTER_FREQUENCY_TYPE_UNCOMMON,
    ENCOUNTER_FREQUENCY_TYPE_COMMON,
    ENCOUNTER_FREQUENCY_TYPE_FREQUENT,
    ENCOUNTER_FREQUENCY_TYPE_FORCED,
    ENCOUNTER_FREQUENCY_TYPE_COUNT,
};

enum EncounterSceneryType : int {
    ENCOUNTER_SCENERY_TYPE_NONE,
    ENCOUNTER_SCENERY_TYPE_LIGHT,
    ENCOUNTER_SCENERY_TYPE_NORMAL,
    ENCOUNTER_SCENERY_TYPE_HEAVY,
    ENCOUNTER_SCENERY_TYPE_COUNT,
};

enum EncounterSituation : int {
    ENCOUNTER_SITUATION_NOTHING,
    ENCOUNTER_SITUATION_AMBUSH,
    ENCOUNTER_SITUATION_FIGHTING,
    ENCOUNTER_SITUATION_AND,
    ENCOUNTER_SITUATION_COUNT,
};

enum EncounterLogicalOperator : int {
    ENCOUNTER_LOGICAL_OPERATOR_NONE,
    ENCOUNTER_LOGICAL_OPERATOR_AND,
    ENCOUNTER_LOGICAL_OPERATOR_OR,
};

enum EncounterConditionType : int {
    ENCOUNTER_CONDITION_TYPE_NONE = 0,
    ENCOUNTER_CONDITION_TYPE_GLOBAL = 1,
    ENCOUNTER_CONDITION_TYPE_NUMBER_OF_CRITTERS = 2,
    ENCOUNTER_CONDITION_TYPE_RANDOM = 3,
    ENCOUNTER_CONDITION_TYPE_PLAYER = 4,
    ENCOUNTER_CONDITION_TYPE_DAYS_PLAYED = 5,
    ENCOUNTER_CONDITION_TYPE_TIME_OF_DAY = 6,
};

enum EncounterConditionalOperator : int {
    ENCOUNTER_CONDITIONAL_OPERATOR_NONE,
    ENCOUNTER_CONDITIONAL_OPERATOR_EQUAL,
    ENCOUNTER_CONDITIONAL_OPERATOR_NOT_EQUAL,
    ENCOUNTER_CONDITIONAL_OPERATOR_LESS_THAN,
    ENCOUNTER_CONDITIONAL_OPERATOR_GREATER_THAN,
    ENCOUNTER_CONDITIONAL_OPERATOR_COUNT,
    ENCOUNTER_CONDITIONAL_OPERATOR_FIRST = ENCOUNTER_CONDITIONAL_OPERATOR_NONE
};

inline EncounterConditionalOperator operator++(EncounterConditionalOperator& e, int)
{
    EncounterConditionalOperator result = e;
    e = static_cast<EncounterConditionalOperator>(static_cast<int>(e) + 1);
    return result;
}

enum EncounterRatioMode : int {
    ENCOUNTER_RATIO_MODE_USE_RATIO,
    ENCOUNTER_RATIO_MODE_SINGLE,
};

enum Daytime : int {
    DAY_PART_MORNING,
    DAY_PART_AFTERNOON,
    DAY_PART_NIGHT,
    DAY_PART_COUNT,
    DAY_PART_FIRST = DAY_PART_MORNING
};

enum LockState : int {
    LOCK_STATE_UNLOCKED,
    LOCK_STATE_LOCKED,
    LOCK_STATE_COUNT
};

enum SubtileState : int {
    SUBTILE_STATE_UNKNOWN,
    SUBTILE_STATE_KNOWN,
    SUBTILE_STATE_VISITED,
};

enum SubtileFill : int {
    SUBTILE_FILL_NONE,
    SUBTILE_FILL_N,
    SUBTILE_FILL_S,
    SUBTILE_FILL_E,
    SUBTILE_FILL_W,
    SUBTILE_FILL_NW,
    SUBTILE_FILL_NE,
    SUBTILE_FILL_SW,
    SUBTILE_FILL_SE,
    SUBTILE_FILL_COUNT,
};

typedef enum WorldMapEncounterFrm {
    WORLD_MAP_ENCOUNTER_FRM_RANDOM_BRIGHT,
    WORLD_MAP_ENCOUNTER_FRM_RANDOM_DARK,
    WORLD_MAP_ENCOUNTER_FRM_SPECIAL_BRIGHT,
    WORLD_MAP_ENCOUNTER_FRM_SPECIAL_DARK,
    WORLD_MAP_ENCOUNTER_FRM_COUNT,
} WorldMapEncounterFrm;

typedef enum WorldmapArrowFrm {
    WORLDMAP_ARROW_FRM_NORMAL,
    WORLDMAP_ARROW_FRM_PRESSED,
    WORLDMAP_ARROW_FRM_COUNT,
} WorldmapArrowFrm;

enum CitySize : int {
    CITY_SIZE_SMALL,
    CITY_SIZE_MEDIUM,
    CITY_SIZE_LARGE,
    CITY_SIZE_COUNT,
    CITY_SIZE_FIRST = CITY_SIZE_SMALL
};

inline CitySize operator++(CitySize& e, int)
{
    CitySize result = e;
    e = static_cast<CitySize>(static_cast<int>(e) + 1);
    return result;
}

typedef struct EntranceInfo {
    int state;
    int x;
    int y;
    Map map;
    MapElevation elevation;
    int tile;
    Rotation rotation;
} EntranceInfo;

typedef struct CityInfo {
    char name[CITY_NAME_SIZE];
    City areaId;
    int x;
    int y;
    CitySize size;
    CityState state;
    LockState lockState;
    VisitedState visitedState;
    int mapFid;
    int labelFid;
    int entrancesLength;
    EntranceInfo entrances[ENTRANCE_LIST_CAPACITY];
} CityInfo;

typedef struct MapAmbientSoundEffectInfo {
    char name[40];
    int chance;
} MapAmbientSoundEffectInfo;

typedef struct MapStartPointInfo {
    MapElevation elevation;
    int tile;
    Rotation rotation;
} MapStartPointInfo;

typedef struct MapInfo {
    char lookupName[40];
    int field_28;
    int field_2C;
    char mapFileName[40];
    char music[40];
    MapFlags flags;
    int ambientSoundEffectsLength;
    MapAmbientSoundEffectInfo ambientSoundEffects[MAP_AMBIENT_SOUND_EFFECTS_CAPACITY];
    int startPointsLength;
    MapStartPointInfo startPoints[MAP_STARTING_POINTS_CAPACITY];
} MapInfo;

typedef struct Terrain {
    char lookupName[40];
    int difficulty;
    int mapsLength;
    Map maps[20];
} Terrain;

typedef struct EncounterConditionEntry {
    EncounterConditionType type;
    EncounterConditionalOperator conditionalOperator;
    int param;
    int value;
} EncounterConditionEntry;

typedef struct EncounterCondition {
    int entriesLength;
    EncounterConditionEntry entries[3];
    EncounterLogicalOperator logicalOperators[2];
} EncounterCondition;

typedef struct EncounterTableSubEntry {
    int minimumCount;
    int maximumCount;
    int encounterIndex;
    EncounterSituation situation;
} EncounterTableSubEntry;

typedef struct EncounterTableEntry {
    EncounterEntryFlag flags;
    Map map;
    EncounterSceneryType scenery;
    int chance;
    int counter;
    EncounterCondition condition;
    int subEntiesLength;
    EncounterTableSubEntry subEntries[6];
} EncounterTableEntry;

typedef struct EncounterTable {
    char lookupName[40];
    int index;
    int mapsLength;
    Map maps[6];
    int field_48;
    int entriesLength;
    EncounterTableEntry entries[41];
} EncounterTable;

typedef struct EncounterItem {
    int pid;
    int minimumQuantity;
    int maximumQuantity;
    bool isEquipped;
} EncounterItem;

typedef struct EncounterEntry {
    char field_0[40];
    int field_28;
    EncounterRatioMode ratioMode;
    int ratio;
    int pid;
    EncounterSubInfoFlag flags;
    int distance;
    int tile;
    int itemsLength;
    EncounterItem items[10];
    int team;
    int scriptIdx;
    EncounterCondition condition;
} EncounterEntry;

typedef struct Encounter {
    char name[40];
    EncounterFormationType position;
    int spacing;
    int distance;
    int entriesLength;
    EncounterEntry entries[10];
} Encounter;

typedef struct SubtileInfo {
    int terrain;
    SubtileFill fill;
    EncounterFrequencyType encounterChance[DAY_PART_COUNT];
    int encounterType;
    SubtileState state;
} SubtileInfo;

// A worldmap tile is 7x6 area, thus consisting of 42 individual subtiles.
typedef struct TileInfo {
    int fid;
    CacheEntry* handle;
    unsigned char* data;
    char walkMaskName[TILE_WALK_MASK_NAME_SIZE];
    unsigned char* walkMaskData;
    int encounterDifficultyModifier;
    SubtileInfo subtiles[SUBTILE_GRID_HEIGHT][SUBTILE_GRID_WIDTH];
} TileInfo;

typedef struct CitySizeDescription {
    int fid;
    FrmImage frmImage;
} CitySizeDescription;

typedef struct WmGenData {
    City currentAreaId;
    int worldPosX;
    int worldPosY;
    SubtileInfo* currentSubtile;

    int dword_672E18;

    bool isWalking;
    int walkDestinationX;
    int walkDestinationY;
    int walkDistance;
    int walkLineDelta;
    int walkLineDeltaMainAxisStep;
    int walkLineDeltaCrossAxisStep;
    int walkWorldPosMainAxisStepX;
    int walkWorldPosCrossAxisStepX;
    int walkWorldPosMainAxisStepY;
    int walkWorldPosCrossAxisStepY;

    bool encounterIconIsVisible;
    Map encounterMapId;
    int encounterTableId;
    int encounterEntryId;
    int encounterCursorId;

    int oldWorldPosX;
    int oldWorldPosY;

    bool isInCar;
    City currentCarAreaId;
    int carFuel;

    CacheEntry* carImageFrmHandle;
    Art* carImageFrm;
    int carImageFrmWidth;
    int carImageFrmHeight;
    int carImageCurrentFrameIndex;

    FrmImage hotspotNormalFrmImage;
    FrmImage hotspotPressedFrmImage;

    FrmImage destinationMarkerFrmImage;
    FrmImage locationMarkerFrmImage;

    FrmImage encounterCursorFrmImages[WORLD_MAP_ENCOUNTER_FRM_COUNT];

    int viewportMaxX;
    int viewportMaxY;

    FrmImage tabsBackgroundFrmImage;
    int tabsOffsetY;

    FrmImage tabsBorderFrmImage;

    CacheEntry* dialFrmHandle;
    int dialFrmWidth;
    int dialFrmHeight;
    int dialFrmCurrentFrameIndex;
    Art* dialFrm;

    FrmImage carOverlayFrmImage;
    FrmImage globeOverlayFrmImage;

    int oldTabsOffsetY;
    int tabsScrollingDelta;

    FrmImage redButtonNormalFrmImage;
    FrmImage redButtonPressedFrmImage;

    FrmImage scrollUpButtonFrmImages[WORLDMAP_ARROW_FRM_COUNT];
    FrmImage scrollDownButtonFrmImages[WORLDMAP_ARROW_FRM_COUNT];

    FrmImage monthsFrmImage;
    FrmImage numbersFrmImage;

    int oldFont;
} WmGenData;

// CE/SFALL: control world map time via script
float gScriptWorldMapMulti = 1.0f;
void wmSetScriptWorldMapMulti(float value)
{
    gScriptWorldMapMulti = value;
}

static std::vector<std::pair<int, std::string>> wmTerrainNameOverrides;
static std::unordered_map<int, std::string> wmTownTitleOverrides;
static bool wmTownNamesHidden;

static void wmSetFlags(MapFlags* flagsPtr, MapFlags flag, bool set);
static int wmGenDataInit();
static int wmGenDataReset();
static void wmGenDataSetStartWorldPos();
static bool wmGetStartWorldMapConfigValue(const char* key, int* valuePtr);
static void wmGenDataClampWorldPosToBounds();
static void wmSetStartWorldView();
static void wmUpdateViewportBounds();
static int wmWorldMapSaveTempData();
static int wmWorldMapLoadTempData();
static int wmConfigInit();
static int wmReadEncounterType(Config* config, char* lookupName, char* sectionKey);
static int wmParseEncounterTableIndex(EncounterTableEntry* encounterTableEntry, char* string);
static int wmParseEncounterSubEncStr(EncounterTableEntry* encounterTableEntry, char** stringPtr);
static int wmParseFindSubEncTypeMatch(char* str, int* valuePtr);
static int wmFindEncBaseTypeMatch(char* str, int* valuePtr);
static int wmReadEncBaseType(char* name, int* valuePtr);
static int wmParseEncBaseSubTypeStr(EncounterEntry* encounterEntry, char** stringPtr);
static int wmEncBaseTypeSlotInit(Encounter* encounter);
static int wmEncBaseSubTypeSlotInit(EncounterEntry* encounterEntry);
static int wmEncounterSubEncSlotInit(EncounterTableSubEntry* encounterTableSubEntry);
static int wmEncounterTypeSlotInit(EncounterTableEntry* encounterTableEntry);
static int wmEncounterTableSlotInit(EncounterTable* encounterTable);
static int wmTileSlotInit(TileInfo* tile);
static int wmTerrainTypeSlotInit(Terrain* terrain);
static int wmConditionalDataInit(EncounterCondition* condition);
static int wmParseTerrainTypes(Config* config, char* string);
static int wmParseTerrainRndMaps(Config* config, Terrain* terrain);
static int wmParseSubTileInfo(TileInfo* tile, int row, int column, char* string);
static int wmParseFindEncounterTypeMatch(char* string, int* valuePtr);
static int wmParseFindTerrainTypeMatch(char* string, int* valuePtr);
static int wmParseEncounterItemType(char** stringPtr, EncounterItem* encounterItem, int* itemCountPtr, const char* delim);
static int wmParseItemType(char* string, EncounterItem* encounterItem);
static int wmParseConditional(char** stringPtr, const char* ifString, EncounterCondition* condition);
static int wmParseSubConditional(char** stringPtr, const char* ifString, EncounterConditionType* typePtr, EncounterConditionalOperator* operatorPtr, int* paramPtr, int* valuePtr);
static int wmParseConditionalEval(char** stringPtr, EncounterConditionalOperator* conditionalOperatorPtr);
static int wmAreaSlotInit(CityInfo* area);
static int wmAreaInit();
static int wmParseFindMapIdxMatch(char* string, int* valuePtr);
static int wmEntranceSlotInit(EntranceInfo* entrance);
static int wmMapSlotInit(MapInfo* map);
static int wmMapInit();
static int wmRStartSlotInit(MapStartPointInfo* rsp);
static int wmMatchEntranceFromMap(City areaIdx, Map mapIdx, int* entranceIdxPtr);
static int wmMatchEntranceElevFromMap(City areaIdx, Map mapIdx, MapElevation elevation, int* entranceIdxPtr);
static int wmMatchAreaFromMap(Map mapIdx, City* areaIdxPtr);
static int wmWorldMapFunc(int a1);
static int wmInterfaceCenterOnParty();
static void wmCheckGameEvents();
static void wmClearRandomEncounterState();
static bool wmTryMatchAreaContainingMapIdx(Map mapIdx, City* areaIdxPtr);
static bool wmEncounterCheckDue();
static int wmRndEncounterOccurred(Map* mapToLoadPtr);
static int wmPartyFindCurSubTile();
static int wmFindCurSubTileFromPos(int x, int y, SubtileInfo** subtilePtr);
static int wmFindCurTileFromPos(int x, int y, TileInfo** tilePtr);
static int wmRndEncounterPick();
static int wmSetupCritterObjs(int encounterIndex, Object** critterPtr, int critterCount);
static int wmSetupRndNextTileNumInit(Encounter* encounter);
static int wmSetupRndNextTileNum(Encounter* encounter, EncounterEntry* encounterEntry, int* tilePtr);
static bool wmEvalConditional(EncounterCondition* encounterCondition, int* critterCountPtr);
static bool wmEvalSubConditional(int operand1, EncounterConditionalOperator condionalOperator, int operand2);
static bool wmGameTimeIncrement(int ticksToAdd);
static int wmGrabTileWalkMask(int tileIdx);
static bool wmWorldPosInvalid(int x, int y);
static void wmPartyInitWalking(int x, int y);
static bool wmTravelTickDue(unsigned int now);
static void wmPartyWalkingStep();
static void wmInterfaceScrollTabsStart(int delta);
static int wmQuickDestinationRow(int keyCode);
static void wmInterfaceScrollTabsStop();
static void wmInterfaceScrollTabsUpdate();
static int wmInterfaceInit();
static int wmInterfaceExit();
static int wmInterfaceScroll(int dx, int dy, bool* successPtr);
static int wmInterfaceScrollPixel(int stepX, int stepY, int dx, int dy, bool* success, bool shouldRefresh);
static void wmMouseBkProc();
static int wmMarkSubTileOffsetVisited(int tile, int subtileX, int subtileY, int offsetX, int offsetY);
static int wmMarkSubTileOffsetKnown(int tile, int subtileX, int subtileY, int offsetX, int offsetY);
static int wmMarkSubTileOffsetVisitedFunc(int tile, int subtileX, int subtileY, int offsetX, int offsetY, SubtileState subtileState);
static void wmMarkSubTileRadiusVisited(int x, int y);
static void wmAreaGetMarkWorldPos(CityInfo* city, int* xPtr, int* yPtr);
static int wmTileGrabArt(int tileIdx);
static int wmInterfaceRefresh();
static void wmInterfaceRefreshDate(bool shouldRefreshWindow);
static bool wmLockCarInterfaceArt(InterfaceFrameId artIndex, Art** artPtr, CacheEntry** handlePtr);
static int wmMatchWorldPosToArea(int x, int y, City* areaIdxPtr);
static int wmInterfaceDrawCircleOverlay(CityInfo* cityInfo, CitySizeDescription* citySizeInfo, unsigned char* buffer, int x, int y);
static int wmInterfaceDrawCircleOverlaySafe(CityInfo* city, CitySizeDescription* citySizeDescription, unsigned char* dest, int x, int y);
static void wmInterfaceDrawSubTileRectFogged(unsigned char* dest, int width, int height, int pitch);
static int wmInterfaceDrawSubTileList(TileInfo* tileInfo, int column, int row, int x, int y, int a6);
static int wmDrawCursorStopped();
static void wmInterfaceDrawTerrainInfo();
static const char* wmGetHotspotText();
static bool wmCursorIsVisible();
static void wmResetTerrainInfo();
static int wmGetAreaName(CityInfo* city, char* name);
static void wmMarkAllSubTiles(SubtileState state);
static int wmTownMapFunc(Map* mapIdxPtr);
static int wmTownMapInit();
static int wmTownMapRefresh();
static int wmTownMapExit();
static int wmRefreshInterfaceOverlay(bool shouldRefreshWindow);
static void wmInterfaceRefreshCarFuel();
static int wmRefreshTabs();
static int wmMakeTabsLabelList(int** quickDestinationsPtr, int* quickDestinationsLengthPtr);
static int wmTabsCompareNames(const void* a1, const void* a2);
static int wmFreeTabsLabelList(int** quickDestinationsListPtr, int* quickDestinationsLengthPtr);
static void wmRefreshInterfaceDial(bool shouldRefreshWindow);
static void wmInterfaceDialSyncTime(bool shouldRefreshWindow);
static int wmAreaFindFirstValidMap(Map* mapIdxPtr, MapElevation* elevationPtr, int* tilePtr, Rotation* rotationPtr);
static void wmRunLocalMapEnterHook(Map* mapIdxPtr);
static void wmBlinkRndEncounterIcon(bool special);

// 0x4BC860 can_rest_here
static const MapFlags _can_rest_here[ELEVATION_COUNT] = {
    MAP_CAN_REST_ELEVATION_0,
    MAP_CAN_REST_ELEVATION_1,
    MAP_CAN_REST_ELEVATION_2,
};

static RestModeFlag wmRestMode = RestModeFlag::None;
static std::unordered_map<int, std::array<int8_t, 4>> wmRestOverrides;

// 0x4BC86C
static const int dayPartEncounterFrequencyModifiers[DAY_PART_COUNT] = {
    40,
    30,
    0,
};

// 0x4BC878
static const char* worldmapEncDefaultMsg[2] = {
    "You detect something up ahead.",
    "Do you wish to encounter it?",
};

// 0x4BC880
static MessageListItem worldmapMessageListItem;

// 0x50EE44 aCricket
static char _aCricket[] = "cricket";

// 0x50EE4C aCricket1
static char _aCricket1[] = "cricket1";

// 0x51DD88 wmStateStrs
static const char* wmStateStrs[2] = {
    "off",
    "on"
};

// 0x51DD90 wmYesNoStrs
static const char* wmYesNoStrs[2] = {
    "no",
    "yes",
};

// 0x51DD98 wmFreqStrs
static const char* wmFreqStrs[ENCOUNTER_FREQUENCY_TYPE_COUNT] = {
    "none",
    "rare",
    "uncommon",
    "common",
    "frequent",
    "forced",
};

// 0x51DDB0 wmFillStrs
static const char* wmFillStrs[SUBTILE_FILL_COUNT] = {
    "no_fill",
    "fill_n",
    "fill_s",
    "fill_e",
    "fill_w",
    "fill_nw",
    "fill_ne",
    "fill_sw",
    "fill_se",
};

// 0x51DDD4 wmSceneryStrs
static const char* wmSceneryStrs[ENCOUNTER_SCENERY_TYPE_COUNT] = {
    "none",
    "light",
    "normal",
    "heavy",
};

// 0x51DDE4 wmTerrainTypeList
static Terrain* wmTerrainTypeList = nullptr;

// 0x51DDE8 wmMaxTerrainTypes
static int wmMaxTerrainTypes = 0;

// 0x51DDEC wmTileInfoList
static TileInfo* wmTileInfoList = nullptr;

// 0x51DDF0 wmMaxTileNum
static int wmMaxTileNum = 0;

// The width of worldmap grid in tiles.
//
// There is no separate variable for grid height, instead its calculated as
// [wmMaxTileNum] / [gWorldmapTilesGridWidth].
//
// num_horizontal_tiles
// 0x51DDF4 wmNumHorizontalTiles
static int wmNumHorizontalTiles = 0;

// 0x51DDF8 wmAreaInfoList
static CityInfo* wmAreaInfoList = nullptr;

// 0x51DDFC wmMaxAreaNum
static int wmMaxAreaNum = 0;

// 0x51DE00 wmAreaSizeStrs
static const char* wmAreaSizeStrs[CITY_SIZE_COUNT] = {
    "small",
    "medium",
    "large",
};

// 0x51DE0C wmMapInfoList
static MapInfo* wmMapInfoList = nullptr;

// 0x51DE10 wmMaxMapNum
static int wmMaxMapNum = 0;

// 0x51DE14 wmBkWin
static int wmBkWin = -1;

int worldmapGetWindow()
{
    return windowGetWindow(wmBkWin) != nullptr ? wmBkWin : -1;
}

// 0x51DE24 wmBkWinBuf
static unsigned char* wmBkWinBuf = nullptr;

// CE: Offscreen buffer for safe city overlay rendering
static unsigned char* wmOverlayOffscreenBuf = nullptr;
#define WM_OVERLAY_BUFFER_SIZE (200)

// 0x51DE2C wmWorldOffsetX
static int wmWorldOffsetX = 0;

// 0x51DE30 wmWorldOffsetY
static int wmWorldOffsetY = 0;

// 0x51DE34 circleBlendTable
Color* circleBlendTable = nullptr;

// 0x51DE38 wmInterfaceWasInitialized
static int wmInterfaceWasInitialized = 0;

static constexpr InterfaceFrameId kDefaultCarInterfaceArtFrmId = InterfaceFrameId::WorldMapCarMovie;

static InterfaceFrameId carInterfaceArtFrmId = kDefaultCarInterfaceArtFrmId;

// 0x51DE3C wmEncOpStrs
static const char* wmEncOpStrs[ENCOUNTER_SITUATION_COUNT] = {
    "nothing",
    "ambush",
    "fighting",
    "and",
};

// 0x51DE4C wmConditionalOpStrs
static const char* wmConditionalOpStrs[ENCOUNTER_CONDITIONAL_OPERATOR_COUNT] = {
    "_",
    "==",
    "!=",
    "<",
    ">",
};

// 0x51DE64
static const char* wmConditionalQualifierStrs[2] = {
    "and",
    "or",
};

// 0x51DE6C wmFormationStrs
static const char* wmFormationStrs[ENCOUNTER_FORMATION_TYPE_COUNT] = {
    "surrounding",
    "straight_line",
    "double_line",
    "wedge",
    "cone",
    "huddle",
};

// 0x51DE84 wmRndCursorFrmIds
constexpr InterfaceFrmId wmRndCursorFrmIds[WORLD_MAP_ENCOUNTER_FRM_COUNT] = {
    InterfaceFrameId::WorldMapFightIcon1,
    InterfaceFrameId::WorldMapFightIcon2,
    InterfaceFrameId::WorldMapRandomEncounterCursor2Bright,
    InterfaceFrameId::WorldMapRandomEncounterCursor2Dark,
};

#define MAX_TRAIL_LENGTH 1000
#define TRAIL_MARKER_STYLE_COUNT 4

typedef struct TrailMarkerStyle {
    int length;
    int spacing;
} TrailMarkerStyle;

typedef struct {
    int x;
    int y;
} TrailDot;

typedef struct TrailMarkerState {
    bool hasPattern;
    int dotCount;
    TrailDot dots[MAX_TRAIL_LENGTH];
    int remainingDots;
    int remainingSpacing;
} TrailMarkerState;

// 0x51DE94 wmLabelList
static int* wmLabelList = nullptr;

// 0x51DE98 wmLabelCount
static int wmLabelCount = 0;

// 0x51DE9C wmTownMapCurArea
static int wmTownMapCurArea = -1;

// 0x51DEA0 wmLastRndTime
static unsigned int wmLastRndTime = 0;

// 0x51DEA4 wmRndIndex
static int wmRndIndex = 0;

// 0x51DEA8 wmRndCallCount
static int wmRndCallCount = 0;

// 0x51DEAC terrainCounter
static int _terrainCounter = 1;

// 0x51DEC8 wmRemapSfxList
static char* wmRemapSfxList[2] = {
    _aCricket,
    _aCricket1,
};

// 0x672DB8 wmRndTileDirs
static Rotation wmRndTileDirs[2];

// 0x672DC0 wmRndCenterTiles
static int wmRndCenterTiles[2];

// 0x672DC8 wmRndCenterRotations
static Rotation wmRndCenterRotations[2];

// 0x672DD0 wmRndRotOffsets
static int wmRndRotOffsets[2];

// Buttons for city entrances.
//
// 0x672DD8 wmTownMapButtonId
static int wmTownMapButtonId[ENTRANCE_LIST_CAPACITY];

// NOTE: There are no symbols in |mapper2.exe| for the range between |wmGenData|
// and |wmMsgFile| implying everything in between are fields of the large
// struct.
//
// 0x672E00 wmGenData

static bool mousePressed;
bool gDidMeetFrankHorrigan;

static WmGenData wmGenData;

// worldmap.msg
//
// 0x672FB0 wmMsgFile
static MessageList wmMsgFile;

static bool wmSubtileCoordsValid(int x, int y)
{
    if (wmNumHorizontalTiles <= 0 || wmMaxTileNum <= 0) {
        return false;
    }

    return x >= 0
        && x < SUBTILE_GRID_WIDTH * wmNumHorizontalTiles
        && y >= 0
        && y < SUBTILE_GRID_HEIGHT * (wmMaxTileNum / wmNumHorizontalTiles);
}

static int wmSubtileNameOverrideKey(int x, int y)
{
    return x + y * (wmNumHorizontalTiles * SUBTILE_GRID_WIDTH);
}

static const char* wmGetTerrainNameOverride(int x, int y)
{
    if (wmTerrainNameOverrides.empty()) {
        return nullptr;
    }

    const int key = wmSubtileNameOverrideKey(x, y);
    auto it = std::find_if(wmTerrainNameOverrides.crbegin(), wmTerrainNameOverrides.crend(),
        [key](const std::pair<int, std::string>& terrainNameOverride) {
            return terrainNameOverride.first == key;
        });

    return it != wmTerrainNameOverrides.crend() ? it->second.c_str() : nullptr;
}

bool wmTerrainNameIsValidSubtile(int x, int y)
{
    return wmSubtileCoordsValid(x, y);
}

void wmSetTerrainName(int x, int y, const char* name)
{
    assert(wmSubtileCoordsValid(x, y));
    assert(name != nullptr);

    wmTerrainNameOverrides.emplace_back(wmSubtileNameOverrideKey(x, y), name);
}

const char* wmGetTerrainName(int x, int y)
{
    assert(wmSubtileCoordsValid(x, y));

    const char* override = wmGetTerrainNameOverride(x, y);
    if (override != nullptr) {
        return override;
    }

    SubtileInfo* subtile;
    if (wmFindCurSubTileFromPos(x * WM_SUBTILE_SIZE, y * WM_SUBTILE_SIZE, &subtile) == -1) {
        return "Error";
    }

    MessageListItem messageListItem;
    return getmsg(&wmMsgFile, &messageListItem, 1000 + subtile->terrain);
}

const char* wmGetCurrentTerrainName()
{
    int x = wmGenData.worldPosX / WM_SUBTILE_SIZE;
    int y = wmGenData.worldPosY / WM_SUBTILE_SIZE;
    if (!wmSubtileCoordsValid(x, y)) {
        return "Error";
    }

    const char* override = wmGetTerrainNameOverride(x, y);
    if (override != nullptr) {
        return override;
    }

    // Walking caches the subtile before moving, which is what sfall's
    // get_current_terrain_name reads.
    SubtileInfo* subtile = wmGenData.currentSubtile;
    if (subtile == nullptr && wmFindCurSubTileFromPos(wmGenData.worldPosX, wmGenData.worldPosY, &subtile) == -1) {
        return "Error";
    }

    MessageListItem messageListItem;
    return getmsg(&wmMsgFile, &messageListItem, 1000 + subtile->terrain);
}

void wmSetTownTitle(City areaIdx, const char* title)
{
    assert(title != nullptr);

    wmTownTitleOverrides[areaIdx] = title;
}

void wmRemoveTownNames(bool state)
{
    if (wmTownNamesHidden == state) {
        return;
    }

    wmTownNamesHidden = state;
    wmInterfaceRefresh();
}

static const char* wmGetTownTitle(City areaIdx)
{
    auto it = wmTownTitleOverrides.find(areaIdx);
    return it != wmTownTitleOverrides.end() ? it->second.c_str() : nullptr;
}

// 0x672FB8 wmFreqValues
static int wmFreqValues[ENCOUNTER_FREQUENCY_TYPE_COUNT];

// 0x672FD0 wmRndOriginalCenterTile
static int wmRndOriginalCenterTile;

// worldmap.txt
//
// 0x672FD4 pConfigCfg
static Config* pConfigCfg;

// 0x672FD8 wmTownMapSubButtonIds
static int wmTownMapSubButtonIds[WorldmapLayout::maxVisibleSlots];

// Separate mouse-button events from keyboard shortcuts (Ctrl-F1 through Ctrl-F7).
static constexpr int townListButtonEvent = 2000;

// 0x672FF4 wmEncBaseTypeList
static Encounter* wmEncBaseTypeList;

// 0x672FF8 wmSphereData
static CitySizeDescription wmSphereData[CITY_SIZE_COUNT];

// 0x673034 wmEncounterTableList
static EncounterTable* wmEncounterTableList;

// Number of enc_base_types.
//
// 0x673038 wmMaxEncBaseTypes
static int wmMaxEncBaseTypes;

// 0x67303C wmMaxEncounterInfoTables
static int wmMaxEncounterInfoTables;

static bool townMapHotkeysFix;
static double gameTimeIncRemainder = 0.0;
static FrmImage _backgroundFrmImage;
static FrmImage _townFrmImage;
static Map wmForceEncounterMapId = MAP_INVALID;
static EncounterFlag wmForceEncounterFlags = ENCOUNTER_FLAG_NONE;
static bool wmEncounterDetectionEnabled = true;
static bool worldmapEncounterFix;
static unsigned int worldmapEncounterRate;
static unsigned int wmEncounterTravelUpdates;
static int worldmapTravelDelay;
static unsigned int wmLastTravelTick;
static int worldmapTrailMarkers;
static bool worldmapTerrainInfo;
static bool wmTerrainInfoIsVisible;
static TrailMarkerState trailMarkerState = {};

static const Color worldmapTrailMarkerColor = Color(134);
static const TrailMarkerStyle worldmapTrailMarkerStyles[TRAIL_MARKER_STYLE_COUNT] = {
    { 1, 2 },
    { 2, 1 },
    { 1, 3 },
    { 1, 2 },
};

static void wmAddTrailDot(TrailDot* trailDots, int* trailDotCount, int x, int y)
{
    if (*trailDotCount < MAX_TRAIL_LENGTH) {
        trailDots[(*trailDotCount)++] = { x, y };
    } else {
        memmove(trailDots, trailDots + 1, sizeof(TrailDot) * (MAX_TRAIL_LENGTH - 1));
        trailDots[MAX_TRAIL_LENGTH - 1] = { x, y };
    }
}

static void wmAddTrailMarker(int terrainId, int x, int y)
{
    int styleIndex = std::clamp(terrainId, 0, TRAIL_MARKER_STYLE_COUNT - 1);
    const TrailMarkerStyle* style = &(worldmapTrailMarkerStyles[styleIndex]);

    if (!trailMarkerState.hasPattern) {
        trailMarkerState.hasPattern = true;
        trailMarkerState.remainingDots = style->length;
        trailMarkerState.remainingSpacing = style->spacing;
    } else {
        trailMarkerState.remainingDots = std::min(trailMarkerState.remainingDots, style->length);
        trailMarkerState.remainingSpacing = std::min(trailMarkerState.remainingSpacing, style->spacing);
    }

    if (trailMarkerState.remainingDots <= 0 && trailMarkerState.remainingSpacing > 0) {
        trailMarkerState.remainingSpacing--;
        if (trailMarkerState.remainingSpacing == 0) {
            trailMarkerState.remainingDots = style->length;
        }
        return;
    }

    trailMarkerState.remainingDots--;
    trailMarkerState.remainingSpacing = style->spacing;
    wmAddTrailDot(trailMarkerState.dots, &(trailMarkerState.dotCount), x, y);
}

static void wmResetTrailMarkers()
{
    trailMarkerState.hasPattern = false;
    trailMarkerState.dotCount = 0;
    trailMarkerState.remainingDots = 0;
    trailMarkerState.remainingSpacing = 0;
}

bool cityIsValid(int city)
{
    return city >= CITY_FIRST && city < wmMaxAreaNum;
}

// 0x4BC890 wmSetFlags
static void wmSetFlags(MapFlags* flagsPtr, MapFlags flag, bool set)
{
    if (set) {
        *flagsPtr |= flag;
    } else {
        *flagsPtr &= ~flag;
    }
}

// CE: Extracted from wmMapInit to support modular config loading.
int wmParseMapsConfig(Config* cfg, bool reindex)
{
    if (cfg == nullptr) return -1;

    char* str;
    int num;
    MapInfo* maps;
    MapInfo* map;

    Map mapIdx = static_cast<Map>(reindex ? MAP_FIRST : wmMaxMapNum);
    int loop_safety_counter = 0;

    while (loop_safety_counter < 5000) {
        char section[40];
        snprintf(section, sizeof(section), "Map %03d", mapIdx);

        if (!configGetString(cfg, section, "lookup_name", &str)) {
            break;
        }

        wmMaxMapNum++;

        maps = (MapInfo*)internal_realloc(wmMapInfoList, sizeof(*wmMapInfoList) * wmMaxMapNum);
        if (maps == nullptr) {
            showMessageBox("\nwmConfigInit::Error loading maps!");
            exit(1);
        }
        wmMapInfoList = maps;

        map = &(maps[wmMaxMapNum - 1]);
        wmMapSlotInit(map);

        strncpy(map->lookupName, str, 40);

        if (!configGetString(cfg, section, "map_name", &str)) {
            showMessageBox("\nwmConfigInit::Error loading maps!");
            exit(1);
        }

        strncpy(map->mapFileName, str, sizeof(map->mapFileName) - 1);
        map->mapFileName[sizeof(map->mapFileName) - 1] = '\0';
        compat_strlwr(map->mapFileName);

        if (configGetString(cfg, section, "music", &str)) {
            strncpy(map->music, str, 40);
        }

        if (configGetString(cfg, section, "ambient_sfx", &str)) {
            while (str != nullptr) {
                if (map->ambientSoundEffectsLength >= MAP_AMBIENT_SOUND_EFFECTS_CAPACITY) {
                    debugPrint("\nwmParseMapsConfig::Error reading ambient sfx.  Too many!  Str: %s, MapIdx: %d", map->lookupName, mapIdx);
                    break;
                }

                MapAmbientSoundEffectInfo* sfx = &(map->ambientSoundEffects[map->ambientSoundEffectsLength]);
                if (strParseKeyValue(&str, sfx->name, &(sfx->chance), ":") == -1) {
                    return -1;
                }

                map->ambientSoundEffectsLength++;

                if (str != nullptr && *str == '\0') {
                    str = nullptr;
                }
            }
        }

        if (configGetString(cfg, section, "saved", &str)) {
            if (strParseStrFromList(&str, &num, wmYesNoStrs, 2) == -1) {
                return -1;
            }

            // NOTE: Uninline.
            wmSetFlags(&(map->flags), MAP_SAVED, num);
        }

        if (configGetString(cfg, section, "dead_bodies_age", &str)) {
            if (strParseStrFromList(&str, &num, wmYesNoStrs, 2) == -1) {
                return -1;
            }

            // NOTE: Uninline.
            wmSetFlags(&(map->flags), MAP_DEAD_BODIES_AGE, num);
        }

        if (configGetString(cfg, section, "can_rest_here", &str)) {
            if (strParseStrFromList(&str, &num, wmYesNoStrs, 2) == -1) {
                return -1;
            }

            // NOTE: Uninline.
            wmSetFlags(&(map->flags), MAP_CAN_REST_ELEVATION_0, num);

            if (strParseStrFromList(&str, &num, wmYesNoStrs, 2) == -1) {
                return -1;
            }

            // NOTE: Uninline.
            wmSetFlags(&(map->flags), MAP_CAN_REST_ELEVATION_1, num);

            if (strParseStrFromList(&str, &num, wmYesNoStrs, 2) == -1) {
                return -1;
            }

            // NOTE: Uninline.
            wmSetFlags(&(map->flags), MAP_CAN_REST_ELEVATION_2, num);
        }

        if (configGetString(cfg, section, "pipboy_active", &str)) {
            if (strParseStrFromList(&str, &num, wmYesNoStrs, 2) == -1) {
                return -1;
            }

            // NOTE: Uninline.
            wmSetFlags(&(map->flags), MAP_PIPBOY_ACTIVE, num);
        }

        // SFALL: Pip-boy automaps patch.
        if (configGetString(cfg, section, "automap", &str)) {
            if (strParseStrFromList(&str, &num, wmYesNoStrs, 2) == -1) {
                return -1;
            }

            // automap has a fixed capacity of 160
            // TODO: exapand capacity, introduce external sources support to automap
            if (!reindex) automapSetDisplayMap(mapIdx, num);
        }

        if (configGetString(cfg, section, "random_start_point_0", &str)) {
            int rspIndex = 0;
            while (str != nullptr) {
                while (*str != '\0') {
                    if (map->startPointsLength >= MAP_STARTING_POINTS_CAPACITY) {
                        break;
                    }

                    MapStartPointInfo* rsp = &(map->startPoints[map->startPointsLength]);

                    // NOTE: Uninline.
                    wmRStartSlotInit(rsp);

                    strParseEnumWithKey<MapElevation>(&str, "elev", &(rsp->elevation), ":");
                    strParseIntWithKey(&str, "tile_num", &(rsp->tile), ":");

                    map->startPointsLength++;
                }

                char key[40];
                snprintf(key, sizeof(key), "random_start_point_%1d", ++rspIndex);

                if (!configGetString(cfg, section, key, &str)) {
                    str = nullptr;
                }
            }
        }

        mapIdx++;
        loop_safety_counter++;
    }

    return 0;
}

// CE: Extracted from wmAreaInit to support modular config loading.
int wmParseAreasConfig(Config* cfg, bool reindex)
{
    if (cfg == nullptr) return -1;

    char section[40];
    char key[40];
    char* str;
    CityInfo* cities;
    CityInfo* city;
    EntranceInfo* entrance;

    City area_idx = static_cast<City>(reindex ? CITY_FIRST : wmMaxAreaNum);
    InterfaceFrameId frameId;

    int loop_safety_counter = 0;

    while (loop_safety_counter < 5000) {
        snprintf(section, sizeof(section), "Area %02d", area_idx);
        if (!configGetEnum<InterfaceFrameId>(cfg, section, "townmap_art_idx", &frameId)) {
            break;
        }

        wmMaxAreaNum++;

        cities = (CityInfo*)internal_realloc(wmAreaInfoList, sizeof(CityInfo) * wmMaxAreaNum);
        if (cities == nullptr) {
            showMessageBox("\nwmConfigInit::Error loading areas!");
            exit(1);
        }
        wmAreaInfoList = cities;

        city = &(cities[wmMaxAreaNum - 1]);

        // NOTE: Uninline.
        wmAreaSlotInit(city);

        city->areaId = City(wmMaxAreaNum - 1);

        InterfaceFrmId frmId = InterfaceFrameId::Invalid;
        if (frameId != InterfaceFrameId::Invalid) {
            frmId = frameId;
        }

        city->mapFid = frmId.fid();

        frmId = InterfaceFrameId::Invalid;
        if (configGetEnum<InterfaceFrameId>(cfg, section, "townmap_label_art_idx", &frameId)) {
            if (frameId != InterfaceFrameId::Invalid) {
                frmId = frameId;
            }

            city->labelFid = frmId.fid();
        }

        if (!configGetString(cfg, section, "area_name", &str)) {
            showMessageBox("\nwmConfigInit::Error loading areas!");
            exit(1);
        }

        strncpy(city->name, str, 40);

        if (!configGetString(cfg, section, "world_pos", &str)) {
            showMessageBox("\nwmConfigInit::Error loading areas!");
            exit(1);
        }

        if (strParseInt(&str, &(city->x)) == -1) {
            return -1;
        }

        if (strParseInt(&str, &(city->y)) == -1) {
            return -1;
        }

        if (!configGetString(cfg, section, "start_state", &str)) {
            showMessageBox("\nwmConfigInit::Error loading areas!");
            exit(1);
        }

        if (strParseStrFromListEnum<CityState>(&str, &(city->state), wmStateStrs, 2) == -1) {
            return -1;
        }

        if (configGetString(cfg, section, "lock_state", &str)) {
            if (strParseStrFromListEnum<LockState>(&str, &(city->lockState), wmStateStrs, LOCK_STATE_COUNT) == -1) {
                return -1;
            }
        }

        if (!configGetString(cfg, section, "size", &str)) {
            showMessageBox("\nwmConfigInit::Error loading areas!");
            exit(1);
        }

        if (strParseStrFromListEnum<CitySize>(&str, &(city->size), wmAreaSizeStrs, CITY_SIZE_COUNT) == -1) {
            return -1;
        }

        while (city->entrancesLength < ENTRANCE_LIST_CAPACITY) {
            snprintf(key, sizeof(key), "entrance_%d", city->entrancesLength);

            if (!configGetString(cfg, section, key, &str)) {
                break;
            }

            entrance = &(city->entrances[city->entrancesLength]);

            // NOTE: Uninline.
            wmEntranceSlotInit(entrance);

            if (strParseStrFromList(&str, &(entrance->state), wmStateStrs, 2) == -1) {
                return -1;
            }

            if (strParseInt(&str, &(entrance->x)) == -1) {
                return -1;
            }

            if (strParseInt(&str, &(entrance->y)) == -1) {
                return -1;
            }

            if (strParseStrFromFuncEnum<Map>(&str, &(entrance->map), &wmParseFindMapIdxMatch) == -1) {
                return -1;
            }

            if (strParseEnum<MapElevation>(&str, &(entrance->elevation)) == -1) {
                return -1;
            }

            if (strParseInt(&str, &(entrance->tile)) == -1) {
                return -1;
            }

            if (strParseEnum<Rotation>(&str, &(entrance->rotation)) == -1) {
                return -1;
            }

            city->entrancesLength++;
        }

        area_idx++;
        loop_safety_counter++;
    }

    // SFALL: CitiesLimitFix (always on)
    /*if (wmMaxAreaNum != CITY_COUNT) {
        showMesageBox("\nwmAreaInit::Error loading Cities!");
        exit(1);
    }*/

    return 0;
}

// 0x4BC89C wmWorldMap_init
int wmWorldMap_init()
{
    char path[COMPAT_MAX_PATH];

    if (wmGenDataInit() == -1) {
        return -1;
    }

    if (!messageListInit(&wmMsgFile)) {
        return -1;
    }

    snprintf(path, sizeof(path), "%s%s", gGameMsgPath, "worldmap.msg");

    if (!messageListLoad(&wmMsgFile, path)) {
        return -1;
    }

    if (wmConfigInit() == -1) {
        return -1;
    }

    wmGenDataClampWorldPosToBounds();

    wmUpdateViewportBounds();
    wmSetStartWorldView();
    circleBlendTable = _getColorBlendTable(COLOR_GREEN);

    wmMarkSubTileRadiusVisited(wmGenData.worldPosX, wmGenData.worldPosY);
    wmWorldMapSaveTempData();

    // SFALL
    configGetBool(&gContentConfig, CONTENT_CONFIG_WORLDMAP_SECTION, "town_map_hotkeys_fix", &townMapHotkeysFix, true);
    configGetBool(&gContentConfig, CONTENT_CONFIG_WORLDMAP_SECTION, "encounter_fix", &worldmapEncounterFix, false);
    int encounterRate;
    configGetInt(&gContentConfig, CONTENT_CONFIG_WORLDMAP_SECTION, "encounter_rate", &encounterRate, 5);
    worldmapEncounterRate = static_cast<unsigned int>(encounterRate);
    configGetInt(&gContentConfig, CONTENT_CONFIG_WORLDMAP_SECTION, "travel_delay", &worldmapTravelDelay, 0);
    worldmapTravelDelay = std::clamp(worldmapTravelDelay, 0, 150);
    configGetInt(&gContentConfig, CONTENT_CONFIG_WORLDMAP_SECTION, "trail_markers", &worldmapTrailMarkers, 0);
    configGetBool(&gContentConfig, CONTENT_CONFIG_WORLDMAP_SECTION, "terrain_info", &worldmapTerrainInfo, false);

    // CE: City size fids should be initialized during startup. They are used
    // during |wmTeleportToArea| to calculate worldmap position when jumping
    // from Temple to Arroyo - before giving a chance to |wmInterfaceInit| to
    // initialize it.
    constexpr InterfaceFrmId kWorldSphereOverlayFrmIds[CITY_SIZE_COUNT] = {
        InterfaceFrameId::WorldSphereOverlay0,
        InterfaceFrameId::WorldSphereOverlay1,
        InterfaceFrameId::WorldSphereOverlay2,
    };

    for (CitySize citySize = CITY_SIZE_FIRST; citySize < CITY_SIZE_COUNT; citySize++) {
        CitySizeDescription* citySizeDescription = &(wmSphereData[citySize]);
        citySizeDescription->fid = kWorldSphereOverlayFrmIds[citySize].fid();
    }

    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_WORLDMAP, &wmMsgFile);

    return 0;
}

// 0x4BC984 wmGenDataInit
static int wmGenDataInit()
{
    worldmapLayout = {};
    gDidMeetFrankHorrigan = false;
    wmGenData.currentAreaId = CITY_INVALID;
    wmGenDataSetStartWorldPos();
    wmGenData.currentSubtile = nullptr;
    wmGenData.dword_672E18 = 0;
    wmGenData.isWalking = false;
    wmGenData.walkDestinationX = -1;
    wmGenData.walkDestinationY = -1;
    wmGenData.walkDistance = 0;
    wmGenData.walkLineDelta = 0;
    wmGenData.walkLineDeltaMainAxisStep = 0;
    wmGenData.walkLineDeltaCrossAxisStep = 0;
    wmGenData.walkWorldPosMainAxisStepX = 0;
    wmGenData.walkWorldPosMainAxisStepY = 0;
    wmGenData.walkWorldPosCrossAxisStepY = 0;
    wmGenData.encounterIconIsVisible = false;
    wmGenData.encounterMapId = MAP_INVALID;
    wmGenData.encounterTableId = -1;
    wmGenData.encounterEntryId = -1;
    wmGenData.encounterCursorId = -1;
    wmGenData.oldWorldPosX = 0;
    wmGenData.oldWorldPosY = 0;
    wmGenData.isInCar = false;
    wmGenData.currentCarAreaId = CITY_INVALID;
    wmGenData.carFuel = CAR_FUEL_MAX;
    wmGenData.carImageFrmHandle = INVALID_CACHE_ENTRY;
    wmGenData.carImageFrmWidth = 0;
    wmGenData.carImageFrmHeight = 0;
    wmGenData.carImageCurrentFrameIndex = 0;
    mousePressed = false;
    wmGenData.walkWorldPosCrossAxisStepX = 0;
    wmGenData.carImageFrm = nullptr;

    wmGenData.viewportMaxY = 0;
    wmGenData.tabsOffsetY = 0;
    wmGenData.dialFrmHandle = INVALID_CACHE_ENTRY;
    wmGenData.dialFrm = nullptr;
    wmGenData.dialFrmWidth = 0;
    wmGenData.dialFrmHeight = 0;
    wmGenData.dialFrmCurrentFrameIndex = 0;
    wmGenData.oldTabsOffsetY = 0;
    wmGenData.tabsScrollingDelta = 0;
    wmGenData.viewportMaxX = 0;

    wmForceEncounterMapId = MAP_INVALID;
    wmForceEncounterFlags = ENCOUNTER_FLAG_NONE;
    wmEncounterDetectionEnabled = true;
    wmTerrainNameOverrides.clear();
    wmResetTrailMarkers();
    wmTownTitleOverrides.clear();
    wmTownNamesHidden = false;
    carInterfaceArtFrmId = kDefaultCarInterfaceArtFrmId;
    wmRestMode = RestModeFlag::None;
    wmRestOverrides.clear();

    return 0;
}

// 0x4BCBFC wmGenDataReset
static int wmGenDataReset()
{
    gDidMeetFrankHorrigan = false;
    wmEncounterTravelUpdates = 0;
    wmGenData.currentSubtile = nullptr;
    wmGenData.dword_672E18 = 0;
    wmGenData.isWalking = false;
    wmGenData.walkDistance = 0;
    wmGenData.walkLineDelta = 0;
    wmGenData.walkLineDeltaMainAxisStep = 0;
    wmGenData.walkLineDeltaCrossAxisStep = 0;
    wmGenData.walkWorldPosMainAxisStepX = 0;
    wmGenData.walkWorldPosMainAxisStepY = 0;
    wmGenData.walkWorldPosCrossAxisStepY = 0;
    wmGenData.encounterIconIsVisible = false;
    mousePressed = false;
    wmGenData.currentAreaId = CITY_INVALID;
    wmGenDataSetStartWorldPos();
    wmGenDataClampWorldPosToBounds();
    wmGenData.walkDestinationX = -1;
    wmGenData.walkDestinationY = -1;
    wmGenData.encounterMapId = MAP_INVALID;
    wmGenData.encounterTableId = -1;
    wmGenData.encounterEntryId = -1;
    wmGenData.encounterCursorId = -1;
    wmGenData.currentCarAreaId = CITY_INVALID;
    wmGenData.carFuel = CAR_FUEL_MAX;
    wmGenData.carImageFrmHandle = INVALID_CACHE_ENTRY;
    wmGenData.dialFrmHandle = INVALID_CACHE_ENTRY;
    wmGenData.walkWorldPosCrossAxisStepX = 0;
    wmGenData.oldWorldPosX = 0;
    wmGenData.oldWorldPosY = 0;
    wmGenData.isInCar = false;
    wmGenData.carImageFrmWidth = 0;
    wmGenData.carImageFrmHeight = 0;
    wmGenData.carImageCurrentFrameIndex = 0;
    wmGenData.tabsOffsetY = 0;
    wmGenData.dialFrm = nullptr;
    wmGenData.dialFrmWidth = 0;
    wmGenData.dialFrmHeight = 0;
    wmGenData.dialFrmCurrentFrameIndex = 0;
    wmGenData.oldTabsOffsetY = 0;
    wmGenData.tabsScrollingDelta = 0;
    wmGenData.carImageFrm = nullptr;

    wmMarkSubTileRadiusVisited(wmGenData.worldPosX, wmGenData.worldPosY);

    wmForceEncounterMapId = MAP_INVALID;
    wmForceEncounterFlags = ENCOUNTER_FLAG_NONE;
    wmEncounterDetectionEnabled = true;
    wmTerrainNameOverrides.clear();
    wmResetTrailMarkers();
    carInterfaceArtFrmId = kDefaultCarInterfaceArtFrmId;
    wmRestMode = RestModeFlag::None;
    wmRestOverrides.clear();

    return 0;
}

static void wmGenDataSetStartWorldPos()
{
    wmGenData.worldPosX = 173;
    wmGenData.worldPosY = 122;

    int value;
    if (wmGetStartWorldMapConfigValue("worldmap_x", &value)) {
        wmGenData.worldPosX = value;
    }

    if (wmGetStartWorldMapConfigValue("worldmap_y", &value)) {
        wmGenData.worldPosY = value;
    }
}

static bool wmGetStartWorldMapConfigValue(const char* key, int* valuePtr)
{
    assert(key != nullptr);
    assert(valuePtr != nullptr);

    int value;
    if (!configGetInt(&gContentConfig, CONTENT_CONFIG_START_SECTION, key, &value)) {
        return false;
    }

    if (value == -1) {
        return false;
    }

    *valuePtr = std::max(value, 0);
    return true;
}

static void wmGenDataClampWorldPosToBounds()
{
    if (wmNumHorizontalTiles <= 0 || wmMaxTileNum <= 0) {
        return;
    }

    int worldMaxX = WM_TILE_WIDTH * wmNumHorizontalTiles;
    int worldMaxY = WM_TILE_HEIGHT * (wmMaxTileNum / wmNumHorizontalTiles);
    if (worldMaxX <= 0 || worldMaxY <= 0) {
        return;
    }

    wmGenData.worldPosX = std::clamp(wmGenData.worldPosX, 0, worldMaxX - 1);
    wmGenData.worldPosY = std::clamp(wmGenData.worldPosY, 0, worldMaxY - 1);
}

static void wmUpdateViewportBounds()
{
    int columns = std::max(wmNumHorizontalTiles, 1);
    wmGenData.viewportMaxX = std::max(0, WM_TILE_WIDTH * wmNumHorizontalTiles - worldmapLayout.viewWidth());
    wmGenData.viewportMaxY = std::max(0, WM_TILE_HEIGHT * (wmMaxTileNum / columns) - worldmapLayout.viewHeight());
    wmWorldOffsetX = std::clamp(wmWorldOffsetX, 0, wmGenData.viewportMaxX);
    wmWorldOffsetY = std::clamp(wmWorldOffsetY, 0, wmGenData.viewportMaxY);
}

static void wmSetStartWorldView()
{
    wmWorldOffsetX = 0;
    wmWorldOffsetY = 0;

    int value;
    if (wmGetStartWorldMapConfigValue("worldmap_view_x", &value)) {
        wmWorldOffsetX = std::clamp(value, 0, std::max(wmGenData.viewportMaxX, 0));
    }

    if (wmGetStartWorldMapConfigValue("worldmap_view_y", &value)) {
        wmWorldOffsetY = std::clamp(value, 0, std::max(wmGenData.viewportMaxY, 0));
    }
}

// 0x4BCE00 wmWorldMap_exit
void wmWorldMap_exit()
{
    wmTerrainNameOverrides.clear();
    wmRestOverrides.clear();
    wmTownTitleOverrides.clear();
    wmResetTerrainInfo();

    if (wmTerrainTypeList != nullptr) {
        internal_free(wmTerrainTypeList);
        wmTerrainTypeList = nullptr;
    }

    if (wmTileInfoList) {
        internal_free(wmTileInfoList);
        wmTileInfoList = nullptr;
    }

    wmNumHorizontalTiles = 0;
    wmMaxTileNum = 0;

    if (wmEncounterTableList != nullptr) {
        internal_free(wmEncounterTableList);
        wmEncounterTableList = nullptr;
    }

    wmMaxEncounterInfoTables = 0;

    if (wmEncBaseTypeList != nullptr) {
        internal_free(wmEncBaseTypeList);
        wmEncBaseTypeList = nullptr;
    }

    wmMaxEncBaseTypes = 0;

    if (wmAreaInfoList != nullptr) {
        internal_free(wmAreaInfoList);
        wmAreaInfoList = nullptr;
    }

    wmMaxAreaNum = 0;

    if (wmMapInfoList != nullptr) {
        internal_free(wmMapInfoList);
    }

    wmMaxMapNum = 0;

    if (circleBlendTable != nullptr) {
        _freeColorBlendTable(COLOR_GREEN);
        circleBlendTable = nullptr;
    }

    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_WORLDMAP, nullptr);
    messageListFree(&wmMsgFile);
}

// 0x4BCEF8 wmWorldMap_reset
int wmWorldMap_reset()
{
    worldmapLayout = {};
    wmUpdateViewportBounds();
    wmWorldOffsetX = 0;
    wmWorldOffsetY = 0;
    wmResetTerrainInfo();

    // CE: Fix Pathfinder perk.
    gameTimeIncRemainder = 0.0;

    wmWorldMapLoadTempData();
    wmSetStartWorldView();
    wmMarkAllSubTiles(SUBTILE_STATE_UNKNOWN);

    return wmGenDataReset();
}

// 0x4BCF28 wmWorldMap_save
int wmWorldMap_save(File* stream)
{
    int i;
    int j;
    int k;
    EncounterTable* encounter_table;
    EncounterTableEntry* encounter_entry;

    if (fileWriteBool(stream, gDidMeetFrankHorrigan) == -1) return -1;
    if (fileWriteInt32Enum<City>(stream, wmGenData.currentAreaId) == -1) return -1;
    if (fileWriteInt32(stream, wmGenData.worldPosX) == -1) return -1;
    if (fileWriteInt32(stream, wmGenData.worldPosY) == -1) return -1;
    if (fileWriteBool(stream, wmGenData.encounterIconIsVisible) == -1) return -1;
    if (fileWriteInt32Enum<Map>(stream, wmGenData.encounterMapId) == -1) return -1;
    if (fileWriteInt32(stream, wmGenData.encounterTableId) == -1) return -1;
    if (fileWriteInt32(stream, wmGenData.encounterEntryId) == -1) return -1;
    if (fileWriteBool(stream, wmGenData.isInCar) == -1) return -1;
    if (fileWriteInt32Enum<City>(stream, wmGenData.currentCarAreaId) == -1) return -1;
    if (fileWriteInt32(stream, wmGenData.carFuel) == -1) return -1;
    if (fileWriteInt32(stream, wmMaxAreaNum) == -1) return -1;

    for (City areaIdx = CITY_FIRST; areaIdx < wmMaxAreaNum; areaIdx++) {
        CityInfo* cityInfo = &(wmAreaInfoList[areaIdx]);
        if (fileWriteInt32(stream, cityInfo->x) == -1) return -1;
        if (fileWriteInt32(stream, cityInfo->y) == -1) return -1;
        if (fileWriteInt32Enum<CityState>(stream, cityInfo->state) == -1) return -1;
        if (fileWriteInt32Enum<VisitedState>(stream, cityInfo->visitedState) == -1) return -1;
        if (fileWriteInt32(stream, cityInfo->entrancesLength) == -1) return -1;

        for (int entranceIdx = 0; entranceIdx < cityInfo->entrancesLength; entranceIdx++) {
            EntranceInfo* entrance = &(cityInfo->entrances[entranceIdx]);
            if (fileWriteInt32(stream, entrance->state) == -1) return -1;
        }
    }

    if (fileWriteInt32(stream, wmMaxTileNum) == -1) return -1;
    if (fileWriteInt32(stream, wmNumHorizontalTiles) == -1) return -1;

    for (int tileIndex = 0; tileIndex < wmMaxTileNum; tileIndex++) {
        TileInfo* tileInfo = &(wmTileInfoList[tileIndex]);

        for (int column = 0; column < SUBTILE_GRID_HEIGHT; column++) {
            for (int row = 0; row < SUBTILE_GRID_WIDTH; row++) {
                SubtileInfo* subtile = &(tileInfo->subtiles[column][row]);

                if (fileWriteInt32Enum<SubtileState>(stream, subtile->state) == -1) return -1;
            }
        }
    }

    k = 0;
    for (i = 0; i < wmMaxEncounterInfoTables; i++) {
        encounter_table = &(wmEncounterTableList[i]);

        for (j = 0; j < encounter_table->entriesLength; j++) {
            encounter_entry = &(encounter_table->entries[j]);

            if (encounter_entry->counter != -1) {
                k++;
            }
        }
    }

    if (fileWriteInt32(stream, k) == -1) return -1;

    for (i = 0; i < wmMaxEncounterInfoTables; i++) {
        encounter_table = &(wmEncounterTableList[i]);

        for (j = 0; j < encounter_table->entriesLength; j++) {
            encounter_entry = &(encounter_table->entries[j]);

            if (encounter_entry->counter != -1) {
                if (fileWriteInt32(stream, i) == -1) return -1;
                if (fileWriteInt32(stream, j) == -1) return -1;
                if (fileWriteInt32(stream, encounter_entry->counter) == -1) return -1;
            }
        }
    }

    return 0;
}

// 0x4BD28C wmWorldMap_load
int wmWorldMap_load(File* stream)
{
    worldmapLayout = {};
    wmUpdateViewportBounds();
    wmResetTrailMarkers();
    wmResetTerrainInfo();

    if (fileReadBool(stream, &gDidMeetFrankHorrigan) == -1) return -1;
    if (fileReadInt32Enum<City>(stream, &(wmGenData.currentAreaId)) == -1) return -1;
    if (fileReadInt32(stream, &(wmGenData.worldPosX)) == -1) return -1;
    if (fileReadInt32(stream, &(wmGenData.worldPosY)) == -1) return -1;
    if (fileReadBool(stream, &(wmGenData.encounterIconIsVisible)) == -1) return -1;
    if (fileReadInt32Enum<Map>(stream, &(wmGenData.encounterMapId)) == -1) return -1;
    if (fileReadInt32(stream, &(wmGenData.encounterTableId)) == -1) return -1;
    if (fileReadInt32(stream, &(wmGenData.encounterEntryId)) == -1) return -1;
    if (fileReadBool(stream, &(wmGenData.isInCar)) == -1) return -1;
    if (fileReadInt32Enum<City>(stream, &(wmGenData.currentCarAreaId)) == -1) return -1;
    if (fileReadInt32(stream, &(wmGenData.carFuel)) == -1) return -1;

#ifdef FALLOUT_VALIDATE_SAVES
    if (wmGenData.currentAreaId != CITY_INVALID && (wmGenData.currentAreaId < CITY_FIRST || wmGenData.currentAreaId >= wmMaxAreaNum)) {
        gSaveValidator.warn("worldmap", "invalid currentAreaId %d -> none", static_cast<int>(wmGenData.currentAreaId));
        wmGenData.currentAreaId = CITY_INVALID;
    }
    if (wmGenData.currentCarAreaId != CITY_INVALID && (wmGenData.currentCarAreaId < CITY_FIRST || wmGenData.currentCarAreaId >= wmMaxAreaNum)) {
        gSaveValidator.warn("worldmap", "invalid currentCarAreaId %d -> none", static_cast<int>(wmGenData.currentCarAreaId));
        wmGenData.currentCarAreaId = CITY_INVALID;
    }
    if (wmGenData.encounterMapId != MAP_INVALID && (wmGenData.encounterMapId < MAP_FIRST || wmGenData.encounterMapId >= wmMaxMapNum)) {
        gSaveValidator.warn("worldmap", "invalid encounterMapId %d -> none", static_cast<int>(wmGenData.encounterMapId));
        wmGenData.encounterMapId = MAP_INVALID;
    }
    if (wmGenData.encounterTableId != -1 && (wmGenData.encounterTableId < 0 || wmGenData.encounterTableId >= wmMaxEncounterInfoTables)) {
        gSaveValidator.warn("worldmap", "invalid encounterTableId %d -> -1", wmGenData.encounterTableId);
        wmGenData.encounterTableId = -1;
        wmGenData.encounterEntryId = -1;
    } else if (wmGenData.encounterTableId != -1 && wmGenData.encounterEntryId != -1) {
        if (wmGenData.encounterEntryId < 0 || wmGenData.encounterEntryId >= wmEncounterTableList[wmGenData.encounterTableId].entriesLength) {
            gSaveValidator.warn("worldmap", "invalid encounterEntryId %d -> -1", wmGenData.encounterEntryId);
            wmGenData.encounterEntryId = -1;
        }
    }
#endif

    int numCities;
    if (fileReadInt32(stream, &numCities) == -1) return -1;
#ifdef FALLOUT_VALIDATE_SAVES
    // City count in the save. worldmap.txt defines ~50 areas (mods ~100-200);
    // 10000 only rejects clearly corrupted values before the read loop.
    constexpr int kMaxWorldmapCities = 10000;
    if (numCities < 0 || numCities > kMaxWorldmapCities) {
        gSaveValidator.error("worldmap", "invalid city count %d", numCities);
        return -1;
    }
#endif

    if (numCities != wmMaxAreaNum) {
        debugPrint("WorldMap Error: number of cities %d in the save file is different from "
                   "the number of cities %d in the worldmap.txt file.",
            numCities, wmMaxAreaNum);
    }

    for (City areaIdx = CITY_FIRST; areaIdx < numCities; areaIdx++) {
        CityInfo* city = nullptr;
        CityInfo dummyCity = {};

        if (areaIdx < wmMaxAreaNum) {
            city = &(wmAreaInfoList[areaIdx]);
        } else {
            debugPrint("[WARNING] Reading extra city info [%d] into empty buffer\n", areaIdx);
            city = &dummyCity;
        }

        if (fileReadInt32(stream, &(city->x)) == -1) return -1;
        if (fileReadInt32(stream, &(city->y)) == -1) return -1;
        if (fileReadInt32Enum<CityState>(stream, &(city->state)) == -1) return -1;
        if (fileReadInt32Enum<VisitedState>(stream, &(city->visitedState)) == -1) return -1;

        int entranceCount;
        if (fileReadInt32(stream, &(entranceCount)) == -1) {
            return -1;
        }
#ifdef FALLOUT_VALIDATE_SAVES
        // Entrances per city. ENTRANCE_LIST_CAPACITY is small (tens); extra ones are
        // read into a dummy, so 10000 only rejects clearly corrupted counts.
        constexpr int kMaxCityEntrances = 10000;
        if (entranceCount < 0 || entranceCount > kMaxCityEntrances) {
            gSaveValidator.error("worldmap", "invalid entrance count %d", entranceCount);
            return -1;
        }
#endif

        for (int entranceIdx = 0; entranceIdx < entranceCount; entranceIdx++) {
            EntranceInfo* entrance = nullptr;
            EntranceInfo dummyEntrance = {};

            if (areaIdx < wmMaxAreaNum && entranceIdx < ENTRANCE_LIST_CAPACITY) {
                entrance = &(city->entrances[entranceIdx]);
            } else {
                debugPrint("[WARNING] Reading extra entrance info [%d] into empty buffer\n", entranceIdx);
                entrance = &dummyEntrance;
            }

            if (fileReadInt32(stream, &(entrance->state)) == -1) {
                return -1;
            }
        }
    }

    int numTiles;
    if (fileReadInt32(stream, &numTiles) == -1) return -1;

    int numHorizontalTiles;
    if (fileReadInt32(stream, &numHorizontalTiles) == -1) return -1;

#ifdef FALLOUT_VALIDATE_SAVES
    // Worldmap tiles. Vanilla has 20 (mods tens); extra ones are drained into a
    // dummy, so 10000 only rejects clearly corrupted counts.
    constexpr int kMaxWorldmapTiles = 10000;
    if (numTiles < 0 || numTiles > kMaxWorldmapTiles) {
        gSaveValidator.error("worldmap", "invalid tile count %d", numTiles);
        return -1;
    }
    if (numTiles > wmMaxTileNum) {
        gSaveValidator.warn("worldmap", "numTiles %d > max %d (draining extra)", numTiles, wmMaxTileNum);
    }
#endif

    for (int tileIndex = 0; tileIndex < numTiles; tileIndex++) {
#ifdef FALLOUT_VALIDATE_SAVES
        TileInfo dummyTile = {};
        TileInfo* tile = (tileIndex < wmMaxTileNum) ? &(wmTileInfoList[tileIndex]) : &dummyTile;
#else
        TileInfo* tile = &(wmTileInfoList[tileIndex]);
#endif

        for (int column = 0; column < SUBTILE_GRID_HEIGHT; column++) {
            for (int row = 0; row < SUBTILE_GRID_WIDTH; row++) {
                SubtileInfo* subtile = &(tile->subtiles[column][row]);

                if (fileReadInt32Enum<SubtileState>(stream, &(subtile->state)) == -1) return -1;
            }
        }
    }

    int numCounters;
    if (fileReadInt32(stream, &numCounters) == -1) return -1;
#ifdef FALLOUT_VALIDATE_SAVES
    // Encounter counters = tables x entries (vanilla a few thousand at most);
    // 100000 only rejects clearly corrupted counts.
    constexpr int kMaxEncounterCounters = 100000;
    if (numCounters < 0 || numCounters > kMaxEncounterCounters) {
        gSaveValidator.error("worldmap", "invalid counter count %d", numCounters);
        return -1;
    }
#endif

    for (int counterIdx = 0; counterIdx < numCounters; counterIdx++) {
        int encounterTableIdx;
        int encounterTableEntryIdx;

        if (fileReadInt32(stream, &encounterTableIdx) == -1) return -1;
        if (fileReadInt32(stream, &encounterTableEntryIdx) == -1) return -1;

#ifdef FALLOUT_VALIDATE_SAVES
        if (encounterTableIdx < 0 || encounterTableIdx >= wmMaxEncounterInfoTables) {
            int dummyCounter;
            if (fileReadInt32(stream, &dummyCounter) == -1) return -1;
            gSaveValidator.warn("worldmap", "encounterTableIdx %d out of range -> skip", encounterTableIdx);
            continue;
        }
        EncounterTable* encounterTable = &(wmEncounterTableList[encounterTableIdx]);
        if (encounterTableEntryIdx < 0 || encounterTableEntryIdx >= encounterTable->entriesLength) {
            int dummyCounter;
            if (fileReadInt32(stream, &dummyCounter) == -1) return -1;
            gSaveValidator.warn("worldmap", "encounterEntryIdx %d out of range -> skip", encounterTableEntryIdx);
            continue;
        }
#else
        EncounterTable* encounterTable = &(wmEncounterTableList[encounterTableIdx]);
#endif
        EncounterTableEntry* encounterTableEntry = &(encounterTable->entries[encounterTableEntryIdx]);

        if (fileReadInt32(stream, &(encounterTableEntry->counter)) == -1) return -1;
    }

    wmInterfaceCenterOnParty();

    return 0;
}

// 0x4BD678 wmWorldMapSaveTempData
static int wmWorldMapSaveTempData()
{
    File* stream = fileOpen("worldmap.dat", "wb");
    if (stream == nullptr) {
        return -1;
    }

    int rc = 0;
    if (wmWorldMap_save(stream) == -1) {
        rc = -1;
    }

    fileClose(stream);

    return rc;
}

// 0x4BD6B4 wmWorldMapLoadTempData
static int wmWorldMapLoadTempData()
{
    File* stream = fileOpen("worldmap.dat", "rb");
    if (stream == nullptr) {
        return -1;
    }

    int rc = 0;
    if (wmWorldMap_load(stream) == -1) {
        rc = -1;
    }

    fileClose(stream);

    return rc;
}

// 0x4BD6F0 wmConfigInit
static int wmConfigInit()
{
    if (wmAreaInit() == -1) {
        return -1;
    }

    ScopedConfig config;
    if (!config) {
        return -1;
    }

    if (configRead(config.get(), "data\\worldmap.txt", true)) {
        for (int index = 0; index < ENCOUNTER_FREQUENCY_TYPE_COUNT; index++) {
            if (!configGetInt(config.get(), "data", wmFreqStrs[index], &(wmFreqValues[index]))) {
                break;
            }
        }

        char* terrainTypes;
        configGetString(config.get(), "data", "terrain_types", &terrainTypes);
        wmParseTerrainTypes(config.get(), terrainTypes);

        for (int index = 0;; index++) {
            char section[40];
            snprintf(section, sizeof(section), "Encounter Table %d", index);

            char* lookupName;
            if (!configGetString(config.get(), section, "lookup_name", &lookupName)) {
                break;
            }

            if (wmReadEncounterType(config.get(), lookupName, section) == -1) {
                return -1;
            }
        }

        if (!configGetInt(config.get(), "Tile Data", "num_horizontal_tiles", &wmNumHorizontalTiles)) {
            showMessageBox("\nwmConfigInit::Error loading tile data!");
            return -1;
        }

        for (int tileIndex = 0; tileIndex < 9999; tileIndex++) {
            char section[40];
            snprintf(section, sizeof(section), "Tile %d", tileIndex);

            InterfaceFrameId artIndex;
            if (!configGetEnum<InterfaceFrameId>(config.get(), section, "art_idx", &artIndex)) {
                break;
            }

            wmMaxTileNum++;

            TileInfo* worldmapTiles = (TileInfo*)internal_realloc(wmTileInfoList, sizeof(*wmTileInfoList) * wmMaxTileNum);
            if (worldmapTiles == nullptr) {
                showMessageBox("\nwmConfigInit::Error loading tiles!");
                exit(1);
            }

            wmTileInfoList = worldmapTiles;

            TileInfo* tile = &(worldmapTiles[wmMaxTileNum - 1]);

            // NOTE: Uninline.
            wmTileSlotInit(tile);

            tile->fid = FrmId(artIndex).fid();

            int encounterDifficulty;
            if (configGetInt(config.get(), section, "encounter_difficulty", &encounterDifficulty)) {
                tile->encounterDifficultyModifier = encounterDifficulty;
            }

            char* walkMaskName;
            if (configGetString(config.get(), section, "walk_mask_name", &walkMaskName)) {
                strncpy(tile->walkMaskName, walkMaskName, TILE_WALK_MASK_NAME_SIZE);
            }

            for (int column = 0; column < SUBTILE_GRID_HEIGHT; column++) {
                for (int row = 0; row < SUBTILE_GRID_WIDTH; row++) {
                    char key[40];
                    snprintf(key, sizeof(key), "%d_%d", row, column);

                    char* subtileProps;
                    if (!configGetString(config.get(), section, key, &subtileProps)) {
                        showMessageBox("\nwmConfigInit::Error loading tiles!");
                        exit(1);
                    }

                    if (wmParseSubTileInfo(tile, row, column, subtileProps) == -1) {
                        showMessageBox("\nwmConfigInit::Error loading tiles!");
                        exit(1);
                    }
                }
            }
        }
    }

    return 0;
}

// 0x4BD9F0 wmReadEncounterType
static int wmReadEncounterType(Config* config, char* lookupName, char* sectionKey)
{
    wmMaxEncounterInfoTables++;

    EncounterTable* encounterTables = (EncounterTable*)internal_realloc(wmEncounterTableList, sizeof(EncounterTable) * wmMaxEncounterInfoTables);
    if (encounterTables == nullptr) {
        showMessageBox("\nwmConfigInit::Error loading Encounter Table!");
        exit(1);
    }

    wmEncounterTableList = encounterTables;

    EncounterTable* encounterTable = &(encounterTables[wmMaxEncounterInfoTables - 1]);

    // NOTE: Uninline.
    wmEncounterTableSlotInit(encounterTable);

    encounterTable->index = wmMaxEncounterInfoTables - 1;
    strncpy(encounterTable->lookupName, lookupName, 40);

    char* str;
    if (configGetString(config, sectionKey, "maps", &str)) {
        while (*str != '\0') {
            if (encounterTable->mapsLength >= 6) {
                break;
            }

            if (strParseStrFromFuncEnum<Map>(&str, &(encounterTable->maps[encounterTable->mapsLength]), wmParseFindMapIdxMatch) == -1) {
                break;
            }

            encounterTable->mapsLength++;
        }
    }

    for (;;) {
        char key[40];
        snprintf(key, sizeof(key), "enc_%02d", encounterTable->entriesLength);

        char* str;
        if (!configGetString(config, sectionKey, key, &str)) {
            break;
        }

        if (encounterTable->entriesLength >= 40) {
            showMessageBox("\nwmConfigInit::Error: Encounter Table: Too many table indexes!!");
            exit(1);
        }

        pConfigCfg = config;

        if (wmParseEncounterTableIndex(&(encounterTable->entries[encounterTable->entriesLength]), str) == -1) {
            return -1;
        }

        encounterTable->entriesLength++;
    }

    return 0;
}

// 0x4BDB64 wmParseEncounterTableIndex
static int wmParseEncounterTableIndex(EncounterTableEntry* encounterTableEntry, char* string)
{
    // NOTE: Uninline.
    if (wmEncounterTypeSlotInit(encounterTableEntry) == -1) {
        return -1;
    }

    while (string != nullptr && *string != '\0') {
        strParseIntWithKey(&string, "chance", &(encounterTableEntry->chance), ":");
        strParseIntWithKey(&string, "counter", &(encounterTableEntry->counter), ":");

        if (strstr(string, "special")) {
            encounterTableEntry->flags |= ENCOUNTER_ENTRY_SPECIAL;

            // CE: Original code unconditionally consumes 8 characters, which is
            // right when "special" is followed by conditions (separated with
            // comma). However when "special" is the last keyword (which I guess
            // is wrong, but present in worldmap.txt), consuming 8 characters
            // sets pointer past NULL terminator, which can lead to many bad
            // things (UB).
            string += 7;
            if (*string != '\0') {
                string++;
            }
        }

        if (string != nullptr) {
            char* pch = strstr(string, "map:");
            if (pch != nullptr) {
                string = pch + 4;
                strParseStrFromFuncEnum<Map>(&string, &(encounterTableEntry->map), wmParseFindMapIdxMatch);
            }
        }

        if (wmParseEncounterSubEncStr(encounterTableEntry, &string) == -1) {
            break;
        }

        if (string != nullptr) {
            char* pch = strstr(string, "scenery:");
            if (pch != nullptr) {
                string = pch + 8;
                strParseStrFromListEnum<EncounterSceneryType>(&string, &(encounterTableEntry->scenery), wmSceneryStrs, ENCOUNTER_SCENERY_TYPE_COUNT);
            }
        }

        wmParseConditional(&string, "if", &(encounterTableEntry->condition));
    }

    return 0;
}

// 0x4BDCA8 wmParseEncounterSubEncStr
static int wmParseEncounterSubEncStr(EncounterTableEntry* encounterTableEntry, char** stringPtr)
{
    char* string = *stringPtr;
    if (compat_strnicmp(string, "enc:", 4) != 0) {
        return -1;
    }

    // Consume "enc:".
    string += 4;

    char* comma = strstr(string, ",");
    if (comma != nullptr) {
        // Comma is present, position string pointer to the next chunk.
        *stringPtr = comma + 1;
        *comma = '\0';
    } else {
        // No comma, this chunk is the last one.
        *stringPtr = nullptr;
    }

    while (string != nullptr) {
        EncounterTableSubEntry* encounterTableSubEntry = &(encounterTableEntry->subEntries[encounterTableEntry->subEntiesLength]);

        // NOTE: Uninline.
        wmEncounterSubEncSlotInit(encounterTableSubEntry);

        if (*string == '(') {
            string++;
            encounterTableSubEntry->minimumCount = atoi(string);

            while (*string != '\0' && *string != '-') {
                string++;
            }

            if (*string == '-') {
                string++;
            }

            encounterTableSubEntry->maximumCount = atoi(string);

            while (*string != '\0' && *string != ')') {
                string++;
            }

            if (*string == ')') {
                string++;
            }
        }

        while (*string == ' ') {
            string++;
        }

        char* end = string;
        while (*end != '\0' && *end != ' ') {
            end++;
        }

        char ch = *end;
        *end = '\0';

        if (strParseStrFromFunc(&string, &(encounterTableSubEntry->encounterIndex), wmParseFindSubEncTypeMatch) == -1) {
            return -1;
        }

        *end = ch;

        if (ch == ' ') {
            string++;
        }

        end = string;
        while (*end != '\0' && *end != ' ') {
            end++;
        }

        ch = *end;
        *end = '\0';

        if (*string != '\0') {
            strParseStrFromListEnum<EncounterSituation>(&string, &(encounterTableSubEntry->situation), wmEncOpStrs, ENCOUNTER_SITUATION_COUNT);
        }

        *end = ch;

        encounterTableEntry->subEntiesLength++;

        while (*string == ' ') {
            string++;
        }

        if (*string == '\0') {
            string = nullptr;
        }
    }

    if (comma != nullptr) {
        *comma = ',';
    }

    return 0;
}

// 0x4BDE94 wmParseFindSubEncTypeMatch
static int wmParseFindSubEncTypeMatch(char* str, int* valuePtr)
{
    *valuePtr = 0;

    if (compat_stricmp(str, "player") == 0) {
        *valuePtr = -1;
        return 0;
    }

    if (wmFindEncBaseTypeMatch(str, valuePtr) == 0) {
        return 0;
    }

    if (wmReadEncBaseType(str, valuePtr) == 0) {
        return 0;
    }

    return -1;
}

// 0x4BDED8 wmFindEncBaseTypeMatch
static int wmFindEncBaseTypeMatch(char* str, int* valuePtr)
{
    for (int index = 0; index < wmMaxEncBaseTypes; index++) {
        if (compat_stricmp(wmEncBaseTypeList[index].name, str) == 0) {
            *valuePtr = index;
            return 0;
        }
    }

    *valuePtr = -1;
    return -1;
}

// 0x4BDF34 wmReadEncBaseType
static int wmReadEncBaseType(char* name, int* valuePtr)
{
    char section[40];
    snprintf(section, sizeof(section), "Encounter: %s", name);

    char key[40];
    snprintf(key, sizeof(key), "type_00");

    char* string;
    if (!configGetString(pConfigCfg, section, key, &string)) {
        return -1;
    }

    wmMaxEncBaseTypes++;

    Encounter* encounters = (Encounter*)internal_realloc(wmEncBaseTypeList, sizeof(*wmEncBaseTypeList) * wmMaxEncBaseTypes);
    if (encounters == nullptr) {
        showMessageBox("\nwmConfigInit::Error Reading EncBaseType!");
        exit(1);
    }

    wmEncBaseTypeList = encounters;

    Encounter* encounter = &(encounters[wmMaxEncBaseTypes - 1]);

    // NOTE: Uninline.
    wmEncBaseTypeSlotInit(encounter);

    strncpy(encounter->name, name, 40);

    while (1) {
        if (wmParseEncBaseSubTypeStr(&(encounter->entries[encounter->entriesLength]), &string) == -1) {
            return -1;
        }

        encounter->entriesLength++;

        snprintf(key, sizeof(key), "type_%02d", encounter->entriesLength);

        if (!configGetString(pConfigCfg, section, key, &string)) {
            int team;
            configGetInt(pConfigCfg, section, "team_num", &team);

            for (int index = 0; index < encounter->entriesLength; index++) {
                EncounterEntry* encounterEntry = &(encounter->entries[index]);
                if (ProtoId(encounterEntry->pid).objectType() == OBJ_TYPE_CRITTER) {
                    encounterEntry->team = team;
                }
            }

            if (configGetString(pConfigCfg, section, "position", &string)) {
                strParseStrFromListEnum<EncounterFormationType>(&string, &(encounter->position), wmFormationStrs, ENCOUNTER_FORMATION_TYPE_COUNT);
                strParseIntWithKey(&string, "spacing", &(encounter->spacing), ":");
                strParseIntWithKey(&string, "distance", &(encounter->distance), ":");
            }

            *valuePtr = wmMaxEncBaseTypes - 1;

            return 0;
        }
    }

    return -1;
}

// 0x4BE140 wmParseEncBaseSubTypeStr
static int wmParseEncBaseSubTypeStr(EncounterEntry* encounterEntry, char** stringPtr)
{
    char* string = *stringPtr;

    // NOTE: Uninline.
    if (wmEncBaseSubTypeSlotInit(encounterEntry) == -1) {
        return -1;
    }

    if (strParseIntWithKey(&string, "ratio", &(encounterEntry->ratio), ":") == 0) {
        encounterEntry->ratioMode = ENCOUNTER_RATIO_MODE_USE_RATIO;
    }

    if (strstr(string, "dead,") == string) {
        encounterEntry->flags |= ENCOUNTER_SUBINFO_DEAD;
        string += 5;
    }

    strParseIntWithKey(&string, "pid", &(encounterEntry->pid), ":");
    if (encounterEntry->pid == 0) {
        encounterEntry->pid = ProtoId::kEmptyPid;
    }

    strParseIntWithKey(&string, "distance", &(encounterEntry->distance), ":");
    strParseIntWithKey(&string, "tilenum", &(encounterEntry->tile), ":");

    for (int index = 0; index < 10; index++) {
        if (strstr(string, "item:") == nullptr) {
            break;
        }

        wmParseEncounterItemType(&string, &(encounterEntry->items[encounterEntry->itemsLength]), &(encounterEntry->itemsLength), ":");
    }

    strParseIntWithKey(&string, "script", &(encounterEntry->scriptIdx), ":");
    wmParseConditional(&string, "if", &(encounterEntry->condition));

    return 0;
}

// NOTE: Inlined.
//
// 0x4BE2A0 wmEncBaseTypeSlotInit
static int wmEncBaseTypeSlotInit(Encounter* encounter)
{
    encounter->name[0] = '\0';
    encounter->position = ENCOUNTER_FORMATION_TYPE_SURROUNDING;
    encounter->spacing = 1;
    encounter->distance = -1;
    encounter->entriesLength = 0;

    return 0;
}

// NOTE: Inlined.
//
// 0x4BE2C4 wmEncBaseSubTypeSlotInit
static int wmEncBaseSubTypeSlotInit(EncounterEntry* encounterEntry)
{
    encounterEntry->field_28 = -1;
    encounterEntry->ratioMode = ENCOUNTER_RATIO_MODE_SINGLE;
    encounterEntry->ratio = 100;
    encounterEntry->pid = ProtoId::kEmptyPid;
    encounterEntry->flags = ENCOUNTER_SUBINFO_NONE;
    encounterEntry->distance = 0;
    encounterEntry->tile = -1;
    encounterEntry->itemsLength = 0;
    encounterEntry->scriptIdx = -1;
    encounterEntry->team = -1;

    return wmConditionalDataInit(&(encounterEntry->condition));
}

// NOTE: Inlined.
//
// 0x4BE32C wmEncounterSubEncSlotInit
static int wmEncounterSubEncSlotInit(EncounterTableSubEntry* encounterTableSubEntry)
{
    encounterTableSubEntry->minimumCount = 1;
    encounterTableSubEntry->maximumCount = 1;
    encounterTableSubEntry->encounterIndex = -1;
    encounterTableSubEntry->situation = ENCOUNTER_SITUATION_NOTHING;

    return 0;
}

// NOTE: Inlined.
//
// 0x4BE34C wmEncounterTypeSlotInit
static int wmEncounterTypeSlotInit(EncounterTableEntry* encounterTableEntry)
{
    encounterTableEntry->flags = ENCOUNTER_ENTRY_NONE;
    encounterTableEntry->map = MAP_INVALID;
    encounterTableEntry->scenery = ENCOUNTER_SCENERY_TYPE_NORMAL;
    encounterTableEntry->chance = 0;
    encounterTableEntry->counter = -1;
    encounterTableEntry->subEntiesLength = 0;

    return wmConditionalDataInit(&(encounterTableEntry->condition));
}

// NOTE: Inlined.
//
// 0x4BE3B8 wmEncounterTableSlotInit
static int wmEncounterTableSlotInit(EncounterTable* encounterTable)
{
    encounterTable->lookupName[0] = '\0';
    encounterTable->mapsLength = 0;
    encounterTable->field_48 = 0;
    encounterTable->entriesLength = 0;

    return 0;
}

// NOTE: Inlined.
//
// 0x4BE3D4 wmTileSlotInit
static int wmTileSlotInit(TileInfo* tile)
{
    tile->fid = -1;
    tile->handle = INVALID_CACHE_ENTRY;
    tile->data = nullptr;
    tile->walkMaskName[0] = '\0';
    tile->walkMaskData = nullptr;
    tile->encounterDifficultyModifier = 0;

    return 0;
}

// NOTE: Inlined.
//
// 0x4BE400 wmTerrainTypeSlotInit
static int wmTerrainTypeSlotInit(Terrain* terrain)
{
    terrain->lookupName[0] = '\0';
    terrain->difficulty = 0;
    terrain->mapsLength = 0;

    return 0;
}

// 0x4BE378
static int wmConditionalDataInit(EncounterCondition* condition)
{
    condition->entriesLength = 0;

    for (int index = 0; index < 3; index++) {
        EncounterConditionEntry* conditionEntry = &(condition->entries[index]);
        conditionEntry->type = ENCOUNTER_CONDITION_TYPE_NONE;
        conditionEntry->conditionalOperator = ENCOUNTER_CONDITIONAL_OPERATOR_NONE;
        conditionEntry->param = 0;
        conditionEntry->value = 0;
    }

    for (int index = 0; index < 2; index++) {
        condition->logicalOperators[index] = ENCOUNTER_LOGICAL_OPERATOR_NONE;
    }

    return 0;
}

// 0x4BE414 wmParseTerrainTypes
static int wmParseTerrainTypes(Config* config, char* string)
{
    if (*string == '\0') {
        return -1;
    }

    int terrainCount = 1;

    char* pch = string;
    while (*pch != '\0') {
        if (*pch == ',') {
            terrainCount++;
        }
        pch++;
    }

    wmMaxTerrainTypes = terrainCount;

    wmTerrainTypeList = (Terrain*)internal_malloc(sizeof(*wmTerrainTypeList) * terrainCount);
    if (wmTerrainTypeList == nullptr) {
        return -1;
    }

    for (int index = 0; index < wmMaxTerrainTypes; index++) {
        Terrain* terrain = &(wmTerrainTypeList[index]);

        // NOTE: Uninline.
        wmTerrainTypeSlotInit(terrain);
    }

    compat_strlwr(string);

    pch = string;
    for (int index = 0; index < wmMaxTerrainTypes; index++) {
        Terrain* terrain = &(wmTerrainTypeList[index]);

        pch += strspn(pch, " ");

        size_t endPos = strcspn(pch, ",");
        char end = pch[endPos];
        pch[endPos] = '\0';

        size_t delimeterPos = strcspn(pch, ":");
        char delimeter = pch[delimeterPos];
        pch[delimeterPos] = '\0';

        strncpy(terrain->lookupName, pch, 40);
        terrain->difficulty = atoi(pch + delimeterPos + 1);

        pch[delimeterPos] = delimeter;
        pch[endPos] = end;

        if (end == ',') {
            pch += endPos + 1;
        }
    }

    for (int index = 0; index < wmMaxTerrainTypes; index++) {
        wmParseTerrainRndMaps(config, &(wmTerrainTypeList[index]));
    }

    return 0;
}

// 0x4BE598 wmParseTerrainRndMaps
static int wmParseTerrainRndMaps(Config* config, Terrain* terrain)
{
    char section[40];
    snprintf(section, sizeof(section), "Random Maps: %s", terrain->lookupName);

    for (;;) {
        char key[40];
        snprintf(key, sizeof(key), "map_%02d", terrain->mapsLength);

        char* string;
        if (!configGetString(config, section, key, &string)) {
            break;
        }

        if (strParseStrFromFuncEnum<Map>(&string, &(terrain->maps[terrain->mapsLength]), wmParseFindMapIdxMatch) == -1) {
            return -1;
        }

        terrain->mapsLength++;

        if (terrain->mapsLength >= 20) {
            return -1;
        }
    }

    return 0;
}

// 0x4BE61C wmParseSubTileInfo
static int wmParseSubTileInfo(TileInfo* tile, int row, int column, char* string)
{
    SubtileInfo* subtile = &(tile->subtiles[column][row]);
    subtile->state = SUBTILE_STATE_UNKNOWN;

    if (strParseStrFromFunc(&string, &(subtile->terrain), wmParseFindTerrainTypeMatch) == -1) {
        return -1;
    }

    if (strParseStrFromListEnum<SubtileFill>(&string, &(subtile->fill), wmFillStrs, SUBTILE_FILL_COUNT) == -1) {
        return -1;
    }

    for (int index = DAY_PART_FIRST; index < DAY_PART_COUNT; index++) {
        if (strParseStrFromListEnum<EncounterFrequencyType>(&string, &(subtile->encounterChance[index]), wmFreqStrs, ENCOUNTER_FREQUENCY_TYPE_COUNT) == -1) {
            return -1;
        }
    }

    if (strParseStrFromFunc(&string, &(subtile->encounterType), wmParseFindEncounterTypeMatch) == -1) {
        return -1;
    }

    return 0;
}

// 0x4BE6D4 wmParseFindEncounterTypeMatch
static int wmParseFindEncounterTypeMatch(char* string, int* valuePtr)
{
    for (int index = 0; index < wmMaxEncounterInfoTables; index++) {
        if (compat_stricmp(string, wmEncounterTableList[index].lookupName) == 0) {
            *valuePtr = index;
            return 0;
        }
    }

    debugPrint("WorldMap Error: Couldn't find match for Encounter Type!");

    *valuePtr = -1;

    return -1;
}

// 0x4BE73C wmParseFindTerrainTypeMatch
static int wmParseFindTerrainTypeMatch(char* string, int* valuePtr)
{
    for (int index = 0; index < wmMaxTerrainTypes; index++) {
        Terrain* terrain = &(wmTerrainTypeList[index]);
        if (compat_stricmp(string, terrain->lookupName) == 0) {
            *valuePtr = index;
            return 0;
        }
    }

    debugPrint("WorldMap Error: Couldn't find match for Terrain Type!");

    *valuePtr = -1;

    return -1;
}

// 0x4BE7A4 wmParseEncounterItemType
static int wmParseEncounterItemType(char** stringPtr, EncounterItem* encounterItem, int* itemCountPtr, const char* delimeters)
{
    char* string = *stringPtr;

    if (*string == '\0') {
        return -1;
    }

    compat_strlwr(string);

    if (*string == ',') {
        string++;
        *stringPtr += 1;
    }

    string += strspn(string, " ");

    size_t commaPos = strcspn(string, ",");

    char comma = string[commaPos];
    string[commaPos] = '\0';

    size_t delimPos = strcspn(string, delimeters);
    char delim = string[delimPos];
    string[delimPos] = '\0';

    bool found = false;
    if (strcmp(string, "item") == 0) {
        *stringPtr += commaPos + 1;
        found = true;
        wmParseItemType(string + delimPos + 1, encounterItem);
        *itemCountPtr += 1;
    }

    string[delimPos] = delim;
    string[commaPos] = comma;

    return found ? 0 : -1;
}

// 0x4BE888 wmParseItemType
static int wmParseItemType(char* string, EncounterItem* encounterItem)
{
    while (*string == ' ') {
        string++;
    }

    encounterItem->minimumQuantity = 1;
    encounterItem->maximumQuantity = 1;
    encounterItem->isEquipped = false;

    if (*string == '(') {
        string++;

        encounterItem->minimumQuantity = atoi(string);

        while (isdigit(*string)) {
            string++;
        }

        if (*string == '-') {
            string++;

            encounterItem->maximumQuantity = atoi(string);

            while (isdigit(*string)) {
                string++;
            }
        } else {
            encounterItem->maximumQuantity = encounterItem->minimumQuantity;
        }

        if (*string == ')') {
            string++;
        }
    }

    while (*string == ' ') {
        string++;
    }

    encounterItem->pid = atoi(string);

    while (isdigit(*string)) {
        string++;
    }

    while (*string == ' ') {
        string++;
    }

    if (strstr(string, "{wielded}") != nullptr
        || strstr(string, "(wielded)") != nullptr
        || strstr(string, "{worn}") != nullptr
        || strstr(string, "(worn)") != nullptr) {
        encounterItem->isEquipped = true;
    }

    return 0;
}

// 0x4BE988 wmParseConditional
static int wmParseConditional(char** stringPtr, const char* ifString, EncounterCondition* condition)
{
    while (condition->entriesLength < 3) {
        EncounterConditionEntry* conditionEntry = &(condition->entries[condition->entriesLength]);
        if (wmParseSubConditional(stringPtr, ifString, &(conditionEntry->type), &(conditionEntry->conditionalOperator), &(conditionEntry->param), &(conditionEntry->value)) == -1) {
            return -1;
        }

        condition->entriesLength++;

        char* andStatement = strstr(*stringPtr, "and");
        if (andStatement != nullptr) {
            *stringPtr = andStatement + 3;
            condition->logicalOperators[condition->entriesLength - 1] = ENCOUNTER_LOGICAL_OPERATOR_AND;
            continue;
        }

        char* orStatement = strstr(*stringPtr, "or");
        if (orStatement != nullptr) {
            *stringPtr = orStatement + 2;
            condition->logicalOperators[condition->entriesLength - 1] = ENCOUNTER_LOGICAL_OPERATOR_OR;
            continue;
        }

        break;
    }

    return 0;
}

// 0x4BEA24 wmParseSubConditional
static int wmParseSubConditional(char** stringPtr, const char* ifString, EncounterConditionType* typePtr, EncounterConditionalOperator* operatorPtr, int* paramPtr, int* valuePtr)
{
    char* string = *stringPtr;

    if (string == nullptr) {
        return -1;
    }

    if (*string == '\0') {
        return -1;
    }

    compat_strlwr(string);

    if (*string == ',') {
        string++;
        *stringPtr = string;
    }

    string += strspn(string, " ");

    size_t commaPos = strcspn(string, ",");

    char comma = string[commaPos];
    string[commaPos] = '\0';

    size_t parenPos = strcspn(string, "(");
    char paren = string[parenPos];
    string[parenPos] = '\0';

    bool found = false;
    if (strstr(string, ifString) == string) {
        found = true;
    }

    string[parenPos] = paren;
    string[commaPos] = comma;

    if (!found) {
        return -1;
    }

    string += parenPos + 1;

    char* pch;
    if (strstr(string, "rand(") == string) {
        string += 5;
        *typePtr = ENCOUNTER_CONDITION_TYPE_RANDOM;
        *operatorPtr = ENCOUNTER_CONDITIONAL_OPERATOR_NONE;
        *paramPtr = atoi(string);

        pch = strstr(string, ")");
        if (pch != nullptr) {
            string = pch + 1;
        }

        pch = strstr(string, ")");
        if (pch != nullptr) {
            string = pch + 1;
        }

        pch = strstr(string, ",");
        if (pch != nullptr) {
            string = pch + 1;
        }

        *stringPtr = string;
        return 0;
    } else if (strstr(string, "global(") == string) {
        string += 7;
        *typePtr = ENCOUNTER_CONDITION_TYPE_GLOBAL;
        *paramPtr = atoi(string);

        pch = strstr(string, ")");
        if (pch != nullptr) {
            string = pch + 1;
        }

        while (*string == ' ') {
            string++;
        }

        if (wmParseConditionalEval(&string, operatorPtr) != -1) {
            *valuePtr = atoi(string);

            pch = strstr(string, ")");
            if (pch != nullptr) {
                string = pch + 1;
            }

            pch = strstr(string, ",");
            if (pch != nullptr) {
                string = pch + 1;
            }
            *stringPtr = string;
            return 0;
        }
    } else if (strstr(string, "player(level)") == string) {
        string += 13;
        *typePtr = ENCOUNTER_CONDITION_TYPE_PLAYER;

        while (*string == ' ') {
            string++;
        }

        if (wmParseConditionalEval(&string, operatorPtr) != -1) {
            *valuePtr = atoi(string);

            pch = strstr(string, ")");
            if (pch != nullptr) {
                string = pch + 1;
            }

            pch = strstr(string, ",");
            if (pch != nullptr) {
                string = pch + 1;
            }
            *stringPtr = string;
            return 0;
        }
    } else if (strstr(string, "days_played") == string) {
        string += 11;
        *typePtr = ENCOUNTER_CONDITION_TYPE_DAYS_PLAYED;

        while (*string == ' ') {
            string++;
        }

        if (wmParseConditionalEval(&string, operatorPtr) != -1) {
            *valuePtr = atoi(string);

            pch = strstr(string, ")");
            if (pch != nullptr) {
                string = pch + 1;
            }

            pch = strstr(string, ",");
            if (pch != nullptr) {
                string = pch + 1;
            }
            *stringPtr = string;
            return 0;
        }
    } else if (strstr(string, "time_of_day") == string) {
        string += 11;
        *typePtr = ENCOUNTER_CONDITION_TYPE_TIME_OF_DAY;

        while (*string == ' ') {
            string++;
        }

        if (wmParseConditionalEval(&string, operatorPtr) != -1) {
            *valuePtr = atoi(string);

            pch = strstr(string, ")");
            if (pch != nullptr) {
                string = pch + 1;
            }

            pch = strstr(string, ",");
            if (pch != nullptr) {
                string = pch + 1;
            }
            *stringPtr = string;
            return 0;
        }
    } else if (strstr(string, "enctr(num_critters)") == string) {
        string += 19;
        *typePtr = ENCOUNTER_CONDITION_TYPE_NUMBER_OF_CRITTERS;

        while (*string == ' ') {
            string++;
        }

        if (wmParseConditionalEval(&string, operatorPtr) != -1) {
            *valuePtr = atoi(string);

            pch = strstr(string, ")");
            if (pch != nullptr) {
                string = pch + 1;
            }

            pch = strstr(string, ",");
            if (pch != nullptr) {
                string = pch + 1;
            }
            *stringPtr = string;
            return 0;
        }
    } else {
        *stringPtr = string;
        return 0;
    }

    return -1;
}

// 0x4BEEBC wmParseConditionalEval
static int wmParseConditionalEval(char** stringPtr, EncounterConditionalOperator* conditionalOperatorPtr)
{
    char* string = *stringPtr;

    *conditionalOperatorPtr = ENCOUNTER_CONDITIONAL_OPERATOR_NONE;

    EncounterConditionalOperator index;
    for (index = ENCOUNTER_CONDITIONAL_OPERATOR_FIRST; index < ENCOUNTER_CONDITIONAL_OPERATOR_COUNT; index++) {
        if (strstr(string, wmConditionalOpStrs[index]) == string) {
            break;
        }
    }

    if (index == ENCOUNTER_CONDITIONAL_OPERATOR_COUNT) {
        return -1;
    }

    *conditionalOperatorPtr = index;

    string += strlen(wmConditionalOpStrs[index]);
    while (*string == ' ') {
        string++;
    }

    *stringPtr = string;

    return 0;
}

// NOTE: Inlined.
//
// 0x4BEF1C wmAreaSlotInit
static int wmAreaSlotInit(CityInfo* area)
{
    area->name[0] = '\0';
    area->areaId = CITY_INVALID;
    area->x = 0;
    area->y = 0;
    area->size = CITY_SIZE_LARGE;
    area->state = CITY_STATE_UNKNOWN;
    area->lockState = LOCK_STATE_UNLOCKED;
    area->visitedState = VisitedState::Unknown;
    area->mapFid = -1;
    area->labelFid = -1;
    area->entrancesLength = 0;

    return 0;
}

// 0x4BEF68 wmAreaInit
static int wmAreaInit()
{
    if (wmMapInit() == -1) {
        return -1;
    }

    ScopedConfig cfg;
    if (!cfg) {
        return -1;
    }

    if (configRead(cfg.get(), "data\\city.txt", true)) {
        if (wmParseAreasConfig(cfg.get()) == -1) {
            return -1;
        }
    }

    return 0;
}

// 0x4BF3E0 wmParseFindMapIdxMatch
static int wmParseFindMapIdxMatch(char* string, int* valuePtr)
{
    for (Map index = MAP_FIRST; index < wmMaxMapNum; index++) {
        MapInfo* map = &(wmMapInfoList[index]);
        if (compat_stricmp(string, map->lookupName) == 0) {
            *valuePtr = index;
            return 0;
        }
    }

    debugPrint("\nWorldMap Error: Couldn't find match for Map Index!");

    *valuePtr = MAP_INVALID;
    return -1;
}

// NOTE: Inlined.
//
// 0x4BF448 wmEntranceSlotInit
static int wmEntranceSlotInit(EntranceInfo* entrance)
{
    entrance->state = 0;
    entrance->x = 0;
    entrance->y = 0;
    entrance->map = MAP_INVALID;
    entrance->elevation = ELEVATION_FIRST;
    entrance->tile = 0;
    entrance->rotation = ROTATION_NE;

    return 0;
}

// 0x4BF47C wmMapSlotInit
static int wmMapSlotInit(MapInfo* map)
{
    map->lookupName[0] = '\0';
    map->field_28 = -1;
    map->field_2C = -1;
    map->mapFileName[0] = '\0';
    map->music[0] = '\0';
    map->flags = MAP_SAVED | MAP_DEAD_BODIES_AGE | MAP_PIPBOY_ACTIVE | MAP_CAN_REST_ELEVATION_0 | MAP_CAN_REST_ELEVATION_1 | MAP_CAN_REST_ELEVATION_2;
    map->ambientSoundEffectsLength = 0;
    map->startPointsLength = 0;

    return 0;
}

// 0x4BF4BC wmMapInit
static int wmMapInit()
{
    ScopedConfig config;
    if (!config) {
        return -1;
    }

    if (configRead(config.get(), "data\\maps.txt", true)) {
        if (wmParseMapsConfig(config.get()) == -1) {
            return -1;
        }
    }

    return 0;
}

// NOTE: Inlined.
//
// 0x4BF954 wmRStartSlotInit
static int wmRStartSlotInit(MapStartPointInfo* rsp)
{
    rsp->elevation = ELEVATION_FIRST;
    rsp->tile = -1;
    rsp->rotation = ROTATION_INVALID;

    return 0;
}

// 0x4BF96C wmMapMaxCount
int wmMapMaxCount()
{
    return wmMaxMapNum;
}

// 0x4BF974 wmMapIdxToName
int wmMapIdxToName(Map mapIdx, char* dest, size_t size)
{
    if (!mapIsValid(mapIdx)) {
        dest[0] = '\0';
        return -1;
    }

    snprintf(dest, size, "%s.MAP", wmMapInfoList[mapIdx].mapFileName);
    return 0;
}

// 0x4BF9BC wmMapMatchNameToIdx
Map wmMapMatchNameToIdx(char* name)
{
    compat_strlwr(name);

    char* pch = name;
    while (*pch != '\0' && *pch != '.') {
        pch++;
    }

    bool truncated = false;
    if (*pch != '\0') {
        *pch = '\0';
        truncated = true;
    }

    Map map = MAP_INVALID;

    for (Map index = MAP_FIRST; index < wmMaxMapNum; index++) {
        if (strcmp(wmMapInfoList[index].mapFileName, name) == 0) {
            map = index;
            break;
        }
    }

    if (truncated) {
        *pch = '.';
    }

    return map;
}

// 0x4BFA44 wmMapIdxIsSaveable
bool wmMapIdxIsSaveable(Map mapIdx)
{
    return (wmMapInfoList[mapIdx].flags & MAP_SAVED) != MAP_NONE;
}

// 0x4BFA64 wmMapIsSaveable
bool wmMapIsSaveable()
{
    return (wmMapInfoList[gMapHeader.index].flags & MAP_SAVED) != MAP_NONE;
}

// 0x4BFA90 wmMapDeadBodiesAge
bool wmMapDeadBodiesAge()
{
    return (wmMapInfoList[gMapHeader.index].flags & MAP_DEAD_BODIES_AGE) != MAP_NONE;
}

// 0x4BFABC wmMapCanRestHere
bool wmMapCanRestHere(int elevation)
{
    if (elevation < 0 || elevation >= ELEVATION_COUNT) {
        return false;
    }

    int overrideValue = wmGetRestOverride(gMapHeader.index, elevation);
    if (overrideValue != -1) {
        return overrideValue != 0;
    }

    MapFlags flags[3];

    // NOTE: I'm not sure why they're copied.
    memcpy(flags, _can_rest_here, sizeof(flags));

    MapInfo* map = &(wmMapInfoList[gMapHeader.index]);

    return (map->flags & flags[elevation]) != MAP_NONE;
}

void wmSetRestOverride(int map, int elevation, bool canRest)
{
    assert(map >= 0);
    assert(elevation >= -1 && elevation < ELEVATION_COUNT);

    auto result = wmRestOverrides.try_emplace(map, std::array<int8_t, 4> { -1, -1, -1, -1 });
    auto& levels = result.first->second;
    if (elevation == -1) {
        std::fill_n(levels.begin(), static_cast<std::size_t>(ELEVATION_COUNT), canRest);
    } else {
        levels[elevation] = canRest;
    }
}

int wmGetRestOverride(int map, int elevation)
{
    if (elevation < 0 || elevation >= ELEVATION_COUNT) {
        return -1;
    }
    auto it = wmRestOverrides.find(map);
    return it != wmRestOverrides.end() ? it->second[elevation] : -1;
}

// sfalldb.sav starts with a little-endian count, followed by map IDs and
// four signed bytes per map (three elevations and an unused byte).
static bool wmWriteRestMapInt(File* stream, uint32_t value)
{
    unsigned char bytes[4] = {
        static_cast<unsigned char>(value),
        static_cast<unsigned char>(value >> 8),
        static_cast<unsigned char>(value >> 16),
        static_cast<unsigned char>(value >> 24),
    };
    return fileWrite(bytes, sizeof(bytes), 1, stream) == 1;
}

static bool wmReadRestMapInt(File* stream, uint32_t& value)
{
    unsigned char bytes[4];
    if (fileRead(bytes, sizeof(bytes), 1, stream) != 1) {
        return false;
    }
    value = static_cast<uint32_t>(bytes[0])
        | (static_cast<uint32_t>(bytes[1]) << 8)
        | (static_cast<uint32_t>(bytes[2]) << 16)
        | (static_cast<uint32_t>(bytes[3]) << 24);
    return true;
}

bool wmRestOverridesSave(File* stream)
{
    if (!wmWriteRestMapInt(stream, wmRestOverrides.size())) {
        return false;
    }
    for (const auto& entry : wmRestOverrides) {
        if (!wmWriteRestMapInt(stream, entry.first)
            || fileWrite(entry.second.data(), entry.second.size(), 1, stream) != 1) {
            return false;
        }
    }
    return true;
}

bool wmRestOverridesLoad(File* stream)
{
    wmRestOverrides.clear();
    uint32_t count;
    if (!wmReadRestMapInt(stream, count)) {
        return false;
    }
    long remaining = fileGetSize(stream) - fileTell(stream);
    if (remaining < 0 || count > static_cast<unsigned long>(remaining) / 8) {
        return false;
    }

    decltype(wmRestOverrides) overrides;
    for (uint32_t index = 0; index < count; index++) {
        uint32_t map;
        std::array<int8_t, 4> levels;
        if (!wmReadRestMapInt(stream, map)
            || map > INT_MAX
            || fileRead(levels.data(), levels.size(), 1, stream) != 1) {
            return false;
        }
        for (int elevation = 0; elevation < ELEVATION_COUNT; elevation++) {
            if (levels[elevation] < -1 || levels[elevation] > 1) {
                return false;
            }
        }
        overrides.emplace(static_cast<int>(map), levels);
    }
    wmRestOverrides.swap(overrides);
    return true;
}

void wmSetRestMode(RestModeFlag mode)
{
    wmRestMode = mode & (RestModeFlag::Disabled | RestModeFlag::Strict | RestModeFlag::NoHealing);
}

void wmSetEncounterDetection(bool enabled)
{
    wmEncounterDetectionEnabled = enabled;
}

bool wmRestModeIsDisabled()
{
    return (wmRestMode & RestModeFlag::Disabled) != RestModeFlag::None;
}

bool wmRestModeIsStrict()
{
    return (wmRestMode & RestModeFlag::Strict) != RestModeFlag::None;
}

bool wmRestModeNoHealing()
{
    return (wmRestMode & RestModeFlag::NoHealing) != RestModeFlag::None;
}

// 0x4BFAFC wmMapPipboyActive
bool wmMapPipboyActive()
{
    return gameMovieIsSeen(MOVIE_VSUIT);
}

// 0x4BFB08 wmMapMarkVisited
int wmMapMarkVisited(Map mapIdx)
{
    if (!mapIsValid(mapIdx)) {
        return -1;
    }

    MapInfo* map = &(wmMapInfoList[mapIdx]);
    if ((map->flags & MAP_SAVED) == MAP_NONE) {
        return 0;
    }

    City areaIdx;
    if (wmMatchAreaContainingMapIdx(mapIdx, &areaIdx) == -1) {
        return -1;
    }

    // NOTE: Uninline.
    wmAreaMarkVisited(areaIdx);

    return 0;
}

// 0x4BFB64 wmMatchEntranceFromMap
static int wmMatchEntranceFromMap(City areaIdx, Map mapIdx, int* entranceIdxPtr)
{
    CityInfo* city = &(wmAreaInfoList[areaIdx]);

    for (int entranceIdx = 0; entranceIdx < city->entrancesLength; entranceIdx++) {
        EntranceInfo* entrance = &(city->entrances[entranceIdx]);

        if (mapIdx == entrance->map) {
            *entranceIdxPtr = entranceIdx;
            return 0;
        }
    }

    *entranceIdxPtr = -1;
    return -1;
}

// 0x4BFBE8 wmMatchEntranceElevFromMap
static int wmMatchEntranceElevFromMap(City areaIdx, Map mapIdx, MapElevation elevation, int* entranceIdxPtr)
{
    CityInfo* city = &(wmAreaInfoList[areaIdx]);

    for (int entranceIdx = 0; entranceIdx < city->entrancesLength; entranceIdx++) {
        EntranceInfo* entrance = &(city->entrances[entranceIdx]);
        if (entrance->map == mapIdx) {
            if (elevation == ELEVATION_INVALID || entrance->elevation == ELEVATION_INVALID || elevation == entrance->elevation) {
                *entranceIdxPtr = entranceIdx;
                return 0;
            }
        }
    }

    *entranceIdxPtr = -1;
    return -1;
}

// 0x4BFC7C wmMatchAreaFromMap
static int wmMatchAreaFromMap(Map mapIdx, City* areaIdxPtr)
{
    for (City areaIdx = CITY_FIRST; areaIdx < wmMaxAreaNum; areaIdx++) {
        CityInfo* city = &(wmAreaInfoList[areaIdx]);

        for (int entranceIdx = 0; entranceIdx < city->entrancesLength; entranceIdx++) {
            EntranceInfo* entrance = &(city->entrances[entranceIdx]);
            if (mapIdx == entrance->map) {
                *areaIdxPtr = areaIdx;
                return 0;
            }
        }
    }

    *areaIdxPtr = CITY_INVALID;
    return -1;
}

// Mark map entrance.
//
// 0x4BFD50 wmMapMarkMapEntranceState
int wmMapMarkMapEntranceState(Map mapIdx, MapElevation elevation, int state)
{
    if (!mapIsValid(mapIdx)) {
        return -1;
    }

    MapInfo* map = &(wmMapInfoList[mapIdx]);
    if ((map->flags & MAP_SAVED) == MAP_NONE) {
        return -1;
    }

    City areaIdx;
    if (wmMatchAreaContainingMapIdx(mapIdx, &areaIdx) == -1) {
        return -1;
    }

    int entranceIdx;
    if (wmMatchEntranceElevFromMap(areaIdx, mapIdx, elevation, &entranceIdx) == -1) {
        return -1;
    }

    CityInfo* city = &(wmAreaInfoList[areaIdx]);
    EntranceInfo* entrance = &(city->entrances[entranceIdx]);
    entrance->state = state;

    return 0;
}

// 0x4BFE0C wmWorldMap
void wmWorldMap()
{
    wmWorldMapFunc(0);
}

// 0x4BFE10 wmWorldMapFunc
static int wmWorldMapFunc(int a1)
{
    ScopedGameMode gm(GameMode::kWorldmap);

    wmResetTrailMarkers();

    if (wmInterfaceInit() == -1) {
        wmInterfaceExit();
        return -1;
    }

    touch_set_touchscreen_mode(false);

    wmMatchWorldPosToArea(wmGenData.worldPosX, wmGenData.worldPosY, &(wmGenData.currentAreaId));

    unsigned int partyHealTime = 0;
    Map map = MAP_INVALID;
    int rc = 0;
    wmResetTerrainInfo();
    wmLastTravelTick = getTicks();

    while (true) {
        int keyCode = inputGetInput();

        // SFALL: WorldmapLoopHook.
        sfall_gl_scr_process_worldmap();

        unsigned int now = getTicks();

        int mouseX;
        int mouseY;
        mouseGetPositionInWindow(wmBkWin, &mouseX, &mouseY);

        int worldX = wmWorldOffsetX + mouseX - WM_VIEW_X;
        int worldY = wmWorldOffsetY + mouseY - WM_VIEW_Y;

        bool terrainInfoIsVisible = (worldmapTerrainInfo || !wmTownTitleOverrides.empty())
            && !wmGenData.isWalking
            && wmCursorIsVisible()
            && mouseHitTestInWindow(wmBkWin, WM_VIEW_X, WM_VIEW_Y, worldmapLayout.viewWidth() + WM_VIEW_X, worldmapLayout.viewHeight() + WM_VIEW_Y)
            && abs(wmGenData.worldPosX - worldX) < 8
            && abs(wmGenData.worldPosY - worldY) < 6
            && wmGetHotspotText() != nullptr;
        if (terrainInfoIsVisible != wmTerrainInfoIsVisible) {
            wmTerrainInfoIsVisible = terrainInfoIsVisible;
            wmInterfaceRefresh();
        }

        if (keyCode == KEY_CTRL_Q || keyCode == KEY_CTRL_X || keyCode == KEY_F10) {
            showQuitConfirmationDialog();
        }

        // NOTE: Uninline.
        wmCheckGameEvents();

        if (_game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
            break;
        }

        MouseButtonEvent mouseEvent = mouseGetEvent();

        if (wmGenData.isWalking && wmTravelTickDue(now)) {
            if (worldmapEncounterFix) {
                // Sfall counts one update even when car travel adds movement steps.
                wmEncounterTravelUpdates++;
            }

            wmPartyWalkingStep();

            if (wmGenData.isInCar) {
                wmPartyWalkingStep();
                wmPartyWalkingStep();
                wmPartyWalkingStep();

                if (gameGetGlobalVar(GVAR_CAR_BLOWER)) {
                    wmPartyWalkingStep();
                }

                if (gameGetGlobalVar(GVAR_NEW_RENO_CAR_UPGRADE)) {
                    wmPartyWalkingStep();
                }

                if (gameGetGlobalVar(GVAR_NEW_RENO_SUPER_CAR)) {
                    wmPartyWalkingStep();
                    wmPartyWalkingStep();
                    wmPartyWalkingStep();
                }

                wmGenData.carImageCurrentFrameIndex++;
                if (wmGenData.carImageCurrentFrameIndex >= artGetFrameCount(wmGenData.carImageFrm)) {
                    wmGenData.carImageCurrentFrameIndex = 0;
                }

                wmCarUseGas(100);

                if (wmGenData.carFuel <= 0) {
                    wmGenData.walkDestinationX = 0;
                    wmGenData.walkDestinationY = 0;
                    wmGenData.isWalking = false;

                    wmMatchWorldPosToArea(worldX, worldY, &(wmGenData.currentAreaId));

                    wmGenData.isInCar = false;

                    if (wmGenData.currentAreaId == CITY_INVALID) {
                        wmGenData.currentCarAreaId = CITY_CAR_OUT_OF_GAS;

                        CityInfo* city = &(wmAreaInfoList[CITY_CAR_OUT_OF_GAS]);

                        CitySizeDescription* citySizeDescription = &(wmSphereData[city->size]);
                        int worldmapX = wmGenData.worldPosX + wmGenData.hotspotNormalFrmImage.getWidth() / 2 + citySizeDescription->frmImage.getWidth() / 2;
                        int worldmapY = wmGenData.worldPosY + wmGenData.hotspotNormalFrmImage.getHeight() / 2 + citySizeDescription->frmImage.getHeight() / 2;
                        wmAreaSetWorldPos(CITY_CAR_OUT_OF_GAS, worldmapX, worldmapY);

                        city->state = CITY_STATE_KNOWN;
                        city->visitedState = VisitedState::Known;

                        wmGenData.currentAreaId = CITY_CAR_OUT_OF_GAS;
                    } else {
                        wmGenData.currentCarAreaId = wmGenData.currentAreaId;
                    }

                    debugPrint("\nRan outta gas!");
                }
            }

            wmInterfaceRefresh();

            if (getTicksBetween(now, partyHealTime) > 1000) {
                if (_partyMemberRestingHeal(3)) {
                    interfaceRenderHitPoints(false);
                    partyHealTime = now;
                }
            }

            wmMarkSubTileRadiusVisited(wmGenData.worldPosX, wmGenData.worldPosY);

            if (wmGenData.walkDistance <= 0) {
                wmGenData.isWalking = false;
                wmMatchWorldPosToArea(wmGenData.worldPosX, wmGenData.worldPosY, &(wmGenData.currentAreaId));
            }

            wmInterfaceRefresh();

            if (wmGameTimeIncrement(18000)) {
                if (_game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
                    break;
                }
            }

            if (wmGenData.isWalking) {
                Map mapToLoad = MAP_INVALID;
                if (wmRndEncounterOccurred(&mapToLoad)) {
                    if (mapToLoad != MAP_INVALID) {
                        if (wmGenData.isInCar) {
                            City areaIdx;
                            if (wmTryMatchAreaContainingMapIdx(mapToLoad, &areaIdx)) {
                                wmGenData.currentCarAreaId = areaIdx;
                            }
                        }

                        mapLoadById(mapToLoad);
                    }
                    break;
                }
            }
        }

        if ((mouseEvent & MouseButtonEvent::LeftButtonDown) != MouseButtonEvent::None && (mouseEvent & MouseButtonEvent::LeftButtonRepeat) == MouseButtonEvent::None) {
            if (mouseHitTestInWindow(wmBkWin, WM_VIEW_X, WM_VIEW_Y, worldmapLayout.viewWidth() + WM_VIEW_X, worldmapLayout.viewHeight() + WM_VIEW_Y)) {
                if (!wmGenData.isWalking && !mousePressed && abs(wmGenData.worldPosX - worldX) < 5 && abs(wmGenData.worldPosY - worldY) < 5) {
                    mousePressed = true;
                    wmInterfaceRefresh();
                    renderFpsCounter();
                    scheduler.presentNow();
                }
            } else {
                continue;
            }
        }

        if ((mouseEvent & MouseButtonEvent::LeftButtonUp) != MouseButtonEvent::None) {
            if (mousePressed) {
                mousePressed = false;
                wmInterfaceRefresh();

                if (abs(wmGenData.worldPosX - worldX) < 5 && abs(wmGenData.worldPosY - worldY) < 5) {
                    if (wmGenData.currentAreaId != CITY_INVALID) {
                        CityInfo* city = &(wmAreaInfoList[wmGenData.currentAreaId]);
                        if (city->visitedState == VisitedState::Visited && city->mapFid != -1) {
                            if (wmTownMapFunc(&map) == -1) {
                                rc = -1;
                                break;
                            }
                        } else {
                            MapElevation elevation;
                            int tile;
                            Rotation rotation;
                            if (wmAreaFindFirstValidMap(&map, &elevation, &tile, &rotation) == -1) {
                                rc = -1;
                                break;
                            }

                            mapSetEnteringLocation(elevation, tile, rotation);

                            // SFALL/CE: LocalMapEnter runs after this first-entry
                            // state transition, so a hook that redirects to a
                            // different map still leaves the clicked area marked
                            // visited.
                            city->visitedState = VisitedState::Visited;
                        }
                    } else {
                        map = MAP_FIRST;
                    }

                    if (map != MAP_INVALID) {
                        wmRunLocalMapEnterHook(&map);
                        if (wmGenData.isInCar) {
                            wmGenData.isInCar = false;
                            if (wmGenData.currentAreaId == CITY_INVALID) {
                                City areaIdx;
                                if (wmTryMatchAreaContainingMapIdx(map, &areaIdx)) {
                                    wmGenData.currentCarAreaId = areaIdx;
                                }
                            } else {
                                wmGenData.currentCarAreaId = wmGenData.currentAreaId;
                            }
                        }

                        mapLoadById(map);
                        break;
                    }
                }
            } else {
                if (mouseHitTestInWindow(wmBkWin, WM_VIEW_X, WM_VIEW_Y, worldmapLayout.viewWidth() + WM_VIEW_X, worldmapLayout.viewHeight() + WM_VIEW_Y)) {
                    wmPartyInitWalking(worldX, worldY);
                }

                mousePressed = false;
            }
        }

        // NOTE: Uninline.
        wmInterfaceScrollTabsUpdate();

        if (keyCode == KEY_UPPERCASE_T || keyCode == KEY_LOWERCASE_T) {
            if (!wmGenData.isWalking && wmGenData.currentAreaId != CITY_INVALID) {
                CityInfo* city = &(wmAreaInfoList[wmGenData.currentAreaId]);
                if (city->visitedState == VisitedState::Visited && city->mapFid != -1) {
                    if (wmTownMapFunc(&map) == -1) {
                        rc = -1;
                    }

                    if (map != MAP_INVALID) {
                        wmRunLocalMapEnterHook(&map);
                        if (wmGenData.isInCar) {
                            // SFALL: Fix for the car being lost when entering a
                            // location via the Town/World button and then
                            // leaving on foot.
                            //
                            // CE: Keep this in sync with the mouse-entry path
                            // above. When already in a town, park the car in
                            // the current area instead of any hook-overridden
                            // destination.
                            wmGenData.isInCar = false;
                            wmGenData.currentCarAreaId = wmGenData.currentAreaId;
                        }

                        mapLoadById(map);
                    }
                }
            }
        } else if (keyCode == KEY_HOME) {
            wmInterfaceCenterOnParty();
        } else if (keyCode == KEY_ARROW_UP) {
            // NOTE: Uninline.
            wmInterfaceScroll(0, -1, nullptr);
        } else if (keyCode == KEY_ARROW_LEFT) {
            // NOTE: Uninline.
            wmInterfaceScroll(-1, 0, nullptr);
        } else if (keyCode == KEY_ARROW_DOWN) {
            // NOTE: Uninline.
            wmInterfaceScroll(0, 1, nullptr);
        } else if (keyCode == KEY_ARROW_RIGHT) {
            // NOTE: Uninline.
            wmInterfaceScroll(1, 0, nullptr);
        } else if (keyCode == KEY_CTRL_ARROW_UP) {
            wmInterfaceScrollTabsStart(-WM_TOWN_LIST_SLOT_HEIGHT);
        } else if (keyCode == KEY_CTRL_ARROW_DOWN) {
            wmInterfaceScrollTabsStart(WM_TOWN_LIST_SLOT_HEIGHT);
        } else if (wmQuickDestinationRow(keyCode) != -1) {
            int quickDestinationIndex = wmGenData.tabsOffsetY / WM_TOWN_LIST_SLOT_HEIGHT + wmQuickDestinationRow(keyCode);
            if (quickDestinationIndex < wmLabelCount) {
                City areaIdx = static_cast<City>(wmLabelList[quickDestinationIndex]);
                CityInfo* city = &(wmAreaInfoList[areaIdx]);
                if (wmAreaIsKnown(city->areaId)) {
                    if (wmGenData.currentAreaId != areaIdx) {
                        int destX;
                        int destY;
                        wmAreaGetMarkWorldPos(city, &destX, &destY);
                        wmPartyInitWalking(destX, destY);
                        mousePressed = 0;
                    }
                }
            }
        }

        if ((mouseEvent & MouseButtonEvent::Wheel) != MouseButtonEvent::None) {
            int wheelX;
            int wheelY;
            mouseGetWheel(&wheelX, &wheelY);

            if (mouseHitTestInWindow(wmBkWin, WM_VIEW_X, WM_VIEW_Y, worldmapLayout.viewWidth() + WM_VIEW_X, worldmapLayout.viewHeight() + WM_VIEW_Y)) {
                wmInterfaceScrollPixel(20, 20, wheelX, -wheelY, nullptr, true);
            } else if (mouseHitTestInWindow(wmBkWin,
                           worldmapLayout.listX(),
                           WM_TOWN_LIST_Y,
                           worldmapLayout.listX() + WM_TOWN_LIST_WIDTH,
                           WM_TOWN_LIST_Y + worldmapLayout.listHeight())) {
                if (wheelY != 0) {
                    wmInterfaceScrollTabsStart(wheelY > 0 ? -WM_TOWN_LIST_SLOT_HEIGHT : WM_TOWN_LIST_SLOT_HEIGHT);
                }
            }
        }

        if (map != MAP_INVALID || rc == -1) {
            break;
        }

        renderFpsCounter();
        scheduler.finishUpdate();
    }

    if (wmInterfaceExit() == -1) {
        paletteSetEntries(_cmap);
        return -1;
    }

    return rc;
}

// 0x4C056C wmCheckGameAreaEvents
int wmCheckGameAreaEvents()
{
    bool disableSpecialAreas;
    configGetBool(&gContentConfig, CONTENT_CONFIG_WORLDMAP_SECTION, "disable_special_areas", &disableSpecialAreas, false);
    if (wmGenData.currentAreaId == CITY_FAKE_VAULT_13_A && !disableSpecialAreas) {
        // NOTE: Uninline.
        wmAreaSetVisibleState(CITY_FAKE_VAULT_13_A, CITY_STATE_UNKNOWN, true);

        // NOTE: Uninline.
        wmAreaSetVisibleState(CITY_FAKE_VAULT_13_B, CITY_STATE_KNOWN, true);

        wmAreaMarkVisitedState(CITY_FAKE_VAULT_13_B, VisitedState::Visited);
    }

    return 0;
}

// 0x4C05C4 wmInterfaceCenterOnParty
static int wmInterfaceCenterOnParty()
{
    wmWorldOffsetX = std::clamp(wmGenData.worldPosX - (worldmapLayout.viewWidth() / 2 - WM_VIEW_X), 0, wmGenData.viewportMaxX);
    wmWorldOffsetY = std::clamp(wmGenData.worldPosY - (worldmapLayout.viewHeight() / 2 - WM_VIEW_Y), 0, wmGenData.viewportMaxY);

    wmInterfaceRefresh();

    return 0;
}

// NOTE: Inlined.
//
// 0x4C0624 wmCheckGameEvents
static void wmCheckGameEvents()
{
    _scriptsCheckGameEvents(nullptr, wmBkWin);
}

static bool wmEncounterCheckDue()
{
    if (worldmapEncounterFix) {
        if (wmEncounterTravelUpdates < worldmapEncounterRate) {
            return false;
        }

        wmEncounterTravelUpdates = 0;
        return true;
    }

    unsigned int now = getTicks();
    if (getTicksBetween(now, wmLastRndTime) < 1500) {
        return false;
    }

    wmLastRndTime = now;
    return true;
}

// 0x4C0634 wmRndEncounterOccurred
static int wmRndEncounterOccurred(Map* mapToLoadPtr)
{
    assert(mapToLoadPtr != nullptr);
    *mapToLoadPtr = MAP_INVALID;

    if (!wmEncounterCheckDue()) {
        return 0;
    }

    if (abs(wmGenData.oldWorldPosX - wmGenData.worldPosX) < 3) {
        return 0;
    }

    if (abs(wmGenData.oldWorldPosY - wmGenData.worldPosY) < 3) {
        return 0;
    }

    City areaIdx;
    wmMatchWorldPosToArea(wmGenData.worldPosX, wmGenData.worldPosY, &areaIdx);
    if (areaIdx != CITY_INVALID) {
        return 0;
    }

    if (!gDidMeetFrankHorrigan) {
        unsigned int gameTime = gameTimeGetTime();
        if (gameTime / GAME_TIME_TICKS_PER_DAY > 35) {
            // SFALL: Add a flashing icon to the Horrigan encounter.
            wmBlinkRndEncounterIcon(true);

            wmGenData.encounterMapId = MAP_INVALID;
            gDidMeetFrankHorrigan = true;
            if (wmGenData.isInCar) {
                wmMatchAreaContainingMapIdx(MAP_IN_GAME_MOVIE1, &(wmGenData.currentCarAreaId));
            }

            mapLoadById(MAP_IN_GAME_MOVIE1);
            return 1;
        }
    }

    // SFALL: Handle forced encounter.
    // CE: In Sfall a check for forced encounter is inserted instead of check
    // for Horrigan encounter (above). This implemenation gives Horrigan
    // encounter a priority.
    if (wmForceEncounterMapId != -1) {
        if ((wmForceEncounterFlags & ENCOUNTER_FLAG_NO_CAR) != ENCOUNTER_FLAG_NONE) {
            if (wmGenData.isInCar) {
                wmMatchAreaContainingMapIdx(wmForceEncounterMapId, &(wmGenData.currentCarAreaId));
            }
        }

        // For unknown reason fadeout and blinking icon are mutually exclusive.
        if ((wmForceEncounterFlags & ENCOUNTER_FLAG_FADEOUT) != ENCOUNTER_FLAG_NONE) {
            // Match sfall: leave the encounter screen black on worldmap exit.
            // Its script is responsible for the next fade in.
            paletteFadeTo(gPaletteBlack);
        } else if ((wmForceEncounterFlags & ENCOUNTER_FLAG_NO_ICON) == ENCOUNTER_FLAG_NONE) {
            bool special = (wmForceEncounterFlags & ENCOUNTER_FLAG_ICON_SP) != ENCOUNTER_FLAG_NONE;
            wmBlinkRndEncounterIcon(special);
        }

        mapLoadById(wmForceEncounterMapId);

        wmForceEncounterMapId = MAP_INVALID;
        wmForceEncounterFlags = ENCOUNTER_FLAG_NONE;

        return 1;
    }

    // NOTE: Uninline.
    wmPartyFindCurSubTile();

    Daytime dayPart;
    int gameTimeHour = gameTimeGetHour();
    // CE: vanilla has gameTimeHour <= 600, so day doesn't start until 6:01
    if (gameTimeHour >= 1800 || gameTimeHour < 600) {
        dayPart = DAY_PART_NIGHT;
    } else if (gameTimeHour >= 1200) {
        dayPart = DAY_PART_AFTERNOON;
    } else {
        dayPart = DAY_PART_MORNING;
    }

    int frequency = wmFreqValues[wmGenData.currentSubtile->encounterChance[dayPart]];
    if (frequency > 0 && frequency < 100) {
        int modifier = frequency / 15;
        switch (settings.preferences.game_difficulty) {
        case GAME_DIFFICULTY_EASY:
            frequency -= modifier;
            break;
        case GAME_DIFFICULTY_HARD:
            frequency += modifier;
            break;
        case GAME_DIFFICULTY_NORMAL:
            break;
        }
    }

    int chance = randomBetween(0, 100);
    if (chance >= frequency) {
        return 0;
    }

    // CE: No encounter candidate.
    if (wmRndEncounterPick() == -1) {
        return 0;
    }

    EncounterTable* encounterTable = &(wmEncounterTableList[wmGenData.encounterTableId]);
    EncounterTableEntry* encounterTableEntry = &(encounterTable->entries[wmGenData.encounterEntryId]);
    Map encounterMapId = wmGenData.encounterMapId;
    bool specialEncounter = (encounterTableEntry->flags & ENCOUNTER_ENTRY_SPECIAL) != ENCOUNTER_ENTRY_NONE;
    switch (scriptHooks_Encounter(EncounterHookEventType::RandomEncounter, &encounterMapId, specialEncounter, wmGenData.encounterTableId, wmGenData.encounterEntryId)) {
    case EncounterHookResult::ContinueTravel:
        wmGenData.oldWorldPosX = wmGenData.worldPosX;
        wmGenData.oldWorldPosY = wmGenData.worldPosY;
        wmClearRandomEncounterState();
        return 0;
    case EncounterHookResult::LoadMapDirectly:
        wmBlinkRndEncounterIcon(specialEncounter);
        *mapToLoadPtr = encounterMapId;
        wmGenData.oldWorldPosX = wmGenData.worldPosX;
        wmGenData.oldWorldPosY = wmGenData.worldPosY;
        wmClearRandomEncounterState();
        return 1;
    case EncounterHookResult::ContinueEncounter:
        wmGenData.encounterMapId = encounterMapId;
        break;
    }

    if ((encounterTableEntry->flags & ENCOUNTER_ENTRY_SPECIAL) != ENCOUNTER_ENTRY_NONE) {
        if (wmTryMatchAreaContainingMapIdx(wmGenData.encounterMapId, &areaIdx)) {
            CityInfo* city = &(wmAreaInfoList[areaIdx]);
            CitySizeDescription* citySizeDescription = &(wmSphereData[city->size]);
            int worldmapX = wmGenData.worldPosX + wmGenData.hotspotNormalFrmImage.getWidth() / 2 + citySizeDescription->frmImage.getWidth() / 2;
            int worldmapY = wmGenData.worldPosY + wmGenData.hotspotNormalFrmImage.getHeight() / 2 + citySizeDescription->frmImage.getHeight() / 2;
            wmAreaSetWorldPos(areaIdx, worldmapX, worldmapY);

            if (city->lockState != LOCK_STATE_LOCKED) {
                city->state = CITY_STATE_KNOWN;
            }
        } else {
            debugPrint("HOOK_ENCOUNTER: special encounter remapped to map %d without worldmap area", wmGenData.encounterMapId);
        }
    }

    // Blinking.
    wmBlinkRndEncounterIcon((encounterTableEntry->flags & ENCOUNTER_ENTRY_SPECIAL) != ENCOUNTER_ENTRY_NONE);

    if (wmGenData.isInCar) {
        int modifiers[DAY_PART_COUNT];

        // NOTE: I'm not sure why they're copied.
        memcpy(modifiers, dayPartEncounterFrequencyModifiers, sizeof(dayPartEncounterFrequencyModifiers));

        frequency -= modifiers[dayPart];
    }

    bool randomEncounterIsDetected = false;
    if (wmEncounterDetectionEnabled) {
        if (frequency > chance) {
            int outdoorsman = partyGetBestSkillValue(SKILL_OUTDOORSMAN);
            Object* scanner = objectGetCarriedObjectByProtoId(gDude, ItemProtoTypeId::MotionSensor);
            if (scanner != nullptr) {
                if (gDude == scanner->owner) {
                    outdoorsman += 20;
                }
            }

            if (outdoorsman > 95) {
                outdoorsman = 95;
            }

            TileInfo* tile;
            // NOTE: Uninline.
            wmFindCurTileFromPos(wmGenData.worldPosX, wmGenData.worldPosY, &tile);
            debugPrint("\nEncounter Difficulty Mod: %d", tile->encounterDifficultyModifier);

            outdoorsman += tile->encounterDifficultyModifier;

            if (randomBetween(1, 100) < outdoorsman) {
                randomEncounterIsDetected = true;

                int xp = 100 - outdoorsman;
                if (xp > 0) {
                    // SFALL: Display actual xp received.
                    debugPrint("WorldMap: Giving Player [%d] Experience For Catching Rnd Encounter!", xp);

                    int xpGained;
                    pcAddExperience(xp, &xpGained);

                    MessageListItem messageListItem;
                    char* text = getmsg(&gMiscMessageList, &messageListItem, 8500);
                    if (strlen(text) < 110) {
                        char formattedText[120];
                        snprintf(formattedText, sizeof(formattedText), text, xpGained);
                        displayMonitorAddMessage(formattedText);
                    } else {
                        debugPrint("WorldMap: Error: Rnd Encounter string too long!");
                    }
                }
            }
        } else {
            randomEncounterIsDetected = true;
        }
    }

    wmGenData.oldWorldPosX = wmGenData.worldPosX;
    wmGenData.oldWorldPosY = wmGenData.worldPosY;

    if (randomEncounterIsDetected) {
        MessageListItem messageListItem;

        const char* title = worldmapEncDefaultMsg[0];
        const char* body = worldmapEncDefaultMsg[1];

        title = getmsg(&wmMsgFile, &messageListItem, 2999);
        body = getmsg(&wmMsgFile, &messageListItem, 3000 + 50 * wmGenData.encounterTableId + wmGenData.encounterEntryId);
        if (showDialogBox(title, &body, 1, 169, 116, COLOR_AMBER, nullptr, COLOR_AMBER, DialogBoxOptions::Large | DialogBoxOptions::YesNoButtons) == 0) {
            wmClearRandomEncounterState();
            return 0;
        }
    }

    *mapToLoadPtr = wmGenData.encounterMapId;
    return 1;
}

static void wmClearRandomEncounterState()
{
    wmGenData.encounterIconIsVisible = false;
    wmGenData.encounterMapId = MAP_INVALID;
    wmGenData.encounterTableId = -1;
    wmGenData.encounterEntryId = -1;
}

static bool wmTryMatchAreaContainingMapIdx(Map mapIdx, City* areaIdxPtr)
{
    assert(areaIdxPtr != nullptr);

    return wmMatchAreaContainingMapIdx(mapIdx, areaIdxPtr) == 0;
}

// NOTE: Inlined.
//
// 0x4C0BE4 wmPartyFindCurSubTile
static int wmPartyFindCurSubTile()
{
    return wmFindCurSubTileFromPos(wmGenData.worldPosX, wmGenData.worldPosY, &(wmGenData.currentSubtile));
}

// 0x4C0C00 wmFindCurSubTileFromPos
static int wmFindCurSubTileFromPos(int x, int y, SubtileInfo** subtilePtr)
{
    int tileIndex = y / WM_TILE_HEIGHT * wmNumHorizontalTiles + x / WM_TILE_WIDTH % wmNumHorizontalTiles;
    TileInfo* tile = &(wmTileInfoList[tileIndex]);

    int column = y % WM_TILE_HEIGHT / WM_SUBTILE_SIZE;
    int row = x % WM_TILE_WIDTH / WM_SUBTILE_SIZE;
    *subtilePtr = &(tile->subtiles[column][row]);

    return 0;
}

// NOTE: Inlined.
//
// 0x4C0CA8 wmFindCurTileFromPos
static int wmFindCurTileFromPos(int x, int y, TileInfo** tilePtr)
{
    int tileIndex = y / WM_TILE_HEIGHT * wmNumHorizontalTiles + x / WM_TILE_WIDTH % wmNumHorizontalTiles;
    *tilePtr = &(wmTileInfoList[tileIndex]);

    return 0;
}

// 0x4C0CF4 wmRndEncounterPick
static int wmRndEncounterPick()
{
    if (wmGenData.currentSubtile == nullptr) {
        // NOTE: Uninline.
        wmPartyFindCurSubTile();
    }

    wmGenData.encounterTableId = wmGenData.currentSubtile->encounterType;

    EncounterTable* encounterTable = &(wmEncounterTableList[wmGenData.encounterTableId]);

    int candidates[41];
    int candidatesLength = 0;
    int totalChance = 0;
    for (int index = 0; index < encounterTable->entriesLength; index++) {
        EncounterTableEntry* encounterTableEntry = &(encounterTable->entries[index]);

        bool selected = true;
        if (wmEvalConditional(&(encounterTableEntry->condition), nullptr) == 0) {
            selected = false;
        }

        if (encounterTableEntry->counter == 0) {
            selected = false;
        }

        if (selected) {
            candidates[candidatesLength++] = index;
            totalChance += encounterTableEntry->chance;
        }
    }

    // CE: Fix crash/getting stuck on an empty map when the encounter table has no available entries.
    if (candidatesLength <= 0) {
        return -1;
    }

    int effectiveLuck = critterGetStat(gDude, STAT_LUCK) - 5;
    int chance = randomBetween(0, totalChance) + effectiveLuck;

    if (perkHasRank(gDude, PERK_EXPLORER)) {
        chance += 2;
    }

    if (perkHasRank(gDude, PERK_RANGER)) {
        chance += 1;
    }

    if (perkHasRank(gDude, PERK_SCOUT)) {
        chance += 1;
    }

    switch (settings.preferences.game_difficulty) {
    case GAME_DIFFICULTY_EASY:
        chance += 5;
        if (chance > totalChance) {
            chance = totalChance;
        }
        break;
    case GAME_DIFFICULTY_HARD:
        chance -= 5;
        if (chance < 0) {
            chance = 0;
        }
        break;
    case GAME_DIFFICULTY_NORMAL:
        break;
    }

    int index;
    for (index = 0; index < candidatesLength; index++) {
        EncounterTableEntry* encounterTableEntry = &(encounterTable->entries[candidates[index]]);
        if (chance < encounterTableEntry->chance) {
            break;
        }

        chance -= encounterTableEntry->chance;
    }

    if (index == candidatesLength) {
        index = candidatesLength - 1;
    }

    wmGenData.encounterEntryId = candidates[index];

    EncounterTableEntry* encounterTableEntry = &(encounterTable->entries[wmGenData.encounterEntryId]);
    if (encounterTableEntry->counter > 0) {
        encounterTableEntry->counter--;
    }

    if (encounterTableEntry->map == MAP_INVALID) {
        if (encounterTable->mapsLength <= 0) {
            Terrain* terrain = &(wmTerrainTypeList[wmGenData.currentSubtile->terrain]);
            int randommapIdx = randomBetween(0, terrain->mapsLength - 1);
            wmGenData.encounterMapId = terrain->maps[randommapIdx];
        } else {
            int randommapIdx = randomBetween(0, encounterTable->mapsLength - 1);
            wmGenData.encounterMapId = encounterTable->maps[randommapIdx];
        }
    } else {
        wmGenData.encounterMapId = encounterTableEntry->map;
    }

    return 0;
}

// 0x4C0FA4 wmSetupRandomEncounter
int wmSetupRandomEncounter()
{
    MessageListItem messageListItem;

    if (wmGenData.encounterMapId == -1) {
        return 0;
    }

    EncounterTable* encounterTable = &(wmEncounterTableList[wmGenData.encounterTableId]);
    EncounterTableEntry* encounterTableEntry = &(encounterTable->entries[wmGenData.encounterEntryId]);

    char* prefix = getmsg(&wmMsgFile, &messageListItem, 2998);
    if (prefix[0] != '\0') {
        char formattedText[512];
        snprintf(formattedText, sizeof(formattedText),
            "%s %s",
            prefix,
            getmsg(&wmMsgFile, &messageListItem, 3000 + 50 * wmGenData.encounterTableId + wmGenData.encounterEntryId));
        displayMonitorAddMessage(formattedText);
    }

    int gameDifficulty = settings.preferences.game_difficulty;
    switch (encounterTableEntry->scenery) {
    case ENCOUNTER_SCENERY_TYPE_NONE:
    case ENCOUNTER_SCENERY_TYPE_LIGHT:
    case ENCOUNTER_SCENERY_TYPE_NORMAL:
    case ENCOUNTER_SCENERY_TYPE_HEAVY:
        debugPrint("\nwmSetupRandomEncounter: Scenery Type: %s", wmSceneryStrs[encounterTableEntry->scenery]);
        break;
    default:
        debugPrint("\nERROR: wmSetupRandomEncounter: invalid Scenery Type!");
        return -1;
    }

    Object* prevCritter = nullptr;
    for (int index = 0; index < encounterTableEntry->subEntiesLength; index++) {
        EncounterTableSubEntry* encounterTableSubEntry = &(encounterTableEntry->subEntries[index]);

        int critterCount = randomBetween(encounterTableSubEntry->minimumCount, encounterTableSubEntry->maximumCount);

        switch (gameDifficulty) {
        case GAME_DIFFICULTY_EASY:
            critterCount -= 2;
            if (critterCount < encounterTableSubEntry->minimumCount) {
                critterCount = encounterTableSubEntry->minimumCount;
            }
            break;
        case GAME_DIFFICULTY_HARD:
            critterCount += 2;
            break;
        }

        int partyMemberCount = _getPartyMemberCount();
        if (partyMemberCount > 2) {
            critterCount += 2;
        }

        if (critterCount != 0) {
            Object* critter = nullptr;
            if (wmSetupCritterObjs(encounterTableSubEntry->encounterIndex, &critter, critterCount) == -1) {
                scriptsRequestWorldMap();
                return -1;
            }

            if (index > 0) {
                if (prevCritter != nullptr) {
                    if (prevCritter != critter) {
                        if (encounterTableEntry->subEntiesLength != 1) {
                            if (encounterTableEntry->subEntiesLength == 2 && !isInCombat() && critter != nullptr) {
                                prevCritter->data.critter.combat.whoHitMe = critter;
                                critter->data.critter.combat.whoHitMe = prevCritter;

                                CombatStartData combat;
                                combat.attacker = prevCritter;
                                combat.defender = critter;
                                combat.actionPointsBonus = 0;
                                combat.accuracyBonus = 0;
                                combat.damageBonus = 0;
                                combat.minDamage = 0;
                                combat.maxDamage = 500;
                                combat.overrideAttackResults = 0;

                                _caiSetupTeamCombat(critter, prevCritter);
                                _scripts_request_combat_locked(&combat);
                            }
                        } else {
                            if (!isInCombat()) {
                                prevCritter->data.critter.combat.whoHitMe = gDude;

                                CombatStartData combat;
                                combat.attacker = prevCritter;
                                combat.defender = gDude;
                                combat.actionPointsBonus = 0;
                                combat.accuracyBonus = 0;
                                combat.damageBonus = 0;
                                combat.minDamage = 0;
                                combat.maxDamage = 500;
                                combat.overrideAttackResults = 0;

                                _caiSetupTeamCombat(gDude, prevCritter);
                                _scripts_request_combat_locked(&combat);
                            }
                        }
                    }
                }
            }

            prevCritter = critter;
        }
    }

    return 0;
}

// wmSetupCritterObjs
// 0x4C11FC wmSetupCritterObjs
static int wmSetupCritterObjs(int encounterIndex, Object** critterPtr, int critterCount)
{
    if (encounterIndex == -1) {
        return 0;
    }

    *critterPtr = nullptr;

    Encounter* encounter = &(wmEncBaseTypeList[encounterIndex]);

    debugPrint("\nwmSetupCritterObjs: typeIdx: %d, Formation: %s", encounterIndex, wmFormationStrs[encounter->position]);

    if (wmSetupRndNextTileNumInit(encounter) == -1) {
        return -1;
    }

    for (int index = 0; index < encounter->entriesLength; index++) {
        EncounterEntry* encounterEntry = &(encounter->entries[index]);

        if (ProtoId(encounterEntry->pid) == ProtoId::Empty()) {
            continue;
        }

        if (!wmEvalConditional(&(encounterEntry->condition), &critterCount)) {
            continue;
        }

        int encounterEntryCritterCount;
        switch (encounterEntry->ratioMode) {
        case ENCOUNTER_RATIO_MODE_USE_RATIO:
            encounterEntryCritterCount = encounterEntry->ratio * critterCount / 100;
            break;
        case ENCOUNTER_RATIO_MODE_SINGLE:
            encounterEntryCritterCount = 1;
            break;
        default:
            assert(false && "Should be unreachable");
        }

        if (encounterEntryCritterCount < 1) {
            encounterEntryCritterCount = 1;
        }

        for (int critterIndex = 0; critterIndex < encounterEntryCritterCount; critterIndex++) {
            int tile;
            if (wmSetupRndNextTileNum(encounter, encounterEntry, &tile) == -1) {
                debugPrint("\nERROR: wmSetupCritterObjs: wmSetupRndNextTileNum:");
                continue;
            }

            if (ProtoId(encounterEntry->pid) == ProtoId::Empty()) {
                continue;
            }

            Object* object;
            if (objectCreateWithProtoId(&object, ProtoId(encounterEntry->pid)) == -1) {
                return -1;
            }

            if (*critterPtr == nullptr) {
                if (ProtoId(encounterEntry->pid).objectType() == OBJ_TYPE_CRITTER) {
                    *critterPtr = object;
                }
            }

            if (encounterEntry->team != -1) {
                if (ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
                    object->data.critter.combat.team = encounterEntry->team;
                }
            }

            if (encounterEntry->scriptIdx != -1) {
                if (object->sid != -1) {
                    scriptRemove(object->sid);
                    object->sid = -1;
                }

                objectSetScript(object, SCRIPT_TYPE_CRITTER, encounterEntry->scriptIdx - 1);
            }

            if (encounter->position != ENCOUNTER_FORMATION_TYPE_SURROUNDING) {
                objectSetLocation(object, tile, gElevation, nullptr);
            } else {
                objectAttemptPlacement(object, tile, ELEVATION_FIRST, 0);
            }

            Rotation rotation = tileGetRotationTo(tile, gDude->tile);
            objectSetRotation(object, rotation, nullptr);

            for (int itemIndex = 0; itemIndex < encounterEntry->itemsLength; itemIndex++) {
                EncounterItem* encounterItem = &(encounterEntry->items[itemIndex]);

                int quantity;
                if (encounterItem->maximumQuantity == encounterItem->minimumQuantity) {
                    quantity = encounterItem->maximumQuantity;
                } else {
                    quantity = randomBetween(encounterItem->minimumQuantity, encounterItem->maximumQuantity);
                }

                if (quantity == 0) {
                    continue;
                }

                Object* item;
                const ProtoId protoId = ProtoId(encounterItem->pid);
                if (objectCreateWithProtoId(&item, protoId) == -1) {
                    return -1;
                }

                if (protoId == ItemProtoTypeId::Money) {
                    if (perkHasRank(gDude, PERK_FORTUNE_FINDER)) {
                        quantity *= 2;
                    }
                }

                if (itemAdd(object, item, quantity) == -1) {
                    return -1;
                }

                _obj_disconnect(item, nullptr);

                if (encounterItem->isEquipped) {
                    if (inventoryEquip(object, item, HAND_RIGHT) == -1) {
                        debugPrint("\nERROR: wmSetupCritterObjs: Inven Wield Failed: %d on %s: Critter Fid: %d", item->pid, critterGetName(object), object->fid);
                    }
                }
            }

            if ((encounterEntry->flags & ENCOUNTER_SUBINFO_DEAD) != 0
                && ProtoId(object).objectType() == OBJ_TYPE_CRITTER) {
                critterKill(object, ANIM_INVALID, false);
            }
        }
    }

    return 0;
}

// 0x4C155C wmSetupRndNextTileNumInit
static int wmSetupRndNextTileNumInit(Encounter* encounter)
{
    for (int index = 0; index < 2; index++) {
        wmRndCenterRotations[index] = ROTATION_NE;
        wmRndTileDirs[index] = ROTATION_NE;
        wmRndCenterTiles[index] = -1;

        if (index & 1) {
            wmRndRotOffsets[index] = 5;
        } else {
            wmRndRotOffsets[index] = 1;
        }
    }

    wmRndCallCount = 0;

    switch (encounter->position) {
    case ENCOUNTER_FORMATION_TYPE_SURROUNDING:
        wmRndCenterTiles[0] = gDude->tile;
        wmRndTileDirs[0] = static_cast<Rotation>(randomBetween(ROTATION_FIRST, ROTATION_LAST));

        wmRndOriginalCenterTile = wmRndCenterTiles[0];

        return 0;
    case ENCOUNTER_FORMATION_TYPE_STRAIGHT_LINE:
    case ENCOUNTER_FORMATION_TYPE_DOUBLE_LINE:
    case ENCOUNTER_FORMATION_TYPE_WEDGE:
    case ENCOUNTER_FORMATION_TYPE_CONE:
    case ENCOUNTER_FORMATION_TYPE_HUDDLE: {
        MapInfo* map = &(wmMapInfoList[gMapHeader.index]);
        if (map->startPointsLength != 0) {
            int rspIndex = randomBetween(0, map->startPointsLength - 1);
            MapStartPointInfo* rsp = &(map->startPoints[rspIndex]);

            wmRndCenterTiles[0] = rsp->tile;
            wmRndCenterTiles[1] = wmRndCenterTiles[0];

            wmRndCenterRotations[0] = rsp->rotation;
            wmRndCenterRotations[1] = wmRndCenterRotations[0];
        } else {
            wmRndCenterRotations[0] = ROTATION_NE;
            wmRndCenterRotations[1] = ROTATION_NE;

            wmRndCenterTiles[0] = gDude->tile;
            wmRndCenterTiles[1] = gDude->tile;
        }

        wmRndTileDirs[0] = tileGetRotationTo(wmRndCenterTiles[0], gDude->tile);
        wmRndTileDirs[1] = tileGetRotationTo(wmRndCenterTiles[1], gDude->tile);

        wmRndOriginalCenterTile = wmRndCenterTiles[0];

        return 0;
    }
    default:
        debugPrint("\nERROR: wmSetupCritterObjs: invalid Formation Type!");

        return -1;
    }
}

// Determines tile to place the next object in the EncounterEntry at.
//
// wmSetupRndNextTileNum
// 0x4C16F0 wmSetupRndNextTileNum
static int wmSetupRndNextTileNum(Encounter* encounter, EncounterEntry* encounterEntry, int* tilePtr)
{
    int tile;

    int attempt = 0;
    while (true) {
        switch (encounter->position) {
        case ENCOUNTER_FORMATION_TYPE_SURROUNDING: {
            int distance;
            if (encounterEntry->distance != 0) {
                distance = encounterEntry->distance;
            } else {
                distance = randomBetween(-2, 2);

                distance += critterGetStat(gDude, STAT_PERCEPTION);

                if (perkHasRank(gDude, PERK_CAUTIOUS_NATURE)) {
                    distance += perkGetCautiousNatureBonus();
                }
            }

            if (distance < 0) {
                distance = 0;
            }

            int origin = encounterEntry->tile;
            if (origin == -1) {
                origin = tileGetTileInDirection(gDude->tile, wmRndTileDirs[0], distance);
            }

            wmRndTileDirs[0]++;
            if (wmRndTileDirs[0] >= ROTATION_COUNT) {
                wmRndTileDirs[0] = ROTATION_FIRST;
            }

            int randomizedDistance = randomBetween(0, distance / 2);
            Rotation randomizedRotation = static_cast<Rotation>(randomBetween(ROTATION_FIRST, ROTATION_LAST));
            tile = tileGetTileInDirection(origin, (randomizedRotation + wmRndTileDirs[0]) % ROTATION_COUNT, randomizedDistance);
            break;
        }
        case ENCOUNTER_FORMATION_TYPE_STRAIGHT_LINE:
            tile = wmRndCenterTiles[wmRndIndex];
            if (wmRndCallCount != 0) {
                Rotation rotation = (wmRndTileDirs[wmRndIndex] + wmRndRotOffsets[wmRndIndex]) % ROTATION_COUNT;
                int origin = tileGetTileInDirection(wmRndCenterTiles[wmRndIndex], rotation, encounter->spacing);
                tile = tileGetTileInDirection(origin, (rotation + wmRndRotOffsets[wmRndIndex]) % ROTATION_COUNT, encounter->spacing);
                wmRndCenterTiles[wmRndIndex] = tile;
                wmRndIndex = 1 - wmRndIndex;
            }
            break;
        case ENCOUNTER_FORMATION_TYPE_DOUBLE_LINE:
            tile = wmRndCenterTiles[wmRndIndex];
            if (wmRndCallCount != 0) {
                Rotation rotation = (wmRndTileDirs[wmRndIndex] + wmRndRotOffsets[wmRndIndex]) % ROTATION_COUNT;
                int origin = tileGetTileInDirection(wmRndCenterTiles[wmRndIndex], rotation, encounter->spacing);
                tile = tileGetTileInDirection(origin, (rotation + wmRndRotOffsets[wmRndIndex]) % ROTATION_COUNT, encounter->spacing);
                wmRndCenterTiles[wmRndIndex] = tile;
                wmRndIndex = 1 - wmRndIndex;
            }
            break;
        case ENCOUNTER_FORMATION_TYPE_WEDGE:
            tile = wmRndCenterTiles[wmRndIndex];
            if (wmRndCallCount != 0) {
                tile = tileGetTileInDirection(wmRndCenterTiles[wmRndIndex], (wmRndTileDirs[wmRndIndex] + wmRndRotOffsets[wmRndIndex]) % ROTATION_COUNT, encounter->spacing);
                wmRndCenterTiles[wmRndIndex] = tile;
                wmRndIndex = 1 - wmRndIndex;
            }
            break;
        case ENCOUNTER_FORMATION_TYPE_CONE:
            tile = wmRndCenterTiles[wmRndIndex];
            if (wmRndCallCount != 0) {
                tile = tileGetTileInDirection(wmRndCenterTiles[wmRndIndex], (wmRndTileDirs[wmRndIndex] + 3 + wmRndRotOffsets[wmRndIndex]) % ROTATION_COUNT, encounter->spacing);
                wmRndCenterTiles[wmRndIndex] = tile;
                wmRndIndex = 1 - wmRndIndex;
            }
            break;
        case ENCOUNTER_FORMATION_TYPE_HUDDLE:
            tile = wmRndCenterTiles[0];
            if (wmRndCallCount != 0) {
                wmRndTileDirs[0] = (wmRndTileDirs[0] + 1) % ROTATION_COUNT;
                tile = tileGetTileInDirection(wmRndCenterTiles[0], wmRndTileDirs[0], encounter->spacing);
                wmRndCenterTiles[0] = tile;
            }
            break;
        default:
            assert(false && "Should be unreachable");
        }

        ++attempt;
        ++wmRndCallCount;

        if (wmEvalTileNumForPlacement(tile)) {
            break;
        }

        debugPrint("\nWARNING: EVAL-TILE-NUM FAILED!");

        if (tileDistanceBetween(wmRndOriginalCenterTile, wmRndCenterTiles[wmRndIndex]) > 25) {
            return -1;
        }

        if (attempt > 25) {
            return -1;
        }
    }

    debugPrint("\nwmSetupRndNextTileNum:TileNum: %d", tile);

    *tilePtr = tile;

    return 0;
}

// 0x4C1A64 wmEvalTileNumForPlacement
bool wmEvalTileNumForPlacement(int tile)
{
    if (_obj_blocking_at(gDude, tile, gElevation) != nullptr) {
        return false;
    }

    if (pathfinderFindPath(gDude, gDude->tile, tile, nullptr, 0, _obj_shoot_blocking_at) == 0) {
        return false;
    }

    return true;
}

// 0x4C1AC8 wmEvalConditional
static bool wmEvalConditional(EncounterCondition* condition, int* critterCountPtr)
{
    int value;

    bool matches = true;
    for (int index = 0; index < condition->entriesLength; index++) {
        EncounterConditionEntry* conditionEntry = &(condition->entries[index]);

        matches = true;
        switch (conditionEntry->type) {
        case ENCOUNTER_CONDITION_TYPE_GLOBAL:
            value = gameGetGlobalVar(static_cast<GameGlobalVar>(conditionEntry->param));
            if (!wmEvalSubConditional(value, conditionEntry->conditionalOperator, conditionEntry->value)) {
                matches = false;
            }
            break;
        case ENCOUNTER_CONDITION_TYPE_NUMBER_OF_CRITTERS:
            if (!wmEvalSubConditional(*critterCountPtr, conditionEntry->conditionalOperator, conditionEntry->value)) {
                matches = false;
            }
            break;
        case ENCOUNTER_CONDITION_TYPE_RANDOM:
            value = randomBetween(0, 100);
            if (value > conditionEntry->param) {
                matches = false;
            }
            break;
        case ENCOUNTER_CONDITION_TYPE_PLAYER:
            value = pcGetStat(PC_STAT_LEVEL);
            if (!wmEvalSubConditional(value, conditionEntry->conditionalOperator, conditionEntry->value)) {
                matches = false;
            }
            break;
        case ENCOUNTER_CONDITION_TYPE_DAYS_PLAYED:
            value = gameTimeGetTime();
            if (!wmEvalSubConditional(value / GAME_TIME_TICKS_PER_DAY, conditionEntry->conditionalOperator, conditionEntry->value)) {
                matches = false;
            }
            break;
        case ENCOUNTER_CONDITION_TYPE_TIME_OF_DAY:
            value = gameTimeGetHour();
            if (!wmEvalSubConditional(value / 100, conditionEntry->conditionalOperator, conditionEntry->value)) {
                matches = false;
            }
            break;
        default:
            break;
        }

        if (!matches) {
            // FIXME: Can overflow with all 3 conditions specified.
            if (condition->logicalOperators[index] == ENCOUNTER_LOGICAL_OPERATOR_AND) {
                break;
            }
        }
    }

    return matches;
}

// 0x4C1C0C wmEvalSubConditional
static bool wmEvalSubConditional(int operand1, EncounterConditionalOperator condionalOperator, int operand2)
{
    switch (condionalOperator) {
    case ENCOUNTER_CONDITIONAL_OPERATOR_EQUAL:
        return operand1 == operand2;
    case ENCOUNTER_CONDITIONAL_OPERATOR_NOT_EQUAL:
        return operand1 != operand2;
    case ENCOUNTER_CONDITIONAL_OPERATOR_LESS_THAN:
        return operand1 < operand2;
    case ENCOUNTER_CONDITIONAL_OPERATOR_GREATER_THAN:
        return operand1 > operand2;
    default:
        return false;
    }
}

// 0x4C1C50 wmGameTimeIncrement
static bool wmGameTimeIncrement(int ticksToAdd)
{
    if (ticksToAdd == 0) {
        return false;
    }

    // SFALL: Fix Pathfinder perk.
    int pathfinderRank = perkGetRank(gDude, PERK_PATHFINDER);
    double newTicks = static_cast<double>(ticksToAdd) * (1.0 - static_cast<double>(pathfinderRank) * 0.25) * gScriptWorldMapMulti + gameTimeIncRemainder;
    gameTimeIncRemainder = modf(newTicks, &newTicks);
    ticksToAdd = static_cast<int>(newTicks);

    while (ticksToAdd != 0) {
        unsigned int gameTime = gameTimeGetTime();
        unsigned int nextEventTime = queueGetNextEventTime();
        int ticksToNextEvent = ticksToAdd;
        if (ticksToAdd > 0 && nextEventTime != 0) {
            const unsigned int ticksUntilEvent = nextEventTime > gameTime ? nextEventTime - gameTime : 0;
            ticksToNextEvent = static_cast<int>(std::min(ticksUntilEvent, static_cast<unsigned int>(ticksToAdd)));
        }
        ticksToAdd -= ticksToNextEvent;

        gameTimeAddTicks(ticksToNextEvent);

        // NOTE: Uninline.
        wmInterfaceDialSyncTime(true);

        wmInterfaceRefreshDate(true);

        EventType interruption;
        queueProcessEvents(&interruption);
        if (interruption == EVENT_TYPE_POISON || _game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
            break;
        }
    }

    return true;
}

// Reads .msk file if needed.
//
// 0x4C1CE8 wmGrabTileWalkMask
static int wmGrabTileWalkMask(int tileIdx)
{
    TileInfo* tileInfo = &(wmTileInfoList[tileIdx]);
    if (tileInfo->walkMaskData != nullptr) {
        return 0;
    }

    if (*tileInfo->walkMaskName == '\0') {
        return 0;
    }

    tileInfo->walkMaskData = (unsigned char*)internal_malloc(13200);
    if (tileInfo->walkMaskData == nullptr) {
        return -1;
    }

    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "data\\%s.msk", tileInfo->walkMaskName);

    File* stream = fileOpen(path, "rb");
    if (stream == nullptr) {
        return -1;
    }

    int rc = 0;

    if (fileReadUInt8List(stream, tileInfo->walkMaskData, 13200) == -1) {
        rc = -1;
    }

    fileClose(stream);

    return rc;
}

// 0x4C1D9C wmWorldPosInvalid
static bool wmWorldPosInvalid(int x, int y)
{
    int tileIdx = y / WM_TILE_HEIGHT * wmNumHorizontalTiles + x / WM_TILE_WIDTH % wmNumHorizontalTiles;
    if (wmGrabTileWalkMask(tileIdx) == -1) {
        return false;
    }

    TileInfo* tileDescription = &(wmTileInfoList[tileIdx]);
    unsigned char* mask = tileDescription->walkMaskData;
    if (mask == nullptr) {
        return false;
    }

    // Mask length is 13200, which is 300 * 44
    // 44 * 8 is 352, which is probably left 2 bytes intact
    // TODO: Check math.
    int pos = (y % WM_TILE_HEIGHT) * 44 + (x % WM_TILE_WIDTH) / 8;
    int bit = 1 << (((x % WM_TILE_WIDTH) / 8) & 3);
    return (mask[pos] & bit) != 0;
}

// 0x4C1E54 wmPartyInitWalking
static void wmPartyInitWalking(int x, int y)
{
    wmGenData.walkDestinationX = x;
    wmGenData.walkDestinationY = y;
    wmGenData.currentAreaId = CITY_INVALID;
    wmGenData.isWalking = true;
    wmLastTravelTick = getTicks();

    int dx = abs(x - wmGenData.worldPosX);
    int dy = abs(y - wmGenData.worldPosY);

    if (dx < dy) {
        wmGenData.walkDistance = dy;
        wmGenData.walkLineDeltaMainAxisStep = 2 * dx;
        wmGenData.walkWorldPosMainAxisStepX = 0;
        wmGenData.walkLineDelta = 2 * dx - dy;
        wmGenData.walkLineDeltaCrossAxisStep = 2 * (dx - dy);
        wmGenData.walkWorldPosCrossAxisStepX = 1;
        wmGenData.walkWorldPosMainAxisStepY = 1;
        wmGenData.walkWorldPosCrossAxisStepY = 1;
    } else {
        wmGenData.walkDistance = dx;
        wmGenData.walkLineDeltaMainAxisStep = 2 * dy;
        wmGenData.walkWorldPosMainAxisStepY = 0;
        wmGenData.walkLineDelta = 2 * dy - dx;
        wmGenData.walkLineDeltaCrossAxisStep = 2 * (dy - dx);
        wmGenData.walkWorldPosMainAxisStepX = 1;
        wmGenData.walkWorldPosCrossAxisStepX = 1;
        wmGenData.walkWorldPosCrossAxisStepY = 1;
    }

    if (wmGenData.walkDestinationX < wmGenData.worldPosX) {
        wmGenData.walkWorldPosCrossAxisStepX = -wmGenData.walkWorldPosCrossAxisStepX;
        wmGenData.walkWorldPosMainAxisStepX = -wmGenData.walkWorldPosMainAxisStepX;
    }

    if (wmGenData.walkDestinationY < wmGenData.worldPosY) {
        wmGenData.walkWorldPosCrossAxisStepY = -wmGenData.walkWorldPosCrossAxisStepY;
        wmGenData.walkWorldPosMainAxisStepY = -wmGenData.walkWorldPosMainAxisStepY;
    }

    if (!wmCursorIsVisible()) {
        wmInterfaceCenterOnParty();
    }
}

static bool wmTravelTickDue(unsigned int now)
{
    // The default previously advanced once per rendered frame. Use the normal
    // frame budget in gameplay time so slow motion doesn't slow input/rendering.
    unsigned int delay = worldmapTravelDelay == 0 ? 1000 / 60 : worldmapTravelDelay;

    if (getTicksBetween(now, wmLastTravelTick) < delay) {
        return false;
    }

    wmLastTravelTick += delay;
    if (getTicksBetween(now, wmLastTravelTick) >= delay) {
        // Drop accumulated ticks after a stall instead of advancing in bursts.
        wmLastTravelTick = now;
    }

    return true;
}

// 0x4C1F90 wmPartyWalkingStep
static void wmPartyWalkingStep()
{
    if (wmGenData.walkDistance <= 0) {
        return;
    }

    _terrainCounter++;
    if (_terrainCounter > 4) {
        _terrainCounter = 1;
    }

    // NOTE: Uninline.
    wmPartyFindCurSubTile();

    Terrain* terrain = &(wmTerrainTypeList[wmGenData.currentSubtile->terrain]);
    // SFALL: Fix Pathfinder perk.
    int terrainDifficulty = terrain->difficulty;
    if (terrainDifficulty < 1) {
        terrainDifficulty = 1;
    }

    if (_terrainCounter / terrainDifficulty >= 1) {
        if (wmGenData.walkLineDelta >= 0) {
            if (wmWorldPosInvalid(wmGenData.walkWorldPosCrossAxisStepX + wmGenData.worldPosX, wmGenData.walkWorldPosCrossAxisStepY + wmGenData.worldPosY)) {
                wmGenData.walkDestinationX = 0;
                wmGenData.walkDestinationY = 0;
                wmGenData.isWalking = false;
                wmMatchWorldPosToArea(wmGenData.worldPosX, wmGenData.worldPosX, &(wmGenData.currentAreaId));
                wmGenData.walkDistance = 0;
                return;
            }

            wmGenData.walkLineDelta += wmGenData.walkLineDeltaCrossAxisStep;
            wmGenData.worldPosX += wmGenData.walkWorldPosCrossAxisStepX;
            wmGenData.worldPosY += wmGenData.walkWorldPosCrossAxisStepY;

            wmInterfaceScrollPixel(1,
                1,
                wmGenData.walkWorldPosCrossAxisStepX,
                wmGenData.walkWorldPosCrossAxisStepY,
                nullptr,
                false);
        } else {
            if (wmWorldPosInvalid(wmGenData.walkWorldPosMainAxisStepX + wmGenData.worldPosX, wmGenData.walkWorldPosMainAxisStepY + wmGenData.worldPosY) == 1) {
                wmGenData.walkDestinationX = 0;
                wmGenData.walkDestinationY = 0;
                wmGenData.isWalking = false;
                wmMatchWorldPosToArea(wmGenData.worldPosX, wmGenData.worldPosX, &(wmGenData.currentAreaId));
                wmGenData.walkDistance = 0;
                return;
            }

            wmGenData.walkLineDelta += wmGenData.walkLineDeltaMainAxisStep;
            wmGenData.worldPosY += wmGenData.walkWorldPosMainAxisStepY;
            wmGenData.worldPosX += wmGenData.walkWorldPosMainAxisStepX;

            wmInterfaceScrollPixel(1,
                1,
                wmGenData.walkWorldPosMainAxisStepX,
                wmGenData.walkWorldPosMainAxisStepY,
                nullptr,
                false);
        }

        if (worldmapTrailMarkers) {
            SubtileInfo* markerSubtile;
            wmFindCurSubTileFromPos(wmGenData.worldPosX, wmGenData.worldPosY, &markerSubtile);
            wmAddTrailMarker(markerSubtile->terrain, wmGenData.worldPosX, wmGenData.worldPosY);
        }

        wmGenData.walkDistance -= 1;
        if (wmGenData.walkDistance == 0) {
            wmGenData.walkDestinationY = 0;
            wmGenData.isWalking = false;
            wmGenData.walkDestinationX = 0;
        }
    }
}

static int wmQuickDestinationRow(int keyCode)
{
    if (keyCode >= KEY_CTRL_F1 && keyCode <= KEY_CTRL_F7) {
        return keyCode - KEY_CTRL_F1;
    }
    if (keyCode >= townListButtonEvent && keyCode < townListButtonEvent + worldmapLayout.visibleSlots()) {
        return keyCode - townListButtonEvent;
    }
    return -1;
}

static int wmTabsScrollLimit()
{
    // Preserve space for the skipped first tab and trailing artwork in WMTABS.
    constexpr int tabsArtworkPadding = 41;
    return std::max(0, wmGenData.tabsBackgroundFrmImage.getHeight() - (WM_TOWN_LIST_SLOT_HEIGHT * worldmapLayout.visibleSlots() + tabsArtworkPadding));
}

// 0x4C219C wmInterfaceScrollTabsStart
static void wmInterfaceScrollTabsStart(int delta)
{
    int tabsScrollMaxOffsetY = wmTabsScrollLimit();

    // SFALL: Fix world map cities list scrolling bug that might leave buttons
    // in the disabled state.
    if (delta >= 0) {
        if (wmGenData.tabsOffsetY < tabsScrollMaxOffsetY) {
            wmGenData.oldTabsOffsetY = std::min(wmGenData.tabsOffsetY + delta, tabsScrollMaxOffsetY);
            wmGenData.tabsScrollingDelta = delta;
        }
    } else {
        if (wmGenData.tabsOffsetY > 0) {
            wmGenData.oldTabsOffsetY = std::max(wmGenData.tabsOffsetY + delta, 0);
            wmGenData.tabsScrollingDelta = delta;
        }
    }

    if (wmGenData.tabsScrollingDelta == 0) {
        return;
    }

    for (int index = 0; index < worldmapLayout.visibleSlots(); index++) {
        buttonDisable(wmTownMapSubButtonIds[index]);
    }

    wmInterfaceScrollTabsUpdate();
}

// 0x4C2270 wmInterfaceScrollTabsStop
static void wmInterfaceScrollTabsStop()
{
    wmGenData.tabsScrollingDelta = 0;

    for (int index = 0; index < worldmapLayout.visibleSlots(); index++) {
        buttonEnable(wmTownMapSubButtonIds[index]);
    }
}

// NOTE: Inlined.
//
// 0x4C2290 wmInterfaceScrollTabsUpdate
static void wmInterfaceScrollTabsUpdate()
{
    if (wmGenData.tabsScrollingDelta != 0) {
        wmGenData.tabsOffsetY += wmGenData.tabsScrollingDelta;
        wmRefreshInterfaceOverlay(true);

        if (wmGenData.tabsScrollingDelta >= 0) {
            if (wmGenData.oldTabsOffsetY <= wmGenData.tabsOffsetY) {
                // NOTE: Uninline.
                wmInterfaceScrollTabsStop();
            }
        } else {
            if (wmGenData.oldTabsOffsetY >= wmGenData.tabsOffsetY) {
                // NOTE: Uninline.
                wmInterfaceScrollTabsStop();
            }
        }
    }
}

static bool wmSelectLayout()
{
    worldmapLayout = {};
    int expandMode = settings.ui.expand_world_map;
    if (expandMode > 0 && screenGetWidth() >= WorldmapLayout::expandedWidth && screenGetHeight() >= WorldmapLayout::expandedHeight
        && _backgroundFrmImage.lock(FrmId(OBJ_TYPE_INTERFACE, "worldmap.frm"))) {
        worldmapLayout = WorldmapLayout::select(expandMode, screenGetWidth(), screenGetHeight(),
            _backgroundFrmImage.getWidth(), _backgroundFrmImage.getHeight(),
            WM_TILE_WIDTH * wmNumHorizontalTiles,
            WM_TILE_HEIGHT * (wmMaxTileNum / std::max(wmNumHorizontalTiles, 1)));
        if (!worldmapLayout.expanded) {
            _backgroundFrmImage.unlock();
        }
    }
    if (!_backgroundFrmImage.isLocked()
        && !_backgroundFrmImage.lock(InterfaceFrameId::WorldMapDialogBox)) {
        return false;
    }

    wmUpdateViewportBounds();

    return true;
}

// 0x4C2324 wmInterfaceInit
static int wmInterfaceInit()
{
    wmLastRndTime = getTicks();
    wmEncounterTravelUpdates = 0;

    // SFALL: Fix default worldmap font.
    // CE: This setting affects only city names. In Sfall it's configurable via
    // WorldMapFontPatch and is turned off by default.
    wmGenData.oldFont = fontGetCurrent();
    fontSetCurrent(101);

    _map_save_in_game(true);

    const char* backgroundSoundFileName = gameSoundGetMusicOverride(
        wmGenData.isInCar ? "worldmap_car_music" : "worldmap_music",
        wmGenData.isInCar ? "20car" : "23world");
    _gsound_background_play_level_music(backgroundSoundFileName, GameSoundReadLimitMode::LimitAfter);

    // CE: Hide entire interface, not just indicator bar, and disable tile
    // engine.
    interfaceBarHide();
    tileDisable();
    isoDisable();
    colorCycleDisable();
    gameMouseSetCursor(MOUSE_CURSOR_ARROW);

    // CE: Clear map window.
    windowFill(gIsoWindow,
        0,
        0,
        windowGetWidth(gIsoWindow),
        windowGetHeight(gIsoWindow),
        COLOR_BLACK);
    windowRefresh(gIsoWindow);

    // CE: Stop all animations.
    animationStop();

    if (!wmSelectLayout()) {
        return -1;
    }

    int worldmapWindowX = (screenGetWidth() - worldmapLayout.width()) / 2;
    int worldmapWindowY = (screenGetHeight() - worldmapLayout.height()) / 2;
    wmBkWin = windowCreate(worldmapWindowX, worldmapWindowY, worldmapLayout.width(), worldmapLayout.height(), COLOR_BLACK, WINDOW_MOVE_ON_TOP);
    if (wmBkWin == -1) {
        return -1;
    }

    wmBkWinBuf = windowGetBuffer(wmBkWin);
    if (wmBkWinBuf == nullptr) {
        return -1;
    }

    // CE: Allocate offscreen buffer for safe city overlay rendering
    wmOverlayOffscreenBuf = (unsigned char*)internal_malloc(WM_OVERLAY_BUFFER_SIZE * WM_OVERLAY_BUFFER_SIZE);
    if (wmOverlayOffscreenBuf == nullptr) {
        return -1;
    }

    blitBuffer2D(_backgroundFrmImage.getBuffer(), Buffer2D(wmBkWinBuf, worldmapLayout.width(), worldmapLayout.height()));

    for (CitySize citySize = CITY_SIZE_FIRST; citySize < CITY_SIZE_COUNT; citySize++) {
        CitySizeDescription* citySizeDescription = &(wmSphereData[citySize]);
        if (!citySizeDescription->frmImage.lock(FrmId(citySizeDescription->fid))) {
            return -1;
        }
    }

    if (!wmGenData.hotspotNormalFrmImage.lock(InterfaceFrameId::TownMapHotspot1)) {
        return -1;
    }

    if (!wmGenData.hotspotPressedFrmImage.lock(InterfaceFrameId::TownMapHotspot2)) {
        return -1;
    }

    if (!wmGenData.destinationMarkerFrmImage.lock(InterfaceFrameId::WorldMapMoveTargetMarker1)) {
        return -1;
    }

    if (!wmGenData.locationMarkerFrmImage.lock(InterfaceFrameId::WorldMapLocationMarker)) {
        return -1;
    }

    for (int index = 0; index < WORLD_MAP_ENCOUNTER_FRM_COUNT; index++) {
        if (!wmGenData.encounterCursorFrmImages[index].lock(wmRndCursorFrmIds[index])) {
            return -1;
        }
    }

    for (int index = 0; index < wmMaxTileNum; index++) {
        wmTileInfoList[index].handle = INVALID_CACHE_ENTRY;
    }

    if (!wmGenData.tabsBackgroundFrmImage.lock(InterfaceFrameId::WorldMapTownTabsUnderlay)) {
        return -1;
    }

    if (!wmGenData.tabsBorderFrmImage.lock(InterfaceFrameId::WorldMapTownTabsEdgingOverlay)) {
        return -1;
    }

    wmGenData.dialFrm = artLock(InterfaceFrameId::WorldMapNightDayDial, &(wmGenData.dialFrmHandle));
    if (wmGenData.dialFrm == nullptr) {
        return -1;
    }

    wmGenData.dialFrmWidth = artGetWidth(wmGenData.dialFrm);
    wmGenData.dialFrmHeight = artGetHeight(wmGenData.dialFrm);

    if (!wmGenData.carOverlayFrmImage.lock(InterfaceFrameId::WorldMapOverlayScreen)) {
        return -1;
    }

    if (!wmGenData.globeOverlayFrmImage.lock(InterfaceFrameId::WorldMapGlobeStampOverlay)) {
        return -1;
    }

    wmGenData.redButtonNormalFrmImage.lock(InterfaceFrameId::LittleRedButtonUp);

    wmGenData.redButtonPressedFrmImage.lock(InterfaceFrameId::LittleRedButtonDown);

    if (!wmGenData.monthsFrmImage.lock(InterfaceFrameId::PipBoyMonthStrings)) {
        return -1;
    }

    if (!wmGenData.numbersFrmImage.lock(InterfaceFrameId::HitPointsNumbers)) {
        return -1;
    }

    // create town/world switch button
    int switchBtn = buttonCreate(wmBkWin,
        worldmapLayout.switchX(),
        worldmapLayout.switchY(),
        wmGenData.redButtonNormalFrmImage.getWidth(),
        wmGenData.redButtonNormalFrmImage.getHeight(),
        -1,
        -1,
        -1,
        KEY_UPPERCASE_T,
        wmGenData.redButtonNormalFrmImage.getData(),
        wmGenData.redButtonPressedFrmImage.getData(),
        nullptr,
        BUTTON_FLAG_TRANSPARENT);

    // SFALL: Add missing button sounds.
    if (switchBtn != -1) {
        buttonSetCallbacks(switchBtn, _gsound_red_butt_press, _gsound_red_butt_release);
    }

    for (int index = 0; index < worldmapLayout.visibleSlots(); index++) {
        wmTownMapSubButtonIds[index] = buttonCreate(wmBkWin,
            worldmapLayout.rightX(508),
            138 + WM_TOWN_LIST_SLOT_HEIGHT * index,
            wmGenData.redButtonNormalFrmImage.getWidth(),
            wmGenData.redButtonNormalFrmImage.getHeight(),
            -1,
            -1,
            -1,
            townListButtonEvent + index,
            wmGenData.redButtonNormalFrmImage.getData(),
            wmGenData.redButtonPressedFrmImage.getData(),
            nullptr,
            BUTTON_FLAG_TRANSPARENT);

        // SFALL: Add missing button sounds.
        if (wmTownMapSubButtonIds[index] != -1) {
            buttonSetCallbacks(wmTownMapSubButtonIds[index], _gsound_red_butt_press, _gsound_red_butt_release);
        }
    }

    constexpr InterfaceFrmId kScrollUpButtonFrmIds[WORLDMAP_ARROW_FRM_COUNT] = {
        InterfaceFrameId::CharacterEditorUpArrowOff,
        InterfaceFrameId::CharacterEditorUpArrowOn,
    };

    for (int index = 0; index < WORLDMAP_ARROW_FRM_COUNT; index++) {
        if (!wmGenData.scrollUpButtonFrmImages[index].lock(kScrollUpButtonFrmIds[index])) {
            return -1;
        }
    }

    constexpr InterfaceFrmId kScrollDownButtonFrmIds[WORLDMAP_ARROW_FRM_COUNT] = {
        InterfaceFrameId::CharacterEditorDownArrowOff,
        InterfaceFrameId::CharacterEditorDownArrowOn,
    };

    for (int index = 0; index < WORLDMAP_ARROW_FRM_COUNT; index++) {
        if (!wmGenData.scrollDownButtonFrmImages[index].lock(kScrollDownButtonFrmIds[index])) {
            return -1;
        }
    }

    // Scroll up button.
    int scrollUpBtn = buttonCreate(wmBkWin,
        worldmapLayout.scrollX(),
        WM_TOWN_LIST_SCROLL_UP_Y,
        wmGenData.scrollUpButtonFrmImages[WORLDMAP_ARROW_FRM_NORMAL].getWidth(),
        wmGenData.scrollUpButtonFrmImages[WORLDMAP_ARROW_FRM_NORMAL].getHeight(),
        -1,
        -1,
        -1,
        KEY_CTRL_ARROW_UP,
        wmGenData.scrollUpButtonFrmImages[WORLDMAP_ARROW_FRM_NORMAL].getData(),
        wmGenData.scrollUpButtonFrmImages[WORLDMAP_ARROW_FRM_PRESSED].getData(),
        nullptr,
        BUTTON_FLAG_TRANSPARENT);

    // SFALL: Add missing button sounds.
    if (scrollUpBtn != -1) {
        buttonSetCallbacks(scrollUpBtn, _gsound_red_butt_press, _gsound_red_butt_release);
    }

    // Scroll down button.
    int scrollDownBtn = buttonCreate(wmBkWin,
        worldmapLayout.scrollX(),
        WM_TOWN_LIST_SCROLL_DOWN_Y,
        wmGenData.scrollDownButtonFrmImages[WORLDMAP_ARROW_FRM_NORMAL].getWidth(),
        wmGenData.scrollDownButtonFrmImages[WORLDMAP_ARROW_FRM_NORMAL].getHeight(),
        -1,
        -1,
        -1,
        KEY_CTRL_ARROW_DOWN,
        wmGenData.scrollDownButtonFrmImages[WORLDMAP_ARROW_FRM_NORMAL].getData(),
        wmGenData.scrollDownButtonFrmImages[WORLDMAP_ARROW_FRM_PRESSED].getData(),
        nullptr,
        BUTTON_FLAG_TRANSPARENT);

    // SFALL: Add missing button sounds.
    if (scrollDownBtn != -1) {
        buttonSetCallbacks(scrollDownBtn, _gsound_red_butt_press, _gsound_red_butt_release);
    }

    if (wmGenData.isInCar) {
        if (!wmLockCarInterfaceArt(carInterfaceArtFrmId, &(wmGenData.carImageFrm), &(wmGenData.carImageFrmHandle))) {
            carInterfaceArtFrmId = kDefaultCarInterfaceArtFrmId;

            if (!wmLockCarInterfaceArt(carInterfaceArtFrmId, &(wmGenData.carImageFrm), &(wmGenData.carImageFrmHandle))) {
                return -1;
            }
        }

        wmGenData.carImageFrmWidth = artGetWidth(wmGenData.carImageFrm);
        wmGenData.carImageFrmHeight = artGetHeight(wmGenData.carImageFrm);
    }

    tickersAdd(wmMouseBkProc);

    if (wmMakeTabsLabelList(&wmLabelList, &wmLabelCount) == -1) {
        return -1;
    }

    wmGenData.tabsOffsetY = std::clamp(wmGenData.tabsOffsetY, 0,
        wmTabsScrollLimit());
    wmGenData.oldTabsOffsetY = wmGenData.tabsOffsetY;
    wmGenData.tabsScrollingDelta = 0;
    wmInterfaceWasInitialized = 1;

    if (wmInterfaceRefresh() == -1) {
        return -1;
    }

    windowRefresh(wmBkWin);
    scriptsDisable();
    _scr_remove_all();

    return 0;
}

// 0x4C2E44 wmInterfaceExit
static int wmInterfaceExit()
{
    int i;
    TileInfo* tile;

    tickersRemove(wmMouseBkProc);

    _backgroundFrmImage.unlock();

    if (wmBkWin != -1) {
        windowDestroy(wmBkWin);
        wmBkWin = -1;
    }

    wmGenData.hotspotNormalFrmImage.unlock();
    wmGenData.hotspotPressedFrmImage.unlock();

    wmGenData.destinationMarkerFrmImage.unlock();
    wmGenData.locationMarkerFrmImage.unlock();

    for (i = 0; i < 4; i++) {
        wmGenData.encounterCursorFrmImages[i].unlock();
    }

    for (CitySize citySize = CITY_SIZE_FIRST; citySize < CITY_SIZE_COUNT; citySize++) {
        CitySizeDescription* citySizeDescription = &(wmSphereData[citySize]);
        citySizeDescription->frmImage.unlock();
    }

    for (i = 0; i < wmMaxTileNum; i++) {
        tile = &(wmTileInfoList[i]);
        if (tile->handle != INVALID_CACHE_ENTRY) {
            artUnlock(tile->handle);
            tile->handle = INVALID_CACHE_ENTRY;
            tile->data = nullptr;

            if (tile->walkMaskData != nullptr) {
                internal_free(tile->walkMaskData);
                tile->walkMaskData = nullptr;
            }
        }
    }

    wmGenData.tabsBackgroundFrmImage.unlock();
    wmGenData.tabsBorderFrmImage.unlock();

    if (wmGenData.dialFrm != nullptr) {
        artUnlock(wmGenData.dialFrmHandle);
        wmGenData.dialFrmHandle = INVALID_CACHE_ENTRY;
        wmGenData.dialFrm = nullptr;
    }

    wmGenData.carOverlayFrmImage.unlock();
    wmGenData.globeOverlayFrmImage.unlock();

    wmGenData.redButtonNormalFrmImage.unlock();
    wmGenData.redButtonPressedFrmImage.unlock();

    for (i = 0; i < 2; i++) {
        wmGenData.scrollUpButtonFrmImages[i].unlock();
        wmGenData.scrollDownButtonFrmImages[i].unlock();
    }

    wmGenData.monthsFrmImage.unlock();
    wmGenData.numbersFrmImage.unlock();

    if (wmGenData.carImageFrm != nullptr) {
        artUnlock(wmGenData.carImageFrmHandle);
        wmGenData.carImageFrmHandle = INVALID_CACHE_ENTRY;
        wmGenData.carImageFrm = nullptr;

        wmGenData.carImageFrmWidth = 0;
        wmGenData.carImageFrmHeight = 0;
    }

    wmGenData.encounterIconIsVisible = false;
    wmGenData.encounterMapId = MAP_INVALID;
    wmGenData.encounterTableId = -1;
    wmGenData.encounterEntryId = -1;

    // CE: Enable tile engine and interface.
    interfaceBarShow();
    tileEnable();
    isoEnable();
    colorCycleEnable();

    fontSetCurrent(wmGenData.oldFont);

    // NOTE: Uninline.
    wmFreeTabsLabelList(&wmLabelList, &wmLabelCount);

    // CE: Free offscreen buffer for safe city overlay rendering
    if (wmOverlayOffscreenBuf != nullptr) {
        internal_free(wmOverlayOffscreenBuf);
        wmOverlayOffscreenBuf = nullptr;
    }

    wmInterfaceWasInitialized = 0;

    scriptsEnable();

    return 0;
}

// NOTE: Inlined.
//
// 0x4C31E8 wmInterfaceScroll
static int wmInterfaceScroll(int dx, int dy, bool* successPtr)
{
    return wmInterfaceScrollPixel(20, 20, dx, dy, successPtr, 1);
}

// FIXME: There is small bug in this function. There is [success] flag returned
// by reference so that calling code can update scrolling mouse cursor to invalid
// range. It works OK on straight directions. But in diagonals when scrolling in
// one direction is possible (and in fact occured), it will still be reported as
// error.
//
// 0x4C3200 wmInterfaceScrollPixel
static int wmInterfaceScrollPixel(int stepX, int stepY, int dx, int dy, bool* success, bool shouldRefresh)
{
    if (success != nullptr) {
        *success = true;
    }

    if (dy < 0) {
        if (wmWorldOffsetY > 0) {
            wmWorldOffsetY -= stepY;
            if (wmWorldOffsetY < 0) {
                wmWorldOffsetY = 0;
            }
        } else {
            if (success != nullptr) {
                *success = false;
            }
        }
    } else if (dy > 0) {
        if (wmWorldOffsetY < wmGenData.viewportMaxY) {
            wmWorldOffsetY += stepY;
            if (wmWorldOffsetY > wmGenData.viewportMaxY) {
                wmWorldOffsetY = wmGenData.viewportMaxY;
            }
        } else {
            if (success != nullptr) {
                *success = false;
            }
        }
    }

    if (dx < 0) {
        if (wmWorldOffsetX > 0) {
            wmWorldOffsetX -= stepX;
            if (wmWorldOffsetX < 0) {
                wmWorldOffsetX = 0;
            }
        } else {
            if (success != nullptr) {
                *success = false;
            }
        }
    } else if (dx > 0) {
        if (wmWorldOffsetX < wmGenData.viewportMaxX) {
            wmWorldOffsetX += stepX;
            if (wmWorldOffsetX > wmGenData.viewportMaxX) {
                wmWorldOffsetX = wmGenData.viewportMaxX;
            }
        } else {
            if (success != nullptr) {
                *success = false;
            }
        }
    }

    if (shouldRefresh) {
        if (wmInterfaceRefresh() == -1) {
            return -1;
        }
    }

    return 0;
}

// 0x4C32EC wmMouseBkProc
static void wmMouseBkProc()
{
    // 0x51DEB0
    static unsigned int lastTime = 0;

    // 0x51DEB4
    static bool couldScroll = true;

    int x;
    int y;
    mouseGetPosition(&x, &y);

    int dx = 0;
    if (x == screenGetWidth() - 1) {
        dx = 1;
    } else if (x == 0) {
        dx = -1;
    }

    int dy = 0;
    if (y == screenGetHeight() - 1) {
        dy = 1;
    } else if (y == 0) {
        dy = -1;
    }

    MouseCursorType oldMouseCursor = gameMouseGetCursor();
    MouseCursorType newMouseCursor = oldMouseCursor;

    if (dx != 0 || dy != 0) {
        if (dx > 0) {
            if (dy > 0) {
                newMouseCursor = MOUSE_CURSOR_SCROLL_SE;
            } else if (dy < 0) {
                newMouseCursor = MOUSE_CURSOR_SCROLL_NE;
            } else {
                newMouseCursor = MOUSE_CURSOR_SCROLL_E;
            }
        } else if (dx < 0) {
            if (dy > 0) {
                newMouseCursor = MOUSE_CURSOR_SCROLL_SW;
            } else if (dy < 0) {
                newMouseCursor = MOUSE_CURSOR_SCROLL_NW;
            } else {
                newMouseCursor = MOUSE_CURSOR_SCROLL_W;
            }
        } else {
            if (dy < 0) {
                newMouseCursor = MOUSE_CURSOR_SCROLL_N;
            } else if (dy > 0) {
                newMouseCursor = MOUSE_CURSOR_SCROLL_S;
            }
        }

        unsigned int tick = getRealTicks();
        if (getTicksBetween(tick, lastTime) > 50) {
            lastTime = tick;
            // NOTE: Uninline.
            wmInterfaceScroll(dx, dy, &couldScroll);
        }

        if (!couldScroll) {
            newMouseCursor = newMouseCursor + MOUSE_CURSOR_SCROLL_OFFSET_INVALID;
        }
    } else {
        if (oldMouseCursor != MOUSE_CURSOR_ARROW) {
            newMouseCursor = MOUSE_CURSOR_ARROW;
        }
    }

    if (oldMouseCursor != newMouseCursor) {
        gameMouseSetCursor(newMouseCursor);
    }
}

// NOTE: Inlined.
//
// 0x4C340C wmMarkSubTileOffsetVisited
static int wmMarkSubTileOffsetVisited(int tile, int subtileX, int subtileY, int offsetX, int offsetY)
{
    return wmMarkSubTileOffsetVisitedFunc(tile, subtileX, subtileY, offsetX, offsetY, SUBTILE_STATE_VISITED);
}

// NOTE: Inlined.
//
// 0x4C3420 wmMarkSubTileOffsetKnown
static int wmMarkSubTileOffsetKnown(int tile, int subtileX, int subtileY, int offsetX, int offsetY)
{
    return wmMarkSubTileOffsetVisitedFunc(tile, subtileX, subtileY, offsetX, offsetY, SUBTILE_STATE_KNOWN);
}

// 0x4C3434 wmMarkSubTileOffsetVisitedFunc
static int wmMarkSubTileOffsetVisitedFunc(int tile, int subtileX, int subtileY, int offsetX, int offsetY, SubtileState subtileState)
{
    int actualTile;
    int actualSubtileX;
    int actualSubtileY;
    TileInfo* tileInfo;
    SubtileInfo* subtileInfo;

    actualSubtileX = subtileX + offsetX;
    actualTile = tile;
    actualSubtileY = subtileY + offsetY;

    if (actualSubtileX >= 0) {
        if (actualSubtileX >= SUBTILE_GRID_WIDTH) {
            if (tile % wmNumHorizontalTiles == wmNumHorizontalTiles - 1) {
                return -1;
            }

            actualTile = tile + 1;
            actualSubtileX %= SUBTILE_GRID_WIDTH;
        }
    } else {
        if (!(tile % wmNumHorizontalTiles)) {
            return -1;
        }

        actualSubtileX += SUBTILE_GRID_WIDTH;
        actualTile = tile - 1;
    }

    if (actualSubtileY >= 0) {
        if (actualSubtileY >= SUBTILE_GRID_HEIGHT) {
            if (actualTile > wmMaxTileNum - wmNumHorizontalTiles - 1) {
                return -1;
            }

            actualTile += wmNumHorizontalTiles;
            actualSubtileY %= SUBTILE_GRID_HEIGHT;
        }
    } else {
        if (actualTile < wmNumHorizontalTiles) {
            return -1;
        }

        actualSubtileY += SUBTILE_GRID_HEIGHT;
        actualTile -= wmNumHorizontalTiles;
    }

    tileInfo = &(wmTileInfoList[actualTile]);
    subtileInfo = &(tileInfo->subtiles[actualSubtileY][actualSubtileX]);
    if (subtileState != SUBTILE_STATE_KNOWN || subtileInfo->state == SUBTILE_STATE_UNKNOWN) {
        subtileInfo->state = subtileState;
    }

    return 0;
}

// 0x4C3550 wmMarkSubTileRadiusVisited
static void wmMarkSubTileRadiusVisited(int x, int y)
{
    int radius = 1;

    if (perkHasRank(gDude, PERK_SCOUT)) {
        radius = 2;
    }

    wmSubTileMarkRadiusVisited(x, y, radius);
}

static void wmSubTileMarkRadiusKnown(int x, int y, int radius)
{
    int tile = x / WM_TILE_WIDTH % wmNumHorizontalTiles + y / WM_TILE_HEIGHT * wmNumHorizontalTiles;
    int subtileX = x % WM_TILE_WIDTH / WM_SUBTILE_SIZE;
    int subtileY = y % WM_TILE_HEIGHT / WM_SUBTILE_SIZE;

    for (int offsetY = -radius; offsetY <= radius; offsetY++) {
        for (int offsetX = -radius; offsetX <= radius; offsetX++) {
            // NOTE: Uninline.
            wmMarkSubTileOffsetKnown(tile, subtileX, subtileY, offsetX, offsetY);
        }
    }
}

static void wmAreaGetMarkWorldPos(CityInfo* city, int* xPtr, int* yPtr)
{
    assert(city != nullptr);
    assert(xPtr != nullptr);
    assert(yPtr != nullptr);

    int markHalfWidth = WM_VIEW_X;
    int markHalfHeight = WM_VIEW_Y;

    switch (city->size) {
    case CITY_SIZE_SMALL:
        markHalfWidth = 7;
        markHalfHeight = 6;
        break;
    case CITY_SIZE_MEDIUM:
        markHalfWidth = 12;
        markHalfHeight = 11;
        break;
    case CITY_SIZE_LARGE:
        break;
    default:
        break;
    }

    int x = city->x + markHalfWidth - WM_VIEW_X;
    int y = city->y + markHalfHeight - WM_VIEW_Y;

    *xPtr = std::max(x, 0);
    *yPtr = std::max(y, 0);
}

// 0x4C35A8 wmSubTileMarkRadiusVisited
int wmSubTileMarkRadiusVisited(int x, int y, int radius)
{
    int tile;
    int subtileX;
    int subtileY;
    int offsetX;
    int offsetY;
    SubtileInfo* subtile;

    tile = x / WM_TILE_WIDTH % wmNumHorizontalTiles + y / WM_TILE_HEIGHT * wmNumHorizontalTiles;
    subtileX = x % WM_TILE_WIDTH / WM_SUBTILE_SIZE;
    subtileY = y % WM_TILE_HEIGHT / WM_SUBTILE_SIZE;

    for (offsetY = -radius; offsetY <= radius; offsetY++) {
        for (offsetX = -radius; offsetX <= radius; offsetX++) {
            // NOTE: Uninline.
            wmMarkSubTileOffsetKnown(tile, subtileX, subtileY, offsetX, offsetY);
        }
    }

    subtile = &(wmTileInfoList[tile].subtiles[subtileY][subtileX]);
    subtile->state = SUBTILE_STATE_VISITED;

    switch (subtile->fill) {
    case SUBTILE_FILL_S:
        while (subtileY-- > 0) {
            // NOTE: Uninline.
            wmMarkSubTileOffsetVisited(tile, subtileX, subtileY, 0, 0);
        }
        break;
    case SUBTILE_FILL_W:
        while (subtileX-- >= 0) {
            // NOTE: Uninline.
            wmMarkSubTileOffsetVisited(tile, subtileX, subtileY, 0, 0);
        }

        if (tile % wmNumHorizontalTiles > 0) {
            for (subtileX = 0; subtileX < SUBTILE_GRID_WIDTH; subtileX++) {
                // NOTE: Uninline.
                wmMarkSubTileOffsetVisited(tile - 1, subtileX, subtileY, 0, 0);
            }
        }
        break;
    default:
        break;
    }

    return 0;
}

// 0x4C3740 wmSubTileGetVisitedState
int wmSubTileGetVisitedState(int x, int y, int* statePtr)
{
    TileInfo* tile;
    SubtileInfo* subtile;

    tile = &(wmTileInfoList[y / WM_TILE_HEIGHT * wmNumHorizontalTiles + x / WM_TILE_WIDTH % wmNumHorizontalTiles]);
    subtile = &(tile->subtiles[y % WM_TILE_HEIGHT / WM_SUBTILE_SIZE][x % WM_TILE_WIDTH / WM_SUBTILE_SIZE]);
    *statePtr = subtile->state;

    return 0;
}

// Load tile art if needed.
//
// 0x4C37EC wmTileGrabArt
static int wmTileGrabArt(int tileIdx)
{
    TileInfo* tile = &(wmTileInfoList[tileIdx]);
    if (tile->data != nullptr) {
        return 0;
    }

    Art* art = artLock(FrmId(tile->fid), &(tile->handle));
    if (art != nullptr) {
        tile->data = artGetFrameData(art, 0, ROTATION_NE);
        if (tile->data != nullptr) {
            return 0;
        }
    }

    wmInterfaceExit();

    return -1;
}

// 0x4C3830 wmInterfaceRefresh
static int wmInterfaceRefresh()
{
    const int windowWidth = worldmapLayout.width();
    const int viewWidth = worldmapLayout.viewWidth();
    const int viewHeight = worldmapLayout.viewHeight();

    if (wmInterfaceWasInitialized != 1) {
        return 0;
    }

    int v17 = wmWorldOffsetX % WM_TILE_WIDTH;
    int v18 = wmWorldOffsetY % WM_TILE_HEIGHT;
    int v20 = WM_TILE_HEIGHT - v18;
    int v21 = WM_TILE_WIDTH * v18;
    int v19 = WM_TILE_WIDTH - v17;

    // Render tiles.
    int y = 0;
    int x = 0;
    int v0 = wmWorldOffsetY / WM_TILE_HEIGHT * wmNumHorizontalTiles + wmWorldOffsetX / WM_TILE_WIDTH % wmNumHorizontalTiles;
    while (y < viewHeight) {
        x = 0;
        int v23 = 0;
        int height = WM_TILE_HEIGHT;
        while (x < viewWidth) {
            if (wmTileGrabArt(v0) == -1) {
                return -1;
            }

            int width = WM_TILE_WIDTH;

            int srcX = 0;
            if (x == 0) {
                srcX = v17;
                width = v19;
            }

            if (width + x > viewWidth) {
                width = viewWidth - x;
            }

            height = WM_TILE_HEIGHT;
            if (y == 0) {
                height = v20;
                srcX += v21;
            }

            if (height + y > viewHeight) {
                height = viewHeight - y;
            }

            TileInfo* tileInfo = &(wmTileInfoList[v0]);
            blitBufferToBuffer(tileInfo->data + srcX,
                width,
                height,
                WM_TILE_WIDTH,
                wmBkWinBuf + windowWidth * (y + WM_VIEW_Y) + WM_VIEW_X + x,
                windowWidth);
            v0++;

            x += width;
            v23++;
        }

        v0 += wmNumHorizontalTiles - v23;
        y += height;
    }

    // Render cities.
    for (int index = 0; index < wmMaxAreaNum; index++) {
        CityInfo* cityInfo = &(wmAreaInfoList[index]);
        if (cityInfo->state != CITY_STATE_UNKNOWN) {
            CitySizeDescription* citySizeDescription = &(wmSphereData[cityInfo->size]);
            int cityX = cityInfo->x - wmWorldOffsetX;
            int cityY = cityInfo->y - wmWorldOffsetY;
            // CE: Use safe overlay drawing with proper bounds checking instead of hardcoded limits
            wmInterfaceDrawCircleOverlaySafe(cityInfo, citySizeDescription, wmBkWinBuf, cityX, cityY);
        }
    }

    // Hide unknown subtiles, dim unvisited.
    int v25 = wmWorldOffsetX / WM_TILE_WIDTH % wmNumHorizontalTiles + wmWorldOffsetY / WM_TILE_HEIGHT * wmNumHorizontalTiles;
    int v30 = 0;
    while (v30 < viewHeight) {
        int v24 = 0;
        int v33 = 0;
        int v29 = WM_TILE_HEIGHT;
        while (v33 < viewWidth) {
            int v31 = WM_TILE_WIDTH;
            if (v33 == 0) {
                v31 = WM_TILE_WIDTH - v17;
            }

            if (v33 + v31 > viewWidth) {
                v31 = viewWidth - v33;
            }

            v29 = WM_TILE_HEIGHT;
            if (v30 == 0) {
                v29 -= v18;
            }

            if (v30 + v29 > viewHeight) {
                v29 = viewHeight - v30;
            }

            int v32;
            if (v30 != 0) {
                v32 = WM_VIEW_Y;
            } else {
                v32 = WM_VIEW_Y - v18;
            }

            int v13 = 0;
            int v34 = v30 + v32;

            for (int row = 0; row < SUBTILE_GRID_HEIGHT; row++) {
                int v35;
                if (v33 != 0) {
                    v35 = WM_VIEW_X;
                } else {
                    v35 = WM_VIEW_X - v17;
                }

                int v15 = v33 + v35;
                for (int column = 0; column < SUBTILE_GRID_WIDTH; column++) {
                    TileInfo* tileInfo = &(wmTileInfoList[v25]);
                    wmInterfaceDrawSubTileList(tileInfo, column, row, v15, v34, 1);

                    v15 += WM_SUBTILE_SIZE;
                    v35 += WM_SUBTILE_SIZE;
                }

                v32 += WM_SUBTILE_SIZE;
                v34 += WM_SUBTILE_SIZE;
            }

            v25++;
            v24++;
            v33 += v31;
        }

        v25 += wmNumHorizontalTiles - v24;
        v30 += v29;
    }

    wmDrawCursorStopped();

    wmRefreshInterfaceOverlay(true);

    return 0;
}

// 0x4C3C9C wmInterfaceRefreshDate
static void wmInterfaceRefreshDate(bool shouldRefreshWindow)
{
    const int windowWidth = worldmapLayout.width();

    int month;
    int day;
    int year;
    gameTimeGetDate(&month, &day, &year);

    month--;

    unsigned char* dest = wmBkWinBuf;

    int numbersFrmWidth = wmGenData.numbersFrmImage.getWidth();
    int numbersFrmHeight = wmGenData.numbersFrmImage.getHeight();
    unsigned char* numbersFrmData = wmGenData.numbersFrmImage.getData();

    dest += windowWidth * 12 + worldmapLayout.rightX(487);
    blitBufferToBuffer(numbersFrmData + 9 * (day / 10), 9, numbersFrmHeight, numbersFrmWidth, dest, windowWidth);
    blitBufferToBuffer(numbersFrmData + 9 * (day % 10), 9, numbersFrmHeight, numbersFrmWidth, dest + 9, windowWidth);

    int monthsFrmWidth = wmGenData.monthsFrmImage.getWidth();
    unsigned char* monthsFrmData = wmGenData.monthsFrmImage.getData();
    blitBufferToBuffer(monthsFrmData + monthsFrmWidth * 15 * month, 29, 14, 29, dest + windowWidth + 26, windowWidth);

    dest += 98;
    for (int index = 0; index < 4; index++) {
        dest -= 9;
        blitBufferToBuffer(numbersFrmData + 9 * (year % 10), 9, numbersFrmHeight, numbersFrmWidth, dest, windowWidth);
        year /= 10;
    }

    int gameTimeHour = gameTimeGetHour();
    dest += 72;
    for (int index = 0; index < 4; index++) {
        blitBufferToBuffer(numbersFrmData + 9 * (gameTimeHour % 10), 9, numbersFrmHeight, numbersFrmWidth, dest, windowWidth);
        dest -= 9;
        gameTimeHour /= 10;
    }

    if (shouldRefreshWindow) {
        Rect rect;
        rect.left = worldmapLayout.rightX(487);
        rect.top = 12;
        rect.bottom = numbersFrmHeight + 12;
        rect.right = worldmapLayout.rightX(630);
        windowRefreshRect(wmBkWin, &rect);
    }
}

// 0x4C3F00 wmMatchWorldPosToArea
static int wmMatchWorldPosToArea(int x, int y, City* areaIdxPtr)
{
    assert(wmAreaInfoList != nullptr);
    assert(areaIdxPtr != nullptr);

    int v3 = y + WM_VIEW_Y;
    int v4 = x + WM_VIEW_X;

    CityInfo* carCity = cityIsValid(CITY_CAR_OUT_OF_GAS)
        ? &(wmAreaInfoList[CITY_CAR_OUT_OF_GAS])
        : nullptr;
    if (carCity != nullptr && carCity->state != CITY_STATE_UNKNOWN) {
        CitySizeDescription* citySizeDescription = &(wmSphereData[carCity->size]);
        if (v4 >= carCity->x && v3 >= carCity->y && v4 <= carCity->x + citySizeDescription->frmImage.getWidth() && v3 <= carCity->y + citySizeDescription->frmImage.getHeight()) {
            *areaIdxPtr = CITY_CAR_OUT_OF_GAS;
            return 0;
        }
    }

    City index;
    for (index = CITY_FIRST; index < wmMaxAreaNum; index++) {
        if (index == CITY_CAR_OUT_OF_GAS) {
            continue;
        }

        CityInfo* city = &(wmAreaInfoList[index]);
        if (city->state != CITY_STATE_UNKNOWN) {
            if (v4 >= city->x && v3 >= city->y) {
                CitySizeDescription* citySizeDescription = &(wmSphereData[city->size]);
                if (v4 <= city->x + citySizeDescription->frmImage.getWidth() && v3 <= city->y + citySizeDescription->frmImage.getHeight()) {
                    break;
                }
            }
        }
    }

    if (index == wmMaxAreaNum) {
        *areaIdxPtr = CITY_INVALID;
    } else {
        *areaIdxPtr = index;
    }

    return 0;
}

// CE: Safe city overlay drawing with proper bounds checking
static int wmInterfaceDrawCircleOverlaySafe(CityInfo* city, CitySizeDescription* citySizeDescription, unsigned char* dest, int xArg, int yArg)
{
    const int windowWidth = worldmapLayout.width();

    MessageListItem messageListItem;
    char name[CITY_NAME_SIZE];
    if (!wmTownNamesHidden) {
        if (wmAreaIsKnown(city->areaId)) {
            wmGetAreaName(city, name);
        } else {
            strncpy(name, getmsg(&wmMsgFile, &messageListItem, 1004), CITY_NAME_SIZE - 1);
            name[CITY_NAME_SIZE - 1] = '\0';
        }
    }

    // Basic dimensions
    int circleWidth = citySizeDescription->frmImage.getWidth();
    int circleHeight = citySizeDescription->frmImage.getHeight();
    int textWidth = wmTownNamesHidden ? 0 : fontGetStringWidth(name);
    int textHeight = wmTownNamesHidden ? 0 : fontGetLineHeight();
    const int spacing = 3;

    // 1. Relative Ideal Positions (Origin at 0,0 for circle's top-left)
    int xTextRel = (circleWidth - textWidth) / 2;
    int yTextRel = circleHeight + spacing;

    // 2. Content Bounding Box (Relative to circle's 0,0 origin)
    int contentMinXRel = std::min(0, xTextRel);
    int contentMaxXRel = std::max(circleWidth, xTextRel + textWidth);

    int contentActualWidth = contentMaxXRel - contentMinXRel;
    int contentActualHeight = circleHeight + (wmTownNamesHidden ? 0 : spacing + textHeight);

    // Viewport boundaries
    int viewportLeft = WM_VIEW_X;
    int viewportTop = WM_VIEW_Y;
    int viewportRight = WM_VIEW_X + worldmapLayout.viewWidth();
    int viewportBottom = WM_VIEW_Y + worldmapLayout.viewHeight();

    // Overall screen position for the content bounding box's top-left
    int screenContentBoxX = xArg + contentMinXRel;
    int screenContentBoxY = yArg; // yArg is for circle's top

    // Check if the entire content box is outside the viewport
    if (screenContentBoxX + contentActualWidth < viewportLeft || screenContentBoxX >= viewportRight || screenContentBoxY + contentActualHeight < viewportTop || screenContentBoxY >= viewportBottom) {
        return 0; // Completely outside viewport
    }

    // 3. Positioning Content Bounding Box within wmOverlayOffscreenBuf
    // This is the top-left of where our combined content will sit in the offscreen buffer.
    int bufferContentStartX = (WM_OVERLAY_BUFFER_SIZE - contentActualWidth) / 2;
    int bufferContentStartY = (WM_OVERLAY_BUFFER_SIZE - contentActualHeight) / 2;

    // Clear/prepare the offscreen buffer
    memset(wmOverlayOffscreenBuf, 0, WM_OVERLAY_BUFFER_SIZE * WM_OVERLAY_BUFFER_SIZE);

    // Copy background from main screen buffer to offscreen buffer
    // Determine the part of the screen that corresponds to our offscreen content area
    int bgCopySrcXOnScreen = screenContentBoxX;
    int bgCopySrcYOnScreen = screenContentBoxY;

    int bgCopyClippedSrcX = std::max(bgCopySrcXOnScreen, viewportLeft);
    int bgCopyClippedSrcY = std::max(bgCopySrcYOnScreen, viewportTop);

    int bgCopyClippedEndX = std::min(bgCopySrcXOnScreen + contentActualWidth, viewportRight);
    int bgCopyClippedEndY = std::min(bgCopySrcYOnScreen + contentActualHeight, viewportBottom);

    int bgFinalCopyWidth = bgCopyClippedEndX - bgCopyClippedSrcX;
    int bgFinalCopyHeight = bgCopyClippedEndY - bgCopyClippedSrcY;

    if (bgFinalCopyWidth > 0 && bgFinalCopyHeight > 0) {
        // Offset into the offscreen buffer where this background piece should go
        int bgDstXInBuffer = bufferContentStartX + (bgCopyClippedSrcX - bgCopySrcXOnScreen);
        int bgDstYInBuffer = bufferContentStartY + (bgCopyClippedSrcY - bgCopySrcYOnScreen);

        if (bgDstXInBuffer >= 0 && bgDstYInBuffer >= 0 && bgDstXInBuffer + bgFinalCopyWidth <= WM_OVERLAY_BUFFER_SIZE && bgDstYInBuffer + bgFinalCopyHeight <= WM_OVERLAY_BUFFER_SIZE) {

            blitBufferToBuffer(
                dest + bgCopyClippedSrcY * windowWidth + bgCopyClippedSrcX, // Source from main screen
                bgFinalCopyWidth,
                bgFinalCopyHeight,
                windowWidth,
                wmOverlayOffscreenBuf + bgDstYInBuffer * WM_OVERLAY_BUFFER_SIZE + bgDstXInBuffer, // Dest in offscreen
                WM_OVERLAY_BUFFER_SIZE);
        }
    }

    // 4. Absolute Drawing Coordinates within wmOverlayOffscreenBuf
    // (relative to top-left of wmOverlayOffscreenBuf)
    int circleDrawAbsX = bufferContentStartX - contentMinXRel;
    int circleDrawAbsY = bufferContentStartY; // since content_min_y_rel is 0

    int textDrawAbsX = bufferContentStartX - contentMinXRel + xTextRel;
    int textDrawAbsY = bufferContentStartY + yTextRel;

    // Draw circle onto offscreen buffer
    if (circleDrawAbsX >= 0 && circleDrawAbsY >= 0 && circleDrawAbsX + circleWidth <= WM_OVERLAY_BUFFER_SIZE && circleDrawAbsY + circleHeight <= WM_OVERLAY_BUFFER_SIZE) {
        _dark_translucent_trans_buf_to_buf(
            citySizeDescription->frmImage.getData(),
            circleWidth, circleHeight, circleWidth,
            wmOverlayOffscreenBuf,
            circleDrawAbsX, circleDrawAbsY,
            WM_OVERLAY_BUFFER_SIZE,
            0x10000, circleBlendTable, _commonGrayTable);
    }

    // Draw text onto offscreen buffer
    if (!wmTownNamesHidden && textDrawAbsX >= 0 && textDrawAbsY >= 0 && textDrawAbsX + textWidth <= WM_OVERLAY_BUFFER_SIZE && textDrawAbsY + textHeight <= WM_OVERLAY_BUFFER_SIZE) {
        fontDrawText(
            wmOverlayOffscreenBuf + textDrawAbsY * WM_OVERLAY_BUFFER_SIZE + textDrawAbsX,
            name, textWidth, WM_OVERLAY_BUFFER_SIZE,
            COLOR_GREEN | DRAW_TEXT_FLAG_SHADOWED);
    }

    // 5. Final Blit to Screen (dest buffer)
    // Source from offscreen buffer (top-left of our centered content)
    int finalBlitSrcXOffscreen = bufferContentStartX;
    int finalBlitSrcYOffscreen = bufferContentStartY;

    // Destination on screen (top-left of where content box should appear)
    int finalBlitDstXScreen = screenContentBoxX;
    int finalBlitDstYScreen = screenContentBoxY;

    // Clip the source region for blitting based on what's visible in the viewport
    // relative to the screen_content_box origin.
    int clippedFinalSrcXOffscreen = finalBlitSrcXOffscreen + std::max(0, viewportLeft - finalBlitDstXScreen);
    int clippedFinalSrcYOffscreen = finalBlitSrcYOffscreen + std::max(0, viewportTop - finalBlitDstYScreen);

    // Clipped destination on screen
    int clippedFinalDstXScreen = std::max(finalBlitDstXScreen, viewportLeft);
    int clippedFinalDstYScreen = std::max(finalBlitDstYScreen, viewportTop);

    // Calculate width and height of the actual region to blit
    int blitWidth = std::min(finalBlitDstXScreen + contentActualWidth, viewportRight) - clippedFinalDstXScreen;
    int blitHeight = std::min(finalBlitDstYScreen + contentActualHeight, viewportBottom) - clippedFinalDstYScreen;

    if (blitWidth > 0 && blitHeight > 0 && clippedFinalSrcXOffscreen >= 0 && clippedFinalSrcYOffscreen >= 0 && clippedFinalSrcXOffscreen + blitWidth <= WM_OVERLAY_BUFFER_SIZE && clippedFinalSrcYOffscreen + blitHeight <= WM_OVERLAY_BUFFER_SIZE && clippedFinalDstXScreen >= 0 && clippedFinalDstYScreen >= 0 && clippedFinalDstXScreen + blitWidth <= windowWidth && clippedFinalDstYScreen + blitHeight <= worldmapLayout.height()) {
        blitBufferToBuffer(
            wmOverlayOffscreenBuf + clippedFinalSrcYOffscreen * WM_OVERLAY_BUFFER_SIZE + clippedFinalSrcXOffscreen,
            blitWidth, blitHeight,
            WM_OVERLAY_BUFFER_SIZE,
            dest + clippedFinalDstYScreen * windowWidth + clippedFinalDstXScreen,
            windowWidth);
    }
    return 0;
}

// 0x4C3FA8 wmInterfaceDrawCircleOverlay
static int wmInterfaceDrawCircleOverlay(CityInfo* city, CitySizeDescription* citySizeDescription, unsigned char* dest, int x, int y)
{
    const int windowWidth = worldmapLayout.width();

    _dark_translucent_trans_buf_to_buf(citySizeDescription->frmImage.getData(),
        citySizeDescription->frmImage.getWidth(),
        citySizeDescription->frmImage.getHeight(),
        citySizeDescription->frmImage.getWidth(),
        dest,
        x,
        y,
        windowWidth,
        0x10000,
        circleBlendTable,
        _commonGrayTable);

    // CE: Slightly increase whitespace between cirle and city name.
    int nameY = y + citySizeDescription->frmImage.getHeight() + 3;
    int maxY = WM_VIEW_Y + worldmapLayout.viewHeight() - fontGetLineHeight();
    if (!wmTownNamesHidden && nameY < maxY) {
        MessageListItem messageListItem;
        char name[40];
        if (wmAreaIsKnown(city->areaId)) {
            // NOTE: Uninline.
            wmGetAreaName(city, name);
        } else {
            strncpy(name, getmsg(&wmMsgFile, &messageListItem, 1004), 40);
        }

        int width = fontGetStringWidth(name);
        fontDrawText(dest + windowWidth * nameY + x + citySizeDescription->frmImage.getWidth() / 2 - width / 2,
            name,
            width,
            windowWidth,
            COLOR_GREEN | DRAW_TEXT_FLAG_SHADOWED);
    }

    return 0;
}

// Helper function that dims specified rectangle in given buffer. It's used to
// slightly darken subtile which is known, but not visited.
//
// 0x4C40A8 wmInterfaceDrawSubTileRectFogged
static void wmInterfaceDrawSubTileRectFogged(unsigned char* dest, int width, int height, int pitch)
{
    int skipY = pitch - width;

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            unsigned char color = *dest;
            *dest++ = intensityColorTable[color][75];
        }
        dest += skipY;
    }
}

// 0x4C40E4 wmInterfaceDrawSubTileList
static int wmInterfaceDrawSubTileList(TileInfo* tileInfo, int column, int row, int x, int y, int a6)
{
    const int windowWidth = worldmapLayout.width();
    const int viewWidth = worldmapLayout.viewWidth();
    const int viewHeight = worldmapLayout.viewHeight();

    SubtileInfo* subtileInfo = &(tileInfo->subtiles[row][column]);

    int destY = y;
    int destX = x;

    int height = WM_SUBTILE_SIZE;
    if (y < WM_VIEW_Y) {
        if (y < 0) {
            height = y + 29;
        } else {
            height = WM_SUBTILE_SIZE - (WM_VIEW_Y - y);
        }
        destY = WM_VIEW_Y;
    }

    if (height + y > WM_VIEW_Y + viewHeight) {
        height -= height + y - (WM_VIEW_Y + viewHeight);
    }

    int width = WM_SUBTILE_SIZE * a6;
    if (x < WM_VIEW_X) {
        destX = WM_VIEW_X;
        width -= WM_VIEW_X - x;
    }

    if (width + x > WM_VIEW_X + viewWidth) {
        width -= width + x - (WM_VIEW_X + viewWidth);
    }

    if (width > 0 && height > 0) {
        unsigned char* dest = wmBkWinBuf + windowWidth * destY + destX;
        switch (subtileInfo->state) {
        case SUBTILE_STATE_UNKNOWN:
            bufferFill(dest, width, height, windowWidth, COLOR_BLACK);
            break;
        case SUBTILE_STATE_KNOWN:
            wmInterfaceDrawSubTileRectFogged(dest, width, height, windowWidth);
            break;
        default:
            break;
        }
    }

    return 0;
}

// 0x4C41EC wmDrawCursorStopped
static int wmDrawCursorStopped()
{
    const int windowWidth = worldmapLayout.width();
    const int viewWidth = worldmapLayout.viewWidth();
    const int viewHeight = worldmapLayout.viewHeight();

    unsigned char* src;
    int width;
    int height;

    bool isWalkingNow = wmGenData.walkDestinationX > 0 || wmGenData.walkDestinationY > 0;

    if (isWalkingNow) {
        // moving cursor
        if (wmGenData.encounterIconIsVisible) {
            src = wmGenData.encounterCursorFrmImages[wmGenData.encounterCursorId].getData();
            width = wmGenData.encounterCursorFrmImages[wmGenData.encounterCursorId].getWidth();
            height = wmGenData.encounterCursorFrmImages[wmGenData.encounterCursorId].getHeight();
        } else {
            // current location (+)
            src = wmGenData.locationMarkerFrmImage.getData();
            width = wmGenData.locationMarkerFrmImage.getWidth();
            height = wmGenData.locationMarkerFrmImage.getHeight();
        }

        if (wmGenData.worldPosX >= wmWorldOffsetX && wmGenData.worldPosX < wmWorldOffsetX + viewWidth
            && wmGenData.worldPosY >= wmWorldOffsetY && wmGenData.worldPosY < wmWorldOffsetY + viewHeight) {
            blitBufferToBufferTrans(src, width, height, width, wmBkWinBuf + windowWidth * (WM_VIEW_Y - wmWorldOffsetY + wmGenData.worldPosY - height / 2) + WM_VIEW_X - wmWorldOffsetX + wmGenData.worldPosX - width / 2, windowWidth);
        }

        if (wmGenData.walkDestinationX >= wmWorldOffsetX && wmGenData.walkDestinationX < wmWorldOffsetX + viewWidth
            && wmGenData.walkDestinationY >= wmWorldOffsetY && wmGenData.walkDestinationY < wmWorldOffsetY + viewHeight) {
            blitBufferToBufferTrans(wmGenData.destinationMarkerFrmImage.getData(),
                wmGenData.destinationMarkerFrmImage.getWidth(),
                wmGenData.destinationMarkerFrmImage.getHeight(),
                wmGenData.destinationMarkerFrmImage.getWidth(),
                wmBkWinBuf + windowWidth * (WM_VIEW_Y - wmWorldOffsetY + wmGenData.walkDestinationY - wmGenData.destinationMarkerFrmImage.getHeight() / 2) + WM_VIEW_X - wmWorldOffsetX + wmGenData.walkDestinationX - wmGenData.destinationMarkerFrmImage.getWidth() / 2,
                windowWidth);
        }
    } else {
        if (wmGenData.encounterIconIsVisible) {
            src = wmGenData.encounterCursorFrmImages[wmGenData.encounterCursorId].getData();
            width = wmGenData.encounterCursorFrmImages[wmGenData.encounterCursorId].getWidth();
            height = wmGenData.encounterCursorFrmImages[wmGenData.encounterCursorId].getHeight();
        } else {
            src = mousePressed ? wmGenData.hotspotPressedFrmImage.getData() : wmGenData.hotspotNormalFrmImage.getData();
            width = wmGenData.hotspotNormalFrmImage.getWidth();
            height = wmGenData.hotspotNormalFrmImage.getHeight();
        }

        if (wmGenData.worldPosX >= wmWorldOffsetX && wmGenData.worldPosX < wmWorldOffsetX + viewWidth
            && wmGenData.worldPosY >= wmWorldOffsetY && wmGenData.worldPosY < wmWorldOffsetY + viewHeight) {
            blitBufferToBufferTrans(src, width, height, width, wmBkWinBuf + windowWidth * (WM_VIEW_Y - wmWorldOffsetY + wmGenData.worldPosY - height / 2) + WM_VIEW_X - wmWorldOffsetX + wmGenData.worldPosX - width / 2, windowWidth);
        }
    }

    // Dotted Trail logic

    if (worldmapTrailMarkers) {
        // Clear the trail when player stops - needs to be done when reloading map too
        if (!isWalkingNow) {
            wmResetTrailMarkers();
        }

        // Render the trail dots
        for (int i = 0; i < trailMarkerState.dotCount; i++) {
            int x = trailMarkerState.dots[i].x;
            int y = trailMarkerState.dots[i].y;
            if (x >= wmWorldOffsetX && x < wmWorldOffsetX + viewWidth
                && y >= wmWorldOffsetY && y < wmWorldOffsetY + viewHeight) {
                int screenY = WM_VIEW_Y - wmWorldOffsetY + y;
                int screenX = WM_VIEW_X - wmWorldOffsetX + x;
                unsigned char* dst = wmBkWinBuf
                    + windowWidth * screenY
                    + screenX;
                *dst = worldmapTrailMarkerColor;
            }
        }
    }

    wmInterfaceDrawTerrainInfo();

    return 0;
}

static void wmInterfaceDrawTerrainInfo()
{
    if (!wmTerrainInfoIsVisible || !wmCursorIsVisible()) {
        return;
    }

    const char* text = wmGetHotspotText();
    if (text == nullptr) {
        return;
    }

    int textWidth = std::min(fontGetStringWidth(text), 200);
    int textX = WM_VIEW_X + wmGenData.worldPosX - wmWorldOffsetX - textWidth / 2;
    textX = std::clamp(textX, WM_VIEW_X, WM_VIEW_X + worldmapLayout.viewWidth() - textWidth);

    int textY = WM_VIEW_Y + wmGenData.worldPosY - wmWorldOffsetY - 17;
    textY = std::clamp(textY, WM_VIEW_Y, WM_VIEW_Y + worldmapLayout.viewHeight() - fontGetLineHeight());

    fontDrawText(
        wmBkWinBuf + worldmapLayout.width() * textY + textX,
        text,
        textWidth,
        worldmapLayout.width(),
        COLOR_GREEN | DRAW_TEXT_FLAG_SHADOWED);
}

static const char* wmGetHotspotText()
{
    if (wmGenData.currentAreaId != CITY_INVALID) {
        return wmGetTownTitle(wmGenData.currentAreaId);
    }

    return worldmapTerrainInfo ? wmGetCurrentTerrainName() : nullptr;
}

// 0x4C4490 wmCursorIsVisible
static bool wmCursorIsVisible()
{
    return wmGenData.worldPosX >= wmWorldOffsetX
        && wmGenData.worldPosY >= wmWorldOffsetY
        && wmGenData.worldPosX < wmWorldOffsetX + worldmapLayout.viewWidth()
        && wmGenData.worldPosY < wmWorldOffsetY + worldmapLayout.viewHeight();
}

static void wmResetTerrainInfo()
{
    wmTerrainInfoIsVisible = false;
}

// NOTE: Inlined.
//
// 0x4C44D8 wmGetAreaName
static int wmGetAreaName(CityInfo* city, char* name)
{
    MessageListItem messageListItem;

    getmsg(&gMapMessageList, &messageListItem, city->areaId + 1500);
    strncpy(name, messageListItem.text, 40);

    return 0;
}

// Copy city short name.
//
// 0x4C450C wmGetAreaIdxName
int wmGetAreaIdxName(City areaIdx, char* name)
{
    MessageListItem messageListItem;

    getmsg(&gMapMessageList, &messageListItem, 1500 + areaIdx);
    strncpy(name, messageListItem.text, 40);

    return 0;
}

// Returns true if world area is known.
//
// 0x4C453C wmAreaIsKnown
bool wmAreaIsKnown(City areaIdx)
{
    if (!cityIsValid(areaIdx)) {
        return false;
    }

    CityInfo* city = &(wmAreaInfoList[areaIdx]);
    if (city->visitedState == VisitedState::Known
        || city->visitedState == VisitedState::Visited
        || city->visitedState == VisitedState::KnownFo1) {
        if (city->state == CITY_STATE_KNOWN) {
            return true;
        }
    }

    return false;
}

// 0x4C457C wmAreaVisitedState
VisitedState wmAreaVisitedState(City areaIdx)
{
    if (!cityIsValid(areaIdx)) {
        return VisitedState::Unknown;
    }

    CityInfo* city = &(wmAreaInfoList[areaIdx]);
    if ((city->visitedState == VisitedState::Known
            || city->visitedState == VisitedState::Visited
            || city->visitedState == VisitedState::KnownFo1)
        && city->state == CITY_STATE_KNOWN) {
        return city->visitedState;
    }

    return VisitedState::Unknown;
}

// 0x4C45BC wmMapIsKnown
bool wmMapIsKnown(Map mapIdx)
{
    City areaIdx;
    if (wmMatchAreaFromMap(mapIdx, &areaIdx) != 0) {
        return false;
    }

    int entranceIdx;
    if (wmMatchEntranceFromMap(areaIdx, mapIdx, &entranceIdx) != 0) {
        return false;
    }

    CityInfo* city = &(wmAreaInfoList[areaIdx]);
    EntranceInfo* entrance = &(city->entrances[entranceIdx]);

    if (entrance->state != 1) {
        return false;
    }

    return true;
}

// 0x4C4624 wmAreaMarkVisited
int wmAreaMarkVisited(City areaIdx)
{
    return wmAreaMarkVisitedState(areaIdx, VisitedState::Visited);
}

// 0x4C4634 wmAreaMarkVisitedState
bool wmAreaMarkVisitedState(City areaIdx, VisitedState state)
{
    if (!cityIsValid(areaIdx)) {
        return false;
    }

    CityInfo* city = &(wmAreaInfoList[areaIdx]);
    VisitedState oldVisitedState = city->visitedState;
    bool noRadius = state == VisitedState::KnownFo1;
    if (noRadius) {
        state = VisitedState::Known;
    }

    int x;
    int y;
    wmAreaGetMarkWorldPos(city, &x, &y);

    SubtileInfo* subtile;
    if (wmFindCurSubTileFromPos(x, y, &subtile) == -1) {
        return false;
    }

    SubtileState oldSubtileState = subtile->state;

    if (city->state == CITY_STATE_KNOWN && state != VisitedState::Unknown) {
        if (state == VisitedState::Visited) {
            wmMarkSubTileRadiusVisited(x, y);
        } else if (!noRadius) {
            wmSubTileMarkRadiusKnown(x, y, 1);
        }
    }

    city->visitedState = state;

    if (state == VisitedState::Known) {
        subtile->state = oldSubtileState == SUBTILE_STATE_UNKNOWN
            ? SUBTILE_STATE_KNOWN
            : oldSubtileState;
    } else if (state == VisitedState::Visited && oldVisitedState == VisitedState::Unknown) {
        city->visitedState = VisitedState::Known;
    }

    return true;
}

// 0x4C46CC wmAreaSetVisibleState
bool wmAreaSetVisibleState(City areaIdx, CityState state, bool force)
{
    if (!cityIsValid(areaIdx)) {
        return false;
    }

    CityInfo* city = &(wmAreaInfoList[areaIdx]);
    if (city->lockState != LOCK_STATE_LOCKED || force) {
        city->state = state;
        return true;
    }

    return false;
}

// 0x4C4710 wmAreaSetWorldPos
int wmAreaSetWorldPos(City areaIdx, int x, int y)
{
    if (!cityIsValid(areaIdx)) {
        return -1;
    }

    if (x < 0 || x >= WM_TILE_WIDTH * wmNumHorizontalTiles) {
        return -1;
    }

    if (y < 0 || y >= WM_TILE_HEIGHT * (wmMaxTileNum / wmNumHorizontalTiles)) {
        return -1;
    }

    CityInfo* city = &(wmAreaInfoList[areaIdx]);
    city->x = x;
    city->y = y;

    return 0;
}

// Returns current town x/y.
//
// 0x4C47A4 wmGetPartyWorldPos
int wmGetPartyWorldPos(int* xPtr, int* yPtr)
{
    if (xPtr != nullptr) {
        *xPtr = wmGenData.worldPosX;
    }

    if (yPtr != nullptr) {
        *yPtr = wmGenData.worldPosY;
    }

    return 0;
}

// Returns current town.
//
// 0x4C47C0 wmGetPartyCurArea
int wmGetPartyCurArea(City* areaIdxPtr)
{
    if (areaIdxPtr != nullptr) {
        *areaIdxPtr = wmGenData.currentAreaId;
        return 0;
    }

    return -1;
}

bool wmStartWorldPosIsConfigured()
{
    int x;
    int y;
    return wmGetStartWorldMapConfigValue("worldmap_x", &x)
        || wmGetStartWorldMapConfigValue("worldmap_y", &y);
}

// 0x4C47D8 wmMarkAllSubTiles
static void wmMarkAllSubTiles(SubtileState state)
{
    for (int tileIndex = 0; tileIndex < wmMaxTileNum; tileIndex++) {
        TileInfo* tile = &(wmTileInfoList[tileIndex]);
        for (int column = 0; column < SUBTILE_GRID_HEIGHT; column++) {
            for (int row = 0; row < SUBTILE_GRID_WIDTH; row++) {
                SubtileInfo* subtile = &(tile->subtiles[column][row]);
                subtile->state = state;
            }
        }
    }
}

// 0x4C4850 wmTownMap
void wmTownMap()
{
    wmWorldMapFunc(1);
}

// 0x4C485C wmTownMapFunc
static int wmTownMapFunc(Map* mapIdxPtr)
{
    *mapIdxPtr = MAP_INVALID;

    if (wmTownMapInit() == -1) {
        wmTownMapExit();
        return -1;
    }

    if (wmGenData.currentAreaId == CITY_INVALID) {
        return -1;
    }

    CityInfo* city = &(wmAreaInfoList[wmGenData.currentAreaId]);

    for (;;) {
        int keyCode = inputGetInput();
        if (keyCode == KEY_CTRL_Q || keyCode == KEY_CTRL_X || keyCode == KEY_F10) {
            showQuitConfirmationDialog();
        }

        if (_game_user_wants_to_quit) {
            break;
        }

        if (keyCode != -1) {
            if (keyCode == KEY_ESCAPE) {
                break;
            }

            if (keyCode >= KEY_1 && keyCode < KEY_1 + city->entrancesLength) {
                EntranceInfo* entrance = &(city->entrances[keyCode - KEY_1]);

                // SFALL: Prevent using number keys to enter unvisited areas on
                // a town map.
                if (townMapHotkeysFix) {
                    if (entrance->state == 0 || entrance->x == -1 || entrance->y == -1) {
                        continue;
                    }
                }

                *mapIdxPtr = entrance->map;

                mapSetEnteringLocation(entrance->elevation, entrance->tile, entrance->rotation);

                break;
            }

            if (wmQuickDestinationRow(keyCode) != -1) {
                int quickDestinationIndex = wmGenData.tabsOffsetY / WM_TOWN_LIST_SLOT_HEIGHT
                    + wmQuickDestinationRow(keyCode);
                if (quickDestinationIndex < wmLabelCount) {
                    City areaIdx = static_cast<City>(wmLabelList[quickDestinationIndex]);
                    CityInfo* city = &(wmAreaInfoList[areaIdx]);
                    if (!wmAreaIsKnown(city->areaId)) {
                        break;
                    }

                    if (areaIdx != wmGenData.currentAreaId) {
                        int destX;
                        int destY;
                        wmAreaGetMarkWorldPos(city, &destX, &destY);
                        wmPartyInitWalking(destX, destY);

                        mousePressed = false;

                        break;
                    }
                }
            } else {
                if (keyCode == KEY_CTRL_ARROW_UP) {
                    wmInterfaceScrollTabsStart(-WM_TOWN_LIST_SLOT_HEIGHT);
                } else if (keyCode == KEY_CTRL_ARROW_DOWN) {
                    wmInterfaceScrollTabsStart(WM_TOWN_LIST_SLOT_HEIGHT);
                } else if (keyCode == 2069) {
                    if (wmTownMapRefresh() == -1) {
                        return -1;
                    }
                }

                if (keyCode == KEY_UPPERCASE_T || keyCode == KEY_LOWERCASE_T || keyCode == KEY_UPPERCASE_W || keyCode == KEY_LOWERCASE_W) {
                    keyCode = KEY_ESCAPE;
                }

                if (keyCode == KEY_ESCAPE) {
                    break;
                }
            }
        }

        renderFpsCounter();
        scheduler.finishUpdate();
    }

    if (wmTownMapExit() == -1) {
        return -1;
    }

    return 0;
}

// 0x4C4A6C wmTownMapInit
static int wmTownMapInit()
{
    wmTownMapCurArea = wmGenData.currentAreaId;

    CityInfo* city = &(wmAreaInfoList[wmGenData.currentAreaId]);

    if (!_townFrmImage.lock(FrmId(city->mapFid))) {
        return -1;
    }

    for (int index = 0; index < city->entrancesLength; index++) {
        wmTownMapButtonId[index] = -1;
    }

    for (int index = 0; index < city->entrancesLength; index++) {
        EntranceInfo* entrance = &(city->entrances[index]);
        if (entrance->state == 0) {
            continue;
        }

        if (entrance->x == -1 || entrance->y == -1) {
            continue;
        }

        wmTownMapButtonId[index] = buttonCreate(wmBkWin,
            worldmapLayout.townX(entrance->x),
            worldmapLayout.townY(entrance->y),
            wmGenData.hotspotNormalFrmImage.getWidth(),
            wmGenData.hotspotNormalFrmImage.getHeight(),
            -1,
            2069,
            -1,
            KEY_1 + index,
            wmGenData.hotspotNormalFrmImage.getData(),
            wmGenData.hotspotPressedFrmImage.getData(),
            nullptr,
            BUTTON_FLAG_TRANSPARENT);

        if (wmTownMapButtonId[index] == -1) {
            return -1;
        }
    }

    tickersRemove(wmMouseBkProc);

    if (wmTownMapRefresh() == -1) {
        return -1;
    }

    return 0;
}

// 0x4C4BD0 wmTownMapRefresh
static int wmTownMapRefresh()
{
    const int viewWidth = worldmapLayout.viewWidth();
    const int viewHeight = worldmapLayout.viewHeight();

    Buffer2D dest(wmBkWinBuf, worldmapLayout.width(), worldmapLayout.height());
    for (int y = WM_VIEW_Y; y < WM_VIEW_Y + viewHeight; y++) {
        memset(dest.data + y * dest.width + WM_VIEW_X, 0, viewWidth);
    }
    if (worldmapLayout.expanded && (_townFrmImage.getWidth() < WorldmapLayout::townWidth || _townFrmImage.getHeight() < WorldmapLayout::townHeight)) {
        blitBuffer2DScaled(_townFrmImage.getBuffer(), dest, WM_VIEW_X, WM_VIEW_Y, WorldmapLayout::scaledTownWidth, WorldmapLayout::scaledTownHeight);
    } else {
        blitBuffer2D(_townFrmImage.getBuffer(), 0, 0,
            std::min(_townFrmImage.getWidth(), viewWidth),
            std::min(_townFrmImage.getHeight(), viewHeight),
            dest, WM_VIEW_X, WM_VIEW_Y);
    }

    wmRefreshInterfaceOverlay(false);

    CityInfo* city = &(wmAreaInfoList[wmGenData.currentAreaId]);

    for (int index = 0; index < city->entrancesLength; index++) {
        EntranceInfo* entrance = &(city->entrances[index]);
        if (entrance->state == 0) {
            continue;
        }

        if (entrance->x == -1 || entrance->y == -1) {
            continue;
        }

        MessageListItem messageListItem;
        messageListItem.num = 200 + 10 * wmTownMapCurArea + index;
        if (messageListGetItem(&wmMsgFile, &messageListItem)) {
            if (messageListItem.text != nullptr) {
                int width = fontGetStringWidth(messageListItem.text);
                // CE: Slightly increase whitespace between marker and entrance name.
                windowDrawText(wmBkWin,
                    messageListItem.text,
                    width,
                    wmGenData.hotspotNormalFrmImage.getWidth() / 2 + worldmapLayout.townX(entrance->x) - width / 2,
                    wmGenData.hotspotNormalFrmImage.getHeight() + worldmapLayout.townY(entrance->y) + 4,
                    COLOR_GREEN | DRAW_TEXT_FLAG_NO_BG | DRAW_TEXT_FLAG_SHADOWED);
            }
        }
    }

    windowRefresh(wmBkWin);

    return 0;
}

// 0x4C4D00 wmTownMapExit
static int wmTownMapExit()
{
    _townFrmImage.unlock();

    if (wmTownMapCurArea != -1) {
        CityInfo* city = &(wmAreaInfoList[wmTownMapCurArea]);
        for (int index = 0; index < city->entrancesLength; index++) {
            if (wmTownMapButtonId[index] != -1) {
                buttonDestroy(wmTownMapButtonId[index]);
                wmTownMapButtonId[index] = -1;
            }
        }
    }

    if (wmInterfaceRefresh() == -1) {
        return -1;
    }

    tickersAdd(wmMouseBkProc);

    return 0;
}

// 0x4C4DA4 wmCarUseGas
int wmCarUseGas(int amount)
{
    if (gameGetGlobalVar(GVAR_NEW_RENO_SUPER_CAR) != 0) {
        amount -= amount * 90 / 100;
    }

    if (gameGetGlobalVar(GVAR_NEW_RENO_CAR_UPGRADE) != 0) {
        amount -= amount * 10 / 100;
    }

    if (gameGetGlobalVar(GVAR_CAR_UPGRADE_FUEL_CELL_REGULATOR) != 0) {
        amount /= 2;
    }

    wmGenData.carFuel -= amount;

    if (wmGenData.carFuel < 0) {
        wmGenData.carFuel = 0;
    }

    return 0;
}

// Returns amount of fuel that does not fit into tank.
//
// 0x4C4E34 wmCarFillGas
int wmCarFillGas(int amount)
{
    if ((amount + wmGenData.carFuel) <= CAR_FUEL_MAX) {
        wmGenData.carFuel += amount;
        return 0;
    }

    int remaining = CAR_FUEL_MAX - wmGenData.carFuel;

    wmGenData.carFuel = CAR_FUEL_MAX;

    return remaining;
}

// 0x4C4E74 wmCarGasAmount
int wmCarGasAmount()
{
    return wmGenData.carFuel;
}

static bool wmLockCarInterfaceArt(InterfaceFrameId artIndex, Art** artPtr, CacheEntry** handlePtr)
{
    if (artIndex < InterfaceFrameId::First || artIndex > InterfaceFrameId::Last) {
        return false;
    }

    CacheEntry* handle = INVALID_CACHE_ENTRY;
    Art* art = artLock(artIndex, &handle);
    if (art == nullptr) {
        return false;
    }

    int width = artGetWidth(art);
    int height = artGetHeight(art);
    if (width <= 0 || height <= 0 || worldmapLayout.carX() + width > worldmapLayout.width() || worldmapLayout.carY() + height > worldmapLayout.height()) {
        artUnlock(handle);
        return false;
    }

    *artPtr = art;
    *handlePtr = handle;

    return true;
}

void wmSetCarInterfaceArt(InterfaceFrameId artIndex)
{
    Art* art = nullptr;
    CacheEntry* handle = INVALID_CACHE_ENTRY;
    if (!wmLockCarInterfaceArt(artIndex, &art, &handle)) {
        artIndex = kDefaultCarInterfaceArtFrmId;

        if (!wmLockCarInterfaceArt(artIndex, &art, &handle)) {
            return;
        }
    }

    carInterfaceArtFrmId = artIndex;

    if (wmGenData.carImageFrm == nullptr) {
        artUnlock(handle);
        return;
    }

    artUnlock(wmGenData.carImageFrmHandle);
    wmGenData.carImageFrmHandle = handle;
    wmGenData.carImageFrm = art;
    wmGenData.carImageFrmWidth = artGetWidth(wmGenData.carImageFrm);
    wmGenData.carImageFrmHeight = artGetHeight(wmGenData.carImageFrm);

    int frameCount = artGetFrameCount(wmGenData.carImageFrm);
    if (frameCount <= 0 || wmGenData.carImageCurrentFrameIndex >= frameCount) {
        wmGenData.carImageCurrentFrameIndex = 0;
    }

    wmRefreshInterfaceOverlay(true);
}

// 0x4C4E7C wmCarIsOutOfGas
bool wmCarIsOutOfGas()
{
    return wmGenData.carFuel <= 0;
}

// 0x4C4E8C wmCarCurrentArea
int wmCarCurrentArea()
{
    return wmGenData.currentCarAreaId;
}

// 0x4C4E94 wmCarGiveToParty
int wmCarGiveToParty()
{
    MessageListItem messageListItem;
    memcpy(&messageListItem, &worldmapMessageListItem, sizeof(MessageListItem));

    if (wmGenData.carFuel <= 0) {
        // The car is out of power.
        char* msg = getmsg(&wmMsgFile, &messageListItem, 1502);
        displayMonitorAddMessage(msg);
        return -1;
    }

    wmGenData.isInCar = true;

    MapTransition transition;
    memset(&transition, 0, sizeof(transition));

    transition.map = MAP_TRANSITION;
    mapSetTransition(&transition);

    CityInfo* city = &(wmAreaInfoList[CITY_CAR_OUT_OF_GAS]);
    city->state = CITY_STATE_UNKNOWN;
    city->visitedState = VisitedState::Unknown;

    return 0;
}

// 0x4C4F28 wmSfxMaxCount
int wmSfxMaxCount()
{
    Map mapIdx = mapGetCurrentMap();
    if (!mapIsValid(mapIdx)) {
        return -1;
    }

    MapInfo* map = &(wmMapInfoList[mapIdx]);
    return map->ambientSoundEffectsLength;
}

// 0x4C4F5C wmSfxRollNextIdx
int wmSfxRollNextIdx()
{
    Map mapIdx = mapGetCurrentMap();
    if (!mapIsValid(mapIdx)) {
        return -1;
    }

    MapInfo* map = &(wmMapInfoList[mapIdx]);

    int totalChances = 0;
    for (int index = 0; index < map->ambientSoundEffectsLength; index++) {
        MapAmbientSoundEffectInfo* sfx = &(map->ambientSoundEffects[index]);
        totalChances += sfx->chance;
    }

    int chance = randomBetween(0, totalChances);
    for (int index = 0; index < map->ambientSoundEffectsLength; index++) {
        MapAmbientSoundEffectInfo* sfx = &(map->ambientSoundEffects[index]);
        if (chance >= sfx->chance) {
            chance -= sfx->chance;
            continue;
        }

        return index;
    }

    return -1;
}

// 0x4C5004 wmSfxIdxName
int wmSfxIdxName(int sfxIdx, char** namePtr)
{
    if (namePtr == nullptr) {
        return -1;
    }

    *namePtr = nullptr;

    Map mapIdx = mapGetCurrentMap();
    if (!mapIsValid(mapIdx)) {
        return -1;
    }

    MapInfo* map = &(wmMapInfoList[mapIdx]);
    if (sfxIdx < 0 || sfxIdx >= map->ambientSoundEffectsLength) {
        return -1;
    }

    MapAmbientSoundEffectInfo* ambientSoundEffectInfo = &(map->ambientSoundEffects[sfxIdx]);
    *namePtr = ambientSoundEffectInfo->name;

    // Remap bird sounds for night.
    int remapped = 0;
    if (strcmp(ambientSoundEffectInfo->name, "brdchir1") == 0) {
        remapped = 1;
    } else if (strcmp(ambientSoundEffectInfo->name, "brdchirp") == 0) {
        remapped = 2;
    }

    if (remapped != 0) {
        Daytime dayPart;

        int gameTimeHour = gameTimeGetHour();
        if (gameTimeHour <= 600 || gameTimeHour >= 1800) {
            dayPart = DAY_PART_NIGHT;
        } else if (gameTimeHour >= 1200) {
            dayPart = DAY_PART_AFTERNOON;
        } else {
            dayPart = DAY_PART_MORNING;
        }

        if (dayPart == DAY_PART_NIGHT) {
            *namePtr = wmRemapSfxList[remapped - 1];
        }
    }

    return 0;
}

// 0x4C50F4 wmRefreshInterfaceOverlay
static int wmRefreshInterfaceOverlay(bool shouldRefreshWindow)
{
    const int windowWidth = worldmapLayout.width();

    blitBufferToBufferTrans(_backgroundFrmImage.getData(),
        _backgroundFrmImage.getWidth(),
        _backgroundFrmImage.getHeight(),
        _backgroundFrmImage.getWidth(),
        wmBkWinBuf,
        windowWidth);

    wmRefreshTabs();

    // NOTE: Uninline.
    wmInterfaceDialSyncTime(false);

    wmRefreshInterfaceDial(false);

    if (wmGenData.isInCar) {
        unsigned char* data = artGetFrameData(wmGenData.carImageFrm, wmGenData.carImageCurrentFrameIndex);
        if (data == nullptr) {
            return -1;
        }

        blitBufferToBuffer(data,
            wmGenData.carImageFrmWidth,
            wmGenData.carImageFrmHeight,
            wmGenData.carImageFrmWidth,
            wmBkWinBuf + windowWidth * worldmapLayout.carY() + worldmapLayout.carX(),
            windowWidth);

        blitBufferToBufferTrans(wmGenData.carOverlayFrmImage.getData(),
            wmGenData.carOverlayFrmImage.getWidth(),
            wmGenData.carOverlayFrmImage.getHeight(),
            wmGenData.carOverlayFrmImage.getWidth(),
            wmBkWinBuf + windowWidth * worldmapLayout.carOverlayY() + worldmapLayout.carOverlayX(),
            windowWidth);

        wmInterfaceRefreshCarFuel();
    } else {
        blitBufferToBufferTrans(wmGenData.globeOverlayFrmImage.getData(),
            wmGenData.globeOverlayFrmImage.getWidth(),
            wmGenData.globeOverlayFrmImage.getHeight(),
            wmGenData.globeOverlayFrmImage.getWidth(),
            wmBkWinBuf + windowWidth * worldmapLayout.globeY() + worldmapLayout.globeX(),
            windowWidth);
    }

    wmInterfaceRefreshDate(false);

    if (shouldRefreshWindow) {
        windowRefresh(wmBkWin);
    }

    return 0;
}

// 0x4C5244 wmInterfaceRefreshCarFuel
static void wmInterfaceRefreshCarFuel()
{
    const int windowWidth = worldmapLayout.width();

    int ratio = (WM_WINDOW_CAR_FUEL_BAR_HEIGHT * wmGenData.carFuel) / CAR_FUEL_MAX;
    if ((ratio & 1) != 0) {
        ratio -= 1;
    }

    unsigned char* dest = wmBkWinBuf + windowWidth * worldmapLayout.fuelY() + worldmapLayout.fuelX();

    for (int index = WM_WINDOW_CAR_FUEL_BAR_HEIGHT; index > ratio; index--) {
        *dest = 14;
        dest += windowWidth;
    }

    while (ratio > 0) {
        *dest = 196;
        dest += windowWidth;

        *dest = 14;
        dest += windowWidth;

        ratio -= 2;
    }
}

// 0x4C52B0 wmRefreshTabs
static int wmRefreshTabs()
{
    Buffer2D dest(wmBkWinBuf, worldmapLayout.width(), worldmapLayout.height());
    ConstBuffer2D tabs = wmGenData.tabsBackgroundFrmImage.getBuffer();
    blitBuffer2DScaledTrans(tabs, 9, WM_TOWN_LIST_SLOT_HEIGHT + wmGenData.tabsOffsetY,
        WM_TOWN_LIST_WIDTH, worldmapLayout.listHeight(), dest,
        worldmapLayout.listX(), WM_TOWN_LIST_Y, WM_TOWN_LIST_WIDTH, worldmapLayout.listHeight());

    int firstLabel = wmGenData.tabsOffsetY / WM_TOWN_LIST_SLOT_HEIGHT;
    int offset = wmGenData.tabsOffsetY % WM_TOWN_LIST_SLOT_HEIGHT;
    int listBottom = WM_TOWN_LIST_Y + worldmapLayout.listHeight();
    for (int slot = 0; slot < worldmapLayout.visibleSlots() && firstLabel + slot < wmLabelCount; slot++) {
        CityInfo* city = &wmAreaInfoList[wmLabelList[firstLabel + slot]];
        const FrmId labelId(city->labelFid);
        if (!labelId.valid()) {
            continue;
        }
        FrmImage label;
        if (!label.lock(labelId)) {
            return -1;
        }
        int y = 138 + slot * WM_TOWN_LIST_SLOT_HEIGHT - offset;
        int top = std::max(y, WM_TOWN_LIST_Y);
        int bottom = std::min(y + label.getHeight(), listBottom);
        if (bottom > top) {
            blitBuffer2D(label.getBuffer(), 0, top - y, label.getWidth(), bottom - top,
                dest, worldmapLayout.rightX(530), top);
        }
    }

    // The expanded frame already includes its border; WMTBEDGE is only 178px tall.
    if (!worldmapLayout.expanded) {
        ConstBuffer2D border = wmGenData.tabsBorderFrmImage.getBuffer();
        blitBuffer2DScaledTrans(border, dest, worldmapLayout.listX(), WM_TOWN_LIST_Y, border.width, border.height);
    }
    return 0;
}

// Creates array of cities available as quick destinations.
//
// 0x4C55D4 wmMakeTabsLabelList
static int wmMakeTabsLabelList(int** quickDestinationsPtr, int* quickDestinationsLengthPtr)
{
    int* quickDestinations = *quickDestinationsPtr;

    // NOTE: Uninline.
    wmFreeTabsLabelList(quickDestinationsPtr, quickDestinationsLengthPtr);

    int capacity = 10;

    quickDestinations = (int*)internal_malloc(sizeof(*quickDestinations) * capacity);
    *quickDestinationsPtr = quickDestinations;

    if (quickDestinations == nullptr) {
        return -1;
    }

    int quickDestinationsLength = *quickDestinationsLengthPtr;
    for (City index = CITY_FIRST; index < wmMaxAreaNum; index++) {
        if (wmAreaIsKnown(index) && wmAreaInfoList[index].labelFid != -1) {
            quickDestinationsLength++;
            *quickDestinationsLengthPtr = quickDestinationsLength;

            if (capacity <= quickDestinationsLength) {
                capacity += 10;

                quickDestinations = (int*)internal_realloc(quickDestinations, sizeof(*quickDestinations) * capacity);
                if (quickDestinations == nullptr) {
                    return -1;
                }

                *quickDestinationsPtr = quickDestinations;
            }

            quickDestinations[quickDestinationsLength - 1] = index;
        }
    }

    qsort(quickDestinations, quickDestinationsLength, sizeof(*quickDestinations), wmTabsCompareNames);

    return 0;
}

// 0x4C56C8 wmTabsCompareNames
static int wmTabsCompareNames(const void* a1, const void* a2)
{
    int index1 = *(int*)a1;
    int index2 = *(int*)a2;

    CityInfo* city1 = &(wmAreaInfoList[index1]);
    CityInfo* city2 = &(wmAreaInfoList[index2]);

    return compat_stricmp(city1->name, city2->name);
}

// NOTE: Inlined.
//
// 0x4C5710 wmFreeTabsLabelList
static int wmFreeTabsLabelList(int** quickDestinationsListPtr, int* quickDestinationsLengthPtr)
{
    if (*quickDestinationsListPtr != nullptr) {
        internal_free(*quickDestinationsListPtr);
        *quickDestinationsListPtr = nullptr;
    }

    *quickDestinationsLengthPtr = 0;

    return 0;
}

// 0x4C5734 wmRefreshInterfaceDial
static void wmRefreshInterfaceDial(bool shouldRefreshWindow)
{
    unsigned char* data = artGetFrameData(wmGenData.dialFrm, wmGenData.dialFrmCurrentFrameIndex);
    blitBufferToBufferTrans(data,
        wmGenData.dialFrmWidth,
        wmGenData.dialFrmHeight,
        wmGenData.dialFrmWidth,
        wmBkWinBuf + worldmapLayout.width() * WM_WINDOW_DIAL_Y + worldmapLayout.dialX(),
        worldmapLayout.width());

    if (shouldRefreshWindow) {
        Rect rect;
        rect.left = worldmapLayout.dialX();
        rect.top = WM_WINDOW_DIAL_Y - 1;
        rect.right = rect.left + wmGenData.dialFrmWidth;
        rect.bottom = rect.top + wmGenData.dialFrmHeight;
        windowRefreshRect(wmBkWin, &rect);
    }
}

// NOTE: Inlined.
//
// 0x4C57BC wmInterfaceDialSyncTime
static void wmInterfaceDialSyncTime(bool shouldRefreshWindow)
{
    int gameHour;
    int frame;

    gameHour = gameTimeGetHour();
    frame = (gameHour / 100 + 12) % artGetFrameCount(wmGenData.dialFrm);
    if (frame != wmGenData.dialFrmCurrentFrameIndex) {
        wmGenData.dialFrmCurrentFrameIndex = frame;
        wmRefreshInterfaceDial(shouldRefreshWindow);
    }
}

static void wmRunLocalMapEnterHook(Map* mapIdxPtr)
{
    Map originalMap = *mapIdxPtr;
    scriptHooks_Encounter(EncounterHookEventType::LocalMapEnter, mapIdxPtr, false, -1, -1);
    if (*mapIdxPtr != originalMap) {
        mapSetEnteringLocation(ELEVATION_INVALID, -1, ROTATION_INVALID);
    }
}

// 0x4C5804 wmAreaFindFirstValidMap
static int wmAreaFindFirstValidMap(Map* mapIdxPtr, MapElevation* elevationPtr, int* tilePtr, Rotation* rotationPtr)
{
    *mapIdxPtr = MAP_INVALID;
    *elevationPtr = ELEVATION_INVALID;
    *tilePtr = -1;
    *rotationPtr = ROTATION_INVALID;

    if (wmGenData.currentAreaId == CITY_INVALID) {
        return -1;
    }

    CityInfo* city = &(wmAreaInfoList[wmGenData.currentAreaId]);
    if (city->entrancesLength == 0) {
        return -1;
    }

    EntranceInfo* entrance = nullptr;
    for (int index = 0; index < city->entrancesLength; index++) {
        if (city->entrances[index].state != 0) {
            entrance = &(city->entrances[index]);
            break;
        }
    }

    if (entrance == nullptr) {
        entrance = &(city->entrances[0]);
        entrance->state = 1;
    }

    *mapIdxPtr = entrance->map;

    // CE: An entrance without a tile enters at the map's own start, as the
    // original did (it only took the map here). Golgotha and the whale
    // encounter in city.txt have elevation 0 with tile -1, and the map
    // failed to load with it (an empty map).
    if (entrance->tile != -1) {
        *elevationPtr = entrance->elevation;
        *tilePtr = entrance->tile;
        *rotationPtr = entrance->rotation;
    }

    return 0;
}

// 0x4C58C0 wmMapMusicStart
int wmMapMusicStart()
{
    do {
        Map mapIdx = mapGetCurrentMap();
        if (!mapIsValid(mapIdx)) {
            break;
        }

        MapInfo* map = &(wmMapInfoList[mapIdx]);
        if (strlen(map->music) == 0) {
            break;
        }

        if (_gsound_background_play_level_music(map->music, GameSoundReadLimitMode::LimitAfter) == -1) {
            break;
        }

        return 0;
    } while (0);

    debugPrint("\nWorldMap Error: Couldn't start map Music!");

    return -1;
}

// 0x4C5928 wmSetMapMusic
int wmSetMapMusic(Map mapIdx, const char* name)
{
    if (!mapIsValid(mapIdx)) {
        return -1;
    }

    if (name == nullptr) {
        return -1;
    }

    debugPrint("\nwmSetMapMusic: %d, %s", mapIdx, name);

    MapInfo* map = &(wmMapInfoList[mapIdx]);

    strncpy(map->music, name, 40);
    map->music[39] = '\0';

    if (mapGetCurrentMap() == mapIdx) {
        backgroundSoundDelete();
        wmMapMusicStart();
    }

    return 0;
}

// 0x4C59A4 wmMatchAreaContainingMapIdx
int wmMatchAreaContainingMapIdx(Map mapIdx, City* areaIdxPtr)
{
    *areaIdxPtr = CITY_FIRST;

    for (City areaIdx = CITY_FIRST; areaIdx < wmMaxAreaNum; areaIdx++) {
        CityInfo* cityInfo = &(wmAreaInfoList[areaIdx]);
        for (int entranceIdx = 0; entranceIdx < cityInfo->entrancesLength; entranceIdx++) {
            EntranceInfo* entranceInfo = &(cityInfo->entrances[entranceIdx]);
            if (entranceInfo->map == mapIdx) {
                *areaIdxPtr = areaIdx;
                return 0;
            }
        }
    }

    return -1;
}

// 0x4C5A1C wmTeleportToArea
int wmTeleportToArea(City areaIdx)
{
    if (!cityIsValid(areaIdx)) {
        return -1;
    }

    if (wmGenData.currentAreaId != areaIdx) {
        CityInfo* city = &(wmAreaInfoList[areaIdx]);
        wmAreaGetMarkWorldPos(city, &wmGenData.worldPosX, &wmGenData.worldPosY);
    }

    wmGenData.currentAreaId = areaIdx;
    wmGenData.walkDestinationX = 0;
    wmGenData.walkDestinationY = 0;
    wmGenData.isWalking = false;

    return 0;
}

void wmBlinkRndEncounterIcon(bool special)
{
    wmGenData.encounterIconIsVisible = true;

    // CE: Original code cycles circled bright and non-circled dark icons.
    int dark;
    int bright;
    if (special) {
        dark = WORLD_MAP_ENCOUNTER_FRM_SPECIAL_DARK;
        bright = WORLD_MAP_ENCOUNTER_FRM_SPECIAL_BRIGHT;
    } else {
        dark = WORLD_MAP_ENCOUNTER_FRM_RANDOM_DARK;
        bright = WORLD_MAP_ENCOUNTER_FRM_RANDOM_BRIGHT;
    }

    for (int index = 0; index < 7; index++) {
        wmGenData.encounterCursorId = index % 2 == 0 ? dark : bright;

        if (wmInterfaceRefresh() == -1) {
            return;
        }

        scheduler.presentNow();
        inputBlockForTocks(200);
    }

    wmGenData.encounterIconIsVisible = false;
}

void wmSetPartyWorldPos(int x, int y)
{
    wmGenData.worldPosX = x;
    wmGenData.worldPosY = y;
}

void wmSetPartyCurArea(City areaIdx)
{
    wmGenData.currentAreaId = cityIsValid(areaIdx) ? areaIdx : CITY_INVALID;
}

void wmClearPartyWalking()
{
    wmGenData.walkDestinationX = 0;
    wmGenData.walkDestinationY = 0;
    wmGenData.isWalking = false;
}

void wmCarSetCurrentArea(City area)
{
    wmGenData.currentCarAreaId = area;
}

void wmForceEncounter(Map map, EncounterFlag flags)
{
    if ((wmForceEncounterFlags & ENCOUNTER_FLAG_LOCK2) != ENCOUNTER_FLAG_NONE) {
        return;
    }

    wmForceEncounterMapId = map;
    wmForceEncounterFlags = flags;

    // I don't quite understand the reason why locking needs one more flag.
    if ((wmForceEncounterFlags & ENCOUNTER_FLAG_LOCK) != ENCOUNTER_FLAG_NONE) {
        wmForceEncounterFlags |= ENCOUNTER_FLAG_LOCK2;
    } else {
        wmForceEncounterFlags &= ~ENCOUNTER_FLAG_LOCK2;
    }
}

} // namespace fallout
