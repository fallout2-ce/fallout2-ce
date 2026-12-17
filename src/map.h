#ifndef MAP_H
#define MAP_H

#include "combat_defs.h"
#include "db.h"
#include "geometry.h"
#include "interpreter.h"
#include "map_defs.h"
#include "message.h"
#include "platform_compat.h"
#include "worldmap.h"

namespace fallout {

#define ORIGINAL_ISO_WINDOW_WIDTH 640
#define ORIGINAL_ISO_WINDOW_HEIGHT 380

// TODO: Probably not needed -> replace with array?
struct TileData {
    int tileFid[SQUARE_GRID_SIZE]; // contains two shortened 16 bit fids within (12 bit FrameId + 4 bit flags), lower half is floor tile fid and upper half is roof tile fid
};

typedef struct MapHeader {
    // map_ver
    int version;

    // map_name
    char name[16];

    // map_ent_tile
    int enteringTile;

    // map_ent_elev
    MapElevation enteringElevation;

    // map_ent_rot
    Rotation enteringRotation;

    // map_num_loc_vars
    int localVariablesCount;

    // 0map_script_idx
    int scriptIndex;

    // map_flags
    MapHeaderFlags flags;

    // map_darkness
    int darkness;

    // map_num_glob_vars
    int globalVariablesCount;

    // map_number
    Map index;

    // Time in game ticks when PC last visited this map.
    unsigned int lastVisitTime;
    int field_3C[44];
} MapHeader;

typedef struct MapTransition {
    Map map;
    MapElevation elevation;
    int tile;
    Rotation rotation;
} MapTransition;

typedef void IsoWindowRefreshProc(Rect* rect);

extern int gMapSid;
extern int* gMapLocalVars;
extern int* gMapGlobalVars;
extern int gMapLocalVarsLength;
extern int gMapGlobalVarsLength;
extern MapElevation gElevation;

extern MessageList gMapMessageList;
extern MapHeader gMapHeader;
extern TileData* _square[ELEVATION_COUNT];
extern int gIsoWindow;

int isoInit();
void isoReset();
void isoExit();
void mapInit();
void mapExit();
void isoEnable();
bool isoDisable();
bool isoIsDisabled();
int mapSetElevation(MapElevation elevation);
int mapSetGlobalVar(int var, ProgramValue& value);
int mapGetGlobalVar(int var, ProgramValue& value);
int mapSetLocalVar(int var, ProgramValue& value);
int mapGetLocalVar(int var, ProgramValue& value);
int mapAllocLocalVars(int numNewVars);
void mapSetStart(int tile, MapElevation elevation, Rotation rotation);
char* mapGetName(Map map_num, MapElevation elev);
bool mapAreSameArea(Map map_num1, Map map_num2);
int _get_map_idx_same(Map map_num1, Map map_num2);
char* mapGetCityName(Map map_num);
char* mapDescriptionById(Map map_index);
Map mapGetCurrentMap();
int mapScroll(int dx, int dy);
int mapSetEnteringLocation(MapElevation elevation, int tile, Rotation rotation);
void mapGetEnteringLocation(MapElevation* elevation, int* tile, Rotation* rotation);
void mapNewMap();
int mapLoadByName(char* fileName);
int mapLoadById(Map map_index);
const char* mapBuildPath(const char* name);
// Resolves a VFS-relative data path (e.g. "MAPS\\ARROYO.MAP") to a writable path, creating its directory.
// Save root is the validated mapper dev_path when set, otherwise the master patches path.
const char* mapBuildDataSavePath(const char* relativePath);
// Convenience wrapper around mapBuildDataSavePath for files under MAPS\, mirroring
// mapBuildPath semantics: name is the bare filename, e.g. "ARROYO.MAP".
const char* mapBuildSavePath(const char* name);
int mapLoadSaved(char* fileName);
int mapGetLoadedAreaId();
int mapSetTransition(MapTransition* transition);
int mapHandleTransition();
int _map_save_in_game(bool isLeavingMap);
bool mapExitScriptsRunning();
int _map_save(bool isInGame = false);

} // namespace fallout

#endif /* MAP_H */
