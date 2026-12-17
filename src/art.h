#ifndef ART_H
#define ART_H

#include <cassert>
#include <cstddef>
#include <cstring>
#include <memory>
#include <type_traits>

#include "animation_defs.h"
#include "art_defs.h"
#include "cache.h"
#include "draw.h"
#include "memory.h"
#include "obj_types.h"
#include "platform_compat.h"
#include "proto_types.h"

namespace fallout {

typedef struct Art {
    int version;
    short framesPerSecond;
    short actionFrame;
    short frameCount;
    short xOffsets[ROTATION_COUNT];
    short yOffsets[ROTATION_COUNT];
    int dataOffsets[ROTATION_COUNT];
    int padding[ROTATION_COUNT];
    int dataSize;
} Art;

typedef struct ArtFrame {
    short width;
    short height;
    int size;
    short x;
    short y;
} ArtFrame;

extern CritterFrameId _art_vault_guy_num;
extern CritterFrameId _art_vault_person_nums[DUDE_NATIVE_LOOK_COUNT][GENDER_COUNT];

extern Cache gArtCache;

#define ART_NAME_SIZE (13)

class NamedCacheEntry;
std::shared_ptr<NamedCacheEntry> artLockNamedFrameData(const char* path);

template <typename T>
struct MapFrameIdToObjectType;

template <>
struct MapFrameIdToObjectType<SceneryFrameId> {
    static constexpr ObjectType value = OBJ_TYPE_SCENERY;
};
template <>
struct MapFrameIdToObjectType<WallFrameId> {
    static constexpr ObjectType value = OBJ_TYPE_WALL;
};
template <>
struct MapFrameIdToObjectType<ItemFrameId> {
    static constexpr ObjectType value = OBJ_TYPE_ITEM;
};
template <>
struct MapFrameIdToObjectType<TileFrameId> {
    static constexpr ObjectType value = OBJ_TYPE_TILE;
};
template <>
struct MapFrameIdToObjectType<SkillDexFrameId> {
    static constexpr ObjectType value = OBJ_TYPE_SKILLDEX;
};
template <>
struct MapFrameIdToObjectType<InterfaceFrameId> {
    static constexpr ObjectType value = OBJ_TYPE_INTERFACE;
};
template <>
struct MapFrameIdToObjectType<BackgroundFrameId> {
    static constexpr ObjectType value = OBJ_TYPE_BACKGROUND;
};
template <>
struct MapFrameIdToObjectType<MiscFrameId> {
    static constexpr ObjectType value = OBJ_TYPE_MISC;
};
template <>
struct MapFrameIdToObjectType<HeadFrameId> {
    static constexpr ObjectType value = OBJ_TYPE_HEAD;
};
template <>
struct MapFrameIdToObjectType<CritterFrameId> {
    static constexpr ObjectType value = OBJ_TYPE_CRITTER;
};

class FrmId {
public:
    static constexpr int kEmptyFid = -1;
    static constexpr short kInvalidFrameId = -1;
    static constexpr short kMinFrameId = 0;
    static constexpr short kMaxFrameId = 4095;

    constexpr FrmId()
        : FrmId(
              OBJ_TYPE_INVALID,
              kEmptyFid,
              kInvalidFrameId,
              nullptr)
    {
    }

    static const FrmId& Empty()
    {
        static const FrmId emptyInstance {};
        return emptyInstance;
    }

    constexpr explicit FrmId(int fid)
        : FrmId(
              fid == kEmptyFid ? OBJ_TYPE_INVALID : objectTypeFromFid(fid),
              fid,
              fid,
              nullptr)
    {
    }

    constexpr FrmId(Proto* proto)
        : FrmId(proto == nullptr ? kEmptyFid : proto->fid)
    {
    }

    constexpr FrmId(Object* object)
        : FrmId(object == nullptr ? kEmptyFid : object->fid)
    {
    }

    constexpr FrmId(MiscFrameId misc, AnimationType animType = ANIM_STAND)
        : FrmId(
              OBJ_TYPE_MISC,
              buildFid(OBJ_TYPE_MISC, static_cast<int>(misc), animType),
              static_cast<int>(misc),
              nullptr)
    {
    }

    template <typename TFrameId,
        typename = std::void_t<
            decltype(MapFrameIdToObjectType<TFrameId>::value)>>
    constexpr FrmId(TFrameId frameId)
        : FrmId(
              MapFrameIdToObjectType<TFrameId>::value,
              buildFid(MapFrameIdToObjectType<TFrameId>::value, static_cast<int>(frameId)),
              static_cast<int>(frameId),
              nullptr)
    {
        static_assert(
            MapFrameIdToObjectType<TFrameId>::value != OBJ_TYPE_CRITTER,
            "FrmId(CritterFrameId) is not supported, use other overload!");
    }

