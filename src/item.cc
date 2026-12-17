#include "item.h"

#include <string.h>

#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "animation_defs.h"
#include "art.h"
#include "art_defs.h"
#include "automap.h"
#include "combat.h"
#include "content_config.h"
#include "critter.h"
#include "debug.h"
#include "display_monitor.h"
#include "game.h"
#include "game_vars.h"
#include "interface.h"
#include "interpreter_extra.h"
#include "inventory.h"
#include "light.h"
#include "map.h"
#include "memory.h"
#include "message.h"
#include "object.h"
#include "party_member.h"
#include "perk.h"
#include "platform_compat.h"
#include "proto.h"
#include "proto_instance.h"
#include "queue.h"
#include "random.h"
#include "scripts.h"
#include "sfall_config.h"
#include "sfall_script_hooks.h"
#include "skill.h"
#include "stat.h"
#include "string_utils.h"
#include "tile.h"
#include "trait.h"
#include "trait_defs.h"

namespace fallout {

#define ADDICTION_COUNT (9)

// Max number of books that can be loaded from books.ini. This limit is imposed
// by Sfall.
#define BOOKS_MAX 50

static int _item_load_(File* stream);
static void _item_compact(int inventoryItemIndex, Inventory* inventory);
static int itemRemoveInternal(Object* owner, Object* itemToRemove, int quantity, RemoveInventoryObjectHookReason reason, Object* target, bool runHook = true);
static int _item_move_func(Object* source, Object* target, Object* item, int quantity, bool force);
static bool _item_identical(Object* item1, Object* item2);
static int stealthBoyTurnOn(Object* object);
static int stealthBoyTurnOff(Object* critter, Object* item);
static int _insert_drug_effect(Object* critter, Object* item, int duration, Stat* stats, int* mods);
static void _perform_drug_effect(Object* critter, Stat* stats, int* mods, bool isImmediate);
static bool _drug_effect_allowed(Object* critter, const ProtoId& protoId);
static int _insert_withdrawal(Object* obj, int active, int duration, Perk perk, const ProtoId& protoId);
static WithdrawalEvent* withdrawalGetEvent(Object* obj, const ProtoId& protoId);
static int _item_wd_clear_all(Object* obj, void* data);
static int itemClearJetWithdrawal(Object* obj, void* data);
static void performWithdrawalStart(Object* obj, Perk perk, const ProtoId& protoId);
static void performWithdrawalEnd(Object* obj, Perk perk);
static int drugGetAddictionGvarByProtoId(const ProtoId& drugProtoId);
static void dudeSetAddiction(const ProtoId& drugProtoId);
static void dudeClearAddiction(const ProtoId& drugProtoId);
static bool dudeIsAddicted(const ProtoId& drugProtoId);

static void booksInit();
static void booksInitVanilla();
static void booksInitCustom();
static void booksAdd(const ProtoId& bookProtoId, int messageId, Skill skill);
static void booksExit();

static void explosionsInit();
static void explosionsReset();
static void explosionsExit();

static void healingItemsInit();

typedef struct DrugDescription {
    int drugPid;
    int gvar;
    int maxActiveEffects;
} DrugDescription;

typedef struct BookDescription {
    int bookPid;
    int messageId;
    Skill skill;
} BookDescription;

typedef struct ExplosiveDescription {
    int pid;
    int activePid;
    int minDamage;
    int maxDamage;
} ExplosiveDescription;

// 0x509FFC aItem_1
static char _aItem_1[] = "<item>";

// Maps weapon extended flags to skill.
//
// 0x519160 attack_skill
static const Skill _attack_skill[9] = {
    SKILL_INVALID,
    SKILL_UNARMED,
    SKILL_UNARMED,
    SKILL_MELEE_WEAPONS,
    SKILL_MELEE_WEAPONS,
    SKILL_THROWING,
    SKILL_SMALL_GUNS,
    SKILL_SMALL_GUNS,
    SKILL_SMALL_GUNS,
};

// A map of item's extendedFlags to animation.
//
// 0x519184 attack_anim
static const AnimationType _attack_anim[9] = {
    ANIM_STAND,
    ANIM_THROW_PUNCH,
    ANIM_KICK_LEG,
    ANIM_SWING_ANIM,
    ANIM_THRUST_ANIM,
    ANIM_THROW_ANIM,
    ANIM_FIRE_SINGLE,
    ANIM_FIRE_BURST,
    ANIM_FIRE_CONTINUOUS,
};

// Maps weapon extended flags to weapon class
//
// 0x5191A8 attack_subtype
static const AttackType _attack_subtype[9] = {
    ATTACK_TYPE_NONE, // 0 // None
    ATTACK_TYPE_UNARMED, // 1 // Punch // Brass Knuckles, Power First
    ATTACK_TYPE_UNARMED, // 2 // Kick?
    ATTACK_TYPE_MELEE, // 3 // Swing //  Sledgehammer (prim), Club, Knife (prim), Spear (prim), Crowbar
    ATTACK_TYPE_MELEE, // 4 // Thrust // Sledgehammer (sec), Knife (sec), Spear (sec)
    ATTACK_TYPE_THROW, // 5 // Throw // Rock,
    ATTACK_TYPE_RANGED, // 6 // Single // 10mm SMG (prim), Rocket Launcher, Hunting Rifle, Plasma Rifle, Laser Pistol
    ATTACK_TYPE_RANGED, // 7 // Burst // 10mm SMG (sec), Minigun
    ATTACK_TYPE_RANGED, // 8 // Continous // Only: Flamer, Improved Flamer, Flame Breath
};

// 0x5191CC drugInfoList
static DrugDescription gDrugDescriptions[ADDICTION_COUNT] = {
    { ProtoId(ItemProtoTypeId::NukaCola).pid(), GVAR_NUKA_COLA_ADDICT, 0 },
    { ProtoId(ItemProtoTypeId::Buffout).pid(), GVAR_BUFF_OUT_ADDICT, 4 },
    { ProtoId(ItemProtoTypeId::Mentats).pid(), GVAR_MENTATS_ADDICT, 4 },
    { ProtoId(ItemProtoTypeId::Psycho).pid(), GVAR_PSYCHO_ADDICT, 4 },
    { ProtoId(ItemProtoTypeId::Radaway).pid(), GVAR_RADAWAY_ADDICT, 0 },
    { ProtoId(ItemProtoTypeId::Beer).pid(), GVAR_ALCOHOL_ADDICT, 0 },
    { ProtoId(ItemProtoTypeId::Booze).pid(), GVAR_ALCOHOL_ADDICT, 0 },
    { ProtoId(ItemProtoTypeId::Jet).pid(), GVAR_ADDICT_JET, 4 },
    { ProtoId(ItemProtoTypeId::DeckOfTragicCards).pid(), GVAR_ADDICT_TRAGIC, 0 },
};

// 0x519238 name_item
static char* _name_item = _aItem_1;

// item.msg
//
// 0x59E980 item_message_file
static MessageList gItemsMessageList;

// 0x59E988 wd_onset
static int _wd_onset;

// 0x59E98C wd_obj
static Object* _wd_obj;

// 0x59E990 wd_gvar
static int _wd_gvar;

static std::vector<BookDescription> gBooks;
static bool gExplosionEmitsLight;
static int gGrenadeExplosionRadius;
static int gRocketExplosionRadius;
static int gDynamiteMinDamage;
static int gDynamiteMaxDamage;
static int gPlasticExplosiveMinDamage;
static int gPlasticExplosiveMaxDamage;
static std::vector<ExplosiveDescription> gExplosives;
static Rotation gExplosionStartRotation;
static Rotation gExplosionEndRotation;
static MiscFrmId gExplosionFrmId;
static int gExplosionRadius;
static DamageType gExplosionDamageType;
static int gExplosionMaxTargets;
static int gHealingItemPids[HEALING_ITEM_COUNT];
static std::unordered_set<int> forcedAimedShotPids;
static std::unordered_set<int> disabledAimedShotPids;

// 0x4770E0
int itemsInit()
{
    if (!messageListInit(&gItemsMessageList)) {
        return -1;
    }

    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "%s%s", gGameMsgPath, "item.msg");

    if (!messageListLoad(&gItemsMessageList, path)) {
        return -1;
    }

    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_ITEM, &gItemsMessageList);

    // SFALL
    booksInit();
    explosionsInit();
    healingItemsInit();

    return 0;
}

// 0x477144
static std::unordered_map<int, int> gDrugNumEffectsOverrides;
static std::unordered_map<int, int> gDrugAddictTimeOffOverrides;

static bool isKnownDrugPid(int pid)
{
    for (int index = 0; index < ADDICTION_COUNT; index++) {
        if (gDrugDescriptions[index].drugPid == pid) {
            return true;
        }
    }
    return false;
}

int drugSetNumEffects(int pid, int numEffects)
{
    if (!isKnownDrugPid(pid)) {
        return -1;
    }
    if (numEffects < 0) {
        numEffects = 0;
    }
    gDrugNumEffectsOverrides[pid] = numEffects;
    return 0;
}

int drugSetAddictTimeOff(int pid, int time)
{
    if (!isKnownDrugPid(pid)) {
        return -1;
    }
    if (time < 0) {
        time = 0;
    }
    gDrugAddictTimeOffOverrides[pid] = time;
    return 0;
}

void itemsReset()
{
    // SFALL
    aimedShotOverridesReset();
    explosionsReset();
    gDrugNumEffectsOverrides.clear();
    gDrugAddictTimeOffOverrides.clear();
}

// 0x477148
void itemsExit()
{
    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_ITEM, nullptr);
    messageListFree(&gItemsMessageList);

    // SFALL
    booksExit();
    explosionsExit();
}

// NOTE: Collapsed.
//
// 0x477154
static int _item_load_(File* stream)
{
    return 0;
}

// NOTE: Uncollapsed 0x477154.
int itemsLoad(File* stream)
{
    return _item_load_(stream);
}

// NOTE: Uncollapsed 0x477154.
int itemsSave(File* stream)
{
    return _item_load_(stream);
}

// 0x477158
int itemAttemptAdd(Object* owner, Object* itemToAdd, int quantity)
{
    if (quantity < 1) {
        return -1;
    }

    ObjectType parentType = FrmId(owner).objectType();
    if (parentType == OBJ_TYPE_ITEM) {
        ItemType itemType = itemGetType(owner);
        if (itemType == ITEM_TYPE_CONTAINER) {
            // NOTE: Uninline.
            int sizeToAdd = itemGetSize(itemToAdd);
            sizeToAdd *= quantity;

            int currentSize = containerGetTotalSize(owner);
            int maxSize = containerGetMaxSize(owner);
            if (currentSize + sizeToAdd > maxSize) {
                return -6;
            }

            Object* containerOwner = objectGetOwner(owner);
            if (containerOwner != nullptr) {
                if (FrmId(containerOwner).objectType() == OBJ_TYPE_CRITTER) {
                    int weightToAdd = itemGetWeight(itemToAdd);
                    weightToAdd *= quantity;

                    int currentWeight = objectGetInventoryWeight(containerOwner);
                    int maxWeight = critterGetStat(containerOwner, STAT_CARRY_WEIGHT);
                    if (currentWeight + weightToAdd > maxWeight) {
                        return -6;
                    }
                }
            }
        } else if (itemType == ITEM_TYPE_MISC) {
            // NOTE: Uninline.
            const ProtoId powerTypeProtoId = miscItemGetPowerTypeProtoId(owner);
            if (powerTypeProtoId != ProtoId(itemToAdd)) {
                return -1;
            }
        } else {
            return -1;
        }
    } else if (parentType == OBJ_TYPE_CRITTER) {
        if (critterGetBodyType(owner) != BODY_TYPE_BIPED) {
            // SFALL: Fix for being unable to plant items on non-biped critters
            // with the "Barter" flag set (e.g. Skynet and Goris).
            Proto* proto;
            if (protoGetProto(owner, &proto) == -1) {
                return -5;
            }

            if ((proto->critter.data.flags & CRITTER_BARTER) == CRITTER_NONE) {
                return -5;
            }
        }

        int weightToAdd = itemGetWeight(itemToAdd);
        weightToAdd *= quantity;

        int currentWeight = objectGetInventoryWeight(owner);
        int maxWeight = critterGetStat(owner, STAT_CARRY_WEIGHT);
        if (currentWeight + weightToAdd > maxWeight) {
            return -6;
        }
    }

    return itemAdd(owner, itemToAdd, quantity);
}

// 0x4772B8 item_add_force
int itemAdd(Object* owner, Object* itemToAdd, int quantity)
{
    if (quantity < 1) {
        return -1;
    }

    Inventory* inventory = &(owner->data.inventory);

    int index;
    for (index = 0; index < inventory->length; index++) {
        if (_item_identical(inventory->items[index].item, itemToAdd) != 0) {
            break;
        }
    }

    if (index == inventory->length) {
        if (inventory->length == inventory->capacity || inventory->items == nullptr) {
            InventoryItem* inventoryItems = (InventoryItem*)internal_realloc(inventory->items, sizeof(InventoryItem) * (inventory->capacity + 10));
            if (inventoryItems == nullptr) {
                return -1;
            }

            inventory->items = inventoryItems;
            inventory->capacity += 10;
        }

        inventory->items[inventory->length].item = itemToAdd;
        inventory->items[inventory->length].quantity = quantity;

        if (ProtoId(itemToAdd) == ItemProtoTypeId::ActivatedStealthBoy) {
            if ((itemToAdd->flags & OBJECT_IN_ANY_HAND) != OBJECT_NONE) {
                // NOTE: Uninline.
                stealthBoyTurnOn(owner);
            }
        }

        inventory->length++;
        itemToAdd->owner = owner;

        return 0;
    }

    if (itemToAdd == inventory->items[index].item) {
        debugPrint("Warning! Attempt to add same item twice in item_add()\n");
        return 0;
    }

    if (itemGetType(itemToAdd) == ITEM_TYPE_AMMO) {
        // NOTE: Uninline.
        int ammoQuantityToAdd = ammoGetQuantity(itemToAdd);

        int ammoQuantity = ammoGetQuantity(inventory->items[index].item);

        // NOTE: Uninline.
        int capacity = ammoGetCapacity(itemToAdd);

        ammoQuantity += ammoQuantityToAdd;
        if (ammoQuantity > capacity) {
            ammoSetQuantity(itemToAdd, ammoQuantity - capacity);
            inventory->items[index].quantity++;
        } else {
            ammoSetQuantity(itemToAdd, ammoQuantity);
        }

        inventory->items[index].quantity += quantity - 1;
    } else {
        inventory->items[index].quantity += quantity;
    }

    objectDestroy(inventory->items[index].item, nullptr);
    inventory->items[index].item = itemToAdd;
    itemToAdd->owner = owner;

    return 0;
}

// 0x477490
int itemRemove(Object* owner, Object* itemToRemove, int quantity)
{
    return itemRemoveInternal(owner, itemToRemove, quantity, RemoveInventoryObjectHookReason::ItemRemovedInventory, nullptr);
}

int itemRemoveWithReason(Object* owner, Object* itemToRemove, int quantity, RemoveInventoryObjectHookReason reason, Object* target)
{
    return itemRemoveInternal(owner, itemToRemove, quantity, reason, target);
}

int itemRemoveQuietly(Object* owner, Object* itemToRemove, int quantity)
{
    return itemRemoveInternal(owner, itemToRemove, quantity, RemoveInventoryObjectHookReason::ItemRemovedInventory, nullptr, false);
}

