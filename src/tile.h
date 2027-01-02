#ifndef TILE_H
#define TILE_H

#include "enums.h"
#include "geometry.h"
#include "map.h"
#include "obj_types.h"

namespace fallout {

#define TILE_SET_CENTER_REFRESH_WINDOW 0x01
#define TILE_SET_CENTER_FLAG_IGNORE_SCROLL_RESTRICTIONS 0x02
// CE: Glide to the new center instead of snapping (map scrolling only).
#define TILE_SET_CENTER_FLAG_SMOOTH 0x04

#define TILE_MAX_DISTANCE 9999

typedef void(TileWindowRefreshProc)(Rect* rect);
typedef void(TileWindowRefreshElevationProc)(Rect* rect, MapElevation elevation);

// Optional overlay drawn over the mapper iso view each refresh (e.g. the edge editor).
// clip is the region being refreshed. Set to nullptr to disable.
typedef void(TileMapperOverlayProc)(unsigned char* buffer, int pitch, MapElevation elevation, const Rect* clip);
void tileSetMapperOverlayProc(TileMapperOverlayProc* proc);
void tileMapperOverlayRender(unsigned char* buffer, int pitch, MapElevation elevation, const Rect* clip);

extern const int _off_tile[ROTATION_COUNT];
extern const int dword_51D984[ROTATION_COUNT];
extern int gHexGridSize;
extern int gCenterTile;

extern bool gTileBorderInitialized;
extern int gTileBorderMinX;
extern int gTileBorderMinY;
extern int gTileBorderMaxX;
extern int gTileBorderMaxY;

int tileInit(TileData** squareGrid, int squareGridWidth, int squareGridHeight, int hexGridWidth, int hexGridHeight, unsigned char* buf, int windowWidth, int windowHeight, int windowPitch, TileWindowRefreshProc* windowRefreshProc);
void _tile_reset_();
void tileReset();
void tileExit();
void tileDisable();
void tileEnable();
void tileWindowRefreshRect(Rect* rect, MapElevation elevation);
void tileWindowRefresh();
int tileSetCenter(int tile, int flags);
void tile_toggle_roof(bool refresh);
int tileRoofIsVisible();
int tileToScreenXY(int tile, int* x, int* y);
int tileFromScreenXY(int x, int y, bool ignoreBounds = false);
void tileHexFromScreenXY(int screenX, int screenY, int* column, int* row);
void tileHexToScreenXY(int column, int row, int* screenX, int* screenY);
int squareTileFromTile(int tile);
int tileDistanceBetween(int tile1, int tile2);
bool tileIsInFrontOf(int tile1, int tile2);
bool tileIsToRightOf(int tile1, int tile2);
int tileGetTileInDirection(int tile, Rotation rotation, int distance);
Rotation tileGetRotationTo(int tile1, int tile2);
int _tile_num_beyond(int from, int to, int distance);
bool tileIsEdge(int tile);
void tileScrollBlockingEnable();
void tileScrollBlockingDisable();
bool tileScrollBlockingIsEnabled();
void tileScrollLimitingEnable();
void tileScrollLimitingDisable();
bool tileScrollLimitingIsEnabled();
int squareTileToScreenXY(int squareTile, int* coordX, int* coordY, MapElevation elevation);
int squareTileToRoofScreenXY(int squareTile, int* screenX, int* screenY, MapElevation elevation);
int squareTileFromScreenXY(int screenX, int screenY, MapElevation elevation);
void squareTileScreenToCoord(int screenX, int screenY, MapElevation elevation, int* coordX, int* coordY);
void squareTileScreenToCoordRoof(int screenX, int screenY, MapElevation elevation, int* coordX, int* coordY);
void tileRenderRoofsInRect(Rect* rect, MapElevation elevation);
void tile_fill_roof(int x, int y, MapElevation elevation, bool on);
void tileRenderFloorsInRect(Rect* rect, MapElevation elevation);
void tileRenderEdgeBlackSquares(Rect* rect, MapElevation elevation, bool drawOnTop);
bool _square_roof_intersect(int x, int y, MapElevation elevation);
void _grid_render(Rect* rect, MapElevation elevation);
int _tile_scroll_to(int tile, int flags);
bool tileSmoothScrollIsEnabled();
bool tileSmoothScrollCanStep(int dx, int dy);
void tileSmoothScrollGetOffset(int* x, int* y);

static bool tileIsValid(int tile)
{
    return tile >= 0 && tile < gHexGridSize;
}

// used to decide whether to clear (blacken) a rect.
bool checkRectNeedsClear(const Rect* rect, bool hasVisArea, const Rect* visArea);

} // namespace fallout

#endif /* TILE_H */