    // cannot be made constexpr as internally calls FrmId::exist and that checks file system
    FrmId(CritterFrameId critter, AnimationType animType = ANIM_STAND, WeaponAnimation weaponAnimation = WeaponAnimation::None, Rotation rotation = ROTATION_NE);
    explicit FrmId(ObjectType objectType, int frmId, AnimationType animType = ANIM_STAND, WeaponAnimation weaponAnimation = WeaponAnimation::None, Rotation rotation = ROTATION_NE);

    explicit FrmId(Object* object, WeaponAnimation weaponAnimation, Rotation rotation);
    explicit FrmId(Object* object, AnimationType animType, WeaponAnimation weaponAnimation, Rotation rotation);
    explicit FrmId(Object* object, AnimationType animType, WeaponAnimation weaponAnimation);
    explicit FrmId(Object* object, AnimationType animType, Rotation rotation);
    explicit FrmId(Object* object, AnimationType animType);

    constexpr FrmId(HeadFrameId head, HeadAnimation headAnimation = HeadAnimation::VeryGoodReaction, HeadFidgetAnimation fidgetAnimation = HeadFidgetAnimation::None)
        : FrmId(
              OBJ_TYPE_HEAD,
              buildFid(OBJ_TYPE_HEAD, static_cast<int>(head), static_cast<unsigned char>(headAnimation), static_cast<unsigned char>(fidgetAnimation)),
              static_cast<int>(head),
              nullptr)
    {
    }

    constexpr FrmId(ObjectType objType, const char* path)
        : FrmId(
              objType,
              kEmptyFid,
              kInvalidFrameId,
              path)
    {
        assert(objectTypeIsValid(objType));
    }

    constexpr bool hasFid() const { return _fid > kEmptyFid; }
    constexpr bool hasObjectType() const { return objectTypeIsValid(_objectType); }
    constexpr bool hasWeaponAnimation() const { return hasFid() && weaponAnimationIsValid(weaponAnimationFromFid(_fid)); }
    constexpr bool hasRotation() const { return hasFid() && rotationIsValid(rotationFromFid(_fid)); }
    constexpr bool hasAnimationType() const { return hasFid() && animationTypeIsValid(animationTypeFromFid(_fid)); }

    bool valid() const { return !empty() && hasObjectType() && ((_frameId >= kMinFrameId && _frameId <= kMaxFrameId) || _path != nullptr); }

    bool exist() const { return hasFid() && valid() && exist(_fid, _builtPath); }

    constexpr int fid() const { return _fid; }
    const char* filePath() const { return _path != nullptr ? _path : buildPath(_fid, _builtPath); }
    constexpr ObjectType objectType() const { return hasObjectType() ? _objectType : OBJ_TYPE_INVALID; }
    constexpr int frameId() const { return _frameId; }

    template <typename TFrameId,
        typename = std::void_t<
            decltype(MapFrameIdToObjectType<TFrameId>::value)>>
    constexpr TFrameId frameId() const
    {
        if (hasFid()) {
            assert(_objectType == MapFrameIdToObjectType<TFrameId>::value && "FrmId::frameId<TFrameId>() object type doesn't match the TFrameId type!");
            if (_objectType == MapFrameIdToObjectType<TFrameId>::value) {
                return static_cast<TFrameId>(_frameId);
            }
        }

        return static_cast<TFrameId>(kInvalidFrameId);
    }

    constexpr WeaponAnimation weaponAnimation() const { return hasWeaponAnimation() ? weaponAnimationFromFid(_fid) : WeaponAnimation::None; }
    constexpr Rotation rotation() const { return hasRotation() ? rotationFromFid(_fid) : ROTATION_INVALID; }
    constexpr AnimationType animationType() const { return hasAnimationType() ? animationTypeFromFid(_fid) : ANIM_INVALID; }

    bool operator==(const FrmId& other) const
    {
        if (_fid != other._fid) return false;
        if (_objectType != other._objectType) return false;
        if (_path == nullptr && other._path == nullptr) return true;
        if (_path == nullptr || other._path == nullptr) return false;

        return std::strcmp(_path, other._path) == 0;
    }

    bool operator!=(const FrmId& other) const
    {
        return !(*this == other);
    }