static int itemRemoveInternal(Object* owner, Object* itemToRemove, int quantity, RemoveInventoryObjectHookReason reason, Object* target, bool runHook)
{
    Inventory* inventory = &(owner->data.inventory);
    Object* item1 = critterGetItem1(owner);
    Object* item2 = critterGetItem2(owner);

    int index = 0;
    for (; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        if (inventoryItem->item == itemToRemove) {
            break;
        }

        if (itemGetType(inventoryItem->item) == ITEM_TYPE_CONTAINER) {
            if (itemRemoveInternal(inventoryItem->item, itemToRemove, quantity, RemoveInventoryObjectHookReason::SubContainer, nullptr, runHook) == 0) {
                return 0;
            }
        }
    }

    if (index == inventory->length) {
        return -1;
    }

    InventoryItem* inventoryItem = &(inventory->items[index]);
    if (inventoryItem->quantity < quantity) {
        return -1;
    }

    if (runHook) {
        scriptHooks_RemoveInventoryObject(owner, itemToRemove, quantity, reason, target);
    }

    if (inventoryItem->quantity == quantity) {
        // NOTE: Uninline.
        _item_compact(index, inventory);
    } else {
        // TODO: Not sure about this line.
        if (_obj_copy(&(inventoryItem->item), itemToRemove) == -1) {
            return -1;
        }

        _obj_disconnect(inventoryItem->item, nullptr);

        inventoryItem->quantity -= quantity;

        if (itemGetType(itemToRemove) == ITEM_TYPE_AMMO) {
            int capacity = ammoGetCapacity(itemToRemove);
            ammoSetQuantity(inventoryItem->item, capacity);
        }
    }

    if (ProtoId(itemToRemove) == ItemProtoTypeId::StealthBoy || ProtoId(itemToRemove) == ItemProtoTypeId::ActivatedStealthBoy) {
        if (itemToRemove == item1 || itemToRemove == item2) {
            Object* owner = objectGetOwner(itemToRemove);
            if (owner != nullptr) {
                stealthBoyTurnOff(owner, itemToRemove);
            }
        }
    }

    itemToRemove->owner = nullptr;
    itemToRemove->flags &= ~OBJECT_EQUIPPED;

    return 0;
}

// NOTE: Inlined.
//
// 0x4775D8
static void _item_compact(int inventoryItemIndex, Inventory* inventory)
{
    for (int index = inventoryItemIndex + 1; index < inventory->length; index++) {
        InventoryItem* prev = &(inventory->items[index - 1]);
        InventoryItem* curr = &(inventory->items[index]);
        memcpy(prev, curr, sizeof(*prev));
    }
    inventory->length--;
}

// 0x477608
static int _item_move_func(Object* source, Object* target, Object* item, int quantity, bool force)
{
    if (itemRemoveWithReason(source, item, quantity, RemoveInventoryObjectHookReason::ItemMove, target) == -1) {
        return -1;
    }

    int rc;
    if (force) {
        rc = itemAdd(target, item, quantity);
    } else {
        rc = itemAttemptAdd(target, item, quantity);
    }

    if (rc != 0) {
        if (itemAdd(source, item, quantity) != 0) {
            Object* owner = objectGetOwner(source);
            if (owner == nullptr) {
                owner = source;
            }

            if (owner->tile != -1) {
                Rect updatedRect;
                _obj_connect(item, owner->tile, owner->elevation, &updatedRect);
                tileWindowRefreshRect(&updatedRect, gElevation);
            }
        }
        return -1;
    }

    item->owner = target;

    return 0;
}

// 0x47769C item_move
int itemMove(Object* from, Object* to, Object* item, int quantity)
{
    return _item_move_func(from, to, item, quantity, false);
}

// 0x4776A4 item_move_force
int itemMoveForce(Object* from, Object* to, Object* item, int quantity)
{
    return _item_move_func(from, to, item, quantity, true);
}

// 0x4776AC item_move_all
void itemMoveAll(Object* from, Object* to)
{
    Inventory* inventory = &(from->data.inventory);
    while (inventory->length > 0) {
        InventoryItem* inventoryItem = &(inventory->items[0]);
        // NOTE: Uninline.
        itemMoveForce(from, to, inventoryItem->item, inventoryItem->quantity);
    }
}

// 0x4776E0 item_move_all_hidden
int itemMoveAllHidden(Object* from, Object* to)
{
    Inventory* inventory = &(from->data.inventory);
    for (int index = 0; index < inventory->length;) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        // NOTE: Uninline.
        if (itemIsHidden(inventoryItem->item)) {
            // NOTE: Uninline.
            itemMoveForce(from, to, inventoryItem->item, inventoryItem->quantity);
        } else {
            index++;
        }
    }
    return 0;
}

// 0x477770 item_destroy_all_hidden
int itemDestroyAllHidden(Object* owner)
{
    Inventory* inventory = &(owner->data.inventory);
    for (int index = 0; index < inventory->length;) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        Object* item = inventoryItem->item;
        // NOTE: Uninline.
        if (itemIsHidden(item)) {
            itemRemoveWithReason(owner, item, 1, RemoveInventoryObjectHookReason::ItemDestroyHidden);
            objectDestroy(item);
        } else {
            index++;
        }
    }
    return 0;
}

// 0x477804
int itemDropAll(Object* critter, int tile)
{
    bool hasEquippedItems = false;

    CritterFrameId frameId = FrmId(critter).frameId<CritterFrameId>();

    Inventory* inventory = &(critter->data.inventory);
    while (inventory->length > 0) {
        InventoryItem* inventoryItem = &(inventory->items[0]);
        Object* item = inventoryItem->item;
        if (ProtoId(item) == ItemProtoTypeId::Money) {
            int quantity = inventoryItem->quantity;
            if (itemRemoveWithReason(critter, item, quantity, RemoveInventoryObjectHookReason::InvenDropAllCaps) != 0) {
                return -1;
            }

            if (_obj_connect(item, tile, critter->elevation, nullptr) != 0) {
                if (itemAdd(critter, item, 1) != 0) {
                    objectDestroy(item);
                }
                return -1;
            }

            item->data.item.misc.charges = quantity;
        } else {
            if ((item->flags & OBJECT_EQUIPPED) != OBJECT_NONE) {
                hasEquippedItems = true;
                InvenSlot invenSlot = InvenSlot::RightHand;

                if ((item->flags & OBJECT_WORN) != OBJECT_NONE) {
                    invenSlot = InvenSlot::Armor;
                } else if ((item->flags & OBJECT_IN_LEFT_HAND) != OBJECT_NONE) {
                    invenSlot = InvenSlot::LeftHand;
                }

                scriptHooks_InvenWield(critter, item, invenSlot, 0, 1);

                if ((item->flags & OBJECT_WORN) != OBJECT_NONE) {
                    Proto* proto;
                    if (protoGetProto(critter, &proto) == -1) {
                        return -1;
                    }

                    frameId = FrmId(proto).frameId<CritterFrameId>();
                    adjustCritterStatsOnArmorChange(critter, item, nullptr);
                }
            }

            // This loop is a little bit tricky. `inventoryItem` is a pointer
            // to the first entry in inventory. It's `quantity` is dynamically
            // decremented during `itemRemove`. It's `item` is also updated with
            // a replacement (`itemRemove` creates new Object instance in
            // inventory).
            //
            // Once entire item stack is dropped, the content pointed to by
            // `inventoryItem` is also updated (see `item_compact`), it points
            // to the next inventory item. It can also become dangling pointer
            // (when `inventoryItem` entry is the last in inventory).
            int quantity = inventoryItem->quantity;
            for (int it = 0; it < quantity; it++) {
                item = inventoryItem->item;
                if (itemRemoveWithReason(critter, item, 1, RemoveInventoryObjectHookReason::InvenDropAllItem) != 0) {
                    return -1;
                }

                if (_obj_connect(item, tile, critter->elevation, nullptr) != 0) {
                    if (itemAdd(critter, item, 1) != 0) {
                        objectDestroy(item);
                    }
                    return -1;
                }
            }
        }
    }

    if (hasEquippedItems) {
        Rect updatedRect;
        const FrmId frmId = FrmId(critter);
        const CritterFrmId critterFrmId = CritterFrmId(frameId, frmId.animationType(), WeaponAnimation::None, frmId.rotation());
        objectSetFrmId(critter, critterFrmId, &updatedRect);
        if (FrmId(critter).animationType() == ANIM_STAND) {
            tileWindowRefreshRect(&updatedRect, gElevation);
        }
    }

    return 0;
}

// 0x4779F0
static bool _item_identical(Object* item1, Object* item2)
{
    if (item1 == item2) {
        // This is mostly to make sure the unique_id check below doesn't falsely return
        // false when the same item is passed in here.  Callers rely on this for checking
        // for "is same pointer"
        return true;
    }

    if (item1->pid != item2->pid) {
        return false;
    }

    // SFALL: Items given unique IDs (`set_unique_id`) don't stack. Only that
    // range: party members' range is never an item's, and items with such IDs
    // from older saves stack as in the original.
    if (item1->id > OBJECT_ID_UNIQUE_START || item2->id > OBJECT_ID_UNIQUE_START) {
        return false;
    }

    if (item1->sid != item2->sid) {
        return false;
    }

    if ((item1->flags & (OBJECT_EQUIPPED | OBJECT_QUEUED)) != OBJECT_NONE) {
        return false;
    }

    if ((item2->flags & (OBJECT_EQUIPPED | OBJECT_QUEUED)) != OBJECT_NONE) {
        return false;
    }

    Proto* proto;
    protoGetProto(item1, &proto);
    if (proto->item.type == ITEM_TYPE_CONTAINER) {
        return false;
    }

    Inventory* inventory1 = &(item1->data.inventory);
    Inventory* inventory2 = &(item2->data.inventory);
    if (inventory1->length != 0 || inventory2->length != 0) {
        return false;
    }

    bool sameFlags = item1->data.flags == item2->data.flags;

    // empty weapons of the same types are always considered the same even the ammo was originally different
    if (sameFlags && proto->item.type == ITEM_TYPE_WEAPON && item1->data.item.weapon.ammoQuantity < 1 && item2->data.item.weapon.ammoQuantity < 1) {
        return true;
    }

    int item2Quantity;
    if (proto->item.type == ITEM_TYPE_AMMO || ProtoId(item1) == ItemProtoTypeId::Money) {
        item2Quantity = item2->data.item.ammo.quantity;
        item2->data.item.ammo.quantity = item1->data.item.ammo.quantity;
    }

    // CE: Original code is different. It compares exactly 32 bytes one by one
    // in the loop starting with `data` (which means it also checks `Inventory`
    // object). Objects with inventories are filtered a moment earlier, so it
    // should be safe to check only the item-specific data.
    bool same = sameFlags && memcmp(&(item1->data.item), &(item2->data.item), sizeof(ItemObjectData)) == 0;

    if (proto->item.type == ITEM_TYPE_AMMO || ProtoId(item1) == ItemProtoTypeId::Money) {
        item2->data.item.ammo.quantity = item2Quantity;
    }

    return same;
}

// 0x477AE4
char* itemGetName(Object* obj)
{
    _name_item = protoGetName(obj);
    return _name_item;
}

// 0x477AF4
char* itemGetDescription(Object* obj)
{
    return protoGetDescription(obj);
}

// 0x477AFC
ItemType itemGetType(Object* item)
{
    const ProtoId protoId = item;
    if (protoId.objectType() != OBJ_TYPE_ITEM) {
        return ITEM_TYPE_MISC;
    }

    if (protoId == ItemProtoTypeId::Shiv) {
        return ITEM_TYPE_MISC;
    }

    Proto* proto;
    protoGetProto(protoId, &proto);

    return proto->item.type;
}

// NOTE: Unused.
//
// 0x477B4C
MaterialType itemGetMaterial(Object* item)
{
    Proto* proto;
    protoGetProto(item, &proto);

    return proto->item.material;
}

// 0x477B68
int itemGetSize(Object* item)
{
    if (item == nullptr) {
        return 0;
    }

    Proto* proto;
    protoGetProto(item, &proto);

    return proto->item.size;
}

// 0x477B88
int itemGetWeight(Object* item)
{
    if (item == nullptr) {
        return 0;
    }

    Proto* proto;
    protoGetProto(item, &proto);
    int weight = proto->item.weight;

    // NOTE: Uninline.
    if (itemIsHidden(item)) {
        weight = 0;
    }

    ItemType itemType = proto->item.type;
    if (itemType == ITEM_TYPE_ARMOR) {
        switch (ProtoId(proto).protoId<ItemProtoTypeId>()) {
        case ItemProtoTypeId::PowerArmor:
        case ItemProtoTypeId::HardenedPowerArmor:
        case ItemProtoTypeId::AdvancedPowerArmor:
        case ItemProtoTypeId::AdvancedPowerArmorMkII:
            weight /= 2;
            break;
        default:
            break;
        }
    } else if (itemType == ITEM_TYPE_CONTAINER) {
        weight += objectGetInventoryWeight(item);
    } else if (itemType == ITEM_TYPE_WEAPON) {
        // NOTE: Uninline.
        int ammoQuantity = ammoGetQuantity(item);
        if (ammoQuantity > 0) {
            // NOTE: Uninline.
            const ProtoId ammoTypeProtoId = weaponGetAmmoTypeProtoId(item);
            if (ammoTypeProtoId.valid()) {
                Proto* ammoProto;
                if (protoGetProto(ammoTypeProtoId, &ammoProto) != -1) {
                    weight += ammoProto->item.weight * ((ammoQuantity - 1) / ammoProto->item.data.ammo.quantity + 1);
                }
            }
        }
    }

    return weight;
}

// Returns cost of item.
//
// When [item] is container the returned cost includes cost of container
// itself plus cost of contained items.
//
// When [item] is a weapon the returned value includes cost of weapon
// itself plus cost of remaining ammo (see below).
//
// When [item] is an ammo it's cost is calculated from ratio of fullness.
//
// 0x477CAC
int itemGetCost(Object* obj)
{
    // TODO: This function needs review. A lot of functionality is inlined.
    // Find these functions and use them.
    if (obj == nullptr) {
        return 0;
    }

    Proto* proto;
    protoGetProto(obj, &proto);

    int cost = proto->item.cost;

    switch (proto->item.type) {
    case ITEM_TYPE_CONTAINER:
        cost += objectGetCost(obj);
        break;
    case ITEM_TYPE_WEAPON:
        if (1) {
            // NOTE: Uninline.
            int ammoQuantity = ammoGetQuantity(obj);
            if (ammoQuantity > 0) {
                // NOTE: Uninline.
                const ProtoId ammoTypeProtoId = weaponGetAmmoTypeProtoId(obj);
                if (ammoTypeProtoId.valid()) {
                    Proto* ammoProto;
                    protoGetProto(ammoTypeProtoId, &ammoProto);

                    cost += ammoQuantity * ammoProto->item.cost / ammoProto->item.data.ammo.quantity;
                }
            }
        }
        break;
    case ITEM_TYPE_AMMO:
        if (1) {
            // NOTE: Uninline.
            int ammoQuantity = ammoGetQuantity(obj);
            cost *= ammoQuantity;
            // NOTE: Uninline.
            int ammoCapacity = ammoGetCapacity(obj);
            cost /= ammoCapacity;
        }
        break;
    default:
        break;
    }

    return cost;
}

