#include "art.h"

#include <lodepng.h>

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "animation_defs.h"
#include "art_defs.h"
#include "content_config.h"
#include "datafile.h"
#include "debug.h"
#include "draw.h"
#include "game.h"
#include "memory.h"
#include "proto.h"
#include "settings.h"

#include <algorithm>
#include <memory>
#include <unordered_map>
#include <vector>

namespace fallout {

typedef struct ArtListDescription {
    int flags;
    char name[16];
    char* fileNames; // dynamic array of null terminated strings 13 bytes long each
    void* field_18;
    int fileNamesLength; // number of entries in list
} ArtListDescription;

typedef struct HeadDescription {
    int goodFidgetCount;
    int neutralFidgetCount;
    int badFidgetCount;
} HeadDescription;

static int artReadList(const char* path, char** out_arr, int* out_count);
static int artCacheGetFileSize(const FrmId& frmId, int* out_size);
static int artCacheReadData(const FrmId& frmId, int* sizePtr, unsigned char* data);
static void artCacheFreeImpl(void* ptr);
static int artReadFrameData(unsigned char* data, size_t dataCapacity, File* stream, int count, int sourceSize, int* paddingPtr);
static int artReadHeader(Art* art, File* stream);
static int artGetDataSize(const Art* art);
static int paddingForSize(int size);
static char artGetCritterWeaponCode(WeaponAnimation weaponType);
static Art* artLock(int fid, CacheEntry** handlePtr);

// A frame is laid out like [ArtFrame header][pixel bytes][padding].
// These functions return a pointer to the pixel bytes, but must be given a pointer to a frame header,
// not any ArtFrame pointer.
static unsigned char* artFrameData(ArtFrame* frame)
{
    return reinterpret_cast<unsigned char*>(frame) + sizeof(*frame);
}

static const unsigned char* artFrameData(const ArtFrame* frame)
{
    return reinterpret_cast<const unsigned char*>(frame) + sizeof(*frame);
}

// 0x5002D8 str2
static char gDefaultJumpsuitMaleFileName[] = "hmjmps";

// 0x05002E0 aHfjmps
static char gDefaultJumpsuitFemaleFileName[] = "hfjmps";

// 0x5002E8 aHmwarr
static char gDefaultTribalMaleFileName[] = "hmwarr";

// 0x5002F0 aHfprim
static char gDefaultTribalFemaleFileName[] = "hfprim";

// 0x510738 art
static ArtListDescription gArtListDescriptions[OBJ_TYPE_COUNT] = {
    { 0, "items", nullptr, nullptr, 0 },
    { 0, "critters", nullptr, nullptr, 0 },
    { 0, "scenery", nullptr, nullptr, 0 },
    { 0, "walls", nullptr, nullptr, 0 },
    { 0, "tiles", nullptr, nullptr, 0 },
    { 0, "misc", nullptr, nullptr, 0 },
    { 0, "intrface", nullptr, nullptr, 0 },
    { 0, "inven", nullptr, nullptr, 0 },
    { 0, "heads", nullptr, nullptr, 0 },
    { 0, "backgrnd", nullptr, nullptr, 0 },
    { 0, "skilldex", nullptr, nullptr, 0 },
};

// This flag denotes that localized arts should be looked up first. Used
// together with [gArtLanguage].
//
// 0x510898 darn_foreigners
static bool gArtLanguageInitialized = false;

// 0x51089C head1
static const char* _head1 = "gggnnnbbbgnb";

// 0x5108A0 head2
static const char* _head2 = "vfngfbnfvppp";

// Current native look base fid.
//
// 0x5108A4 art_vault_guy_num
CritterFrameId _art_vault_guy_num = CritterFrameId::First;

// Base fids for unarmored dude.
//
// Outfit file names:
// - tribal: "hmwarr", "hfprim"
// - jumpsuit: "hmjmps", "hfjmps"
//
// NOTE: This value could have been done with two separate arrays - one for
// tribal look, and one for jumpsuit look. However in this case it would have
// been accessed differently in 0x49F984, which clearly uses look type as an
// index, not gender.
//
// 0x5108A8 art_vault_person_nums
CritterFrameId _art_vault_person_nums[DUDE_NATIVE_LOOK_COUNT][GENDER_COUNT];

// Index of "grid001.frm" in tiles.lst.
//
// 0x5108B8 art_mapper_blank_tile
static int _art_mapper_blank_tile = 1;

// Non-english language name.
//
// This value is used as a directory name to display localized arts.
//
// 0x56C970 darn_foreign_sub_path
static char gArtLanguage[32];

// 0x56C990 art_cache
Cache gArtCache;

// 0x56C9E4 art_name
static char _art_name[COMPAT_MAX_PATH];

// head_info
// 0x56CAE8 head_info
static HeadDescription* gHeadDescriptions;

// anon_alias
// 0x56CAEC anon_alias
static CritterFrameId* _anon_alias;

// artCritterFidShouldRunData
// 0x56CAF0 artCritterFidShouldRunData
static int* gArtCritterFidShoudRunData;

static std::unordered_map<std::string, std::shared_ptr<NamedCacheEntry>> gNamedArtCache;
constexpr int kNamedCacheMaxBytes = 32 * 1024 * 1024; // 32MB soft limit
constexpr size_t kMaxNamedPngPixels = 16 * 1024 * 1024;
static unsigned int gNamedArtCacheMruCounter = 0;
static int gNamedArtCacheCurrentBytes = 0;

void artSetDefaultModel(Gender gender, const char* modelName)
{
    if (modelName == nullptr || modelName[0] == '\0' || strlen(modelName) > 64) {
        return;
    }
    char* critterFileNames = gArtListDescriptions[OBJ_TYPE_CRITTER].fileNames;
    if (critterFileNames == nullptr) {
        return;
    }
    for (int critterIndex = 0; critterIndex < gArtListDescriptions[OBJ_TYPE_CRITTER].fileNamesLength; critterIndex++) {
        if (compat_stricmp(critterFileNames, modelName) == 0) {
            _art_vault_person_nums[DUDE_NATIVE_LOOK_JUMPSUIT][gender] = static_cast<CritterFrameId>(critterIndex);
            break;
        }
        critterFileNames += ART_NAME_SIZE;
    }
}

// 0x418840
int artInit()
{
    char path[COMPAT_MAX_PATH];
    File* stream;
    char string[200];

    CacheSizeProc* artCacheGetFileSizeImpl = [](int fid, int* sizePtr) {
        return artCacheGetFileSize(FrmId(fid), sizePtr);
    };

    CacheReadProc* artCacheReadDataImpl = [](int fid, int* sizePtr, unsigned char* data) {
        return artCacheReadData(FrmId(fid), sizePtr, data);
    };

    int cacheSize = settings.system.art_cache_size;
    if (!cacheInit(&gArtCache, artCacheGetFileSizeImpl, artCacheReadDataImpl, artCacheFreeImpl, cacheSize << 20)) {
        debugPrint("cache_init failed in art_init\n");
        return -1;
    }

    const char* language = settings.system.language.c_str();
    if (compat_stricmp(language, ENGLISH) != 0) {
        strcpy(gArtLanguage, language);
        gArtLanguageInitialized = true;
    }

    bool critterDbSelected = false;
    for (ObjectType objectType = OBJ_TYPE_FIRST; objectType < OBJ_TYPE_COUNT; objectType++) {
        gArtListDescriptions[objectType].flags = 0;
        snprintf(path, sizeof(path), "%s%s%s\\%s.lst", _cd_path_base, "art\\", gArtListDescriptions[objectType].name, gArtListDescriptions[objectType].name);

        if (artReadList(path, &(gArtListDescriptions[objectType].fileNames), &(gArtListDescriptions[objectType].fileNamesLength)) != 0) {
            debugPrint("art_read_lst failed in art_init\n");
            cacheFree(&gArtCache);
            return -1;
        }
    }

    _anon_alias = (CritterFrameId*)internal_malloc(sizeof(*_anon_alias) * gArtListDescriptions[OBJ_TYPE_CRITTER].fileNamesLength);
    if (_anon_alias == nullptr) {
        gArtListDescriptions[OBJ_TYPE_CRITTER].fileNamesLength = 0;
        debugPrint("Out of memory for anon_alias in art_init\n");
        cacheFree(&gArtCache);
        return -1;
    }

    gArtCritterFidShoudRunData = (int*)internal_malloc(sizeof(*gArtCritterFidShoudRunData) * gArtListDescriptions[1].fileNamesLength);
    if (gArtCritterFidShoudRunData == nullptr) {
        gArtListDescriptions[OBJ_TYPE_CRITTER].fileNamesLength = 0;
        debugPrint("Out of memory for artCritterFidShouldRunData in art_init\n");
        cacheFree(&gArtCache);
        return -1;
    }

    for (int critterIndex = 0; critterIndex < gArtListDescriptions[OBJ_TYPE_CRITTER].fileNamesLength; critterIndex++) {
        gArtCritterFidShoudRunData[critterIndex] = 0;
    }

    snprintf(path, sizeof(path), "%s%s%s\\%s.lst", _cd_path_base, "art\\", gArtListDescriptions[OBJ_TYPE_CRITTER].name, gArtListDescriptions[OBJ_TYPE_CRITTER].name);

    stream = fileOpen(path, "rt");
    if (stream == nullptr) {
        debugPrint("Unable to open %s in art_init\n", path);
        cacheFree(&gArtCache);
        return -1;
    }

    // SFALL: Modify player model settings.
    char* jumpsuitMaleFileName = nullptr;
    configGetString(&gContentConfig, CONTENT_CONFIG_START_SECTION, "model_male_default", &jumpsuitMaleFileName, gDefaultJumpsuitMaleFileName);

    char* jumpsuitFemaleFileName = nullptr;
    configGetString(&gContentConfig, CONTENT_CONFIG_START_SECTION, "model_female_default", &jumpsuitFemaleFileName, gDefaultJumpsuitFemaleFileName);

    char* tribalMaleFileName = nullptr;
    configGetString(&gContentConfig, CONTENT_CONFIG_START_SECTION, "model_male", &tribalMaleFileName, gDefaultTribalMaleFileName);

    char* tribalFemaleFileName = nullptr;
    configGetString(&gContentConfig, CONTENT_CONFIG_START_SECTION, "model_female", &tribalFemaleFileName, gDefaultTribalFemaleFileName);

    char* critterFileNames = gArtListDescriptions[OBJ_TYPE_CRITTER].fileNames;
    for (int critterIndex = 0; critterIndex < gArtListDescriptions[OBJ_TYPE_CRITTER].fileNamesLength; critterIndex++) {
        const CritterFrameId critterFrameId = static_cast<CritterFrameId>(critterIndex);
        if (compat_stricmp(critterFileNames, jumpsuitMaleFileName) == 0) {
            _art_vault_person_nums[DUDE_NATIVE_LOOK_JUMPSUIT][GENDER_MALE] = critterFrameId;
        } else if (compat_stricmp(critterFileNames, jumpsuitFemaleFileName) == 0) {
            _art_vault_person_nums[DUDE_NATIVE_LOOK_JUMPSUIT][GENDER_FEMALE] = critterFrameId;
        }

        if (compat_stricmp(critterFileNames, tribalMaleFileName) == 0) {
            _art_vault_person_nums[DUDE_NATIVE_LOOK_TRIBAL][GENDER_MALE] = critterFrameId;
            _art_vault_guy_num = critterFrameId;
        } else if (compat_stricmp(critterFileNames, tribalFemaleFileName) == 0) {
            _art_vault_person_nums[DUDE_NATIVE_LOOK_TRIBAL][GENDER_FEMALE] = critterFrameId;
        }

        critterFileNames += ART_NAME_SIZE;
    }

    for (int critterIndex = 0; critterIndex < gArtListDescriptions[OBJ_TYPE_CRITTER].fileNamesLength; critterIndex++) {
        if (!fileReadString(string, sizeof(string), stream)) {
            break;
        }

        char* sep1 = strchr(string, ',');
        if (sep1 != nullptr) {
            _anon_alias[critterIndex] = static_cast<CritterFrameId>(atoi(sep1 + 1));

            char* sep2 = strchr(sep1 + 1, ',');
            if (sep2 != nullptr) {
                gArtCritterFidShoudRunData[critterIndex] = atoi(sep2 + 1);
            } else {
                gArtCritterFidShoudRunData[critterIndex] = 0;
            }
        } else {
            _anon_alias[critterIndex] = _art_vault_guy_num;
            gArtCritterFidShoudRunData[critterIndex] = 1;
        }
    }

    fileClose(stream);

    char* tileFileNames = gArtListDescriptions[OBJ_TYPE_TILE].fileNames;
    for (int tileIndex = 0; tileIndex < gArtListDescriptions[OBJ_TYPE_TILE].fileNamesLength; tileIndex++) {
        if (compat_stricmp(tileFileNames, "grid001.frm") == 0) {
            _art_mapper_blank_tile = tileIndex;
        }
        tileFileNames += ART_NAME_SIZE;
    }

    gHeadDescriptions = (HeadDescription*)internal_malloc(sizeof(*gHeadDescriptions) * gArtListDescriptions[OBJ_TYPE_HEAD].fileNamesLength);
    if (gHeadDescriptions == nullptr) {
        gArtListDescriptions[OBJ_TYPE_HEAD].fileNamesLength = 0;
        debugPrint("Out of memory for head_info in art_init\n");
        cacheFree(&gArtCache);
        return -1;
    }

    snprintf(path, sizeof(path), "%s%s%s\\%s.lst", _cd_path_base, "art\\", gArtListDescriptions[OBJ_TYPE_HEAD].name, gArtListDescriptions[OBJ_TYPE_HEAD].name);

    stream = fileOpen(path, "rt");
    if (stream == nullptr) {
        debugPrint("Unable to open %s in art_init\n", path);
        cacheFree(&gArtCache);
        return -1;
    }

    for (int headIndex = 0; headIndex < gArtListDescriptions[OBJ_TYPE_HEAD].fileNamesLength; headIndex++) {
        if (!fileReadString(string, sizeof(string), stream)) {
            break;
        }

        char* sep1 = strchr(string, ',');
        if (sep1 != nullptr) {
            *sep1 = '\0';
        } else {
            sep1 = string;
        }

        char* sep2 = strchr(sep1 + 1, ',');
        if (sep2 != nullptr) {
            *sep2 = '\0';
        } else {
            sep2 = sep1;
        }

        gHeadDescriptions[headIndex].goodFidgetCount = atoi(sep1 + 1);

        char* sep3 = strchr(sep2 + 1, ',');
        if (sep3 != nullptr) {
            *sep3 = '\0';
        } else {
            sep3 = sep2;
        }

        gHeadDescriptions[headIndex].neutralFidgetCount = atoi(sep2 + 1);

        char* sep4 = strpbrk(sep3 + 1, " ,;\t\n");
        if (sep4 != nullptr) {
            *sep4 = '\0';
        }

        gHeadDescriptions[headIndex].badFidgetCount = atoi(sep3 + 1);
    }

    fileClose(stream);

    return 0;
}

// 0x418EB8
void artReset()
{
}

// 0x418EBC
void artExit()
{
    cacheFree(&gArtCache);

    internal_free(_anon_alias);
    internal_free(gArtCritterFidShoudRunData);

    for (ObjectType index = OBJ_TYPE_FIRST; index < OBJ_TYPE_COUNT; index++) {
        internal_free(gArtListDescriptions[index].fileNames);
        gArtListDescriptions[index].fileNames = nullptr;

        internal_free(gArtListDescriptions[index].field_18);
        gArtListDescriptions[index].field_18 = nullptr;
    }

    internal_free(gHeadDescriptions);
}

// 0x418F1C
char* artGetObjectTypeName(ObjectType objectType)
{
    return objectTypeIsValid(objectType) ? gArtListDescriptions[objectType].name : nullptr;
}

// 0x418F34
int artIsObjectTypeHidden(ObjectType objectType)
{
    return objectTypeIsValid(objectType) ? gArtListDescriptions[objectType].flags & 1 : 0;
}

// 0x409DF0
void artToggleObjectTypeHidden(ObjectType objectType)
{
    if (objectTypeIsValid(objectType)) {
        gArtListDescriptions[objectType].flags ^= 1;
    }
}

// 0x418F7C
int artGetFidgetCount(const HeadFrmId& frmId)
{
    if (!frmId.valid() || !frmId.hasFid()) {
        return -1;
    }

    int head = frmId.frameId();

    if (head >= gArtListDescriptions[OBJ_TYPE_HEAD].fileNamesLength) {
        return 0;
    }

    HeadDescription* headDescription = &(gHeadDescriptions[head]);

    HeadFidget fidget = frmId.fidget();
    switch (fidget) {
    case HeadFidget::Invalid:
        return -1;
    case HeadFidget::Good:
        return headDescription->goodFidgetCount;
    case HeadFidget::Neutral:
        return headDescription->neutralFidgetCount;
    case HeadFidget::Bad:
        return headDescription->badFidgetCount;
    default:
        return 0;
    }
}

// 0x418FFC
void artRender(const FrmId& frmId, unsigned char* dest, int width, int height, int pitch)
{
    // NOTE: Original code is different. For unknown reason it directly calls
    // many art functions, for example instead of [artLock] it calls lower level
    // [cacheLock], instead of [artGetWidth] is calls [artGetFrame], then get
    // width from frame's struct field. I don't know if this was intentional or
    // not. I've replaced these calls with higher level functions where
    // appropriate.

    FrmImage frmImage;

    if (!frmImage.lock(frmId)) {
        return;
    }

    unsigned char* frameData = frmImage.getData();
    int frameWidth = frmImage.getWidth();
    int frameHeight = frmImage.getHeight();

    int remainingWidth = width - frameWidth;
    int remainingHeight = height - frameHeight;
    if (remainingWidth < 0 || remainingHeight < 0) {
        if (height * frameWidth >= width * frameHeight) {
            blitBufferToBufferStretchTrans(frameData,
                frameWidth,
                frameHeight,
                frameWidth,
                dest + pitch * ((height - width * frameHeight / frameWidth) / 2),
                width,
                width * frameHeight / frameWidth,
                pitch);
        } else {
            blitBufferToBufferStretchTrans(frameData,
                frameWidth,
                frameHeight,
                frameWidth,
                dest + (width - height * frameWidth / frameHeight) / 2,
                height * frameWidth / frameHeight,
                height,
                pitch);
        }
    } else {
        blitBufferToBufferTrans(frameData,
            frameWidth,
            frameHeight,
            frameWidth,
            dest + pitch * (remainingHeight / 2) + remainingWidth / 2,
            pitch);
    }

    frmImage.unlock();
}

int artListIndex(ObjectType objectType, const char* name)
{
    if (!objectTypeIsValid(objectType)) return -1;
    if (gArtListDescriptions[objectType].fileNames == nullptr) return -1;

    char upperName[ART_NAME_SIZE] = { 0 };
    strncpy(upperName, name, ART_NAME_SIZE - 1);
    upperName[ART_NAME_SIZE - 1] = '\0';
    compat_strupr(upperName);

    int length = gArtListDescriptions[objectType].fileNamesLength;
    const char* fileNames = gArtListDescriptions[objectType].fileNames;

    for (int index = 0; index < length; index++) {
        const char* entry = fileNames + index * ART_NAME_SIZE;

        char upperEntry[ART_NAME_SIZE];
        strncpy(upperEntry, entry, ART_NAME_SIZE - 1);
        upperEntry[ART_NAME_SIZE - 1] = '\0';
        compat_strupr(upperEntry);

        char* p = upperEntry;
        while (*p && ((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_'))
            p++;
        *p = '\0';

        if (strcmp(upperEntry, upperName) == 0) {
            return index;
        }
    }

    return -1;
}

// 0x419160
static Art* artLock(int fid, CacheEntry** handlePtr)
{
    if (handlePtr == nullptr) {
        return nullptr;
    }

    if (fid == FrmId::kEmptyFid) {
        *handlePtr = nullptr;
        return nullptr;
    }

    Art* art = nullptr;
    cacheLock(&gArtCache, fid, (void**)&art, handlePtr);
    return art;
}

// works for fid based FrmIds only, to be replaced by FrmImage::lock
Art* artLock(const FrmId& frmId, CacheEntry** handlePtr)
{
    if (!frmId.valid()) {
        if (handlePtr != nullptr) {
            *handlePtr = nullptr;
        }
        return nullptr;
    }

    assert(frmId.hasFid() && "artLock(const FrmId& frmId, CacheEntry** handlePtr) called with path based FrmId which is not supported!");

    return artLock(frmId.fid(), handlePtr);
}

// 0x419260
int artUnlock(CacheEntry* handle)
{
    return cacheUnlock(&gArtCache, handle);
}

// 0x41927C
int artCacheFlush()
{
    return cacheFlush(&gArtCache);
}

// 0x4192B0
int artCopyFileName(const FrmId& frmId, char* dest)
{
    ArtListDescription* ptr;

    if (!frmId.valid()) {
        return -1;
    }

    assert(frmId.hasFid() && "artCopyFileName(const FrmId& frmId, char* dest) called with path based FrmId which is not supported!");

    ptr = &(gArtListDescriptions[frmId.objectType()]);

    if (!frmId.hasFid() || frmId.frameId() >= ptr->fileNamesLength) {
        return -1;
    }

    strcpy(dest, ptr->fileNames + frmId.frameId() * ART_NAME_SIZE);

    return 0;
}

// 0x419314
int _art_get_code(AnimationType animation, WeaponAnimation weaponType, char* weaponCodePtr, char* animationCodePtr)
{
    if (!weaponAnimationIsValid(weaponType)) {
        return -1;
    }

    if (animation >= ANIM_TAKE_OUT && animation <= ANIM_FIRE_CONTINUOUS) {
        *animationCodePtr = 'c' + (animation - ANIM_TAKE_OUT);
        if (weaponType == WeaponAnimation::None) {
            return -1;
        }

        *weaponCodePtr = artGetCritterWeaponCode(weaponType);
        return 0;
    } else if (animation == ANIM_PRONE_TO_STANDING) {
        *animationCodePtr = 'h';
        *weaponCodePtr = 'c';
        return 0;
    } else if (animation == ANIM_BACK_TO_STANDING) {
        *animationCodePtr = 'j';
        *weaponCodePtr = 'c';
        return 0;
    } else if (animation == ANIM_CALLED_SHOT_PIC) {
        *animationCodePtr = 'a';
        *weaponCodePtr = 'n';
        return 0;
    } else if (animation >= FIRST_SF_DEATH_ANIM) {
        *animationCodePtr = 'a' + (animation - FIRST_SF_DEATH_ANIM);
        *weaponCodePtr = 'r';
        return 0;
    } else if (animation >= FIRST_KNOCKDOWN_AND_DEATH_ANIM) {
        *animationCodePtr = 'a' + (animation - FIRST_KNOCKDOWN_AND_DEATH_ANIM);
        *weaponCodePtr = 'b';
        return 0;
    } else if (animation == ANIM_THROW_ANIM) {
        if (weaponType == WeaponAnimation::Knife) {
            // knife
            *weaponCodePtr = 'd';
            *animationCodePtr = 'm';
        } else if (weaponType == WeaponAnimation::Spear) {
            // spear
            *weaponCodePtr = 'g';
            *animationCodePtr = 'm';
        } else {
            // other -> probably rock or grenade
            *weaponCodePtr = 'a';
            *animationCodePtr = 's';
        }
        return 0;
    } else if (animation == ANIM_DODGE_ANIM) {
        if (weaponType == WeaponAnimation::None) {
            *weaponCodePtr = 'a';
            *animationCodePtr = 'n';
        } else {
            *weaponCodePtr = artGetCritterWeaponCode(weaponType);
            *animationCodePtr = 'e';
        }
        return 0;
    }

    *animationCodePtr = 'a' + animation;
    if (animation <= ANIM_WALK && weaponType != WeaponAnimation::None) {
        *weaponCodePtr = artGetCritterWeaponCode(weaponType);
        return 0;
    }
    *weaponCodePtr = 'a';

    return 0;
}

static char artGetCritterWeaponCode(WeaponAnimation weaponType)
{
    switch (weaponType) {
    case WeaponAnimation::SfallS:
        return 's';
    case WeaponAnimation::SfallO:
        return 'o';
    case WeaponAnimation::SfallP:
        return 'p';
    case WeaponAnimation::SfallQ:
        return 'q';
    case WeaponAnimation::SfallT:
        return 't';
    default:
        return 'd' + (static_cast<int>(weaponType) - 1);
    }
}

char* FrmId::buildPathRaw(int fid, char* path)
{
    Rotation rotation = rotationFromFid(fid);

    *path = '\0';

    int frmId = frameIdFromFid(fid);
    AnimationType animType = animationTypeFromFid(fid);
    WeaponAnimation weaponCode = weaponAnimationFromFid(fid);
    ObjectType objectType = objectTypeFromFid(fid);

    if (!objectTypeIsValid(objectType)) {
        return nullptr;
    }

    if (frmId >= gArtListDescriptions[objectType].fileNamesLength) {
        return nullptr;
    }

    int fileNameOffset = frmId * ART_NAME_SIZE;

    if (objectType == OBJ_TYPE_CRITTER) {
        char critterWeaponCode;
        char critterAnimationCode;
        if (_art_get_code(animType, weaponCode, &critterWeaponCode, &critterAnimationCode) == -1) {
            return nullptr;
        }
        if (rotation > ROTATION_NE) {
            snprintf(path, COMPAT_MAX_PATH, "%s%s%s\\%s%c%c.fr%c", _cd_path_base, "art\\", gArtListDescriptions[OBJ_TYPE_CRITTER].name, gArtListDescriptions[OBJ_TYPE_CRITTER].fileNames + fileNameOffset, critterWeaponCode, critterAnimationCode, rotation + ('0' - 1));
        } else {
            snprintf(path, COMPAT_MAX_PATH, "%s%s%s\\%s%c%c.frm", _cd_path_base, "art\\", gArtListDescriptions[OBJ_TYPE_CRITTER].name, gArtListDescriptions[OBJ_TYPE_CRITTER].fileNames + fileNameOffset, critterWeaponCode, critterAnimationCode);
        }
    } else if (objectType == OBJ_TYPE_HEAD) {
        char headSuffix = _head2[animType];
        if (headSuffix == 'f') {
            snprintf(path, COMPAT_MAX_PATH, "%s%s%s\\%s%c%c%d.frm", _cd_path_base, "art\\", gArtListDescriptions[OBJ_TYPE_HEAD].name, gArtListDescriptions[OBJ_TYPE_HEAD].fileNames + fileNameOffset, _head1[animType], 102, static_cast<int>(weaponCode));
        } else {
            snprintf(path, COMPAT_MAX_PATH, "%s%s%s\\%s%c%c.frm", _cd_path_base, "art\\", gArtListDescriptions[OBJ_TYPE_HEAD].name, gArtListDescriptions[OBJ_TYPE_HEAD].fileNames + fileNameOffset, _head1[animType], headSuffix);
        }
    } else {
        snprintf(path, COMPAT_MAX_PATH, "%s%s%s\\%s", _cd_path_base, "art\\", gArtListDescriptions[objectType].name, gArtListDescriptions[objectType].fileNames + fileNameOffset);
    }

    return path;
}

// 0x419428
char* FrmId::buildPath(int fid, char* path)
{
    if (buildPathRaw(fid, path) == nullptr) {
        return nullptr;
    }

    int aliasFid = buildAliasFid(fid);
    if (aliasFid != kEmptyFid && aliasFid != fid) {
        // SFALL: Prefer the critter's own art; aliases only supply missing FRMs.
        int fileSize;
        if (dbGetFileSize(path, &fileSize) == -1) {
            return buildPathRaw(aliasFid, path);
        }
    }

    return path;
}

// art_read_lst
// 0x419664
static int artReadList(const char* path, char** artListPtr, int* artListSizePtr)
{
    File* stream = fileOpen(path, "rt");
    if (stream == nullptr) {
        return -1;
    }

    int count = 0;
    char string[200];
    while (fileReadString(string, sizeof(string), stream)) {
        count++;
    }

    fileSeek(stream, 0, SEEK_SET);

    *artListSizePtr = count;

    char* artList = (char*)internal_malloc(ART_NAME_SIZE * count);
    *artListPtr = artList;
    if (artList == nullptr) {
        fileClose(stream);
        return -1;
    }

    while (fileReadString(string, sizeof(string), stream)) {
        char* brk = strpbrk(string, " ,;\r\t\n");
        if (brk != nullptr) {
            *brk = '\0';
        }

        strncpy(artList, string, ART_NAME_SIZE - 1);
        artList[ART_NAME_SIZE - 1] = '\0';

        artList += ART_NAME_SIZE;

        count--;
    }

    // Sanity check. There was a bug with uncompressed database file seek
    assert(count == 0);

    fileClose(stream);

    return 0;
}

// 0x419760
int artGetFramesPerSecond(Art* art)
{
    if (art == nullptr) {
        return 10;
    }

    return art->framesPerSecond == 0 ? 10 : art->framesPerSecond;
}

// 0x419778
int artGetActionFrame(Art* art)
{
    return art == nullptr ? -1 : art->actionFrame;
}

// 0x41978C
int artGetFrameCount(Art* art)
{
    return art == nullptr ? -1 : art->frameCount;
}

// 0x4197A0
int artGetWidth(Art* art, int frame, Rotation rotation)
{
    ArtFrame* frm;

    frm = artGetFrame(art, frame, rotation);
    if (frm == nullptr) {
        return -1;
    }

    return frm->width;
}

// 0x4197B8
int artGetHeight(Art* art, int frame, Rotation rotation)
{
    ArtFrame* frm;

    frm = artGetFrame(art, frame, rotation);
    if (frm == nullptr) {
        return -1;
    }

    return frm->height;
}

// 0x4197D4
int artGetSize(Art* art, int frame, Rotation rotation, int* widthPtr, int* heightPtr)
{
    ArtFrame* frm;

    frm = artGetFrame(art, frame, rotation);
    if (frm == nullptr) {
        if (widthPtr != nullptr) {
            *widthPtr = 0;
        }

        if (heightPtr != nullptr) {
            *heightPtr = 0;
        }

        return -1;
    }

    if (widthPtr != nullptr) {
        *widthPtr = frm->width;
    }

    if (heightPtr != nullptr) {
        *heightPtr = frm->height;
    }

    return 0;
}

// 0x419820
int artGetFrameOffsets(const Art* art, int frame, Rotation rotation, int* xPtr, int* yPtr)
{
    return artGetFrameData(art, frame, rotation, nullptr, nullptr, xPtr, yPtr) != nullptr ? 0 : -1;
}

// 0x41984C
int artGetRotationOffsets(Art* art, Rotation rotation, int* xPtr, int* yPtr)
{
    if (art == nullptr) {
        return -1;
    }

    *xPtr = art->xOffsets[rotation];
    *yPtr = art->yOffsets[rotation];

    return 0;
}

// 0x419870
unsigned char* artGetFrameData(Art* art, int frame, Rotation rotation)
{
    return artGetFrameData(art, frame, rotation, nullptr, nullptr, nullptr, nullptr);
}

unsigned char* artGetFrameData(const Art* art, int frame, Rotation rotation, int* widthPtr, int* heightPtr, int* xOffsetPtr, int* yOffsetPtr)
{
    ArtFrame* frm = artGetFrame(art, frame, rotation);
    if (frm == nullptr) {
        return nullptr;
    }

    if (widthPtr != nullptr) {
        *widthPtr = frm->width;
    }

    if (heightPtr != nullptr) {
        *heightPtr = frm->height;
    }

    if (xOffsetPtr != nullptr) {
        *xOffsetPtr = frm->x;
    }

    if (yOffsetPtr != nullptr) {
        *yOffsetPtr = frm->y;
    }

    return artFrameData(frm);
}

// 0x419880
ArtFrame* artGetFrame(const Art* art, int frame, Rotation rotation)
{
    if (!rotationIsValid(rotation)) {
        return nullptr;
    }

    if (art == nullptr) {
        return nullptr;
    }

    if (frame < 0 || frame >= art->frameCount) {
        return nullptr;
    }

    ArtFrame* frm = (ArtFrame*)((unsigned char*)art + sizeof(*art) + art->dataOffsets[rotation] + art->padding[rotation]);
    for (int index = 0; index < frame; index++) {
        frm = (ArtFrame*)((unsigned char*)frm + sizeof(*frm) + frm->size + paddingForSize(frm->size));
    }
    return frm;
}

ConstBuffer2D artGetFrameBuffer(const Art* art, int frame, Rotation rotation)
{
    int width = 0;
    int height = 0;
    unsigned char* data = artGetFrameData(art, frame, rotation, &width, &height, nullptr, nullptr);
    return { data, width, height };
}

// 0x419998
CritterFrameId _art_alias_num(CritterFrameId index)
{
    return _anon_alias[static_cast<int>(index)];
}

// 0x4199AC
int artCritterFrmIdShouldRun(const FrmId& frmId)
{
    if (frmId.objectType() == OBJ_TYPE_CRITTER && frmId.valid() && frmId.hasFid()) {
        return gArtCritterFidShoudRunData[frmId.frameId()];
    }

    return 0;
}

static bool artGetLocalizedPath(const char* basePath, const char** outPath)
{
    static char localizedPath[COMPAT_MAX_PATH];

    if (!gArtLanguageInitialized) {
        return false;
    }
    const char* pch = strchr(basePath, '\\');
    if (pch == nullptr) {
        pch = basePath;
    }
    snprintf(localizedPath, sizeof(localizedPath), "art\\%s\\%s", gArtLanguage, pch);
    *outPath = localizedPath;
    return true;
}

// 0x419A78
static int artCacheGetFileSize(const FrmId& frmId, int* sizePtr)
{
    int result = -1;

    const char* artFilePath = frmId.filePath();
    if (artFilePath != nullptr) {
        File* stream = nullptr;
        const char* openedPath = artFilePath;
        const char* localizedPath;
        if (artGetLocalizedPath(artFilePath, &localizedPath)) {
            stream = fileOpen(localizedPath, "rb");
            if (stream != nullptr) {
                openedPath = localizedPath;
            }
        }
        if (stream == nullptr) {
            stream = fileOpen(artFilePath, "rb");
        }

        if (stream != nullptr) {
            Art art;
            if (artReadHeader(&art, stream) == 0) {
                *sizePtr = artGetDataSize(&art);
                if (*sizePtr <= 0) {
                    debugPrint("ART ERROR: fid %d path %s returned invalid data size %d\n", frmId.fid(), artFilePath, *sizePtr);
                    *sizePtr = 0;
                } else {
                    result = 0;
                }
            } else {
                debugPrint("ART ERROR: rejected %s: invalid header\n", openedPath);
            }
            fileClose(stream);
        }
    }

    return result;
}

// 0x419B78
static int artCacheReadData(const FrmId& frmId, int* sizePtr, unsigned char* data)
{
    int result = -1;

    const char* artFileName = frmId.filePath();
    if (artFileName != nullptr) {
        bool loaded = false;
        const char* localizedPath;
        if (artGetLocalizedPath(artFileName, &localizedPath)) {
            if (artRead(localizedPath, data, *sizePtr) == 0) {
                loaded = true;
            }
        }

        if (!loaded) {
            if (artRead(artFileName, data, *sizePtr) == 0) {
                loaded = true;
            }
        }

        if (loaded) {
            *sizePtr = artGetDataSize((Art*)data);
            if (*sizePtr < 0) {
                debugPrint("ART ERROR: fid %d path %s read data returned negative size %d\n", frmId.fid(), artFileName, *sizePtr);
            }
            result = 0;
        } else {
            debugPrint("ART ERROR: failed to load ART data for fid %d path %s\n", frmId.fid(), artFileName);
        }
    }

    return result;
}

// 0x419C80
static void artCacheFreeImpl(void* ptr)
{
    internal_free(ptr);
}

// 0x419D60
static int artReadFrameData(unsigned char* data, size_t dataCapacity, File* stream, int count, int sourceSize, int* paddingPtr)
{
    size_t dataOffset = 0;
    int sourceOffset = 0;
    int padding = 0;
    for (int index = 0; index < count; index++) {
        ArtFrame frame;

        if (sourceSize - sourceOffset < static_cast<int>(sizeof(ArtFrame))) return -1;
        if (fileReadInt16(stream, &(frame.width)) == -1) return -1;
        if (fileReadInt16(stream, &(frame.height)) == -1) return -1;
        if (fileReadInt32(stream, &(frame.size)) == -1) return -1;
        if (fileReadInt16(stream, &(frame.x)) == -1) return -1;
        if (fileReadInt16(stream, &(frame.y)) == -1) return -1;
        sourceOffset += sizeof(ArtFrame);

        if (frame.width < 0
            || frame.height < 0
            || frame.size < 0
            || static_cast<size_t>(frame.width) * static_cast<size_t>(frame.height) != static_cast<size_t>(frame.size)
            || frame.size > sourceSize - sourceOffset) {
            return -1;
        }

        int framePadding = paddingForSize(frame.size);
        size_t frameDataSize = sizeof(ArtFrame) + static_cast<size_t>(frame.size) + framePadding;
        if (frameDataSize > dataCapacity - dataOffset) {
            return -1;
        }

        ArtFrame* destFrame = reinterpret_cast<ArtFrame*>(data + dataOffset);
        *destFrame = frame;
        if (frame.size > 0 && fileRead(data + dataOffset + sizeof(ArtFrame), frame.size, 1, stream) != 1) return -1;

        sourceOffset += frame.size;
        dataOffset += frameDataSize;
        padding += framePadding;
    }

    *paddingPtr = padding;

    return 0;
}

// 0x419E1C
static int artReadHeader(Art* art, File* stream)
{
    if (fileReadInt32(stream, &(art->version)) == -1) return -1;
    if (fileReadInt16(stream, &(art->framesPerSecond)) == -1) return -1;
    if (fileReadInt16(stream, &(art->actionFrame)) == -1) return -1;
    if (fileReadInt16(stream, &(art->frameCount)) == -1) return -1;
    if (fileReadInt16List(stream, art->xOffsets, ROTATION_COUNT) == -1) return -1;
    if (fileReadInt16List(stream, art->yOffsets, ROTATION_COUNT) == -1) return -1;
    if (fileReadInt32List(stream, art->dataOffsets, ROTATION_COUNT) == -1) return -1;
    if (fileReadInt32(stream, &(art->dataSize)) == -1) return -1;

    long frameDataOffset = fileTell(stream);
    int fileSize = fileGetSize(stream);
    if (frameDataOffset < 0 || fileSize < 0 || art->frameCount < 0) {
        return -1;
    }

    int payloadSize;
    if (fileSize != 0) {
        if (fileSize < frameDataOffset) {
            return -1;
        }

        payloadSize = fileSize - static_cast<int>(frameDataOffset);
        if (art->dataSize < 0) {
            return -1;
        }

        // The file payload is authoritative. Split directional art (.FR0-.FR5)
        // repeats the aggregate size of all six files in every header, while
        // some FRMs from Resurrection report the size of only the first
        // rotation. Frame reads below validate the actual payload in either
        // case.
        art->dataSize = payloadSize;
    } else {
        // The decompressed size is unavailable for gzip streams. Keep the header
        // size as the boundary; frame reads below still validate every source and
        // destination range and fail if the stream is truncated.
        if (art->dataSize <= 0) {
            return -1;
        }

        payloadSize = art->dataSize;
    }

    for (int rotation = 0; rotation < ROTATION_COUNT; rotation++) {
        if (art->dataOffsets[rotation] < 0
            || art->dataOffsets[rotation] > payloadSize
            || (rotation > 0 && art->dataOffsets[rotation] < art->dataOffsets[rotation - 1])) {
            return -1;
        }
    }

    return 0;
}

static bool artPathHasExtension(const char* path, const char* extension)
{
    size_t pathLength = strlen(path);
    size_t extensionLength = strlen(extension);
    if (pathLength < extensionLength) {
        return false;
    }

    return compat_stricmp(path + pathLength - extensionLength, extension) == 0;
}

static bool artReadFile(const char* path, std::vector<unsigned char>& data)
{
    int size = 0;
    if (dbGetFileSize(path, &size) != 0 || size <= 0) {
        return false;
    }

    data.resize(size);
    return dbGetFileContents(path, data.data()) == 0;
}

static bool artUnpackIndexedPngPixels(const std::vector<unsigned char>& indexedData, unsigned width, unsigned height, unsigned bitdepth, unsigned char* output)
{
    if (bitdepth != 8) {
        return false;
    }

    size_t pixelCount = static_cast<size_t>(width) * static_cast<size_t>(height);
    if (indexedData.size() < pixelCount) {
        return false;
    }

    memcpy(output, indexedData.data(), pixelCount);
    return true;
}

static bool artValidateIndexedPngHeader(const char* path, unsigned width, unsigned height, const LodePNGColorMode& color)
{
    if (color.colortype != LCT_PALETTE) {
        debugPrint("ART: PNG is not palette-indexed: %s\n", path);
        return false;
    }

    if (color.bitdepth != 8) {
        debugPrint("ART: indexed PNG bit depth must be 8: %s\n", path);
        return false;
    }

    if (width == 0 || height == 0 || width > SHRT_MAX || height > SHRT_MAX) {
        debugPrint("ART: invalid indexed PNG dimensions for %s: %ux%u\n", path, width, height);
        return false;
    }

    size_t pixelCount = static_cast<size_t>(width) * static_cast<size_t>(height);
    if (pixelCount > kMaxNamedPngPixels || pixelCount > INT_MAX) {
        debugPrint("ART: indexed PNG is too large: %s\n", path);
        return false;
    }

    return true;
}

static bool artIndexedPngHasSupportedTransparency(const LodePNGColorMode& color)
{
    if (!lodepng_has_palette_alpha(&color)) {
        return true;
    }

    for (size_t index = 0; index < color.palettesize; index++) {
        unsigned char alpha = color.palette[index * 4 + 3];
        if (index == 0) {
            // palette index 0 is allowed to be either fully transparent or fully opaque
            if (alpha != 0 && alpha != 255) {
                return false;
            }
        } else if (alpha != 255) {
            return false;
        }
    }

    return true;
}

static Art* artAllocateSingleFrame(int width, int height, unsigned char** frameDataPtr)
{
    if (width <= 0 || height <= 0 || width > SHRT_MAX || height > SHRT_MAX) {
        return nullptr;
    }

    size_t pixelCount = static_cast<size_t>(width) * static_cast<size_t>(height);
    if (pixelCount > kMaxNamedPngPixels || pixelCount > INT_MAX) {
        return nullptr;
    }

    if (pixelCount > static_cast<size_t>(INT_MAX) - sizeof(ArtFrame)) {
        return nullptr;
    }

    Art header = {};
    header.version = 4;
    header.framesPerSecond = 10;
    header.actionFrame = 0;
    header.frameCount = 1;
    // FRM dataSize excludes in-memory alignment padding; artGetDataSize adds
    // the padding needed by artGetFrame's adjusted frame offsets.
    header.dataSize = static_cast<int>(sizeof(ArtFrame) + pixelCount);

    int currentPadding = paddingForSize(sizeof(Art));
    for (Rotation rotation = ROTATION_FIRST; rotation < ROTATION_COUNT; rotation++) {
        header.dataOffsets[rotation] = 0;
        header.padding[rotation] = currentPadding;
    }

    int dataSize = artGetDataSize(&header);
    unsigned char* data = reinterpret_cast<unsigned char*>(internal_malloc(dataSize));
    if (data == nullptr) {
        return nullptr;
    }

    memset(data, 0, dataSize);
    Art* art = reinterpret_cast<Art*>(data);
    *art = header;

    ArtFrame* frame = reinterpret_cast<ArtFrame*>(data + sizeof(Art) + art->padding[0]);
    frame->width = static_cast<short>(width);
    frame->height = static_cast<short>(height);
    frame->size = static_cast<int>(pixelCount);
    frame->x = 0;
    frame->y = 0;

    *frameDataPtr = artFrameData(frame);
    return art;
}

static Art* artLoadIndexedPng(const char* path)
{
    std::vector<unsigned char> encoded;
    if (!artReadFile(path, encoded)) {
        return nullptr;
    }

    lodepng::State state;
    state.decoder.color_convert = 0;

    unsigned width = 0;
    unsigned height = 0;
    unsigned error = lodepng_inspect(&width, &height, &state, encoded.data(), encoded.size());
    if (error != 0) {
        debugPrint("ART: failed to inspect indexed PNG %s: %s\n", path, lodepng_error_text(error));
        return nullptr;
    }

    if (!artValidateIndexedPngHeader(path, width, height, state.info_png.color)) {
        return nullptr;
    }

    std::vector<unsigned char> indexedData;
    error = lodepng::decode(indexedData, width, height, state, encoded);
    if (error != 0) {
        debugPrint("ART: failed to decode indexed PNG %s: %s\n", path, lodepng_error_text(error));
        return nullptr;
    }

    if (!artIndexedPngHasSupportedTransparency(state.info_png.color)) {
        debugPrint("ART: indexed PNG transparency is unsupported, reserve palette index 0 instead: %s\n", path);
        return nullptr;
    }

    unsigned char* frameData = nullptr;
    Art* art = artAllocateSingleFrame(static_cast<int>(width), static_cast<int>(height), &frameData);
    if (art == nullptr) {
        return nullptr;
    }

    if (!artUnpackIndexedPngPixels(indexedData, width, height, state.info_png.color.bitdepth, frameData)) {
        debugPrint("ART: failed to read indexed PNG pixels: %s\n", path);
        internal_free(art);
        return nullptr;
    }

    return art;
}

static Art* artLoadPcx(const char* path)
{
    char mutablePath[COMPAT_MAX_PATH];
    strncpy(mutablePath, path, sizeof(mutablePath));
    mutablePath[sizeof(mutablePath) - 1] = '\0';

    int width = 0;
    int height = 0;
    unsigned char* pcxData = datafileRead(mutablePath, &width, &height);
    if (pcxData == nullptr) {
        return nullptr;
    }

    unsigned char* frameData = nullptr;
    Art* art = artAllocateSingleFrame(width, height, &frameData);
    if (art != nullptr) {
        memcpy(frameData, pcxData, static_cast<size_t>(width) * static_cast<size_t>(height));
    }

    internal_free(pcxData);
    return art;
}

static Art* artLoadFrm(const char* path)
{
    File* stream = fileOpen(path, "rb");
    if (stream == nullptr) {
        return nullptr;
    }

    Art header;
    if (artReadHeader(&header, stream) != 0) {
        debugPrint("ART ERROR: rejected %s: invalid header\n", path);
        fileClose(stream);
        return nullptr;
    }

    fileClose(stream);

    int dataSize = artGetDataSize(&header);
    if (dataSize <= 0) {
        debugPrint("ART ERROR: rejected %s: invalid data size %d\n", path, dataSize);
        return nullptr;
    }

    unsigned char* data = reinterpret_cast<unsigned char*>(internal_malloc(dataSize));
    if (data == nullptr) {
        return nullptr;
    }

    if (artRead(path, data, dataSize) != 0) {
        internal_free(data);
        return nullptr;
    }

    return reinterpret_cast<Art*>(data);
}

// NOTE: Original function was slightly different, but never used. Basically
// it's a memory allocating variant of `artRead` (which reads data into given
// buffer). This function is useful to load custom `frm` files since `Art` now
// needs more memory then it's on-disk size (due to memory padding).
//
// 0x419EC0
Art* artLoad(const char* path)
{
    if (path == nullptr) {
        return nullptr;
    }

    if (artPathHasExtension(path, ".png")) {
        return artLoadIndexedPng(path);
    }

    if (artPathHasExtension(path, ".pcx")) {
        return artLoadPcx(path);
    }

    Art* art = artLoadFrm(path);
    if (art != nullptr) {
        return art;
    }

    return nullptr;
}

static Art* artLoadLocalized(const char* path)
{
    const char* localizedPath;
    Art* result = artGetLocalizedPath(path, &localizedPath)
        ? artLoad(localizedPath)
        : nullptr;

    return result != nullptr ? result : artLoad(path);
}

// 0x419FC0
int artRead(const char* path, unsigned char* data, size_t size)
{
    if (path == nullptr || data == nullptr || size < sizeof(Art)) {
        return -1;
    }

    File* stream = fileOpen(path, "rb");
    if (stream == nullptr) {
        return -2;
    }

    Art* art = (Art*)data;
    if (artReadHeader(art, stream) != 0) {
        debugPrint("ART ERROR: rejected %s: invalid header\n", path);
        fileClose(stream);
        return -3;
    }

    int totalAllocSize = artGetDataSize(art);
    if (totalAllocSize <= 0 || static_cast<size_t>(totalAllocSize) > size) {
        debugPrint("ART ERROR: artRead computed invalid totalAllocSize %d for %s\n", totalAllocSize, path);
        fileClose(stream);
        return -5;
    }

    long frameDataOffset = fileTell(stream);
    if (frameDataOffset < 0) {
        debugPrint("ART ERROR: rejected %s: invalid frame data offset\n", path);
        fileClose(stream);
        return -5;
    }

    int currentPadding = paddingForSize(sizeof(Art));
    int previousPadding = 0;

    for (int index = 0; index < ROTATION_COUNT; index++) {
        art->padding[index] = currentPadding;

        if (index == 0 || art->dataOffsets[index - 1] != art->dataOffsets[index]) {
            art->padding[index] += previousPadding;
            currentPadding += previousPadding;

            int nextDataOffset = art->dataSize;
            for (int nextIndex = index + 1; nextIndex < ROTATION_COUNT; nextIndex++) {
                if (art->dataOffsets[nextIndex] != art->dataOffsets[index]) {
                    nextDataOffset = art->dataOffsets[nextIndex];
                    break;
                }
            }

            size_t destOffset = sizeof(Art) + art->dataOffsets[index] + art->padding[index];
            if (destOffset > static_cast<size_t>(totalAllocSize)
                || fileSeek(stream, frameDataOffset + art->dataOffsets[index], SEEK_SET) == -1
                || artReadFrameData(data + destOffset,
                       totalAllocSize - destOffset,
                       stream,
                       art->frameCount,
                       nextDataOffset - art->dataOffsets[index],
                       &previousPadding)
                    != 0) {
                debugPrint("ART ERROR: rejected %s: invalid frame data for rotation %d\n", path, index);
                fileClose(stream);
                return -5;
            }
        }
    }

    fileClose(stream);
    return 0;
}

// NOTE: Unused.
//
// 0x41A070
int artWriteFrameData(unsigned char* data, File* stream, int count)
{
    unsigned char* ptr = data;
    for (int index = 0; index < count; index++) {
        ArtFrame* frame = (ArtFrame*)ptr;

        if (fileWriteInt16(stream, frame->width) == -1) return -1;
        if (fileWriteInt16(stream, frame->height) == -1) return -1;
        if (fileWriteInt32(stream, frame->size) == -1) return -1;
        if (fileWriteInt16(stream, frame->x) == -1) return -1;
        if (fileWriteInt16(stream, frame->y) == -1) return -1;
        if (fileWrite(ptr + sizeof(ArtFrame), frame->size, 1, stream) != 1) return -1;

        ptr += sizeof(ArtFrame) + frame->size;
        ptr += paddingForSize(frame->size);
    }

    return 0;
}

// NOTE: Unused.
//
// 0x41A138
int artWriteHeader(Art* art, File* stream)
{
    if (fileWriteInt32(stream, art->version) == -1) return -1;
    if (fileWriteInt16(stream, art->framesPerSecond) == -1) return -1;
    if (fileWriteInt16(stream, art->actionFrame) == -1) return -1;
    if (fileWriteInt16(stream, art->frameCount) == -1) return -1;
    if (fileWriteInt16List(stream, art->xOffsets, ROTATION_COUNT) == -1) return -1;
    if (fileWriteInt16List(stream, art->yOffsets, ROTATION_COUNT) == -1) return -1;
    if (fileWriteInt32List(stream, art->dataOffsets, ROTATION_COUNT) == -1) return -1;
    if (fileWriteInt32(stream, art->dataSize) == -1) return -1;

    return 0;
}

// NOTE: Unused.
//
// 0x41A1E8
int artWrite(const char* path, unsigned char* data)
{
    if (data == nullptr) {
        return -1;
    }

    File* stream = fileOpen(path, "wb");
    if (stream == nullptr) {
        return -1;
    }

    Art* art = (Art*)data;
    if (artWriteHeader(art, stream) == -1) {
        fileClose(stream);
        return -1;
    }

    for (int index = 0; index < ROTATION_COUNT; index++) {
        if (index == 0 || art->dataOffsets[index - 1] != art->dataOffsets[index]) {
            if (artWriteFrameData(data + sizeof(Art) + art->dataOffsets[index] + art->padding[index], stream, art->frameCount) != 0) {
                fileClose(stream);
                return -1;
            }
        }
    }

    fileClose(stream);
    return 0;
}

static int artGetDataSize(const Art* art)
{
    if (art->dataSize < 0 || art->frameCount < 0) {
        return -1;
    }

    size_t dataSize = sizeof(*art) + static_cast<size_t>(art->dataSize);

    for (int index = 0; index < ROTATION_COUNT; index++) {
        if (index == 0 || art->dataOffsets[index - 1] != art->dataOffsets[index]) {
            // Assume worst case - every frame is unaligned and need
            // max padding.
            dataSize += static_cast<size_t>(sizeof(int) - 1) * art->frameCount;
        }
    }

    return dataSize <= INT_MAX ? static_cast<int>(dataSize) : -1;
}

static int paddingForSize(int size)
{
    return (sizeof(int) - size % sizeof(int)) % sizeof(int);
}

class NamedCacheEntry {
public:
    explicit NamedCacheEntry(ArtPtr&& art);

    const Art* art() const { return _art.get(); }

    unsigned int mru = 0;

private:
    ArtPtr _art;
};

NamedCacheEntry::NamedCacheEntry(ArtPtr&& art)
    : _art(std::move(art))
{
}

std::shared_ptr<NamedCacheEntry> artLockNamedFrameData(const char* path)
{
    auto it = gNamedArtCache.find(path);
    if (it != gNamedArtCache.end()) {
        it->second->mru = ++gNamedArtCacheMruCounter;
        return it->second;
    }

    Art* art = artLoadLocalized(path);
    if (!art) return nullptr;

    if (gNamedArtCacheMruCounter == UINT_MAX) {
        // This looks complicated, but it should happen rarely and needed to preserve mru order.
        std::vector<NamedCacheEntry*> sorted;
        sorted.reserve(gNamedArtCache.size());
        for (auto& [key, e] : gNamedArtCache) {
            sorted.push_back(e.get());
        }
        std::sort(sorted.begin(), sorted.end(), [](auto* a, auto* b) { return a->mru < b->mru; });
        unsigned int mru = 0;
        for (auto* e : sorted) {
            e->mru = mru++;
        }
        gNamedArtCacheMruCounter = mru;
    }

    auto entry = std::make_shared<NamedCacheEntry>(ArtPtr(art));
    entry->mru = ++gNamedArtCacheMruCounter;

    gNamedArtCacheCurrentBytes += artGetDataSize(art);

    // Evict LRU entries if over soft limit (post-insertion)
    while (gNamedArtCacheCurrentBytes > kNamedCacheMaxBytes) {
        unsigned int lowestMru = UINT_MAX;
        auto evictIt = gNamedArtCache.end();
        for (auto iter = gNamedArtCache.begin(); iter != gNamedArtCache.end(); ++iter) {
            if (iter->second.use_count() == 1 && iter->second->mru < lowestMru) {
                lowestMru = iter->second->mru;
                evictIt = iter;
            }
        }

        if (evictIt == gNamedArtCache.end()) {
            break;
        }

        gNamedArtCacheCurrentBytes -= artGetDataSize(evictIt->second->art());
        gNamedArtCache.erase(evictIt);
    }

    return gNamedArtCache.emplace(path, std::move(entry)).first->second;
}

FrmId::FrmId(CritterFrameId critter, AnimationType animType, WeaponAnimation weaponAnimation, Rotation rotation)
    : FrmId(
          OBJ_TYPE_CRITTER,
          buildObjectFid(OBJ_TYPE_CRITTER, static_cast<int>(critter), animType, weaponAnimation, rotation),
          static_cast<int>(critter),
          nullptr)
{
}

FrmId::FrmId(ObjectType objectType, int frmId, AnimationType animType, WeaponAnimation weaponAnimation, Rotation rotation)
    : FrmId(
          objectType,
          buildObjectFid(objectType, frmId, animType, weaponAnimation, rotation),
          frmId,
          nullptr)
{
    assert(objectTypeIsValid(objectType));
}

FrmId::FrmId(Object* object, AnimationType animType, WeaponAnimation weaponAnimation, Rotation rotation)
    : FrmId(
          object == nullptr ? OBJ_TYPE_INVALID : objectTypeFromFid(object->fid),
          object == nullptr ? kEmptyFid : buildObjectFid(objectTypeFromFid(object->fid), frameIdFromFid(object->fid), animType, weaponAnimation, rotation),
          object == nullptr ? kInvalidFrameId : object->fid,
          nullptr)
{
}

FrmId::FrmId(Object* object, WeaponAnimation weaponAnimation, Rotation rotation)
    : FrmId(
          object == nullptr ? OBJ_TYPE_INVALID : objectTypeFromFid(object->fid),
          object == nullptr ? kEmptyFid : buildObjectFid(objectTypeFromFid(object->fid), frameIdFromFid(object->fid), animationTypeFromFid(object->fid), weaponAnimation, rotation),
          object == nullptr ? kInvalidFrameId : object->fid,
          nullptr)
{
}

FrmId::FrmId(Object* object, AnimationType animType, WeaponAnimation weaponAnimation)
    : FrmId(
          object == nullptr ? OBJ_TYPE_INVALID : objectTypeFromFid(object->fid),
          object == nullptr ? kEmptyFid : buildObjectFid(objectTypeFromFid(object->fid), frameIdFromFid(object->fid), animType, weaponAnimation, rotationFromFid(object->fid)),
          object == nullptr ? kInvalidFrameId : object->fid,
          nullptr)
{
}

FrmId::FrmId(Object* object, AnimationType animType, Rotation rotation)
    : FrmId(
          object == nullptr ? OBJ_TYPE_INVALID : objectTypeFromFid(object->fid),
          object == nullptr ? kEmptyFid : buildObjectFid(objectTypeFromFid(object->fid), frameIdFromFid(object->fid), animType, weaponAnimationFromFid(object->fid), rotation),
          object == nullptr ? kInvalidFrameId : object->fid,
          nullptr)
{
}

FrmId::FrmId(Object* object, AnimationType animType)
    : FrmId(
          object == nullptr ? OBJ_TYPE_INVALID : objectTypeFromFid(object->fid),
          object == nullptr ? kEmptyFid : buildObjectFid(objectTypeFromFid(object->fid), frameIdFromFid(object->fid), animType, weaponAnimationFromFid(object->fid), rotationFromFid(object->fid)),
          object == nullptr ? kInvalidFrameId : object->fid,
          nullptr)
{
}

// 0x419C88
// animType doesn't have to be of AnimationType enum only but also HeadAnimation
// weaponCode doesn't have to be WeaponAnimation enum only but also Fidget or flags
int FrmId::buildObjectFid(ObjectType objectType, int frmId, AnimationType animType, WeaponAnimation weaponAnimation, Rotation rotation)
{
    // Always use rotation 0 (NE) for non-critters, for certain critter animations.
    // For other critter animations, check if art for the given rotation exists, if not try rotation 1 (E) and if that also doesn't exist, then default to 0 (NE).
    if (objectType != OBJ_TYPE_CRITTER
        || animType == ANIM_FIRE_DANCE
        || animType < ANIM_FALL_BACK
        || animType > ANIM_FALL_FRONT_BLOOD) {
        rotation = ROTATION_NE;
    } else if (!exist(buildFid(OBJ_TYPE_CRITTER, frmId, animType, static_cast<unsigned char>(weaponAnimation), rotation))) {
        rotation = rotation != ROTATION_E
                && exist(buildFid(OBJ_TYPE_CRITTER, frmId, animType, static_cast<unsigned char>(weaponAnimation), ROTATION_E))
            ? ROTATION_E
            : ROTATION_NE;
    }

    return buildFid(objectType, frmId, animType, static_cast<unsigned char>(weaponAnimation), rotation);
}

// 0x4198C8
bool FrmId::exist(int fid)
{
    return fid > kEmptyFid && exist(fid, _art_name);
}

bool FrmId::exist(int fid, char* path)
{
    bool result = false;

    if (fid > kEmptyFid) {
        const char* filePath = buildPath(fid, path);
        if (filePath != nullptr) {
            int fileSize;
            if (dbGetFileSize(filePath, &fileSize) != -1) {
                result = true;
            }
        }
    }

    return result;
}

// 0x4199D4
int FrmId::buildAliasFid(int fid)
{
    if (fid <= FrmId::kEmptyFid || objectTypeFromFid(fid) != OBJ_TYPE_CRITTER) {
        return FrmId::kEmptyFid;
    }

    AnimationType anim = animationTypeFromFid(fid);
    if (anim == ANIM_ELECTRIFY
        || anim == ANIM_CHARRED_BODY
        || anim == ANIM_BURNED_TO_NOTHING
        || anim == ANIM_ELECTRIFIED_TO_NOTHING
        || anim == ANIM_ELECTRIFY_SF
        || anim == ANIM_CHARRED_BODY_SF
        || anim == ANIM_BURNED_TO_NOTHING_SF
        || anim == ANIM_ELECTRIFIED_TO_NOTHING_SF
        || anim == ANIM_FIRE_DANCE
        || anim == ANIM_CALLED_SHOT_PIC) {
        CritterFrameId aliasedFrameId = _anon_alias[frameIdFromFid(fid)];
        return buildFid(
            OBJ_TYPE_CRITTER,
            static_cast<int>(aliasedFrameId),
            anim,
            static_cast<unsigned char>(weaponAnimationFromFid(fid)),
            rotationFromFid(fid));
    }

    return FrmId::kEmptyFid;
}

FrmImage::FrmImage()
{
    _key = nullptr;
    _data = nullptr;
    _width = 0;
    _height = 0;
    _xOffset = 0;
    _yOffset = 0;
}

FrmImage::~FrmImage()
{
    unlock();
}

FrmImage::FrmImage(FrmImage&& other) noexcept
    : _namedKey(std::move(other._namedKey))
    , _key(other._key)
    , _data(other._data)
    , _width(other._width)
    , _height(other._height)
    , _xOffset(other._xOffset)
    , _yOffset(other._yOffset)
{
    other.resetInternal();
}

FrmImage& FrmImage::operator=(FrmImage&& other) noexcept
{
    if (this != &other) {
        unlock();
        _namedKey = std::move(other._namedKey);
        _key = other._key;
        _data = other._data;
        _width = other._width;
        _height = other._height;
        _xOffset = other._xOffset;
        _yOffset = other._yOffset;

        other.resetInternal();
    }
    return *this;
}

bool FrmImage::lock(const FrmId& frmId, int frame, Rotation rotation)
{
    if (frmId.fid() >= 0) {
        return lock(frmId.fid(), frame, rotation);
    }
    if (frmId.filePath() != nullptr) {
        return frmId.hasObjectType()
            ? lock(frmId.objectType(), frmId.filePath(), frame, rotation)
            : lock(frmId.filePath(), frame, rotation);
    }
    return false;
}

bool FrmImage::lock(unsigned int fid, int frame, Rotation rotation)
{
    if (isLocked()) {
        return false;
    }

    Art* art = artLock(fid, &_key);
    if (art == nullptr) {
        return false;
    }

    if (!setFrame(art, frame, rotation)) {
        unlock();
        return false;
    }

    return true;
}

bool FrmImage::lock(const char* frmPath, int frame, Rotation direction)
{
    if (isLocked()) {
        return false;
    }

    _namedKey = artLockNamedFrameData(frmPath);
    if (!_namedKey) return false;

    if (!setFrame(_namedKey->art(), frame, direction)) {
        unlock();
        return false;
    }

    return true;
}

bool FrmImage::lock(ObjectType objType, const char* frmRelativePath, int frame, Rotation rotation)
{
    if (!objectTypeIsValid(objType)) {
        return false;
    }
    snprintf(_art_name, sizeof(_art_name), "%s%s%s\\%s", _cd_path_base, "art\\", gArtListDescriptions[objType].name, frmRelativePath);
    return lock(_art_name, frame, rotation);
}

void FrmImage::unlock()
{
    if (_key != nullptr) {
        artUnlock(_key);
    }
    resetInternal();
}

void FrmImage::resetInternal()
{
    _namedKey = nullptr;
    _key = nullptr;
    _data = nullptr;
    _width = 0;
    _height = 0;
    _xOffset = 0;
    _yOffset = 0;
}

bool FrmImage::setFrame(const Art* art, int frame, Rotation rotation)
{
    unsigned char* data = artGetFrameData(art, frame, rotation, &_width, &_height, nullptr, nullptr);
    if (data == nullptr) {
        return false;
    }

    _xOffset = art->xOffsets[rotation];
    _yOffset = art->yOffsets[rotation];
    _data = data;
    return true;
}

} // namespace fallout