    template <typename TFrameId,
        typename = std::void_t<
            decltype(MapFrameIdToObjectType<TFrameId>::value)>>
    constexpr bool operator==(TFrameId frameId) const
    {
        // Path-backed IDs are not comparable to enum FrameIds via FID.
        return _path == nullptr && _fid == buildFid(MapFrameIdToObjectType<TFrameId>::value, static_cast<int>(frameId));
    }

    template <typename TFrameId,
        typename = std::void_t<
            decltype(MapFrameIdToObjectType<TFrameId>::value)>>
    constexpr bool operator!=(TFrameId frameId) const
    {
        return !(*this == frameId);
    }

protected:
    static constexpr int kFrameIdMask = 0x00000FFF;
    static constexpr int kWeaponAnimationMask = 0x0000F000;
    static constexpr int kAnimationTypeMask = 0x00FF0000;
    static constexpr int kObjectTypeMask = 0x0F000000;
    static constexpr int kRotationMask = 0x70000000;

    static constexpr int kWeaponAnimationMaskPosition = 12;
    static constexpr int kAnimationTypeMaskPosition = 16;
    static constexpr int kObjectTypeMaskPosition = 24;
    static constexpr int kRotationMaskPosition = 28;

    constexpr FrmId(ObjectType objectType, int fid, int frameId, const char* path)
        : _objectType(objectType)
        , _fid(fid)
        , _frameId(frameId < kMinFrameId ? kInvalidFrameId : frameIdFromFid(frameId))
        , _path(path)
    {
    }

private:
    ObjectType _objectType;
    int _fid;
    int _frameId;

    const char* _path;
    mutable char _builtPath[COMPAT_MAX_PATH] {};

    bool empty() const { return (*this) == Empty(); }

    static constexpr int frameIdFromFid(int fid) { return fid & kFrameIdMask; }
    static constexpr WeaponAnimation weaponAnimationFromFid(int fid) { return static_cast<WeaponAnimation>((fid & kWeaponAnimationMask) >> kWeaponAnimationMaskPosition); }
    static constexpr AnimationType animationTypeFromFid(int fid) { return static_cast<AnimationType>((fid & kAnimationTypeMask) >> kAnimationTypeMaskPosition); }
    static constexpr ObjectType objectTypeFromFid(int fid) { return static_cast<ObjectType>((fid & kObjectTypeMask) >> kObjectTypeMaskPosition); }
    static constexpr Rotation rotationFromFid(int fid) { return static_cast<Rotation>((fid & kRotationMask) >> kRotationMaskPosition); }

    /* FID Structure:
        3 bits for rotation
        4 bits for object type
        8 bits for animation type
        4 bits for weapon code
        12 bits for frame ID

        animType doesn't have to be of AnimationType enum only but also HeadAnimation
        weaponAnimation doesn't have to be WeaponAnimation enum only but also Fidget or TileFlags
    */
    static constexpr int buildFid(ObjectType objectType, int frmId, unsigned char animType = 0, unsigned char weaponAnimation = 0, Rotation rotation = ROTATION_NE)
    {
        if (!objectTypeIsValid(objectType) || !rotationIsValid(rotation) || frmId < kMinFrameId) {
            return kEmptyFid;
        }

        assert(frmId <= kMaxFrameId && "FrameId overflow, possible mismatch with Fid!");

        return ((rotation << kRotationMaskPosition) & kRotationMask) | ((objectType << kObjectTypeMaskPosition) & kObjectTypeMask) | ((animType << kAnimationTypeMaskPosition) & kAnimationTypeMask) | ((weaponAnimation << kWeaponAnimationMaskPosition) & kWeaponAnimationMask) | (frmId & kFrameIdMask);
    }

    static int buildObjectFid(ObjectType objectType, int frmId, AnimationType animType, WeaponAnimation weaponCode, Rotation rotation);

    static char* buildPathRaw(int fid, char* path);
    static int buildAliasFid(int fid);

    static char* buildPath(int fid, char* path);

    static bool exist(int fid);

    static bool exist(int fid, char* path);
};

template <ObjectType ObjType, typename TFrameId>
class TypedFrmId : public FrmId {
public:
    static_assert(
        MapFrameIdToObjectType<TFrameId>::value == ObjType,
        "TypedFrmId can only be instantiated with a supported frame id type");

    constexpr TypedFrmId()
        : FrmId()
    {
    }

    constexpr TypedFrmId(TFrameId frameId)
        : FrmId(frameId)
    {
    }

    constexpr TypedFrmId(const char* path)
        : FrmId(ObjType, path)
    {
    }