// Returns cost of object's items.
//
// 0x477DAC item_total_cost
int objectGetCost(Object* obj)
{
    if (obj == nullptr) {
        return 0;
    }

    int cost = 0;

    Inventory* inventory = &(obj->data.inventory);
    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        if (itemGetType(inventoryItem->item) == ITEM_TYPE_AMMO) {
            Proto* proto;
            protoGetProto(inventoryItem->item, &proto);

            // Ammo stack in inventory is a bit special. It is counted in clips,
            // `inventoryItem->quantity` is the number of clips. The ammo object
            // itself tracks remaining number of ammo in only one instance of
            // the clip implying all other clips in the stack are full.
            //
            // In order to correctly calculate cost of the ammo stack, add cost
            // of all full clips...
            cost += proto->item.cost * (inventoryItem->quantity - 1);

            // ...and add cost of the current clip, which is proportional to
            // it's capacity.
            cost += itemGetCost(inventoryItem->item);
        } else {
            cost += itemGetCost(inventoryItem->item) * inventoryItem->quantity;
        }
    }

    if (FrmId(obj).objectType() == OBJ_TYPE_CRITTER) {
        Object* item2 = critterGetItem2(obj);
        if (item2 != nullptr && (item2->flags & OBJECT_IN_RIGHT_HAND) == OBJECT_NONE) {
            cost += itemGetCost(item2);
        }

        Object* item1 = critterGetItem1(obj);
        if (item1 != nullptr && (item1->flags & OBJECT_IN_LEFT_HAND) == OBJECT_NONE) {
            cost += itemGetCost(item1);
        }

        Object* armor = critterGetArmor(obj);
        if (armor != nullptr && (armor->flags & OBJECT_WORN) == OBJECT_NONE) {
            cost += itemGetCost(armor);
        }
    }

    return cost;
}

// Calculates total weight of the items in inventory.
//
// 0x477E98
int objectGetInventoryWeight(Object* obj)
{
    if (obj == nullptr) {
        return 0;
    }

    int weight = 0;

    Inventory* inventory = &(obj->data.inventory);
    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        Object* item = inventoryItem->item;
        weight += itemGetWeight(item) * inventoryItem->quantity;
    }

    if (FrmId(obj).objectType() == OBJ_TYPE_CRITTER) {
        Object* item2 = critterGetItem2(obj);
        if (item2 != nullptr) {
            if ((item2->flags & OBJECT_IN_RIGHT_HAND) == OBJECT_NONE) {
                weight += itemGetWeight(item2);
            }
        }

        Object* item1 = critterGetItem1(obj);
        if (item1 != nullptr) {
            if ((item1->flags & OBJECT_IN_LEFT_HAND) == OBJECT_NONE) {
                weight += itemGetWeight(item1);
            }
        }

        Object* armor = critterGetArmor(obj);
        if (armor != nullptr) {
            if ((armor->flags & OBJECT_WORN) == OBJECT_NONE) {
                weight += itemGetWeight(armor);
            }
        }
    }

    return weight;
}

// 0x477F3C
bool dudeIsWeaponDisabled(Object* weapon)
{
    if (weapon == nullptr) {
        return false;
    }

    if (itemGetType(weapon) != ITEM_TYPE_WEAPON) {
        return false;
    }

    bool canUse = true;

    Dam flags = gDude->data.critter.combat.results;
    if ((flags & DAM_CRIP_ARM_LEFT) != DAM_NONE && (flags & DAM_CRIP_ARM_RIGHT) != DAM_NONE) {
        canUse = false;
    }

    // NOTE: Uninline.
    bool isTwoHanded = weaponIsTwoHanded(weapon);
    if (canUse && isTwoHanded) {
        if ((flags & DAM_CRIP_ARM_LEFT) != DAM_NONE || (flags & DAM_CRIP_ARM_RIGHT) != DAM_NONE) {
            canUse = false;
        }
    }

    return !scriptHooks_CanUseWeapon(canUse, gDude, weapon, HIT_MODE_INVALID);
}

// 0x477FB0
FrmId itemGetInventoryFrmId(Object* item)
{
    if (item == nullptr) {
        return FrmId::Empty();
    }

    Proto* proto;
    protoGetProto(item, &proto);

    return FrmId(proto->item.inventoryFid);
}

// 0x477FF8
Object* critterGetWeaponForHitMode(Object* critter, HitMode hitMode)
{
    switch (hitMode) {
    case HIT_MODE_LEFT_WEAPON_PRIMARY:
    case HIT_MODE_LEFT_WEAPON_SECONDARY:
    case HIT_MODE_LEFT_WEAPON_RELOAD:
        return critterGetItem1(critter);
    case HIT_MODE_RIGHT_WEAPON_PRIMARY:
    case HIT_MODE_RIGHT_WEAPON_SECONDARY:
    case HIT_MODE_RIGHT_WEAPON_RELOAD:
        return critterGetItem2(critter);
    default:
        return nullptr;
    }
}

// 0x478040
int itemGetActionPointCost(Object* obj, HitMode hitMode, bool aiming)
{
    if (obj == nullptr) {
        return 0;
    }

    Object* item_obj = critterGetWeaponForHitMode(obj, hitMode);

    if (item_obj != nullptr && itemGetType(item_obj) != ITEM_TYPE_WEAPON) {
        // consider passing object here instead of null.  null matches Sfall
        return scriptHooks_CalcApCost(obj, hitMode, aiming, 2, nullptr);
    }

    return weaponGetActionPointCost(obj, hitMode, aiming);
}

// Returns quantity of [item] in [obj]s inventory.
//
// 0x47808C
int itemGetQuantity(Object* obj, Object* item)
{
    int quantity = 0;

    Inventory* inventory = &(obj->data.inventory);
    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        if (inventoryItem->item == item) {
            quantity = inventoryItem->quantity;

            // SFALL: Fix incorrect value being returned if there is a container
            // item in the inventory.
            break;
        } else {
            if (itemGetType(inventoryItem->item) == ITEM_TYPE_CONTAINER) {
                quantity = itemGetQuantity(inventoryItem->item, item);
                if (quantity > 0) {
                    break;
                }
            }
        }
    }

    return quantity;
}

// Returns true if [obj] posesses an item with 0x2000 flag.
//
// 0x4780E4
int itemIsQueued(Object* obj)
{
    return itemGetQueued(obj) != nullptr;
}

// SFALL: Fix for being unable to sell used geiger counters or stealth boys:
// `item_queued` returns the queued item (the object itself or an item in its
// inventory, containers included), see `barterAttemptTransaction`.
Object* itemGetQueued(Object* obj)
{
    if (obj == nullptr) {
        return nullptr;
    }

    if ((obj->flags & OBJECT_QUEUED) != OBJECT_NONE) {
        return obj;
    }

    Inventory* inventory = &(obj->data.inventory);
    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        if ((inventoryItem->item->flags & OBJECT_QUEUED) != OBJECT_NONE) {
            return inventoryItem->item;
        }

        if (itemGetType(inventoryItem->item) == ITEM_TYPE_CONTAINER) {
            Object* queuedItem = itemGetQueued(inventoryItem->item);
            if (queuedItem != nullptr) {
                return queuedItem;
            }
        }
    }

    return nullptr;
}

// 0x478154
Object* itemReplace(Object* owner, Object* itemToReplace, ObjectFlags flags)
{
    if (owner == nullptr) {
        return nullptr;
    }

    if (itemToReplace == nullptr) {
        return nullptr;
    }

    Inventory* inventory = &(owner->data.inventory);
    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);
        if (_item_identical(inventoryItem->item, itemToReplace)) {
            Object* item = inventoryItem->item;
            if (itemRemoveWithReason(owner, item, 1, RemoveInventoryObjectHookReason::ItemReplace) == 0) {
                item->flags |= flags;
                if (itemAdd(owner, item, 1) == 0) {
                    return item;
                }

                item->flags &= ~flags;
                if (itemAdd(owner, item, 1) != 0) {
                    objectDestroy(item);
                }
            }
        }

        if (itemGetType(inventoryItem->item) == ITEM_TYPE_CONTAINER) {
            Object* obj = itemReplace(inventoryItem->item, itemToReplace, flags);
            if (obj != nullptr) {
                return obj;
            }
        }
    }

    return nullptr;
}

// 0x478244
bool itemIsHidden(Object* item)
{
    const ProtoId protoId = item;
    if (protoId.objectType() != OBJ_TYPE_ITEM) {
        return false;
    }

    Proto* proto;
    if (protoGetProto(protoId, &proto) == -1) {
        return false;
    }

    return (proto->item.extendedFlags & PROTO_EXT_FLAG_HIDDEN) != PROTO_EXT_FLAG_NONE;
}

// 0x478280
AttackType weaponGetAttackTypeForHitMode(Object* weapon, HitMode hitMode)
{
    if (weapon == nullptr) {
        return ATTACK_TYPE_UNARMED;
    }

    Proto* proto;
    protoGetProto(weapon, &proto);

    int index;
    if (hitMode == HIT_MODE_LEFT_WEAPON_PRIMARY || hitMode == HIT_MODE_RIGHT_WEAPON_PRIMARY) {
        index = proto->item.extendedFlags & 0xF;
    } else {
        index = (proto->item.extendedFlags & 0xF0) >> 4;
    }

    return _attack_subtype[index];
}

// 0x4782CC
Skill weaponGetSkillForHitMode(Object* weapon, HitMode hitMode)
{
    if (weapon == nullptr) {
        return SKILL_UNARMED;
    }

    Proto* proto;
    protoGetProto(weapon, &proto);

    int index;
    if (hitMode == HIT_MODE_LEFT_WEAPON_PRIMARY || hitMode == HIT_MODE_RIGHT_WEAPON_PRIMARY) {
        index = proto->item.extendedFlags & 0xF;
    } else {
        index = (proto->item.extendedFlags & 0xF0) >> 4;
    }

    Skill skill = _attack_skill[index];

    if (skill == SKILL_SMALL_GUNS) {
        DamageType damageType = weaponGetDamageType(nullptr, weapon);
        if (damageType == DAMAGE_TYPE_LASER || damageType == DAMAGE_TYPE_PLASMA || damageType == DAMAGE_TYPE_ELECTRICAL) {
            skill = SKILL_ENERGY_WEAPONS;
        } else {
            if ((proto->item.extendedFlags & PROTO_EXT_FLAG_BIG_GUN) != PROTO_EXT_FLAG_NONE) {
                skill = SKILL_BIG_GUNS;
            }
        }
    }

    return skill;
}

// Returns skill value when critter is about to perform hitMode.
//
// 0x478370
int weaponGetSkillValue(Object* critter, HitMode hitMode)
{
    if (critter == nullptr) {
        return 0;
    }

    Skill skill;

    // NOTE: Uninline.
    Object* weapon = critterGetWeaponForHitMode(critter, hitMode);
    if (weapon != nullptr) {
        skill = weaponGetSkillForHitMode(weapon, hitMode);
    } else {
        skill = SKILL_UNARMED;
    }

    return skillGetValue(critter, skill);
}

// 0x4783B8
int weaponGetDamageMinMax(Object* weapon, int* minDamagePtr, int* maxDamagePtr)
{
    if (weapon == nullptr) {
        return -1;
    }

    Proto* proto;
    protoGetProto(weapon, &proto);

    if (minDamagePtr != nullptr) {
        *minDamagePtr = proto->item.data.weapon.minDamage;
    }

    if (maxDamagePtr != nullptr) {
        *maxDamagePtr = proto->item.data.weapon.maxDamage;
    }

    return 0;
}

// 0x478448
int weaponGetDamage(Object* critter, HitMode hitMode)
{
    if (critter == nullptr) {
        return 0;
    }

    int minDamage = 0;
    int maxDamage = 0;
    int meleeDamage = 0;
    int bonusDamage = 0;
    bool isMeleeWeaponAttack = false;

    // NOTE: Uninline.
    Object* weapon = critterGetWeaponForHitMode(critter, hitMode);

    if (weapon != nullptr) {
        // NOTE: Uninline.
        weaponGetDamageMinMax(weapon, &minDamage, &maxDamage);

        AttackType attackType = weaponGetAttackTypeForHitMode(weapon, hitMode);
        if (attackType == ATTACK_TYPE_MELEE || attackType == ATTACK_TYPE_UNARMED) {
            meleeDamage = critterGetStat(critter, STAT_MELEE_DAMAGE);
            isMeleeWeaponAttack = attackType == ATTACK_TYPE_MELEE;

            // SFALL: Bonus HtH Damage fix.
            if (damageModGetBonusHthDamageFix()) {
                if (critter == gDude) {
                    // See explanation below.
                    minDamage += 2 * perkGetRank(gDude, PERK_BONUS_HTH_DAMAGE);
                }
            }
        }
    } else {
        // SFALL
        bonusDamage = unarmedGetDamage(hitMode, &minDamage, &maxDamage);
        meleeDamage = critterGetStat(critter, STAT_MELEE_DAMAGE);

        // SFALL: Bonus HtH Damage fix.
        if (damageModGetBonusHthDamageFix()) {
            if (critter == gDude) {
                // Increase only min damage. Max damage should not be changed.
                // It is calculated later by adding `meleeDamage` which already
                // includes damage bonus (via `perkAddEffect`).
                minDamage += 2 * perkGetRank(gDude, PERK_BONUS_HTH_DAMAGE);
            }
        }
    }

    minDamage += bonusDamage;
    maxDamage += bonusDamage + meleeDamage;

    scriptHooks_ItemDamage(weapon, critter, hitMode, isMeleeWeaponAttack, &minDamage, &maxDamage);
    return randomBetween(minDamage, maxDamage);
}

// 0x478570
DamageType weaponGetDamageType(Object* critter, Object* weapon)
{
    Proto* proto;

    if (weapon != nullptr) {
        protoGetProto(weapon, &proto);

        return proto->item.data.weapon.damageType;
    }

    if (critter != nullptr) {
        return critterGetDamageType(critter);
    }

    return DAMAGE_TYPE_NORMAL;
}

// 0x478598
int weaponIsTwoHanded(Object* weapon)
{
    Proto* proto;

    if (weapon == nullptr) {
        return 0;
    }

    protoGetProto(weapon, &proto);

    return (proto->item.extendedFlags & PROTO_EXT_FLAG_IS_TWO_HANDED) != PROTO_EXT_FLAG_NONE;
}

// 0x4785DC
AnimationType critterGetAnimationForHitMode(Object* critter, HitMode hitMode)
{
    // NOTE: Uninline.
    Object* weapon = critterGetWeaponForHitMode(critter, hitMode);
    return weaponGetAnimationForHitMode(weapon, hitMode);
}

// 0x47860C
AnimationType weaponGetAnimationForHitMode(Object* weapon, HitMode hitMode)
{
    if (hitMode == HIT_MODE_KICK || (hitMode >= FIRST_ADVANCED_KICK_HIT_MODE && hitMode <= LAST_ADVANCED_KICK_HIT_MODE)) {
        return ANIM_KICK_LEG;
    }

    if (weapon == nullptr) {
        return ANIM_THROW_PUNCH;
    }

    Proto* proto;
    protoGetProto(weapon, &proto);

    int index;
    if (hitMode == HIT_MODE_LEFT_WEAPON_PRIMARY || hitMode == HIT_MODE_RIGHT_WEAPON_PRIMARY) {
        index = proto->item.extendedFlags & 0xF;
    } else {
        index = (proto->item.extendedFlags & 0xF0) >> 4;
    }

    return _attack_anim[index];
}

