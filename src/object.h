#ifndef OBJECT_H
#define OBJECT_H

#include "art.h"
#include "color.h"
#include "db.h"
#include "geometry.h"
#include "inventory.h"
#include "map_defs.h"
#include "obj_types.h"

namespace fallout {

typedef struct ObjectWithFlags {
    ObjectFlags flags;
    Object* object;
} ObjectWithFlags;

extern Color* _wallBlendTable;
extern Object* _moveBlockObj;

extern Color _commonGrayTable[COLOR_COUNT];
extern Object* gEgg;
extern Object* gDude;

int objectsInit(unsigned char* buf, int width, int height, int pitch);
void objectsReset();
void objectsExit();
int objectRead(Object* obj, File* stream);
bool objectIsSavable(Object* obj);
int objectLoadAll(File* stream);
int objectSaveAll(File* stream);
void _obj_render_pre_roof(Rect* rect, MapElevation elevation);
void _obj_render_post_roof(Rect* rect, MapElevation elevation);
int objectCreateWithFrmIdProtoId(Object** objectPtr, const FrmId& frmId, const ProtoId& protoId);
int objectCreateWithProtoId(Object** objectPtr, const ProtoId& protoId);
int _obj_copy(Object** a1, Object* a2);
int _obj_connect(Object* obj, int tile_index, MapElevation elev, Rect* rect);
int _obj_disconnect(Object* obj, Rect* rect);
int _obj_offset(Object* obj, int x, int y, Rect* rect);
int _obj_move(Object* a1, int a2, int a3, MapElevation elevation, Rect* a5);
int objectSetLocation(Object* obj, int tile, MapElevation elevation, Rect* rect);
int _obj_reset_roof();
int objectSetFrmId(Object* obj, const FrmId& frmId, Rect* rect);
int objectSetFrame(Object* obj, int frame, Rect* rect);
int objectSetNextFrame(Object* obj, Rect* rect);
int objectSetPrevFrame(Object* obj, Rect* rect);
int objectSetRotation(Object* obj, Rotation rotation, Rect* rect);
int objectRotateClockwise(Object* obj, Rect* rect);
int objectRotateCounterClockwise(Object* obj, Rect* rect);
void _obj_rebuild_all_light();
int objectSetLight(Object* obj, int lightDistance, int lightIntensity, Rect* rect);
int objectGetLightIntensity(Object* obj);
int _obj_turn_on_light(Object* obj, Rect* rect);
int _obj_turn_off_light(Object* obj, Rect* rect);
int objectShow(Object* obj, Rect* rect);
int objectHide(Object* obj, Rect* rect);
int objectEnableOutline(Object* obj, Rect* rect);
int objectDisableOutline(Object* obj, Rect* rect);
int _obj_toggle_flat(Object* obj, Rect* rect);
int objectDestroy(Object* object, Rect* rect);
int _obj_inven_free(Inventory* inventory);
bool _obj_action_can_use(Object* obj);
bool _obj_action_can_talk_to(Object* obj);
bool _obj_portal_is_walk_thru(Object* obj);
Object* objectFindById(int a1);
Object* objectGetOwner(Object* obj);
void _obj_remove_all();
Object* objectFindFirst();
Object* objectFindNext();
Object* objectFindFirstAtElevation(MapElevation elevation);
Object* objectFindNextAtElevation();
Object* objectFindFirstAtLocation(MapElevation elevation, int tile);
Object* objectFindNextAtLocation();
void objectGetRect(Object* obj, Rect* rect);
bool _obj_occupied(int tile_num, MapElevation elev);
Object* _obj_blocking_at(Object* excludeObj, int tile_num, MapElevation elev);
Object* _obj_shoot_blocking_at(Object* excludeObj, int tile, MapElevation elev);
Object* _obj_ai_blocking_at(Object* excludeObj, int tile, MapElevation elevation);
int _obj_scroll_blocking_at(int tile_num, MapElevation elev);
Object* _obj_sight_blocking_at(Object* excludeObj, int tile_num, MapElevation elev);
Object* objectShootBlockingAtHooked(Object* excludeObj, int tile, MapElevation elev);
Object* objectAiBlockingAtHooked(Object* excludeObj, int tile, MapElevation elevation);
Object* objectSightBlockingAtHooked(Object* excludeObj, int tile, MapElevation elevation);
int objectGetDistanceBetween(Object* object1, Object* object2);
int objectGetDistanceBetweenTiles(Object* object1, int tile1, Object* object2, int tile2);
bool objectWithinWalkDistance(Object* critter, Object* target);
int objectListCreate(int tile, MapElevation elevation, ObjectType objectType, Object*** objectsPtr);
void objectListFree(Object** objects);
void _translucent_trans_buf_to_buf(unsigned char* src, int srcWidth, int srcHeight, int srcPitch, unsigned char* dest, int destX, int destY, int destPitch, Color* blendTable, Color* colorTable);
void _dark_trans_buf_to_buf(unsigned char* src, int srcWidth, int srcHeight, int srcPitch, unsigned char* dest, int destX, int destY, int destPitch, int light);
void _dark_translucent_trans_buf_to_buf(unsigned char* src, int srcWidth, int srcHeight, int srcPitch, unsigned char* dest, int destX, int destY, int destPitch, int light, Color* blendTable, Color* colorTable);
void _intensity_mask_buf_to_buf(unsigned char* src, int srcWidth, int srcHeight, int srcPitch, unsigned char* dest, int destPitch, unsigned char* mask, int maskPitch, int light);
int objectSetOutline(Object* obj, OutlineType outlineType, Rect* rect);
int objectClearOutline(Object* obj, Rect* rect);
ObjectFlags _obj_intersects_with(Object* object, int x, int y);
int _obj_create_intersect_list(int x, int y, MapElevation elevation, ObjectType objectType, ObjectWithFlags** entriesPtr);
void _obj_delete_intersect_list(ObjectWithFlags** a1);
void obj_set_seen(int tile);
void _obj_clear_seen();
void _obj_process_seen();
char* objectGetName(Object* obj);
char* objectGetDescription(Object* obj);
void _obj_preload_art_cache(MapHeaderFlags flags);
int _obj_save_dude(File* stream);
int _obj_load_dude(File* stream);
void _obj_fix_violence_settings(int* frmId);

Object* objectTypedFindById(int id, ObjectType type);
bool isExitGridAt(int tile, MapElevation elevation);

inline bool objectHasOutline(Object* obj)
{
    return obj != nullptr && (obj->outline & OUTLINE_TYPE_MAX) != OUTLINE_TYPE_NONE;
}

inline bool objectHasVisibleOutline(Object* obj)
{
    return objectHasOutline(obj) && (obj->outline & OUTLINE_DISABLED) == OUTLINE_TYPE_NONE;
}

// RAII wrapper for Object*.
class UniqueObject {
public:
    UniqueObject() = default;
    explicit UniqueObject(Object* ptr);
    ~UniqueObject();
    UniqueObject(const UniqueObject&) = delete;
    UniqueObject& operator=(const UniqueObject&) = delete;
    UniqueObject(UniqueObject&& other) noexcept;
    UniqueObject& operator=(UniqueObject&& other) noexcept;
    Object* get() const { return _ptr; }
    Object* operator->() const { return _ptr; }
    Object& operator*() const { return *_ptr; }
    Object* release();
    void reset(Object* p = nullptr);

private:
    Object* _ptr = nullptr;
};

int objectCreateWithFrmIdProtoId(UniqueObject& obj, const FrmId& frmId, const ProtoId& protoId);

} // namespace fallout

#endif /* OBJECT_H */