    using FrmId::operator==;
    using FrmId::operator!=;
};

using SceneryFrmId = TypedFrmId<OBJ_TYPE_SCENERY, SceneryFrameId>;
using WallFrmId = TypedFrmId<OBJ_TYPE_WALL, WallFrameId>;
using ItemFrmId = TypedFrmId<OBJ_TYPE_ITEM, ItemFrameId>;
using SkillDexFrmId = TypedFrmId<OBJ_TYPE_SKILLDEX, SkillDexFrameId>;
using InterfaceFrmId = TypedFrmId<OBJ_TYPE_INTERFACE, InterfaceFrameId>;
using BackgroundFrmId = TypedFrmId<OBJ_TYPE_BACKGROUND, BackgroundFrameId>;

constexpr int kFloorTileFidShift = 0;
constexpr int kRoofTileFidShift = 16;

template <int FidShift>
class HalfTileFrmId : public FrmId {
public:
    static_assert(
        FidShift == kFloorTileFidShift || FidShift == kRoofTileFidShift,
        "Only 0 and 16 bit shifts are supported");

    constexpr HalfTileFrmId()
        : FrmId()
    {
    }

    constexpr explicit HalfTileFrmId(int fid)
        : FrmId(
              OBJ_TYPE_TILE,
              (fid >> FidShift) & kHalfFidMask,
              (fid >> FidShift) & kHalfFidMask,
              nullptr)
    {
    }

    constexpr explicit HalfTileFrmId(TileFrameId tile, TileFlags flags)
        : FrmId(
              OBJ_TYPE_TILE,
              buildHalfFid(tile, flags),
              static_cast<int>(tile),
              nullptr)
    {
    }

    constexpr TileFlags flags() const
    {
        if (!hasFid()) {
            return TileFlags::None;
        }

        int flags = (fid() & kFlagsMask) >> kFlagsPosition;
        return static_cast<TileFlags>(flags);
    }

    using FrmId::operator==;
    using FrmId::operator!=;

private:
    static constexpr int kHalfFidMask = 0xFFFF;
    static constexpr int kFlagsMask = 0xF000;
    static constexpr int kFlagsPosition = 12;

    /* Tile Half FID Structure:
        12 bits for floor tile frame id
         4 bits for floor tile flags
    */
    static constexpr int buildHalfFid(TileFrameId frameId, TileFlags flags)
    {
        return ((static_cast<int>(frameId) & kFrameIdMask) | ((static_cast<int>(flags) & 0xF) << kFlagsPosition)) & kHalfFidMask;
    }
};

using FloorTileFrmId = HalfTileFrmId<kFloorTileFidShift>;
using RoofTileFrmId = HalfTileFrmId<kRoofTileFidShift>;

class TileFrmId : public FrmId {
public:
    constexpr TileFrmId()
        : FrmId()
    {
    }

    constexpr explicit TileFrmId(const FloorTileFrmId& floorFid, const RoofTileFrmId& roofFid)
        : FrmId(
              OBJ_TYPE_TILE,
              buildFid(floorFid, roofFid),
              floorFid.frameId(),
              nullptr)
    {
    }

    constexpr TileFrmId(TileFrameId tile)
        : FrmId(tile)
    {
    }

    constexpr TileFrmId(const char* path)
        : FrmId(OBJ_TYPE_TILE, path)
    {
    }

    using FrmId::operator==;
    using FrmId::operator!=;

private:
    /* Tile FID Structure:
        12 bits for floor tile frame id
         4 bits for floor tile flags
        12 bits for roof tile frame id
         4 bits for roof tile flags
    */
    static constexpr int buildFid(const FloorTileFrmId& floorFrmId, const RoofTileFrmId& roofFrmId)
    {
        return static_cast<int>(static_cast<unsigned int>(floorFrmId.fid()) | (static_cast<unsigned int>(roofFrmId.fid()) << kRoofTileFidShift));
    }
};

class CritterFrmId : public FrmId {
public:
    constexpr CritterFrmId()
        : FrmId()
    {
    }

    // cannot be made constexpr as internally calls artExists which cannot be constexpr
    CritterFrmId(CritterFrameId critter, AnimationType animType = ANIM_STAND, WeaponAnimation weaponAnimation = WeaponAnimation::None, Rotation rotation = ROTATION_NE)
        : FrmId(critter, animType, weaponAnimation, rotation)
    {
    }

    constexpr CritterFrmId(const char* path)
        : FrmId(OBJ_TYPE_CRITTER, path)
    {
    }

    using FrmId::operator==;
    using FrmId::operator!=;
};

class HeadFrmId : public FrmId {
public:
    constexpr HeadFrmId()
        : FrmId()
    {
    }