// 0x478674
int ammoGetCapacity(Object* ammoOrWeapon)
{
    if (ammoOrWeapon == nullptr) {
        return 0;
    }

    Proto* proto;
    protoGetProto(ammoOrWeapon, &proto);

    if (proto->item.type == ITEM_TYPE_AMMO) {
        return proto->item.data.ammo.quantity;
    } else {
        return proto->item.data.weapon.ammoCapacity;
    }
}

// 0x4786A0
int ammoGetQuantity(Object* ammoOrWeapon)
{
    if (ammoOrWeapon == nullptr) {
        return 0;
    }

    Proto* proto;
    protoGetProto(ammoOrWeapon, &proto);

    // NOTE: Looks like the condition jumps were erased during compilation only
    // because ammo's quantity and weapon's ammo quantity coincidently stored
    // in the same offset relative to [Object].
    if (proto->item.type == ITEM_TYPE_AMMO) {
        return ammoOrWeapon->data.item.ammo.quantity;
    } else {
        return ammoOrWeapon->data.item.weapon.ammoQuantity;
    }
}

// 0x4786C8
CaliberType ammoGetCaliber(Object* ammoOrWeapon)
{
    Proto* proto;

    if (ammoOrWeapon == nullptr) {
        return CALIBER_TYPE_NONE;
    }

    protoGetProto(ammoOrWeapon, &proto);

    if (proto->item.type != ITEM_TYPE_AMMO) {
        if (protoGetProto(ProtoId(ammoOrWeapon->data.item.weapon.ammoTypePid), &proto) == -1) {
            return CALIBER_TYPE_NONE;
        }
    }

    return proto->item.data.ammo.caliber;
}

// 0x478714
void ammoSetQuantity(Object* ammoOrWeapon, int quantity)
{
    if (ammoOrWeapon == nullptr) {
        return;
    }

    // NOTE: Uninline.
    int capacity = ammoGetCapacity(ammoOrWeapon);
    if (quantity > capacity) {
        quantity = capacity;
    }

    if (quantity < 0) {
        quantity = 0;
    }

    Proto* proto;
    protoGetProto(ammoOrWeapon, &proto);

    if (proto->item.type == ITEM_TYPE_AMMO) {
        ammoOrWeapon->data.item.ammo.quantity = quantity;
    } else {
        ammoOrWeapon->data.item.weapon.ammoQuantity = quantity;
    }
}

// 0x478768
int weaponAttemptReload(Object* critter, Object* weapon)
{
    // NOTE: Uninline.
    int quantity = ammoGetQuantity(weapon);
    int capacity = ammoGetCapacity(weapon);
    if (quantity == capacity) {
        return -1;
    }

    if (ProtoId(weapon) != ItemProtoTypeId::SolarScorcher) {
        int inventoryItemIndex = -1;
        for (;;) {
            Object* ammo = inventoryFindByType(critter, ITEM_TYPE_AMMO, &inventoryItemIndex);
            if (ammo == nullptr) {
                break;
            }

            if (weapon->data.item.weapon.ammoTypePid == ammo->pid) {
                if (weaponCanBeReloadedWith(weapon, ammo) != 0) {
                    int rc = weaponReload(weapon, ammo);
                    if (rc == 0) {
                        objectDestroy(ammo);
                    }

                    if (rc == -1) {
                        return -1;
                    }

                    return 0;
                }
            }
        }

        inventoryItemIndex = -1;
        for (;;) {
            Object* ammo = inventoryFindByType(critter, ITEM_TYPE_AMMO, &inventoryItemIndex);
            if (ammo == nullptr) {
                break;
            }

            if (weaponCanBeReloadedWith(weapon, ammo) != 0) {
                int rc = weaponReload(weapon, ammo);
                if (rc == 0) {
                    objectDestroy(ammo);
                }

                if (rc == -1) {
                    return -1;
                }

                return 0;
            }
        }
    }

    if (weaponReload(weapon, nullptr) != 0) {
        return -1;
    }

    return 0;
}

// 0x478874
static bool weaponCanBeReloadedWithInternal(Object* weapon, Object* ammo, bool allowReplacingAmmo)
{
    if (weapon == nullptr) {
        return false;
    }

    if (ProtoId(weapon) == ItemProtoTypeId::SolarScorcher) {
        // Check light level to recharge solar scorcher.
        if (lightGetAmbientIntensity() > LIGHT_INTENSITY_MAX * 0.95) {
            return true;
        }

        // There is not enough light to recharge this item.
        MessageListItem messageListItem;
        char* msg = getmsg(&gItemsMessageList, &messageListItem, 500);
        displayMonitorAddMessage(msg);

        return false;
    }

    if (ammo == nullptr) {
        return false;
    }

    Proto* weaponProto;
    protoGetProto(weapon, &weaponProto);

    Proto* ammoProto;
    protoGetProto(ammo, &ammoProto);

    if (weaponProto->item.type != ITEM_TYPE_WEAPON) {
        return false;
    }

    if (ammoProto->item.type != ITEM_TYPE_AMMO) {
        return false;
    }

    // Check ammo matches weapon caliber.
    if (weaponProto->item.data.weapon.caliber != ammoProto->item.data.ammo.caliber) {
        return false;
    }

    // If weapon is not empty, we should only reload it with the same ammo.
    if (!allowReplacingAmmo && ammoGetQuantity(weapon) != 0) {
        if (weapon->data.item.weapon.ammoTypePid != ammo->pid) {
            return false;
        }
    }

    return true;
}

// Checks if weapon can be reloaded with the specified ammo.
//
// 0x478874
bool weaponCanBeReloadedWith(Object* weapon, Object* ammo)
{
    return weaponCanBeReloadedWithInternal(weapon, ammo, false);
}

bool weaponCanBeReloadedWithReplacingAmmo(Object* weapon, Object* ammo)
{
    return weaponCanBeReloadedWithInternal(weapon, ammo, true);
}

// 0x478918
// weaponReload adds ammo to the weapon and removes it from the given ammo stack
// return -1 if ammo is incompatible with weapon; otherwise returns the number of
// rounds left in the ammo stack
int weaponReload(Object* weapon, Object* ammo)
{
    if (!weaponCanBeReloadedWith(weapon, ammo)) {
        return -1;
    }

    // NOTE: Uninline.
    int ammoQuantity = ammoGetQuantity(weapon);

    // NOTE: Uninline.
    int ammoCapacity = ammoGetCapacity(weapon);

    if (ProtoId(weapon) == ItemProtoTypeId::SolarScorcher) {
        ammoSetQuantity(weapon, ammoCapacity);
        return 0;
    }

    // NOTE: Uninline.
    int quantity = ammoGetQuantity(ammo);

    int left = quantity;
    if (ammoQuantity < ammoCapacity) {
        int newQuantity;
        if (ammoQuantity + quantity > ammoCapacity) {
            left = quantity - (ammoCapacity - ammoQuantity);
            newQuantity = ammoCapacity;
        } else {
            left = 0;
            newQuantity = ammoQuantity + quantity;
        }

        weapon->data.item.weapon.ammoTypePid = ammo->pid;

        ammoSetQuantity(ammo, left);
        ammoSetQuantity(weapon, newQuantity);
    }

    return left;
}

// 0x478A1C
int weaponGetRange(Object* critter, HitMode hitMode)
{
    int range;
    int effectiveStrength;

    // NOTE: Uninline.
    Object* weapon = critterGetWeaponForHitMode(critter, hitMode);

    if (weapon != nullptr && hitMode != 4 && hitMode != 5 && (hitMode < 8 || hitMode > 19)) {
        Proto* proto;
        protoGetProto(weapon, &proto);
        if (hitMode == HIT_MODE_LEFT_WEAPON_PRIMARY || hitMode == HIT_MODE_RIGHT_WEAPON_PRIMARY) {
            range = proto->item.data.weapon.maxRange1;
        } else {
            range = proto->item.data.weapon.maxRange2;
        }

        if (weaponGetAttackTypeForHitMode(weapon, hitMode) == ATTACK_TYPE_THROW) {
            if (perkIsHeaveHoFixApplied()) {
                // Each rank adds 6 hexes on top of the strength limit.
                range = std::min(range, 3 * critterGetStat(critter, STAT_STRENGTH));
                return range + 6 * perkGetRank(critter, PERK_HEAVE_HO);
            }
            effectiveStrength = critterGetStat(critter, STAT_STRENGTH);
            if (critter == gDude || objectIsPartyMember(critter)) {
                // SFALL: Fix for Heave Ho! increasing effective strength above
                // 10.
                if (effectiveStrength < PRIMARY_STAT_MAX) {
                    effectiveStrength += 2 * perkGetRank(critter, PERK_HEAVE_HO);
                    if (effectiveStrength > PRIMARY_STAT_MAX) {
                        effectiveStrength = PRIMARY_STAT_MAX;
                    }
                }
            }

            int maxRange = 3 * effectiveStrength;
            if (range >= maxRange) {
                range = maxRange;
            }
        }

        return range;
    }

    if (critterFlagCheck(critter, CRITTER_LONG_LIMBS)) {
        return 2;
    }

    return 1;
}

// Returns action points required for hit mode.
//
// 0x478B24
int weaponGetActionPointCost(Object* critter, HitMode hitMode, bool aiming)
{
    int actionPoints;

    // NOTE: Uninline.
    Object* weapon = critterGetWeaponForHitMode(critter, hitMode);

    if (hitMode == HIT_MODE_LEFT_WEAPON_RELOAD || hitMode == HIT_MODE_RIGHT_WEAPON_RELOAD) {
        if (weapon != nullptr) {
            Proto* proto;
            protoGetProto(weapon, &proto);
            if (proto->item.data.weapon.perk == PERK_WEAPON_FAST_RELOAD) {
                actionPoints = 1;
            } else if (ProtoId(weapon) == ItemProtoTypeId::SolarScorcher) {
                actionPoints = 0;
            } else {
                actionPoints = 2;
            }
        } else {
            actionPoints = 2;
        }
        return scriptHooks_CalcApCost(critter, hitMode, aiming, actionPoints, weapon);
    }

    // CE: The entire function is different in Sfall.
    if (isUnarmedHitMode(hitMode)) {
        actionPoints = unarmedGetActionPointCost(hitMode);
    } else {
        if (weapon != nullptr) {
            if (hitMode == HIT_MODE_LEFT_WEAPON_PRIMARY || hitMode == HIT_MODE_RIGHT_WEAPON_PRIMARY) {
                // NOTE: Uninline.
                actionPoints = weaponGetPrimaryActionPointCost(weapon);
            } else {
                // NOTE: Uninline.
                actionPoints = weaponGetSecondaryActionPointCost(weapon);
            }

            if (critter == gDude) {
                if (traitIsSelectedAndActive(TRAIT_FAST_SHOT)) {
                    int fastShotFix = 0;
                    configGetInt(&gSfallConfig, SFALL_CONFIG_MISC_KEY, "FastShotFix", &fastShotFix, 0);
                    if (fastShotFix == 1) {
                        AttackType type = weaponGetAttackTypeForHitMode(weapon, hitMode);
                        if ((type == ATTACK_TYPE_THROW || type == ATTACK_TYPE_RANGED) && weaponGetRange(critter, hitMode) > 2) {
                            actionPoints--;
                        }
                    } else if (fastShotFix == 2 || fastShotFix == 3) {
                        actionPoints--;
                    } else if (weaponGetRange(critter, hitMode) > 2) {
                        actionPoints--;
                    }
                }
            }
        } else {
            actionPoints = 3;
        }
    }

    if (critter == gDude) {
        AttackType attackType = weaponGetAttackTypeForHitMode(weapon, hitMode);

        if (perkHasRank(gDude, PERK_BONUS_HTH_ATTACKS)) {
            if (attackType == ATTACK_TYPE_MELEE || attackType == ATTACK_TYPE_UNARMED) {
                actionPoints -= 1;
            }
        }

        if (perkHasRank(gDude, PERK_BONUS_RATE_OF_FIRE)) {
            if (attackType == ATTACK_TYPE_RANGED) {
                actionPoints -= 1;
            }
        }
    }

    if (aiming) {
        actionPoints += 1;
    }

    if (actionPoints < 1) {
        actionPoints = 1;
    }

    return scriptHooks_CalcApCost(critter, hitMode, aiming, actionPoints, weapon);
}

// 0x478D08
int weaponGetMinStrengthRequired(Object* weapon)
{
    if (weapon == nullptr) {
        return -1;
    }

    Proto* proto;
    protoGetProto(weapon, &proto);

    return proto->item.data.weapon.minStrength;
}

// 0x478D30
int weaponGetCriticalFailureType(Object* weapon)
{
    if (weapon == nullptr) {
        return -1;
    }

    Proto* proto;
    protoGetProto(weapon, &proto);

    return proto->item.data.weapon.criticalFailureType;
}

// 0x478D58
Perk weaponGetPerk(Object* weapon)
{
    if (weapon == nullptr) {
        return PERK_INVALID;
    }

    Proto* proto;
    protoGetProto(weapon, &proto);

    return proto->item.data.weapon.perk;
}

// 0x478D80
int weaponGetBurstRounds(Object* weapon)
{
    if (weapon == nullptr) {
        return -1;
    }

    Proto* proto;
    protoGetProto(weapon, &proto);

    return proto->item.data.weapon.rounds;
}

// 0x478DA8
WeaponAnimation weaponGetAnimationCode(Object* weapon)
{
    if (weapon == nullptr) {
        return WeaponAnimation::None;
    }

    Proto* proto;
    protoGetProto(weapon, &proto);

    return proto->item.data.weapon.animationCode;
}

// 0x478DD0
ProtoId weaponGetProjectileProtoId(Object* weapon)
{
    if (weapon == nullptr) {
        return ProtoId::Empty();
    }

    Proto* proto;
    protoGetProto(weapon, &proto);

    return ProtoId(proto->item.data.weapon.projectilePid);
}

// 0x478DF8
ProtoId weaponGetAmmoTypeProtoId(Object* weapon)
{
    if (weapon == nullptr) {
        return ProtoId::Empty();
    }

    if (itemGetType(weapon) != ITEM_TYPE_WEAPON) {
        return ProtoId::Empty();
    }

    return ProtoId(weapon->data.item.weapon.ammoTypePid);
}

// 0x478E18
char weaponGetSoundId(Object* weapon)
{
    if (weapon == nullptr) {
        return '\0';
    }

    Proto* proto;
    protoGetProto(weapon, &proto);

    return proto->item.data.weapon.soundCode & 0xFF;
}

// 0x478E5C
bool critterCanAim(Object* critter, HitMode hitMode)
{
    if (critter == gDude && traitIsSelectedAndActive(TRAIT_FAST_SHOT)) {
        int fastShotFix = 0;
        configGetInt(&gSfallConfig, SFALL_CONFIG_MISC_KEY, "FastShotFix", &fastShotFix, 0);
        if (fastShotFix == 1) {
            Object* fastShotWeapon = critterGetWeaponForHitMode(critter, hitMode);
            AttackType type = weaponGetAttackTypeForHitMode(fastShotWeapon, hitMode);
            if ((type == ATTACK_TYPE_THROW || type == ATTACK_TYPE_RANGED) && weaponGetRange(critter, hitMode) > 2) {
                return false;
            }
        } else {
            return false;
        }
    }

    Object* weapon = critterGetWeaponForHitMode(critter, hitMode);
    ProtoId protoId = ProtoId(weapon);
    if (!protoId.valid()) {
        protoId = ProtoId(0);
    }

    if (disabledAimedShotPids.find(protoId.pid()) != disabledAimedShotPids.end()) {
        return false;
    }

    // NOTE: Uninline.
    AnimationType anim = critterGetAnimationForHitMode(critter, hitMode);
    if (anim == ANIM_FIRE_BURST || anim == ANIM_FIRE_CONTINUOUS) {
        return false;
    }

    if (forcedAimedShotPids.find(protoId.pid()) != forcedAimedShotPids.end()) {
        return true;
    }

    // NOTE: Uninline.
    DamageType damageType = weaponGetDamageType(critter, weapon);

    return damageType != DAMAGE_TYPE_EXPLOSION
        && damageType != DAMAGE_TYPE_FIRE
        && damageType != DAMAGE_TYPE_EMP
        && (damageType != DAMAGE_TYPE_PLASMA || anim != ANIM_THROW_ANIM);
}

void aimedShotOverridesReset()
{
    forcedAimedShotPids.clear();
    disabledAimedShotPids.clear();
}

void forceAimedShots(const ProtoId& protoId)
{
    const ProtoId normalizedProtoId = ProtoId(protoId.valid() ? protoId.pid() : 0);
    disabledAimedShotPids.erase(normalizedProtoId.pid());
    forcedAimedShotPids.insert(normalizedProtoId.pid());
}

void disableAimedShots(const ProtoId& protoId)
{
    const ProtoId normalizedProtoId = ProtoId(protoId.valid() ? protoId.pid() : 0);
    forcedAimedShotPids.erase(normalizedProtoId.pid());
    disabledAimedShotPids.insert(normalizedProtoId.pid());
}

// 0x478EF4
int weaponCanBeUnloaded(Object* weapon)
{
    if (weapon == nullptr) {
        return false;
    }

    if (itemGetType(weapon) != ITEM_TYPE_WEAPON) {
        return false;
    }

    // NOTE: Uninline.
    int ammoCapacity = ammoGetCapacity(weapon);
    if (ammoCapacity <= 0) {
        return false;
    }

    // NOTE: Uninline.
    int ammoQuantity = ammoGetQuantity(weapon);
    if (ammoQuantity <= 0) {
        return false;
    }

    if (ProtoId(weapon) == ItemProtoTypeId::SolarScorcher) {
        return false;
    }

    return weaponGetAmmoTypeProtoId(weapon).valid();
}

// 0x478F80
Object* weaponUnload(Object* weapon)
{
    if (!weaponCanBeUnloaded(weapon)) {
        return nullptr;
    }

    // NOTE: Uninline.
    ProtoId ammoTypeProtoId = weaponGetAmmoTypeProtoId(weapon);
    if (!ammoTypeProtoId.valid()) {
        return nullptr;
    }

    Object* ammo;
    if (objectCreateWithProtoId(&ammo, ammoTypeProtoId) != 0) {
        return nullptr;
    }

    _obj_disconnect(ammo, nullptr);

    // NOTE: Uninline.
    int ammoQuantity = ammoGetQuantity(weapon);

    // NOTE: Uninline.
    int ammoCapacity = ammoGetCapacity(ammo);

    int remainingQuantity;
    if (ammoQuantity <= ammoCapacity) {
        ammoSetQuantity(ammo, ammoQuantity);
        remainingQuantity = 0;
    } else {
        ammoSetQuantity(ammo, ammoCapacity);
        remainingQuantity = ammoQuantity - ammoCapacity;
    }
    ammoSetQuantity(weapon, remainingQuantity);

    return ammo;
}

// 0x47905C
int weaponGetPrimaryActionPointCost(Object* weapon)
{
    if (weapon == nullptr) {
        return -1;
    }

    Proto* proto;
    protoGetProto(weapon, &proto);

    return proto->item.data.weapon.actionPointCost1;
}

// NOTE: Inlined.
//
// 0x479084
int weaponGetSecondaryActionPointCost(Object* weapon)
{
    if (weapon == nullptr) {
        return -1;
    }

    Proto* proto;
    protoGetProto(weapon, &proto);

    return proto->item.data.weapon.actionPointCost2;
}

// 0x4790AC item_w_compute_ammo_cost
int weaponComputeAmmoCost(const Object* obj, int* ammoQty)
{
    if (ammoQty == nullptr) {
        return -1;
    }

    if (obj == nullptr) {
        return 0;
    }

    const ProtoId protoId = ProtoId(obj);
    if (protoId == ItemProtoTypeId::SuperCattleProd || protoId == ItemProtoTypeId::MegaPowerFist) {
        *ammoQty *= 2;
    }

    return 0;
}

// Returns whether the weapon has enough loaded ammo to perform at least one
// shot/bullet for the selected hit mode.
bool weaponHasAmmoForAttack(const Object* weapon, HitMode hitMode)
{
    if (weapon == nullptr) {
        return false;
    }

    if (ammoGetCapacity(const_cast<Object*>(weapon)) <= 0) {
        return true;
    }

    int currentAmmo = ammoGetQuantity(const_cast<Object*>(weapon));
    if (currentAmmo <= 0) {
        // Exiting early here matches Sfall, but means that a hook can't
        // make attacks cost zero ammo if the weapon is empty.
        return false;
    }

    int checkWeaponAmmoCost = 0;
    configGetInt(&gContentConfig, CONTENT_CONFIG_COMBAT_SECTION, "check_weapon_ammo_cost", &checkWeaponAmmoCost, 1);
    if (checkWeaponAmmoCost == 0) {
        return true;
    }

    int rounds = 1;
    AnimationType anim = weaponGetAnimationForHitMode(const_cast<Object*>(weapon), hitMode);
    if (anim == ANIM_FIRE_BURST || anim == ANIM_FIRE_CONTINUOUS) {
        rounds = weaponGetBurstRounds(const_cast<Object*>(weapon));
    }

    int ammoCost = rounds;
    if (rounds == 1 && weaponComputeAmmoCost(weapon, &ammoCost) == -1) {
        return false;
    }

    ammoCost = scriptHooks_AmmoCost(const_cast<Object*>(weapon), rounds, ammoCost, AMMO_COST_HOOK_CHECK_OUT_OF_AMMO);

    int ammoCostPerRound = ammoCost;
    if (rounds > 1) {
        if (ammoCost == 0) {
            ammoCostPerRound = 0;
        } else {
            ammoCostPerRound = (ammoCost + rounds - 1) / rounds;
        }
    }

    return ammoCostPerRound <= currentAmmo;
}

// 0x4790E8
bool weaponIsGrenade(Object* weapon)
{
    DamageType damageType = weaponGetDamageType(nullptr, weapon);
    return damageType == DAMAGE_TYPE_EXPLOSION || damageType == DAMAGE_TYPE_PLASMA || damageType == DAMAGE_TYPE_EMP;
}

// 0x47910C
int weaponGetDamageRadius(Object* weapon, HitMode hitMode)
{
    AttackType attackType = weaponGetAttackTypeForHitMode(weapon, hitMode);
    AnimationType anim = weaponGetAnimationForHitMode(weapon, hitMode);
    DamageType damageType = weaponGetDamageType(nullptr, weapon);

    int radius = 0;
    if (attackType == ATTACK_TYPE_RANGED) {
        if (anim == ANIM_FIRE_SINGLE && damageType == DAMAGE_TYPE_EXPLOSION) {
            // NOTE: Uninline.
            radius = weaponGetRocketExplosionRadius(weapon);
        }
    } else if (attackType == ATTACK_TYPE_THROW) {
        // NOTE: Uninline.
        if (weaponIsGrenade(weapon)) {
            // NOTE: Uninline.
            radius = weaponGetGrenadeExplosionRadius(weapon);
        }
    }
    return radius;
}

// 0x479180
int weaponGetGrenadeExplosionRadius(Object* weapon)
{
    // SFALL
    if (gExplosionRadius != -1) {
        return gExplosionRadius;
    }

    return gGrenadeExplosionRadius;
}

// 0x479188
int weaponGetRocketExplosionRadius(Object* weapon)
{
    // SFALL
    if (gExplosionRadius != -1) {
        return gExplosionRadius;
    }

    return gRocketExplosionRadius;
}

// 0x479190
int weaponGetAmmoArmorClassModifier(Object* weapon)
{
    // NOTE: Uninline.
    const ProtoId ammoTypeProtoId = weaponGetAmmoTypeProtoId(weapon);
    if (!ammoTypeProtoId.valid()) {
        return 0;
    }

    Proto* proto;
    if (protoGetProto(ammoTypeProtoId, &proto) == -1) {
        return 0;
    }

    return proto->item.data.ammo.armorClassModifier;
}

// 0x4791E0
int weaponGetAmmoDamageResistanceModifier(Object* weapon)
{
    // NOTE: Uninline.
    const ProtoId ammoTypeProtoId = weaponGetAmmoTypeProtoId(weapon);
    if (!ammoTypeProtoId.valid()) {
        return 0;
    }

    Proto* proto;
    if (protoGetProto(ammoTypeProtoId, &proto) == -1) {
        return 0;
    }

    return proto->item.data.ammo.damageResistanceModifier;
}

// 0x479230
int weaponGetAmmoDamageMultiplier(Object* weapon)
{
    // NOTE: Uninline.
    const ProtoId ammoTypeProtoId = weaponGetAmmoTypeProtoId(weapon);
    if (!ammoTypeProtoId.valid()) {
        return 1;
    }

    Proto* proto;
    if (protoGetProto(ammoTypeProtoId, &proto) == -1) {
        return 1;
    }

    return proto->item.data.ammo.damageMultiplier;
}

// 0x479294
int weaponGetAmmoDamageDivisor(Object* weapon)
{
    // NOTE: Uninline.
    const ProtoId ammoTypeProtoId = weaponGetAmmoTypeProtoId(weapon);
    if (!ammoTypeProtoId.valid()) {
        return 1;
    }

    Proto* proto;
    if (protoGetProto(ammoTypeProtoId, &proto) == -1) {
        return 1;
    }

    return proto->item.data.ammo.damageDivisor;
}

// 0x4792F8
int armorGetArmorClass(Object* armor)
{
    if (armor == nullptr) {
        return 0;
    }

    Proto* proto;
    protoGetProto(armor, &proto);

    return proto->item.data.armor.armorClass;
}

// 0x479318
int armorGetDamageResistance(Object* armor, DamageType damageType)
{
    if (armor == nullptr) {
        return 0;
    }

    Proto* proto;
    protoGetProto(armor, &proto);

    return proto->item.data.armor.damageResistance[damageType];
}

// 0x479338
int armorGetDamageThreshold(Object* armor, DamageType damageType)
{
    if (armor == nullptr) {
        return 0;
    }

    Proto* proto;
    protoGetProto(armor, &proto);

    return proto->item.data.armor.damageThreshold[damageType];
}

// 0x479358
Perk armorGetPerk(Object* armor)
{
    if (armor == nullptr) {
        return PERK_INVALID;
    }

    Proto* proto;
    protoGetProto(armor, &proto);

    return proto->item.data.armor.perk;
}

// 0x479380
CritterFrameId armorGetMaleFrameId(Object* armor)
{
    if (armor == nullptr) {
        return CritterFrameId::Invalid;
    }

    Proto* proto;
    protoGetProto(armor, &proto);

    return FrmId(proto->item.data.armor.maleFid).frameId<CritterFrameId>();
}

// 0x4793A8
CritterFrameId armorGetFemaleFrameId(Object* armor)
{
    if (armor == nullptr) {
        return CritterFrameId::Invalid;
    }

    Proto* proto;
    protoGetProto(armor, &proto);

    return FrmId(proto->item.data.armor.femaleFid).frameId<CritterFrameId>();
}

// 0x4793D0
int miscItemGetMaxCharges(Object* miscItem)
{
    if (miscItem == nullptr) {
        return 0;
    }

    Proto* proto;
    protoGetProto(miscItem, &proto);

    return proto->item.data.misc.charges;
}

// 0x4793F0
int miscItemGetCharges(Object* miscItem)
{
    if (miscItem == nullptr) {
        return 0;
    }

    return miscItem->data.item.misc.charges;
}

// 0x4793F8
int miscItemSetCharges(Object* miscItem, int charges)
{
    if (miscItem == nullptr) {
        return -1;
    }

    // NOTE: Uninline.
    int maxCharges = miscItemGetMaxCharges(miscItem);

    if (charges < 0) {
        charges = 0;
    } else if (charges > maxCharges) {
        charges = maxCharges;
    }

    miscItem->data.item.misc.charges = charges;

    return 0;
}

// NOTE: Unused.
//
// 0x479434
int miscItemGetPowerType(Object* miscItem)
{
    if (miscItem == nullptr) {
        return 0;
    }

    Proto* proto;
    protoGetProto(miscItem, &proto);

    return proto->item.data.misc.powerType;
}

// NOTE: Inlined.
//
// 0x479454
ProtoId miscItemGetPowerTypeProtoId(Object* miscItem)
{
    if (miscItem == nullptr) {
        return ProtoId::Empty();
    }

    Proto* proto;
    protoGetProto(miscItem, &proto);

    return ProtoId(proto->item.data.misc.powerTypePid);
}

// 0x47947C
bool miscItemUsesCharges(Object* miscItem)
{
    if (miscItem == nullptr) {
        return false;
    }

    Proto* proto;
    protoGetProto(miscItem, &proto);

    return proto->item.data.misc.charges != 0;
}

// 0x4794A4
UseItemResultCode miscItemUseCharged(Object* critter, Object* miscItem)
{
    const ProtoId miscItemProtoId = ProtoId(miscItem);
    if (miscItemProtoId == ItemProtoTypeId::StealthBoy
        || miscItemProtoId == ItemProtoTypeId::GeigerCounter
        || miscItemProtoId == ItemProtoTypeId::ActivatedStealthBoy
        || miscItemProtoId == ItemProtoTypeId::ActivatedGeigerCounter) {
        // NOTE: Uninline.
        bool isOn = miscItemIsOn(miscItem);

        if (isOn) {
            miscItemTurnOff(miscItem);
        } else {
            miscItemTurnOn(miscItem);
        }
    } else if (miscItemProtoId == ItemProtoTypeId::MotionSensor) {
        // NOTE: Uninline.
        if (miscItemConsumeCharge(miscItem) == 0) {
            automapShow(true, true);
        } else {
            MessageListItem messageListItem;
            // %s has no charges left.
            messageListItem.num = 5;
            if (messageListGetItem(&gItemsMessageList, &messageListItem)) {
                char text[80];
                const char* itemName = objectGetName(miscItem);
                snprintf(text, sizeof(text), messageListItem.text, itemName);
                displayMonitorAddMessage(text);
            }
        }
    }

    return USE_ITEM_RESULT_OK;
}

// 0x4795A4
int miscItemConsumeCharge(Object* item)
{
    // NOTE: Uninline.
    int charges = miscItemGetCharges(item);
    if (charges <= 0) {
        return -1;
    }

    // NOTE: Uninline.
    miscItemSetCharges(item, charges - 1);

    return 0;
}