    constexpr HeadFrmId(HeadFrameId head, HeadFidget headFidget, HeadFidgetAnimation fidgetAnimation = HeadFidgetAnimation::None)
        : HeadFrmId(head, headAnimationFromHeadFidget(headFidget), fidgetAnimation)
    {
    }

    constexpr HeadFrmId(HeadFrameId head, HeadAnimation headAnimation = HeadAnimation::VeryGoodReaction, HeadFidgetAnimation fidgetAnimation = HeadFidgetAnimation::None)
        : FrmId(head, headAnimation, fidgetAnimation)
    {
    }

    constexpr HeadFrmId(const char* path)
        : FrmId(OBJ_TYPE_HEAD, path)
    {
    }

    constexpr HeadFidget fidget() const
    {
        if (!hasFid()) {
            return HeadFidget::Invalid;
        }
        int fidget = (fid() & kAnimationTypeMask) >> kAnimationTypeMaskPosition;
        return static_cast<HeadFidget>(fidget);
    }

    using FrmId::operator==;
    using FrmId::operator!=;

private:
    static constexpr HeadAnimation headAnimationFromHeadFidget(HeadFidget fidget)
    {
        return fidget != HeadFidget::Invalid ? static_cast<HeadAnimation>(fidget) : HeadAnimation::VeryGoodReaction;
    }
};

class MiscFrmId : public FrmId {
public:
    constexpr MiscFrmId()
        : FrmId()
    {
    }

    constexpr MiscFrmId(MiscFrameId misc, AnimationType animType = ANIM_STAND)
        : FrmId(misc, animType)
    {
    }

    constexpr MiscFrmId(const char* path)
        : FrmId(OBJ_TYPE_MISC, path)
    {
    }

    using FrmId::operator==;
    using FrmId::operator!=;
};

int artInit();
void artReset();
void artExit();
char* artGetObjectTypeName(ObjectType objectType);
int artIsObjectTypeHidden(ObjectType objectType);
void artToggleObjectTypeHidden(ObjectType objectType);
int artGetFidgetCount(const HeadFrmId& frmId);
void artRender(const FrmId& frmId, unsigned char* dest, int width, int height, int pitch);

// works for fid based FrmIds only, to be replaced by FrmImage::lock
Art* artLock(const FrmId& frmId, CacheEntry** handlePtr);

int artUnlock(CacheEntry* cache_entry);
int artCacheFlush();
int artCopyFileName(const FrmId& frmId, char* dest);
int _art_get_code(AnimationType animation, WeaponAnimation weaponType, char* weaponCodePtr, char* animationCodePtr);
int artGetFramesPerSecond(Art* art);
int artGetActionFrame(Art* art);
int artGetFrameCount(Art* art);
int artGetWidth(Art* art, int frame = 0, Rotation rotation = ROTATION_NE);
int artGetHeight(Art* art, int frame = 0, Rotation rotation = ROTATION_NE);
int artGetSize(Art* art, int frame, Rotation rotation, int* out_width, int* out_height);
int artGetFrameOffsets(const Art* art, int frame, Rotation rotation, int* xPtr, int* yPtr);
int artGetRotationOffsets(Art* art, Rotation rotation, int* out_offset_x, int* out_offset_y);
unsigned char* artGetFrameData(Art* art, int frame = 0, Rotation rotation = ROTATION_NE);
unsigned char* artGetFrameData(const Art* art, int frame, Rotation rotation, int* widthPtr, int* heightPtr, int* xOffsetPtr, int* yOffsetPtr);
ArtFrame* artGetFrame(const Art* art, int frame, Rotation rotation);
ConstBuffer2D artGetFrameBuffer(const Art* art, int frame, Rotation rotation);
CritterFrameId _art_alias_num(CritterFrameId index);
int artCritterFrmIdShouldRun(const FrmId& frmId);
int artListIndex(ObjectType objectType, const char* name);
Art* artLoad(const char* path);
int artRead(const char* path, unsigned char* data, size_t size);
int artWrite(const char* path, unsigned char* data);

using ArtPtr = InternalPtr<Art>;

class NamedCacheEntry;
std::shared_ptr<NamedCacheEntry> artLockNamedFrameData(const char* path);

// Frm groups (work in progress — structure and naming are subject to change as UI helpers evolve)
struct InterfaceFrameButtonGroup {
    InterfaceFrmId up;
    InterfaceFrmId down;
    InterfaceFrmId disabled;

    constexpr bool isValid() const
    {
        return up.hasFid() && down.hasFid();
    }

    constexpr bool hasDisabled() const
    {
        return disabled.hasFid();
    }
};

namespace InterfaceFrameButtonGroups {
    // Common buttons
    inline constexpr InterfaceFrameButtonGroup BigRedButton {
        InterfaceFrameId::BigRedButtonUp,
        InterfaceFrameId::BigRedButtonDown,
    };

    inline constexpr InterfaceFrameButtonGroup LittleRedButton {
        InterfaceFrameId::LittleRedButtonUp,
        InterfaceFrameId::LittleRedButtonDown,
    };

    inline constexpr InterfaceFrameButtonGroup AutoSwitch {
        InterfaceFrameId::AutoUp,
        InterfaceFrameId::AutoDown,
    };

    // Main interface & HUD
    inline constexpr InterfaceFrameButtonGroup AutomapButton {
        InterfaceFrameId::AutomapButtonUp,
        InterfaceFrameId::AutomapButtonDown,
    };

    inline constexpr InterfaceFrameButtonGroup OptionsButton {
        InterfaceFrameId::OptionsButtonUp,
        InterfaceFrameId::OptionsButtonDown,
    };

    inline constexpr InterfaceFrameButtonGroup InventoryButton {
        InterfaceFrameId::InventoryButtonUp,
        InterfaceFrameId::InventoryButtonDown,
    };

    inline constexpr InterfaceFrameButtonGroup InventoryButtonOut {
        InterfaceFrameId::InventoryButtonOutUp,
        InterfaceFrameId::InventoryButtonInUp,
        InterfaceFrameId::InventoryButtonUpDisabled,
    };

    inline constexpr InterfaceFrameButtonGroup InventoryButtonIn {
        InterfaceFrameId::InventoryButtonOutDown,
        InterfaceFrameId::InventoryButtonInDown,
        InterfaceFrameId::InventoryButtonDownDisabled,
    };

    inline constexpr InterfaceFrameButtonGroup CharacterButton {
        InterfaceFrameId::CharacterButtonUp,
        InterfaceFrameId::CharacterButtonDown,
    };

    inline constexpr InterfaceFrameButtonGroup PipBoyButton {
        InterfaceFrameId::PipBoyButtonUp,
        InterfaceFrameId::PipBoyButtonDown,
    };

    inline constexpr InterfaceFrameButtonGroup SingleAttackBig {
        InterfaceFrameId::SingleAttackBigUp,
        InterfaceFrameId::SingleAttackBigDown,
    };

    inline constexpr InterfaceFrameButtonGroup EndTurnButton {
        InterfaceFrameId::EndTurnButtonUp,
        InterfaceFrameId::EndTurnButtonDown,
    };

    inline constexpr InterfaceFrameButtonGroup EndCombatButton {
        InterfaceFrameId::EndCombatButtonUp,
        InterfaceFrameId::EndCombatButtonDown,
    };

    inline constexpr InterfaceFrameButtonGroup SkilldexButton {
        InterfaceFrameId::SkilldexOffButton,
        InterfaceFrameId::SkilldexOnButton,
    };

    // Arrows & navigation
    inline constexpr InterfaceFrameButtonGroup LeftArrow {
        InterfaceFrameId::LeftArrowUp,
        InterfaceFrameId::LeftArrowDown,
    };

    inline constexpr InterfaceFrameButtonGroup RightArrow {
        InterfaceFrameId::RightArrowUp,
        InterfaceFrameId::RightArrowDown,
    };

    // Dialog screen
    inline constexpr InterfaceFrameButtonGroup DialogBigDownArrow {
        InterfaceFrameId::DialogBigDownArrowUp,
        InterfaceFrameId::DialogBigDownArrowDown,
    };

    inline constexpr InterfaceFrameButtonGroup DialogBigUpArrow {
        InterfaceFrameId::DialogBigUpArrowUp,
        InterfaceFrameId::DialogBigUpArrowDown,
    };

    inline constexpr InterfaceFrameButtonGroup DialogBigDoneButton {
        InterfaceFrameId::DialogBigDoneButtonUp,
        InterfaceFrameId::DialogBigDoneButtonDown,
    };

    inline constexpr InterfaceFrameButtonGroup DialogDownButton {
        InterfaceFrameId::DialogDownButtonUp,
        InterfaceFrameId::DialogDownButtonDown,
    };

    inline constexpr InterfaceFrameButtonGroup DialogUpButton {
        InterfaceFrameId::DialogUpButtonUp,
        InterfaceFrameId::DialogUpButtonDown,
    };