// 0x4795F0
int miscItemTrickleEventProcess(Object* item, void* data)
{
    // NOTE: Uninline.
    if (miscItemConsumeCharge(item) == 0) {
        int delay;
        const ProtoId itemProtoId = ProtoId(item);
        if (itemProtoId == ItemProtoTypeId::StealthBoy || itemProtoId == ItemProtoTypeId::ActivatedStealthBoy) {
            delay = 600;
        } else {
            delay = 3000;
        }

        queueAddEvent(delay, item, nullptr, EVENT_TYPE_ITEM_TRICKLE);
    } else {
        Object* critter = objectGetOwner(item);
        if (critter == gDude) {
            MessageListItem messageListItem;
            // %s has no charges left.
            messageListItem.num = 5;
            if (messageListGetItem(&gItemsMessageList, &messageListItem)) {
                char text[80];
                const char* itemName = objectGetName(item);
                snprintf(text, sizeof(text), messageListItem.text, itemName);
                displayMonitorAddMessage(text);
            }
        }
        miscItemTurnOff(item);
    }

    return 0;
}

// 0x4796A8
bool miscItemIsOn(Object* obj)
{
    if (obj == nullptr) {
        return false;
    }

    if (!miscItemUsesCharges(obj)) {
        return false;
    }

    return queueHasEvent(obj, EVENT_TYPE_ITEM_TRICKLE);
}

// Turns on geiger counter or stealth boy.
//
// 0x4796D0
int miscItemTurnOn(Object* item)
{
    MessageListItem messageListItem;
    char text[80];

    Object* critter = objectGetOwner(item);
    if (critter == nullptr) {
        // This item can only be used from the interface bar.
        messageListItem.num = 9;
        if (messageListGetItem(&gItemsMessageList, &messageListItem)) {
            displayMonitorAddMessage(messageListItem.text);
        }

        return -1;
    }

    // NOTE: Uninline.
    if (miscItemConsumeCharge(item) != 0) {
        if (critter == gDude) {
            messageListItem.num = 5;
            if (messageListGetItem(&gItemsMessageList, &messageListItem)) {
                char* name = objectGetName(item);
                snprintf(text, sizeof(text), messageListItem.text, name);
                displayMonitorAddMessage(text);
            }
        }

        return -1;
    }

    ProtoId itemProtoId = ProtoId(item);
    if (itemProtoId == ItemProtoTypeId::StealthBoy || itemProtoId == ItemProtoTypeId::ActivatedStealthBoy) {
        queueAddEvent(600, item, nullptr, EVENT_TYPE_ITEM_TRICKLE);
        itemProtoId = ItemProtoTypeId::ActivatedStealthBoy;

        if (critter != nullptr) {
            // NOTE: Uninline.
            stealthBoyTurnOn(critter);
        }
    } else {
        queueAddEvent(3000, item, nullptr, EVENT_TYPE_ITEM_TRICKLE);
        itemProtoId = ItemProtoTypeId::ActivatedGeigerCounter;
    }

    item->pid = itemProtoId.pid();

    if (critter == gDude) {
        // %s is on.
        messageListItem.num = 6;
        if (messageListGetItem(&gItemsMessageList, &messageListItem)) {
            char* name = objectGetName(item);
            snprintf(text, sizeof(text), messageListItem.text, name);
            displayMonitorAddMessage(text);
        }

        if (itemProtoId == ItemProtoTypeId::ActivatedGeigerCounter) {
            // You pass the Geiger counter over you body. The rem counter reads: %d
            messageListItem.num = 8;
            if (messageListGetItem(&gItemsMessageList, &messageListItem)) {
                int radiation = critterGetRadiation(critter);
                snprintf(text, sizeof(text), messageListItem.text, radiation);
                displayMonitorAddMessage(text);
            }
        }
    }

    return 0;
}