    inline constexpr InterfaceFrameButtonGroup DialogRedButton {
        InterfaceFrameId::DialogRedButtonUp,
        InterfaceFrameId::DialogRedButtonDown,
    };

    inline constexpr InterfaceFrameButtonGroup DialogRestButton {
        InterfaceFrameId::DialogRestButtonUp,
        InterfaceFrameId::DialogRestButtonDown,
    };

    // Main menu & preferences
    inline constexpr InterfaceFrameButtonGroup MainMenuButton {
        InterfaceFrameId::MainMenuButtonUp,
        InterfaceFrameId::MainMenuButtonDown,
    };

    inline constexpr InterfaceFrameButtonGroup PreferencesSlider {
        InterfaceFrameId::PreferencesSliderOff,
        InterfaceFrameId::PreferencesSliderOn,
    };

    inline constexpr InterfaceFrameButtonGroup PreferencesX {
        InterfaceFrameId::PreferencesXOut,
        InterfaceFrameId::PreferencesXIn,
    };

    // Pip-Boy & map
    inline constexpr InterfaceFrameButtonGroup PipBoySleepAlarm {
        InterfaceFrameId::PipBoySleepAlarmOut,
        InterfaceFrameId::PipBoySleepAlarmIn,
    };

    inline constexpr InterfaceFrameButtonGroup MapElevatorButton {
        InterfaceFrameId::MapElevatorButtonOut,
        InterfaceFrameId::MapElevatorButtonIn,
    };

    // Inventory & loot
    inline constexpr InterfaceFrameButtonGroup AllButton {
        InterfaceFrameId::AllButtonUnpressed,
        InterfaceFrameId::AllButtonPressed,
    };

    inline constexpr InterfaceFrameButtonGroup InventoryLootAll {
        InterfaceFrameId::InventoryLootAllUp,
        InterfaceFrameId::InventoryLootAllDown,
    };

    // Character editor
    inline constexpr InterfaceFrameButtonGroup CharacterEditorAge {
        InterfaceFrameId::CharacterEditorAgeOff,
        InterfaceFrameId::CharacterEditorAgeOn,
    };

    inline constexpr InterfaceFrameButtonGroup CharacterEditorDownArrow {
        InterfaceFrameId::CharacterEditorDownArrowOff,
        InterfaceFrameId::CharacterEditorDownArrowOn,
    };

    inline constexpr InterfaceFrameButtonGroup CharacterEditorUpArrow {
        InterfaceFrameId::CharacterEditorUpArrowOff,
        InterfaceFrameId::CharacterEditorUpArrowOn,
    };

    inline constexpr InterfaceFrameButtonGroup CharacterEditorName {
        InterfaceFrameId::CharacterEditorNameOff,
        InterfaceFrameId::CharacterEditorNameOn,
    };

    inline constexpr InterfaceFrameButtonGroup CharacterEditorSex {
        InterfaceFrameId::CharacterEditorSexOff,
        InterfaceFrameId::CharacterEditorSexOn,
    };

    inline constexpr InterfaceFrameButtonGroup CharacterEditorFemale {
        InterfaceFrameId::CharacterEditorFemaleOff,
        InterfaceFrameId::CharacterEditorFemaleOn,
    };

    inline constexpr InterfaceFrameButtonGroup CharacterEditorMale {
        InterfaceFrameId::CharacterEditorMaleOff,
        InterfaceFrameId::CharacterEditorMaleOn,
    };

    inline constexpr InterfaceFrameButtonGroup CharacterEditorSpecialNegative {
        InterfaceFrameId::CharacterEditorSpecialNegativeOff,
        InterfaceFrameId::CharacterEditorSpecialNegativeOn,
    };

    inline constexpr InterfaceFrameButtonGroup CharacterEditorSpecialPositive {
        InterfaceFrameId::CharacterEditorSpecialPositiveOff,
        InterfaceFrameId::CharacterEditorSpecialPositiveOn,
    };

    inline constexpr InterfaceFrameButtonGroup CharacterEditorStrengthNegative {
        InterfaceFrameId::CharacterEditorStrengthNegativeOff,
        InterfaceFrameId::CharacterEditorStrengthNegativeOn,
    };

    inline constexpr InterfaceFrameButtonGroup CharacterEditorStrengthPositive {
        InterfaceFrameId::CharacterEditorStrengthPositiveOff,
        InterfaceFrameId::CharacterEditorStrengthPositiveOn,
    };

    inline constexpr InterfaceFrameButtonGroup CharacterEditorTaggedSkills {
        InterfaceFrameId::CharacterEditorTaggedSkillsOff,
        InterfaceFrameId::CharacterEditorTaggedSkillsOn,
    };

    inline constexpr InterfaceFrameButtonGroup CharacterEditorOptionsButton {
        InterfaceFrameId::OptionsButtonOff,
        InterfaceFrameId::OptionsButtonOn,
    };

    // Party control
    inline constexpr InterfaceFrameButtonGroup PartyAggressive {
        InterfaceFrameId::PartyAggressiveUp,
        InterfaceFrameId::PartyAggressiveDown,
        InterfaceFrameId::PartyAggressiveDisabled,
    };

    inline constexpr InterfaceFrameButtonGroup PartyBerserk {
        InterfaceFrameId::PartyBerserkUp,
        InterfaceFrameId::PartyBerserkDown,
        InterfaceFrameId::PartyBerserkDisabled,
    };

    inline constexpr InterfaceFrameButtonGroup PartyCoward {
        InterfaceFrameId::PartyCowardUp,
        InterfaceFrameId::PartyCowardDown,
        InterfaceFrameId::PartyCowardDisabled,
    };

    inline constexpr InterfaceFrameButtonGroup PartyCustom {
        InterfaceFrameId::PartyCustomUp,
        InterfaceFrameId::PartyCustomDown,
        InterfaceFrameId::PartyCustomDisabled,
    };

    inline constexpr InterfaceFrameButtonGroup PartyDefensive {
        InterfaceFrameId::PartyDefensiveUp,
        InterfaceFrameId::PartyDefensiveDown,
        InterfaceFrameId::PartyDefensiveDisabled,
    };

    inline constexpr InterfaceFrameButtonGroup PartyAttack {
        InterfaceFrameId::PartyAttackUp,
        InterfaceFrameId::PartyAttackDown,
    };

    inline constexpr InterfaceFrameButtonGroup PartyBurst {
        InterfaceFrameId::PartyBurstUp,
        InterfaceFrameId::PartyBurstDown,
    };

    inline constexpr InterfaceFrameButtonGroup PartyChem {
        InterfaceFrameId::PartyChemUp,
        InterfaceFrameId::PartyChemDown,
    };

    inline constexpr InterfaceFrameButtonGroup PartyDistance {
        InterfaceFrameId::PartyDistanceUp,
        InterfaceFrameId::PartyDistanceDown,
    };

    inline constexpr InterfaceFrameButtonGroup PartyRun {
        InterfaceFrameId::PartyRunUp,
        InterfaceFrameId::PartyRunDown,
    };

    inline constexpr InterfaceFrameButtonGroup PartyWeapon {
        InterfaceFrameId::PartyWeaponUp,
        InterfaceFrameId::PartyWeaponDown,
    };
} // namespace InterfaceFrameButtonGroups

// RAII helper for locking one selected frame from FID-backed or path-backed art.
// lock/unlock use caches instead of just loading/unloading directly.
class FrmImage {
public:
    FrmImage();
    ~FrmImage();

    FrmImage(const FrmImage&) = delete;
    FrmImage& operator=(const FrmImage&) = delete;

    FrmImage(FrmImage&& other) noexcept;

    FrmImage& operator=(FrmImage&& other) noexcept;

    bool isLocked() const { return _key != nullptr || _namedKey; }
    bool lock(const FrmId& frmId, int frame = 0, Rotation rotation = ROTATION_NE);
    bool lock(const char* frmPath, int frame = 0, Rotation rotation = ROTATION_NE);
    bool lock(ObjectType objType, const char* frmRelativePath, int frame = 0, Rotation rotation = ROTATION_NE);
    void unlock();

    int getWidth() const { return _width; }
    int getHeight() const { return _height; }
    int getXOffset() const { return _xOffset; }
    int getYOffset() const { return _yOffset; }
    // Returns FRM frame data if locked, nullptr otherwise.
    unsigned char* getData() const { return _data; }

    ConstBuffer2D getBuffer() const { return { _data, _width, _height }; };

private:
    bool lock(unsigned int fid, int frame = 0, Rotation rotation = ROTATION_NE);
    void resetInternal();
    bool setFrame(const Art* art, int frame, Rotation rotation);

    std::shared_ptr<NamedCacheEntry> _namedKey;
    CacheEntry* _key = nullptr;
    unsigned char* _data = nullptr;
    int _width = 0;
    int _height = 0;
    int _xOffset = 0;
    int _yOffset = 0;
};

void artSetDefaultModel(Gender gender, const char* modelName);

} // namespace fallout

#endif