// Turns off geiger counter or stealth boy.
//
// 0x479898
int miscItemTurnOff(Object* item)
{
    Object* owner = objectGetOwner(item);

    // SFALL: Fix for being unable to sell used geiger counters or stealth
    // boys: a turned off item isn't queued anymore (the flag stayed, and the
    // barter refused the item as an active one).
    if (itemCanSellUsedGeiger()) {
        item->flags &= ~OBJECT_QUEUED;
    }
    queueRemoveEventsByType(item, EVENT_TYPE_ITEM_TRICKLE);

    ProtoId itemProtoId = ProtoId(item);
    if (owner != nullptr && itemProtoId == ItemProtoTypeId::ActivatedStealthBoy) {
        stealthBoyTurnOff(owner, item);
    }

    if (itemProtoId == ItemProtoTypeId::StealthBoy || itemProtoId == ItemProtoTypeId::ActivatedStealthBoy) {
        itemProtoId = ItemProtoTypeId::StealthBoy;
    } else {
        itemProtoId = ItemProtoTypeId::GeigerCounter;
    }

    item->pid = itemProtoId.pid();

    if (owner == gDude) {
        interfaceUpdateItems(false, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
    }

    if (owner == gDude) {
        // %s is off.
        MessageListItem messageListItem;
        messageListItem.num = 7;
        if (messageListGetItem(&gItemsMessageList, &messageListItem)) {
            const char* name = objectGetName(item);
            char text[80];
            snprintf(text, sizeof(text), messageListItem.text, name);
            displayMonitorAddMessage(text);
        }
    }

    return 0;
}

// 0x479954
int miscItemTurnOffFromQueue(Object* obj, void* data)
{
    miscItemTurnOff(obj);
    return 1;
}

// NOTE: Inlined.
//
// 0x479960
static int stealthBoyTurnOn(Object* object)
{
    if ((object->flags & OBJECT_TRANS_GLASS) != OBJECT_NONE) {
        return -1;
    }

    object->flags |= OBJECT_TRANS_GLASS;

    Rect rect;
    objectGetRect(object, &rect);
    tileWindowRefreshRect(&rect, object->elevation);

    return 0;
}

// 0x479998
static int stealthBoyTurnOff(Object* critter, Object* item)
{
    Object* item1 = critterGetItem1(critter);
    if (item1 != nullptr && item1 != item && ProtoId(item1) == ItemProtoTypeId::ActivatedStealthBoy) {
        return -1;
    }

    Object* item2 = critterGetItem2(critter);
    if (item2 != nullptr && item2 != item && ProtoId(item2) == ItemProtoTypeId::ActivatedStealthBoy) {
        return -1;
    }

    if ((critter->flags & OBJECT_TRANS_GLASS) == OBJECT_NONE) {
        return -1;
    }

    critter->flags &= ~OBJECT_TRANS_GLASS;

    Rect rect;
    objectGetRect(critter, &rect);
    tileWindowRefreshRect(&rect, critter->elevation);

    return 0;
}

// 0x479A00
int containerGetMaxSize(Object* container)
{
    if (container == nullptr) {
        return 0;
    }

    Proto* proto;
    protoGetProto(container, &proto);

    return proto->item.data.container.maxSize;
}

// 0x479A20
int containerGetTotalSize(Object* container)
{
    if (container == nullptr) {
        return 0;
    }

    int totalSize = 0;

    Inventory* inventory = &(container->data.inventory);
    for (int index = 0; index < inventory->length; index++) {
        InventoryItem* inventoryItem = &(inventory->items[index]);

        int size = itemGetSize(inventoryItem->item);
        totalSize += inventory->items[index].quantity * size;
    }

    return totalSize;
}

// 0x479A74
int ammoGetArmorClassModifier(Object* armor)
{
    if (armor == nullptr) {
        return 0;
    }

    Proto* proto;
    if (protoGetProto(armor, &proto) == -1) {
        return 0;
    }

    return proto->item.data.ammo.armorClassModifier;
}

// 0x479AA4
int ammoGetDamageResistanceModifier(Object* armor)
{
    if (armor == nullptr) {
        return 0;
    }

    Proto* proto;
    if (protoGetProto(armor, &proto) == -1) {
        return 0;
    }

    return proto->item.data.ammo.damageResistanceModifier;
}

// 0x479AD4
int ammoGetDamageMultiplier(Object* armor)
{
    if (armor == nullptr) {
        return 0;
    }

    Proto* proto;
    if (protoGetProto(armor, &proto) == -1) {
        return 0;
    }

    return proto->item.data.ammo.damageMultiplier;
}

// 0x479B04
int ammoGetDamageDivisor(Object* armor)
{
    if (armor == nullptr) {
        return 0;
    }

    Proto* proto;
    if (protoGetProto(armor, &proto) == -1) {
        return 0;
    }

    return proto->item.data.ammo.damageDivisor;
}

// Adds Drug event to event queue.
// [duration] is in minutes
//
// 0x479B44
static int _insert_drug_effect(Object* critter, Object* item, int duration, Stat* stats, int* mods)
{
    int index;
    for (index = 0; index < 3; index++) {
        if (mods[index] != 0) {
            break;
        }
    }

    if (index == 3) {
        return -1;
    }

    DrugEffectEvent* drugEffectEvent = (DrugEffectEvent*)internal_malloc(sizeof(*drugEffectEvent));
    if (drugEffectEvent == nullptr) {
        return -1;
    }

    drugEffectEvent->drugPid = item->pid;

    for (index = 0; index < 3; index++) {
        drugEffectEvent->stats[index] = stats[index];
        drugEffectEvent->modifiers[index] = mods[index];
    }

    int delay = 600 * duration;
    if (critter == gDude) {
        if (traitIsSelectedAndActive(TRAIT_CHEM_RESISTANT)) {
            delay /= 2;
        }
    }

    if (queueAddEvent(delay, critter, drugEffectEvent, EVENT_TYPE_DRUG) == -1) {
        internal_free(drugEffectEvent);
        return -1;
    }

    return 0;
}

// 0x479C20
static void _perform_drug_effect(Object* critter, Stat* stats, int* mods, bool isImmediate)
{
    MessageListItem messageListItem;
    const char* name;
    const char* text;
    char msgBuf[92]; // TODO: Size is probably wrong.

    bool statsChanged = false;

    int startIndex = 0;
    bool firstStatIsMinimum = false;
    if (stats[0] == -2) {
        startIndex = 1;
        firstStatIsMinimum = true;
    }

    for (int index = startIndex; index < 3; index++) {
        int oldStatBonus;
        int statBonus;
        Stat stat = stats[index];
        if (stat == STAT_INVALID) {
            continue;
        }

        if (stat == STAT_CURRENT_HIT_POINTS) {
            critter->data.critter.combat.maneuver &= ~CRITTER_MANUEVER_FLEEING;
        }

        oldStatBonus = critterGetBonusStat(critter, stat);

        int before = (critter == gDude)
            ? critterGetStat(gDude, stat)
            : 0;

        if (firstStatIsMinimum) {
            statBonus = randomBetween(mods[index - 1], mods[index]) + oldStatBonus;
            firstStatIsMinimum = false;
        } else {
            statBonus = mods[index] + oldStatBonus;
        }

        if (stat == STAT_CURRENT_HIT_POINTS) {
            int currentHp = critterGetBaseStatWithTraitModifier(critter, STAT_CURRENT_HIT_POINTS);
            if (statBonus + currentHp <= 0 && critter != gDude) {
                name = critterGetName(critter);
                // %s succumbs to the adverse effects of chems.
                text = getmsg(&gItemsMessageList, &messageListItem, 600);
                snprintf(msgBuf, sizeof(msgBuf), text, name);
                _combatKillCritterOutsideCombat(critter, msgBuf);
            }
        }

        critterSetBonusStat(critter, stat, statBonus);

        if (critter == gDude) {
            if (stat == STAT_CURRENT_HIT_POINTS) {
                interfaceRenderHitPoints(true);
            }

            int after = critterGetStat(critter, stat);
            if (after != before) {
                // 1 - You gained %d %s.
                // 2 - You lost %d %s.
                messageListItem.num = after < before ? 2 : 1;
                if (messageListGetItem(&gItemsMessageList, &messageListItem)) {
                    char* statName = statGetName(stat);
                    snprintf(msgBuf, sizeof(msgBuf), messageListItem.text, after < before ? before - after : after - before, statName);
                    displayMonitorAddMessage(msgBuf);
                    statsChanged = true;
                }
            }
        }
    }

    if (critterGetStat(critter, STAT_CURRENT_HIT_POINTS) > 0) {
        if (critter == gDude && !statsChanged && isImmediate) {
            // Nothing happens.
            messageListItem.num = 10;
            if (messageListGetItem(&gItemsMessageList, &messageListItem)) {
                displayMonitorAddMessage(messageListItem.text);
            }
        }
    } else {
        if (critter == gDude) {
            // You suffer a fatal heart attack from chem overdose.
            messageListItem.num = 4;
            if (messageListGetItem(&gItemsMessageList, &messageListItem)) {
                stringCopy(msgBuf, messageListItem.text);
                // TODO: Why message is ignored?
            }
        } else {
            name = critterGetName(critter);
            // %s succumbs to the adverse effects of chems.
            text = getmsg(&gItemsMessageList, &messageListItem, 600);
            snprintf(msgBuf, sizeof(msgBuf), text, name);
            // TODO: Why message is ignored?
        }
    }
}

// 0x479EE4
static bool _drug_effect_allowed(Object* critter, const ProtoId& protoId)
{
    int index;
    DrugDescription* drugDescription;
    for (index = 0; index < ADDICTION_COUNT; index++) {
        drugDescription = &(gDrugDescriptions[index]);
        if (ProtoId(drugDescription->drugPid) == protoId) {
            break;
        }
    }

    if (index == ADDICTION_COUNT) {
        return true;
    }

    int maxEffects = drugDescription->maxActiveEffects;
    auto overrideIt = gDrugNumEffectsOverrides.find(protoId.pid());
    if (overrideIt != gDrugNumEffectsOverrides.end()) {
        maxEffects = overrideIt->second;
    }

    if (maxEffects == 0) {
        return true;
    }

    // TODO: Probably right, but let's check it once.
    int count = 0;
    DrugEffectEvent* drugEffectEvent = (DrugEffectEvent*)queueFindFirstEvent(critter, EVENT_TYPE_DRUG);
    while (drugEffectEvent != nullptr) {
        if (ProtoId(drugEffectEvent->drugPid) == protoId) {
            count++;
            if (count >= maxEffects) {
                return false;
            }
        }
        drugEffectEvent = (DrugEffectEvent*)queueFindNextEvent(critter, EVENT_TYPE_DRUG);
    }

    return true;
}

// 0x479F60
UseItemResultCode drugItemTakeDrug(Object* critter, Object* item)
{
    // This matches original HOOK_USEOBJON implementation from sfall.
    // This was needed because normally objectUseItemOnInternal won't get called for drugs.
    int hookResult = scriptHooks_UseItemOn(critter, critter, item);
    if (hookResult != -1) {
        return static_cast<UseItemResultCode>(hookResult);
    }

    if (critterIsDead(critter)) {
        return USE_ITEM_RESULT_ERROR;
    }

    if (critterGetBodyType(critter) == BODY_TYPE_ROBOTIC) {
        return USE_ITEM_RESULT_ERROR;
    }

    Proto* proto;
    protoGetProto(item, &proto);

    if (ProtoId(item) == ItemProtoTypeId::JetAntidote) {
        WithdrawalEvent* withdrawalEvent = withdrawalGetEvent(critter, ItemProtoTypeId::Jet);
        bool isLegacyDudeAddiction = critter == gDude
            && withdrawalEvent == nullptr
            && dudeIsAddicted(ItemProtoTypeId::Jet);

        if (withdrawalEvent != nullptr || isLegacyDudeAddiction) {
            if (withdrawalEvent == nullptr || !withdrawalEvent->active) {
                performWithdrawalEnd(critter, PERK_JET_ADDICTION);
            }

            if (withdrawalEvent != nullptr) {
                _wd_obj = critter;
                queueClearByEventType(EVENT_TYPE_WITHDRAWAL, itemClearJetWithdrawal);
            }

            if (critter == gDude) {
                // NOTE: Uninline.
                dudeClearAddiction(ItemProtoTypeId::Jet);
            }

            // SFALL: Fix for Jet antidote not being removed.
            return USE_ITEM_RESULT_REMOVE;
        }
    }

    _wd_obj = critter;
    _wd_gvar = drugGetAddictionGvarByProtoId(item);
    _wd_onset = proto->item.data.drug.withdrawalOnset;

    queueClearByEventType(EVENT_TYPE_WITHDRAWAL, _item_wd_clear_all);

    if (_drug_effect_allowed(critter, item)) {
        _perform_drug_effect(critter, proto->item.data.drug.stat, proto->item.data.drug.amount, true);
        _insert_drug_effect(critter, item, proto->item.data.drug.duration1, proto->item.data.drug.stat, proto->item.data.drug.amount1);
        _insert_drug_effect(critter, item, proto->item.data.drug.duration2, proto->item.data.drug.stat, proto->item.data.drug.amount2);
    } else {
        if (critter == gDude) {
            MessageListItem messageListItem;
            // That didn't seem to do that much.
            char* msg = getmsg(&gItemsMessageList, &messageListItem, 50);
            displayMonitorAddMessage(msg);
        }
    }

    bool isAddicted = withdrawalGetEvent(critter, item) != nullptr;
    if (critter == gDude) {
        // Preserve addictions from saves created before permanent Jet
        // withdrawal events were kept in the queue.
        isAddicted = isAddicted || dudeIsAddicted(item);
    }

    if (!isAddicted) {
        int addictionChance = proto->item.data.drug.addictionChance;
        if (critter == gDude) {
            if (traitIsSelectedAndActive(TRAIT_CHEM_RELIANT)) {
                addictionChance *= 2;
            }

            if (traitIsSelectedAndActive(TRAIT_CHEM_RESISTANT)) {
                addictionChance /= 2;
            }

            if (perkGetRank(gDude, PERK_FLOWER_CHILD)) {
                addictionChance /= 2;
            }
        }

        if (randomBetween(1, 100) <= addictionChance) {
            _insert_withdrawal(critter, 1, proto->item.data.drug.withdrawalOnset, proto->item.data.drug.withdrawalEffect, item);

            if (critter == gDude) {
                // NOTE: Uninline.
                dudeSetAddiction(item);
            }
        }
    }

    return USE_ITEM_RESULT_REMOVE;
}

// 0x47A178
int drugItemClear(Object* obj, void* data)
{
    if (objectIsPartyMember(obj)) {
        return 0;
    }

    drugEffectEventProcess(obj, data);

    return 1;
}

// 0x47A198
int drugEffectEventProcess(Object* obj, void* data)
{
    DrugEffectEvent* drugEffectEvent = (DrugEffectEvent*)data;

    if (ProtoId(obj).objectType() != OBJ_TYPE_CRITTER) {
        return 0;
    }

    _perform_drug_effect(obj, drugEffectEvent->stats, drugEffectEvent->modifiers, false);

    if (!(obj->data.critter.combat.results & DAM_DEAD)) {
        return 0;
    }

    return 1;
}

// 0x47A1D0
int drugEffectEventRead(File* stream, void** dataPtr)
{
    DrugEffectEvent* drugEffectEvent = (DrugEffectEvent*)internal_malloc(sizeof(*drugEffectEvent));
    if (drugEffectEvent == nullptr) {
        return -1;
    }

    if (fileReadInt32EnumList<Stat>(stream, drugEffectEvent->stats, 3) == -1) goto err;
    if (fileReadInt32List(stream, drugEffectEvent->modifiers, 3) == -1) goto err;

    // SFALL: The drug pid isn't in the save, it's restored after the game is
    // loaded (see `drugEffectEventsRestorePids`).
    drugEffectEvent->drugPid = 0;

    *dataPtr = drugEffectEvent;
    return 0;

err:

    internal_free(drugEffectEvent);
    return -1;
}

// 0x47A254
int drugEffectEventWrite(File* stream, void* data)
{
    DrugEffectEvent* drugEffectEvent = (DrugEffectEvent*)data;

    if (fileWriteInt32EnumList<Stat>(stream, drugEffectEvent->stats, 3) == -1) return -1;
    if (fileWriteInt32List(stream, drugEffectEvent->modifiers, 3) == -1) return -1;

    return 0;
}

// SFALL: Fix for gaining stats from more than two doses of a specific chem
// after save-load. The original doesn't save the drug pid of a drug effect
// event, so the loaded effects didn't count as doses (`_drug_effect_allowed`).
// sfall saves the pids in sfallgv.sav, in the order of the events in the
// queue.
static std::vector<int> gDrugEffectLoadedPids;

std::vector<int> drugEffectEventsGetPids()
{
    std::vector<int> pids;
    for (void* data : queueGetEventsData(EVENT_TYPE_DRUG)) {
        pids.push_back(static_cast<DrugEffectEvent*>(data)->drugPid);
    }
    return pids;
}

void drugEffectEventsSetLoadedPids(const std::vector<int>& pids)
{
    gDrugEffectLoadedPids = pids;
}

// SFALL: The pid of a loaded drug effect: the saved one in the queue order;
// without it (a save made without sfallgv.sav's list) the drug whose effects
// match the event's (sfall's `item_d_load_subfix`).
void drugEffectEventsRestorePids()
{
    size_t pidIndex = 0;
    for (void* data : queueGetEventsData(EVENT_TYPE_DRUG)) {
        DrugEffectEvent* drugEffectEvent = static_cast<DrugEffectEvent*>(data);
        if (drugEffectEvent->drugPid != 0) {
            continue;
        }

        if (pidIndex < gDrugEffectLoadedPids.size()) {
            // Only a drug's pid (a bad one is inferred, as without the list).
            int drugPid = gDrugEffectLoadedPids[pidIndex++];
            Proto* proto;
            if (ProtoId(drugPid).objectType() == OBJ_TYPE_ITEM
                && protoGetProto(ProtoId(drugPid), &proto) != -1
                && proto->item.type == ITEM_TYPE_DRUG) {
                drugEffectEvent->drugPid = drugPid;
            }
        }

        if (drugEffectEvent->drugPid != 0) {
            continue;
        }

        for (int index = 0; index < ADDICTION_COUNT; index++) {
            DrugDescription* drugDescription = &(gDrugDescriptions[index]);
            if (drugDescription->maxActiveEffects == 0) {
                continue;
            }

            Proto* proto;
            if (protoGetProto(ProtoId(drugDescription->drugPid), &proto) == -1) {
                continue;
            }

            bool matches = true;
            for (int effect = 0; effect < 3; effect++) {
                if (proto->item.data.drug.stat[effect] != drugEffectEvent->stats[effect]
                    || proto->item.data.drug.amount[effect] != drugEffectEvent->modifiers[effect]) {
                    matches = false;
                    break;
                }
            }

            if (matches) {
                drugEffectEvent->drugPid = drugDescription->drugPid;
                break;
            }
        }
    }

    gDrugEffectLoadedPids.clear();
}

// 0x47A290
static int _insert_withdrawal(Object* obj, int active, int duration, Perk perk, const ProtoId& protoId)
{
    WithdrawalEvent* withdrawalEvent = (WithdrawalEvent*)internal_malloc(sizeof(*withdrawalEvent));
    if (withdrawalEvent == nullptr) {
        return -1;
    }

    withdrawalEvent->active = active;
    withdrawalEvent->pid = protoId.pid();
    withdrawalEvent->perk = perk;

    if (queueAddEvent(600 * duration, obj, withdrawalEvent, EVENT_TYPE_WITHDRAWAL) == -1) {
        internal_free(withdrawalEvent);
        return -1;
    }

    return 0;
}

static WithdrawalEvent* withdrawalGetEvent(Object* obj, const ProtoId& protoId)
{
    WithdrawalEvent* withdrawalEvent = (WithdrawalEvent*)queueFindFirstEvent(obj, EVENT_TYPE_WITHDRAWAL);
    while (withdrawalEvent != nullptr && ProtoId(withdrawalEvent->pid) != protoId) {
        withdrawalEvent = (WithdrawalEvent*)queueFindNextEvent(obj, EVENT_TYPE_WITHDRAWAL);
    }

    return withdrawalEvent;
}

// 0x47A2FC
int withdrawalClear(Object* obj, void* data)
{
    WithdrawalEvent* withdrawalEvent = (WithdrawalEvent*)data;

    if (objectIsPartyMember(obj)) {
        return 0;
    }

    if (!withdrawalEvent->active) {
        performWithdrawalEnd(obj, withdrawalEvent->perk);
    }

    return 1;
}

// 0x47A324
static int _item_wd_clear_all(Object* obj, void* data)
{
    WithdrawalEvent* withdrawalEvent = (WithdrawalEvent*)data;

    if (obj != _wd_obj) {
        return 0;
    }

    const ProtoId protoId = ProtoId(withdrawalEvent->pid);
    if (drugGetAddictionGvarByProtoId(protoId) != _wd_gvar) {
        return 0;
    }

    if (!withdrawalEvent->active) {
        performWithdrawalEnd(_wd_obj, withdrawalEvent->perk);
    }

    // schedule start of withdrawal
    _insert_withdrawal(obj, 1, _wd_onset, withdrawalEvent->perk, protoId);

    _wd_obj = nullptr;

    return 1;
}

static int itemClearJetWithdrawal(Object* obj, void* data)
{
    WithdrawalEvent* withdrawalEvent = (WithdrawalEvent*)data;

    return obj == _wd_obj && ProtoId(withdrawalEvent->pid) == ItemProtoTypeId::Jet;
}

// 0x47A384
int withdrawalEventProcess(Object* obj, void* data)
{
    WithdrawalEvent* withdrawalEvent = (WithdrawalEvent*)data;
    const ProtoId protoId = ProtoId(withdrawalEvent->pid);

    if (withdrawalEvent->active) {
        performWithdrawalStart(obj, withdrawalEvent->perk, protoId);
    } else {
        if (withdrawalEvent->perk == PERK_JET_ADDICTION) {
            // TODO: Support sfall's Drugs.ini JetWithdrawal setting, which can
            // make Jet withdrawal expire like other drug withdrawals.
            // SFALL: Keep a queue entry for permanent Jet addiction. Besides
            // preserving the addiction state, this lets UI code distinguish an
            // addicted critter from one whose withdrawal has ended.
            _insert_withdrawal(obj, 0, 10080, withdrawalEvent->perk, protoId);
            return 0;
        }

        performWithdrawalEnd(obj, withdrawalEvent->perk);

        if (obj == gDude) {
            // NOTE: Uninline.
            dudeClearAddiction(protoId);
        }
    }

    if (obj == gDude) {
        return 1;
    }

    return 0;
}

// read withdrawal event
// 0x47A404
int withdrawalEventRead(File* stream, void** dataPtr)
{
    WithdrawalEvent* withdrawalEvent = (WithdrawalEvent*)internal_malloc(sizeof(*withdrawalEvent));
    if (withdrawalEvent == nullptr) {
        return -1;
    }

    if (fileReadInt32(stream, &(withdrawalEvent->active)) == -1) goto err;
    if (fileReadInt32(stream, &(withdrawalEvent->pid)) == -1) goto err;
    if (fileReadInt32Enum<Perk>(stream, &(withdrawalEvent->perk)) == -1) goto err;

    *dataPtr = withdrawalEvent;
    return 0;

err:

    internal_free(withdrawalEvent);
    return -1;
}

// 0x47A484
int withdrawalEventWrite(File* stream, void* data)
{
    WithdrawalEvent* withdrawalEvent = (WithdrawalEvent*)data;

    if (fileWriteInt32(stream, withdrawalEvent->active) == -1) return -1;
    if (fileWriteInt32(stream, withdrawalEvent->pid) == -1) return -1;
    if (fileWriteInt32(stream, withdrawalEvent->perk) == -1) return -1;

    return 0;
}

// perform_withdrawal_start
// 0x47A4C4
static void performWithdrawalStart(Object* obj, Perk perk, const ProtoId& protoId)
{
    if (ProtoId(obj).objectType() != OBJ_TYPE_CRITTER) {
        debugPrint("\nERROR: perform_withdrawal_start: Was called on non-critter!");
        return;
    }

    perkAddEffect(obj, perk);

    if (obj == gDude) {
        char* description = perkGetDescription(perk);
        // SFALL: Fix crash when description is missing.
        if (description != nullptr) {
            displayMonitorAddMessage(description);
        }
    }

    int duration = 10080;
    auto durationOverride = gDrugAddictTimeOffOverrides.find(protoId.pid());
    if (durationOverride != gDrugAddictTimeOffOverrides.end()) {
        duration = durationOverride->second;
    }
    if (obj == gDude) {
        if (traitIsSelectedAndActive(TRAIT_CHEM_RELIANT)) {
            duration /= 2;
        }

        if (perkGetRank(obj, PERK_FLOWER_CHILD)) {
            duration /= 2;
        }
    }

    // schedule end of withdrawal
    _insert_withdrawal(obj, 0, duration, perk, protoId);
}

// perform_withdrawal_end
// 0x47A558
static void performWithdrawalEnd(Object* obj, Perk perk)
{
    if (ProtoId(obj).objectType() != OBJ_TYPE_CRITTER) {
        debugPrint("\nERROR: perform_withdrawal_end: Was called on non-critter!");
        return;
    }

    perkRemoveEffect(obj, perk);

    if (obj == gDude) {
        MessageListItem messageListItem;
        messageListItem.num = 3;
        if (messageListGetItem(&gItemsMessageList, &messageListItem)) {
            displayMonitorAddMessage(messageListItem.text);
        }
    }
}

// 0x47A5B4
static int drugGetAddictionGvarByProtoId(const ProtoId& drugProtoId)
{
    for (int index = 0; index < ADDICTION_COUNT; index++) {
        DrugDescription* drugDescription = &(gDrugDescriptions[index]);
        if (ProtoId(drugDescription->drugPid) == drugProtoId) {
            return drugDescription->gvar;
        }
    }

    return -1;
}

// NOTE: Inlined.
//
// 0x47A5E8
static void dudeSetAddiction(const ProtoId& drugProtoId)
{
    int gvar = drugGetAddictionGvarByProtoId(drugProtoId);
    if (gvar != -1) {
        gGameGlobalVars[gvar] = 1;
    }

    dudeEnableState(DUDE_STATE_ADDICTED);
}

// NOTE: Inlined.
//
// 0x47A60C
static void dudeClearAddiction(const ProtoId& drugProtoId)
{
    int gvar = drugGetAddictionGvarByProtoId(drugProtoId);
    if (gvar != -1) {
        gGameGlobalVars[gvar] = 0;
    }

    if (!dudeIsAddicted(ProtoId::Empty())) {
        dudeDisableState(DUDE_STATE_ADDICTED);
    }
}

// Returns `true` if dude has addiction to item with given pid or any addition
// if [pid] is -1.
//
// 0x47A640
static bool dudeIsAddicted(const ProtoId& drugProtoId)
{
    for (int index = 0; index < ADDICTION_COUNT; index++) {
        DrugDescription* drugDescription = &(gDrugDescriptions[index]);
        if (!drugProtoId.valid() || drugProtoId == ProtoId(drugDescription->drugPid)) {
            if (gGameGlobalVars[drugDescription->gvar] != 0) {
                return true;
            } else if (drugProtoId.valid()) {
                return false;
            }
        }
    }

    return false;
}

// item_caps_total
// 0x47A6A8
int itemGetTotalCaps(Object* obj)
{
    int amount = 0;

    Inventory* inventory = &(obj->data.inventory);
    for (int i = 0; i < inventory->length; i++) {
        InventoryItem* inventoryItem = &(inventory->items[i]);
        Object* item = inventoryItem->item;

        if (ProtoId(item) == ItemProtoTypeId::Money) {
            amount += inventoryItem->quantity;
        } else {
            if (itemGetType(item) == ITEM_TYPE_CONTAINER) {
                // recursively collect amount of caps in container
                amount += itemGetTotalCaps(item);
            }
        }
    }

    return amount;
}

// item_caps_adjust
// 0x47A6F8
int itemCapsAdjust(Object* obj, int amount)
{
    int caps = itemGetTotalCaps(obj);
    if (amount < 0 && caps < -amount) {
        return -1;
    }

    if (amount <= 0 || caps != 0) {
        Inventory* inventory = &(obj->data.inventory);

        for (int index = 0; index < inventory->length && amount != 0; index++) {
            InventoryItem* inventoryItem = &(inventory->items[index]);
            Object* item = inventoryItem->item;
            if (ProtoId(item) == ItemProtoTypeId::Money) {
                if (amount <= 0 && -amount >= inventoryItem->quantity) {
                    objectDestroy(item, nullptr);

                    amount += inventoryItem->quantity;

                    // NOTE: Uninline.
                    _item_compact(index, inventory);

                    index = -1;
                } else {
                    inventoryItem->quantity += amount;
                    amount = 0;
                }
            }
        }

        for (int index = 0; index < inventory->length && amount != 0; index++) {
            InventoryItem* inventoryItem = &(inventory->items[index]);
            Object* item = inventoryItem->item;
            if (itemGetType(item) == ITEM_TYPE_CONTAINER) {
                int capsInContainer = itemGetTotalCaps(item);
                if (amount <= 0 || capsInContainer <= 0) {
                    if (amount < 0) {
                        if (capsInContainer < -amount) {
                            if (itemCapsAdjust(item, capsInContainer) == 0) {
                                amount += capsInContainer;
                            }
                        } else {
                            if (itemCapsAdjust(item, amount) == 0) {
                                amount = 0;
                            }
                        }
                    }
                } else {
                    if (itemCapsAdjust(item, amount) == 0) {
                        amount = 0;
                    }
                }
            }
        }

        return 0;
    }

    Object* item;
    if (objectCreateWithProtoId(&item, ItemProtoTypeId::Money) == 0) {
        _obj_disconnect(item, nullptr);
        if (itemAdd(obj, item, amount) != 0) {
            objectDestroy(item, nullptr);
            return -1;
        }
    }

    return 0;
}

// 0x47A8C8
int itemGetMoney(Object* item)
{
    if (ProtoId(item) != ItemProtoTypeId::Money) {
        return -1;
    }

    return item->data.item.misc.charges;
}

// 0x47A8D8
int itemSetMoney(Object* item, int amount)
{
    if (ProtoId(item) != ItemProtoTypeId::Money) {
        return -1;
    }

    item->data.item.misc.charges = amount;

    return 0;
}

static void booksInit()
{
    booksInitVanilla();
    booksInitCustom();
}

static void booksExit()
{
    gBooks.clear();
}

static void booksInitVanilla()
{
    // 802: You learn new science information.
    booksAdd(ItemProtoTypeId::BigBookOfScience, 802, SKILL_SCIENCE);

    // 803: You learn a lot about repairing broken electronics.
    booksAdd(ItemProtoTypeId::DeansElectronics, 803, SKILL_REPAIR);

    // 804: You learn new ways to heal injury.
    booksAdd(ItemProtoTypeId::FirstAidBook, 804, SKILL_FIRST_AID);

    // 805: You learn how to handle your guns better.
    booksAdd(ItemProtoTypeId::GunsAndBullets, 805, SKILL_SMALL_GUNS);

    // 806: You learn a lot about wilderness survival.
    booksAdd(ItemProtoTypeId::ScoutHandBook, 806, SKILL_OUTDOORSMAN);
}

static void booksInitCustom()
{
    char* booksFilePath;
    configGetString(&gSfallConfig, SFALL_CONFIG_MISC_KEY, SFALL_CONFIG_BOOKS_FILE_KEY, &booksFilePath);
    if (booksFilePath == nullptr || *booksFilePath == '\0') {
        return;
    }

    ScopedConfig booksConfig(booksFilePath, false);
    if (!booksConfig) {
        return;
    }

    bool overrideVanilla = false;
    configGetBool(booksConfig.get(), "main", "overrideVanilla", &overrideVanilla);
    if (overrideVanilla) {
        gBooks.clear();
    }

    int bookCount = 0;
    configGetInt(booksConfig.get(), "main", "count", &bookCount);
    if (bookCount > BOOKS_MAX) {
        bookCount = BOOKS_MAX;
    }

    char sectionKey[4];
    for (int index = 0; index < bookCount; index++) {
        // Books numbering starts with 1.
        snprintf(sectionKey, sizeof(sectionKey), "%d", index + 1);

        int bookPid;
        if (!configGetInt(booksConfig.get(), sectionKey, "PID", &bookPid)) continue;

        int messageId;
        if (!configGetInt(booksConfig.get(), sectionKey, "TextID", &messageId)) continue;

        Skill skill;
        if (!configGetEnum<Skill>(booksConfig.get(), sectionKey, "Skill", &skill)) continue;

        booksAdd(ProtoId(bookPid), messageId, skill);
    }
}

static void booksAdd(const ProtoId& bookProtoId, int messageId, Skill skill)
{
    BookDescription bookDescription;
    bookDescription.bookPid = bookProtoId.pid();
    bookDescription.messageId = messageId;
    bookDescription.skill = skill;
    gBooks.emplace_back(std::move(bookDescription));
}

bool booksGetInfo(const ProtoId& protoId, int* messageIdPtr, Skill* skillPtr)
{
    for (auto& bookDescription : gBooks) {
        if (ProtoId(bookDescription.bookPid) == protoId) {
            *messageIdPtr = bookDescription.messageId;
            *skillPtr = bookDescription.skill;
            return true;
        }
    }
    return false;
}

static void explosionsInit()
{
    gExplosionEmitsLight = false;
    configGetBool(&gContentConfig, CONTENT_CONFIG_EXPLOSIONS_SECTION, "emit_light", &gExplosionEmitsLight);

    explosionsReset();
}

static void explosionsReset()
{
    gGrenadeExplosionRadius = 2;
    gRocketExplosionRadius = 3;

    gDynamiteMinDamage = 30;
    gDynamiteMaxDamage = 50;
    gPlasticExplosiveMinDamage = 40;
    gPlasticExplosiveMaxDamage = 80;

    configGetInt(&gContentConfig, CONTENT_CONFIG_EXPLOSIONS_SECTION, "dynamite_max", &gDynamiteMaxDamage, 50);
    gDynamiteMaxDamage = std::clamp(gDynamiteMaxDamage, 0, 9999);
    configGetInt(&gContentConfig, CONTENT_CONFIG_EXPLOSIONS_SECTION, "dynamite_min", &gDynamiteMinDamage, 30);
    gDynamiteMinDamage = std::clamp(gDynamiteMinDamage, 0, gDynamiteMaxDamage);
    configGetInt(&gContentConfig, CONTENT_CONFIG_EXPLOSIONS_SECTION, "plastic_explosive_max", &gPlasticExplosiveMaxDamage, 80);
    gPlasticExplosiveMaxDamage = std::clamp(gPlasticExplosiveMaxDamage, 0, 9999);
    configGetInt(&gContentConfig, CONTENT_CONFIG_EXPLOSIONS_SECTION, "plastic_explosive_min", &gPlasticExplosiveMinDamage, 40);
    gPlasticExplosiveMinDamage = std::clamp(gPlasticExplosiveMinDamage, 0, gPlasticExplosiveMaxDamage);

    gExplosives.clear();

    explosionSettingsReset();
}

static void explosionsExit()
{
    gExplosives.clear();
}

bool explosionEmitsLight()
{
    return gExplosionEmitsLight;
}

void weaponSetGrenadeExplosionRadius(int value)
{
    gGrenadeExplosionRadius = value;
}

void weaponSetRocketExplosionRadius(int value)
{
    gRocketExplosionRadius = value;
}

void explosiveAdd(const ProtoId& protoId, const ProtoId& activeProtoId, int minDamage, int maxDamage)
{
    for (auto it = gExplosives.begin(); it != gExplosives.end(); ++it) {
        if (ProtoId(it->pid) == protoId) {
            gExplosives.erase(it);
            break;
        }
    }
    ExplosiveDescription explosiveDescription;
    explosiveDescription.pid = protoId.pid();
    explosiveDescription.activePid = activeProtoId.pid();
    explosiveDescription.minDamage = minDamage;
    explosiveDescription.maxDamage = maxDamage;
    gExplosives.push_back(std::move(explosiveDescription));
}

bool explosiveIsExplosive(const ProtoId& protoId)
{
    if (protoId == ItemProtoTypeId::Dynamite) return true;
    if (protoId == ItemProtoTypeId::PlasticExplosives) return true;

    for (const auto& explosive : gExplosives) {
        if (ProtoId(explosive.pid) == protoId) return true;
    }

    return false;
}

bool explosiveIsActiveExplosive(const ProtoId& protoId)
{
    if (protoId == ItemProtoTypeId::ArmedDynamite) return true;
    if (protoId == ItemProtoTypeId::ArmedPlasticExplosives) return true;

    for (const auto& explosive : gExplosives) {
        if (ProtoId(explosive.activePid) == protoId) return true;
    }

    return false;
}

bool explosiveActivate(ProtoId& protoId)
{
    if (protoId == ItemProtoTypeId::Dynamite) {
        protoId = ItemProtoTypeId::ArmedDynamite;
        return true;
    }

    if (protoId == ItemProtoTypeId::PlasticExplosives) {
        protoId = ItemProtoTypeId::ArmedPlasticExplosives;
        return true;
    }

    for (const auto& explosive : gExplosives) {
        if (ProtoId(explosive.pid) == protoId) {
            protoId = ProtoId(explosive.activePid);
            return true;
        }
    }

    return false;
}

bool explosiveSetDamage(const ProtoId& protoId, int minDamage, int maxDamage)
{
    if (protoId == ItemProtoTypeId::Dynamite) {
        gDynamiteMinDamage = minDamage;
        gDynamiteMaxDamage = maxDamage;
        return true;
    }

    if (protoId == ItemProtoTypeId::PlasticExplosives) {
        gPlasticExplosiveMinDamage = minDamage;
        gPlasticExplosiveMaxDamage = maxDamage;
        return true;
    }

    // NOTE: For unknown reason this function do not update custom explosives
    // damage. Since we're after compatibility (at least at this time), the
    // only way to follow this behaviour.

    return false;
}

bool explosiveGetDamage(const ProtoId& protoId, int* minDamagePtr, int* maxDamagePtr)
{
    if (protoId == ItemProtoTypeId::Dynamite || protoId == ItemProtoTypeId::ArmedDynamite) {
        *minDamagePtr = gDynamiteMinDamage;
        *maxDamagePtr = gDynamiteMaxDamage;
        return true;
    }

    if (protoId == ItemProtoTypeId::PlasticExplosives || protoId == ItemProtoTypeId::ArmedPlasticExplosives) {
        *minDamagePtr = gPlasticExplosiveMinDamage;
        *maxDamagePtr = gPlasticExplosiveMaxDamage;
        return true;
    }

    for (const auto& explosive : gExplosives) {
        if (ProtoId(explosive.pid) == protoId) {
            *minDamagePtr = explosive.minDamage;
            *maxDamagePtr = explosive.maxDamage;
            return true;
        }
    }

    return false;
}

void explosionSettingsReset()
{
    gExplosionStartRotation = ROTATION_FIRST;
    gExplosionEndRotation = ROTATION_COUNT;
    gExplosionFrmId = MiscFrameId::Invalid;
    gExplosionRadius = -1;
    gExplosionDamageType = DAMAGE_TYPE_EXPLOSION;
    gExplosionMaxTargets = 6;
}

void explosionGetPattern(Rotation* startRotationPtr, Rotation* endRotationPtr)
{
    *startRotationPtr = gExplosionStartRotation;
    *endRotationPtr = gExplosionEndRotation;
}

void explosionSetPattern(Rotation startRotation, Rotation endRotation)
{
    gExplosionStartRotation = startRotation;
    gExplosionEndRotation = endRotation;
}

MiscFrmId explosionGetFrmId()
{
    return gExplosionFrmId;
}

void explosionSetFrmId(MiscFrmId frm)
{
    gExplosionFrmId = frm;
}

void explosionSetRadius(int radius)
{
    gExplosionRadius = radius;
}

DamageType explosionGetDamageType()
{
    return gExplosionDamageType;
}

void explosionSetDamageType(DamageType damageType)
{
    gExplosionDamageType = damageType;
}

int explosionGetMaxTargets()
{
    return gExplosionMaxTargets;
}

void explosionSetMaxTargets(int maxTargets)
{
    gExplosionMaxTargets = maxTargets;
}

// SFALL: Fix for being unable to sell used geiger counters or stealth boys
// (`CanSellUsedGeiger`, on by default).
bool itemCanSellUsedGeiger()
{
    bool canSellUsedGeiger;
    configGetBool(&gContentConfig, CONTENT_CONFIG_ITEMS_SECTION, "can_sell_used_geiger", &canSellUsedGeiger, true);
    return canSellUsedGeiger;
}

static void healingItemsInit()
{
    configGetInt(&gContentConfig, CONTENT_CONFIG_ITEMS_SECTION, "stimpak", &gHealingItemPids[HEALING_ITEM_STIMPAK], ProtoId(ItemProtoTypeId::Stimpak).pid());
    configGetInt(&gContentConfig, CONTENT_CONFIG_ITEMS_SECTION, "super_stimpak", &gHealingItemPids[HEALING_ITEM_SUPER_STIMPAK], ProtoId(ItemProtoTypeId::SuperStimpak).pid());
    configGetInt(&gContentConfig, CONTENT_CONFIG_ITEMS_SECTION, "healing_powder", &gHealingItemPids[HEALING_ITEM_HEALING_POWDER], ProtoId(ItemProtoTypeId::HealingPowder).pid());
}

bool itemIsHealing(const ProtoId& protoId)
{
    for (HealingItem index = HEALING_ITEM_FIRST; index < HEALING_ITEM_COUNT; index++) {
        if (gHealingItemPids[index] == protoId.pid()) {
            return true;
        }
    }

    return false;
}

} // namespace fallout
