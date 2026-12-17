#include "sfall_metarules.h"

#include <algorithm>
#include <math.h>
#include <memory>
#include <string.h>
#include <string>
#include <unordered_map>

#include "art.h"
#include "automap.h"
#include "character_editor.h"
#include "color.h"
#include "combat.h"
#include "combat_ai.h"
#include "config.h" // For Config, configInit, configFree
#include "critter.h"
#include "dbox.h"
#include "debug.h"
#include "game.h"
#include "game_dialog.h"
#include "game_mouse.h"
#include "interface.h"
#include "interpreter.h"
#include "interpreter_extra.h"
#include "inventory.h"
#include "item.h"
#include "mainmenu.h"
#include "map.h"
#include "memory.h"
#include "message.h"
#include "object.h"
#include "opcode_context.h"
#include "options.h"
#include "party_member.h"
#include "pipboy.h"
#include "platform_compat.h"
#include "proto_instance.h"
#include "queue.h"
#include "reaction.h"
#include "scripts.h"
#include "sfall_animation.h"
#include "sfall_arrays.h" // For CreateTempArray, SetArray
#include "sfall_global_scripts.h"
#include "sfall_ini.h"
#include "sfall_object_name.h"
#include "sfall_opcodes.h"
#include "sfall_perks.h"
#include "sfall_script_hooks.h"
#include "skill.h"
#include "skilldex.h"
#include "stat.h"
#include "svga.h"
#include "text_font.h"
#include "tile.h"
#include "trait.h"
#include "trait_defs.h"
#include "window.h"
#include "window_manager.h"
#include "worldmap.h"

#include <assert.h>
#include <cstddef>

namespace fallout {

namespace {

    // these were real struct offsets in vanilla; now we use them as an enum of field ids
    enum class ObjectDataField : int {
        Id = 0x00,
        TileNum = 0x04,
        CurrFrm = 0x18,
        Rotation = 0x1C,
        Fid = 0x20,
        Flags = 0x24,
        Elevation = 0x28,
        Inventory = 0x2C,
        MiscFlags = 0x38,
        CurCharges = 0x3C,
        CombatState = 0x3C,
        CurActionPoint = 0x40,
        DamageFlags = 0x44,
        DamageLastTurn = 0x48,
        WhoHitMe = 0x54,
        CritterHp = 0x58,
        Pid = 0x64,
        Cid = 0x68,
        LightDistance = 0x6C,
        LightIntensity = 0x70,
        Sid = 0x78,
        ScriptIndex = 0x80,
    };

    enum class AttackDataField : int {
        Source = 0x00,
        HitMode = 0x04,
        Weapon = 0x08,
        Unused = 0x0C,
        DamageSource = 0x10,
        FlagsSource = 0x14,
        Rounds = 0x18,
        Message = 0x1C,
        Target = 0x20,
        BodyPart = 0x28,
        DamageTarget = 0x2C,
        FlagsTarget = 0x30,
        KnockbackValue = 0x34,
        MainTarget = 0x38,
        AroundNumber = 0x3C,
        Target1 = 0x40,
        Target2 = 0x44,
        Target3 = 0x48,
        Target4 = 0x4C,
        Target5 = 0x50,
        Target6 = 0x54,
        BodyPart1 = 0x58,
        BodyPart2 = 0x5C,
        BodyPart3 = 0x60,
        BodyPart4 = 0x64,
        BodyPart5 = 0x68,
        BodyPart6 = 0x6C,
        DamageTarget1 = 0x70,
        DamageTarget2 = 0x74,
        DamageTarget3 = 0x78,
        DamageTarget4 = 0x7C,
        DamageTarget5 = 0x80,
        DamageTarget6 = 0x84,
        FlagsTarget1 = 0x88,
        FlagsTarget2 = 0x8C,
        FlagsTarget3 = 0x90,
        FlagsTarget4 = 0x94,
        FlagsTarget5 = 0x98,
        FlagsTarget6 = 0x9C,
        KnockbackValue1 = 0xA0,
        KnockbackValue2 = 0xA4,
        KnockbackValue3 = 0xA8,
        KnockbackValue4 = 0xAC,
        KnockbackValue5 = 0xB0,
        KnockbackValue6 = 0xB4,
    };

    // this applies to Attack* arrays
    int fieldArrayIndex(int offset, int firstOffset)
    {
        const int index = (offset - firstOffset) / 4;
        assert(index >= 0 && index < EXPLOSION_TARGET_COUNT);
        return index;
    }

    bool intDataValue(const ProgramValue& value, int& out)
    {
        if (!value.isInt() && !value.isFloat()) {
            return false;
        }

        out = value.asInt();
        return true;
    }

    bool objectDataValue(const ProgramValue& value, Object*& out)
    {
        if (value.isInt() && value.integerValue == 0) {
            out = nullptr;
            return true;
        }

        if (!value.isPointer()) {
            return false;
        }

        out = static_cast<Object*>(value.pointerValue);
        return true;
    }

    // activeAttackData returns Attack* iff it matches pointer passed in.
    Attack* activeAttackData(const ProgramValue& value)
    {
        if (!value.isPointer() || value.pointerValue == nullptr) {
            return nullptr;
        }

        const auto hookCall = ScriptHookCall::current();
        if (hookCall != nullptr
            && hookCall->hookType() == HOOK_COMBATDAMAGE
            && hookCall->numArgs() > 12) {
            ProgramValue attackArg = hookCall->getArgAt(12, nullptr);
            if (attackArg.isPointer() && attackArg.pointerValue == value.pointerValue) {
                return static_cast<Attack*>(value.pointerValue);
            }
        }

        if (value.pointerValue == combat_get_data()) {
            return combat_get_data();
        }

        return nullptr;
    }

    ProgramValue getAttackData(Attack* attack, AttackDataField field, bool& handled)
    {
        assert(attack != nullptr);

        handled = true;

        switch (field) {
        case AttackDataField::Source:
            return ProgramValue(attack->attacker);
        case AttackDataField::HitMode:
            return ProgramValue(attack->hitMode);
        case AttackDataField::Weapon:
            return ProgramValue(attack->weapon);
        case AttackDataField::Unused:
            return ProgramValue(attack->attackHitLocation);
        case AttackDataField::DamageSource:
            return ProgramValue(attack->attackerDamage);
        case AttackDataField::FlagsSource:
            return ProgramValue(attack->attackerFlags);
        case AttackDataField::Rounds:
            return ProgramValue(attack->ammoQuantity);
        case AttackDataField::Message:
            return ProgramValue(attack->criticalMessageId);
        case AttackDataField::Target:
            return ProgramValue(attack->defender);
        case AttackDataField::BodyPart:
            return ProgramValue(attack->defenderHitLocation);
        case AttackDataField::DamageTarget:
            return ProgramValue(attack->defenderDamage);
        case AttackDataField::FlagsTarget:
            return ProgramValue(attack->defenderFlags);
        case AttackDataField::KnockbackValue:
            return ProgramValue(attack->defenderKnockback);
        case AttackDataField::MainTarget:
            return ProgramValue(attack->intendedTarget);
        case AttackDataField::AroundNumber:
            return ProgramValue(attack->extrasLength);
        case AttackDataField::Target1:
        case AttackDataField::Target2:
        case AttackDataField::Target3:
        case AttackDataField::Target4:
        case AttackDataField::Target5:
        case AttackDataField::Target6:
            return ProgramValue(attack->extras[fieldArrayIndex(static_cast<int>(field), static_cast<int>(AttackDataField::Target1))]);
        case AttackDataField::BodyPart1:
        case AttackDataField::BodyPart2:
        case AttackDataField::BodyPart3:
        case AttackDataField::BodyPart4:
        case AttackDataField::BodyPart5:
        case AttackDataField::BodyPart6:
            return ProgramValue(attack->extrasHitLocation[fieldArrayIndex(static_cast<int>(field), static_cast<int>(AttackDataField::BodyPart1))]);
        case AttackDataField::DamageTarget1:
        case AttackDataField::DamageTarget2:
        case AttackDataField::DamageTarget3:
        case AttackDataField::DamageTarget4:
        case AttackDataField::DamageTarget5:
        case AttackDataField::DamageTarget6:
            return ProgramValue(attack->extrasDamage[fieldArrayIndex(static_cast<int>(field), static_cast<int>(AttackDataField::DamageTarget1))]);
        case AttackDataField::FlagsTarget1:
        case AttackDataField::FlagsTarget2:
        case AttackDataField::FlagsTarget3:
        case AttackDataField::FlagsTarget4:
        case AttackDataField::FlagsTarget5:
        case AttackDataField::FlagsTarget6:
            return ProgramValue(attack->extrasFlags[fieldArrayIndex(static_cast<int>(field), static_cast<int>(AttackDataField::FlagsTarget1))]);
        case AttackDataField::KnockbackValue1:
        case AttackDataField::KnockbackValue2:
        case AttackDataField::KnockbackValue3:
        case AttackDataField::KnockbackValue4:
        case AttackDataField::KnockbackValue5:
        case AttackDataField::KnockbackValue6:
            return ProgramValue(attack->extrasKnockback[fieldArrayIndex(static_cast<int>(field), static_cast<int>(AttackDataField::KnockbackValue1))]);
        default:
            handled = false;
            return ProgramValue(0);
        }
    }

    bool setAttackData(Attack* attack, AttackDataField field, const ProgramValue& data)
    {
        assert(attack != nullptr);

        int intValue = 0;
        Object* objectValue = nullptr;

        switch (field) {
        case AttackDataField::Source:
            if (!objectDataValue(data, objectValue)) return false;
            attack->attacker = objectValue;
            return true;
        case AttackDataField::HitMode:
            if (!intDataValue(data, intValue) || !hitModeIsValid(intValue)) {
                return false;
            }
            attack->hitMode = static_cast<HitMode>(intValue);
            return true;
        case AttackDataField::Weapon:
            if (!objectDataValue(data, objectValue)) return false;
            attack->weapon = objectValue;
            return true;
        case AttackDataField::Unused:
            if (!intDataValue(data, intValue) || !hitLocationIsValid(intValue)) {
                return false;
            }
            attack->attackHitLocation = static_cast<HitLocation>(intValue);
            return true;
        case AttackDataField::DamageSource:
            if (!intDataValue(data, intValue)) return false;
            attack->attackerDamage = intValue;
            return true;
        case AttackDataField::FlagsSource:
            if (!intDataValue(data, intValue)) return false;
            attack->attackerFlags = static_cast<Dam>(intValue);
            return true;
        case AttackDataField::Rounds:
            if (!intDataValue(data, intValue)) return false;
            attack->ammoQuantity = intValue;
            return true;
        case AttackDataField::Message:
            if (!intDataValue(data, intValue)) return false;
            attack->criticalMessageId = intValue;
            return true;
        case AttackDataField::Target:
            if (!objectDataValue(data, objectValue)) return false;
            attack->defender = objectValue;
            return true;
        case AttackDataField::BodyPart:
            if (!intDataValue(data, intValue) || !hitLocationIsValid(intValue)) {
                return false;
            }
            attack->defenderHitLocation = static_cast<HitLocation>(intValue);
            return true;
        case AttackDataField::DamageTarget:
            if (!intDataValue(data, intValue)) return false;
            attack->defenderDamage = intValue;
            return true;
        case AttackDataField::FlagsTarget:
            if (!intDataValue(data, intValue)) return false;
            attack->defenderFlags = static_cast<Dam>(intValue);
            return true;
        case AttackDataField::KnockbackValue:
            if (!intDataValue(data, intValue)) return false;
            attack->defenderKnockback = intValue;
            return true;
        case AttackDataField::MainTarget:
            if (!objectDataValue(data, objectValue)) return false;
            attack->intendedTarget = objectValue;
            return true;
        case AttackDataField::AroundNumber:
            if (!intDataValue(data, intValue)) return false;
            if (intValue < 0 || intValue > EXPLOSION_TARGET_COUNT) return false;
            attack->extrasLength = intValue;
            return true;
        case AttackDataField::Target1:
        case AttackDataField::Target2:
        case AttackDataField::Target3:
        case AttackDataField::Target4:
        case AttackDataField::Target5:
        case AttackDataField::Target6:
            if (!objectDataValue(data, objectValue)) return false;
            attack->extras[fieldArrayIndex(static_cast<int>(field), static_cast<int>(AttackDataField::Target1))] = objectValue;
            return true;
        case AttackDataField::BodyPart1:
        case AttackDataField::BodyPart2:
        case AttackDataField::BodyPart3:
        case AttackDataField::BodyPart4:
        case AttackDataField::BodyPart5:
        case AttackDataField::BodyPart6:
            if (!intDataValue(data, intValue)) return false;
            attack->extrasHitLocation[fieldArrayIndex(static_cast<int>(field), static_cast<int>(AttackDataField::BodyPart1))] = intValue;
            return true;
        case AttackDataField::DamageTarget1:
        case AttackDataField::DamageTarget2:
        case AttackDataField::DamageTarget3:
        case AttackDataField::DamageTarget4:
        case AttackDataField::DamageTarget5:
        case AttackDataField::DamageTarget6:
            if (!intDataValue(data, intValue)) return false;
            attack->extrasDamage[fieldArrayIndex(static_cast<int>(field), static_cast<int>(AttackDataField::DamageTarget1))] = intValue;
            return true;
        case AttackDataField::FlagsTarget1:
        case AttackDataField::FlagsTarget2:
        case AttackDataField::FlagsTarget3:
        case AttackDataField::FlagsTarget4:
        case AttackDataField::FlagsTarget5:
        case AttackDataField::FlagsTarget6:
            if (!intDataValue(data, intValue)) return false;
            attack->extrasFlags[fieldArrayIndex(static_cast<int>(field), static_cast<int>(AttackDataField::FlagsTarget1))] = static_cast<Dam>(intValue);
            return true;
        case AttackDataField::KnockbackValue1:
        case AttackDataField::KnockbackValue2:
        case AttackDataField::KnockbackValue3:
        case AttackDataField::KnockbackValue4:
        case AttackDataField::KnockbackValue5:
        case AttackDataField::KnockbackValue6:
            if (!intDataValue(data, intValue)) return false;
            attack->extrasKnockback[fieldArrayIndex(static_cast<int>(field), static_cast<int>(AttackDataField::KnockbackValue1))] = intValue;
            return true;
        default:
            return false;
        }
    }

    bool isKnownObjectDataField(ObjectDataField field)
    {
        switch (field) {
        case ObjectDataField::Id:
        case ObjectDataField::TileNum:
        case ObjectDataField::CurrFrm:
        case ObjectDataField::Rotation:
        case ObjectDataField::Fid:
        case ObjectDataField::Flags:
        case ObjectDataField::Elevation:
        case ObjectDataField::Inventory:
        case ObjectDataField::MiscFlags:
        case ObjectDataField::CurCharges:
        case ObjectDataField::CurActionPoint:
        case ObjectDataField::DamageFlags:
        case ObjectDataField::DamageLastTurn:
        case ObjectDataField::WhoHitMe:
        case ObjectDataField::CritterHp:
        case ObjectDataField::Pid:
        case ObjectDataField::Cid:
        case ObjectDataField::LightDistance:
        case ObjectDataField::LightIntensity:
        case ObjectDataField::Sid:
        case ObjectDataField::ScriptIndex:
            return true;
        default:
            return false;
        }
    }

    ProgramValue getCommonObjectData(Object* object, ObjectDataField field, bool& handled)
    {
        assert(object != nullptr);

        handled = true;

        switch (field) {
        case ObjectDataField::Id:
            return ProgramValue(object->id);
        case ObjectDataField::TileNum:
            return ProgramValue(object->tile);
        case ObjectDataField::CurrFrm:
            return ProgramValue(object->frame);
        case ObjectDataField::Rotation:
            return ProgramValue(object->rotation);
        case ObjectDataField::Fid:
            return ProgramValue(object->fid);
        case ObjectDataField::Flags:
            return ProgramValue(object->flags);
        case ObjectDataField::Elevation:
            return ProgramValue(object->elevation);
        case ObjectDataField::Inventory:
            return ProgramValue(object->data.inventory.length);
        case ObjectDataField::Pid:
            return ProgramValue(object->pid);
        case ObjectDataField::Cid:
            return ProgramValue(object->cid);
        case ObjectDataField::LightDistance:
            return ProgramValue(object->lightDistance);
        case ObjectDataField::LightIntensity:
            return ProgramValue(object->lightIntensity);
        case ObjectDataField::Sid:
            return ProgramValue(object->sid);
        case ObjectDataField::ScriptIndex:
            return ProgramValue(object->scriptIndex);
        default:
            handled = false;
            return ProgramValue(0);
        }
    }

    ProgramValue getCritterObjectData(Object* object, ObjectDataField field)
    {
        assert(object != nullptr);

        switch (field) {
        case ObjectDataField::MiscFlags:
            return ProgramValue(object->data.critter.reaction);
        case ObjectDataField::CurCharges:
            return ProgramValue(object->data.critter.combat.maneuver);
        case ObjectDataField::CurActionPoint:
            return ProgramValue(object->data.critter.combat.ap);
        case ObjectDataField::DamageFlags:
            return ProgramValue(object->data.critter.combat.results);
        case ObjectDataField::DamageLastTurn:
            return ProgramValue(object->data.critter.combat.damageLastTurn);
        case ObjectDataField::WhoHitMe:
            return ProgramValue(object->data.critter.combat.whoHitMe);
        case ObjectDataField::CritterHp:
            return ProgramValue(object->data.critter.hp);
        default:
            return ProgramValue(0);
        }
    }

    ProgramValue getItemObjectData(Object* object, ObjectDataField field)
    {
        assert(object != nullptr);

        switch (field) {
        case ObjectDataField::MiscFlags:
            return ProgramValue(object->data.flags);
        case ObjectDataField::CurCharges:
            switch (itemGetType(object)) {
            case ITEM_TYPE_WEAPON:
                return ProgramValue(object->data.item.weapon.ammoQuantity);
            case ITEM_TYPE_AMMO:
                return ProgramValue(object->data.item.ammo.quantity);
            case ITEM_TYPE_MISC:
                return ProgramValue(object->data.item.misc.charges);
            case ITEM_TYPE_KEY:
                return ProgramValue(object->data.item.key.keyCode);
            default:
                return ProgramValue(0);
            }
        case ObjectDataField::CurActionPoint:
            if (itemGetType(object) == ITEM_TYPE_WEAPON) {
                return ProgramValue(object->data.item.weapon.ammoTypePid);
            }
            return ProgramValue(0);
        default:
            return ProgramValue(0);
        }
    }

    ProgramValue getSceneryObjectData(Object* object, ObjectDataField field)
    {
        assert(object != nullptr);

        switch (field) {
        case ObjectDataField::MiscFlags:
            return ProgramValue(object->data.flags);
        case ObjectDataField::CurCharges:
            return ProgramValue(object->data.scenery.door.openFlags);
        default:
            return ProgramValue(0);
        }
    }

    ProgramValue getOtherObjectData(Object* object, ObjectDataField field)
    {
        assert(object != nullptr);

        switch (field) {
        case ObjectDataField::MiscFlags:
            return ProgramValue(object->data.flags);
        default:
            return ProgramValue(0);
        }
    }

    ProgramValue getObjectData(Object* object, ObjectDataField field, bool& handled)
    {
        assert(object != nullptr);

        handled = false;
        ProgramValue value = getCommonObjectData(object, field, handled);
        if (handled) {
            return value;
        }

        if (!isKnownObjectDataField(field)) {
            return ProgramValue(0);
        }

        handled = true;

        switch (ProtoId(object).objectType()) {
        case OBJ_TYPE_CRITTER:
            return getCritterObjectData(object, field);
        case OBJ_TYPE_ITEM:
            return getItemObjectData(object, field);
        case OBJ_TYPE_SCENERY:
            return getSceneryObjectData(object, field);
        default:
            return getOtherObjectData(object, field);
        }
    }

    bool setCommonObjectData(Object* object, ObjectDataField field, const ProgramValue& data, bool& handled)
    {
        assert(object != nullptr);

        int intValue = 0;
        handled = true;

        switch (field) {
        case ObjectDataField::Id:
            if (!intDataValue(data, intValue)) return false;
            object->id = intValue;
            scriptsSyncObjectId(object);
            return true;
        case ObjectDataField::TileNum:
            if (!intDataValue(data, intValue)) return false;
            return objectSetLocation(object, intValue, object->elevation, nullptr) == 0;
        case ObjectDataField::CurrFrm:
            if (!intDataValue(data, intValue)) return false;
            return objectSetFrame(object, intValue, nullptr) == 0;
        case ObjectDataField::Rotation:
            if (!intDataValue(data, intValue)) return false;
            return objectSetRotation(object, static_cast<Rotation>(intValue), nullptr) == 0;
        case ObjectDataField::Fid:
            if (!intDataValue(data, intValue)) return false;
            return objectSetFrmId(object, FrmId(intValue), nullptr) == 0;
        case ObjectDataField::Flags:
            if (!intDataValue(data, intValue)) return false;
            object->flags = static_cast<ObjectFlags>(intValue);
            return true;
        case ObjectDataField::Elevation:
            if (!intDataValue(data, intValue)) return false;
            return objectSetLocation(object, object->tile, static_cast<MapElevation>(intValue), nullptr) == 0;
        case ObjectDataField::Inventory:
            return false;
        case ObjectDataField::Pid:
            if (!intDataValue(data, intValue)) return false;
            object->pid = intValue;
            return true;
        case ObjectDataField::Cid:
            if (!intDataValue(data, intValue)) return false;
            object->cid = intValue;
            return true;
        case ObjectDataField::LightDistance:
            if (!intDataValue(data, intValue)) return false;
            return objectSetLight(object, intValue, object->lightIntensity, nullptr) == 0;
        case ObjectDataField::LightIntensity:
            if (!intDataValue(data, intValue)) return false;
            return objectSetLight(object, object->lightDistance, intValue, nullptr) == 0;
        case ObjectDataField::Sid:
        case ObjectDataField::ScriptIndex:
            return false;
        default:
            handled = false;
            return false;
        }
    }

    bool setCritterObjectData(Object* object, ObjectDataField field, const ProgramValue& data)
    {
        assert(object != nullptr);

        int intValue = 0;
        Object* objectValue = nullptr;

        switch (field) {
        case ObjectDataField::MiscFlags:
            if (!intDataValue(data, intValue)) return false;
            object->data.critter.reaction = intValue;
            return true;
        case ObjectDataField::CurCharges:
            if (!intDataValue(data, intValue)) return false;
            object->data.critter.combat.maneuver = static_cast<CritterManeuver>(intValue);
            return true;
        case ObjectDataField::CurActionPoint:
            if (!intDataValue(data, intValue)) return false;
            object->data.critter.combat.ap = intValue;
            return true;
        case ObjectDataField::DamageFlags:
            if (!intDataValue(data, intValue)) return false;
            object->data.critter.combat.results = static_cast<Dam>(intValue);
            return true;
        case ObjectDataField::DamageLastTurn:
            if (!intDataValue(data, intValue)) return false;
            object->data.critter.combat.damageLastTurn = intValue;
            return true;
        case ObjectDataField::WhoHitMe:
            if (!objectDataValue(data, objectValue)) return false;
            object->data.critter.combat.whoHitMe = objectValue;
            return true;
        case ObjectDataField::CritterHp:
            if (!intDataValue(data, intValue)) return false;
            object->data.critter.hp = intValue;
            return true;
        default:
            return false;
        }
    }

    bool setItemObjectData(Object* object, ObjectDataField field, const ProgramValue& data)
    {
        assert(object != nullptr);

        int intValue = 0;

        switch (field) {
        case ObjectDataField::MiscFlags:
            if (!intDataValue(data, intValue)) return false;
            object->data.flags = intValue;
            return true;
        case ObjectDataField::CurCharges:
            if (!intDataValue(data, intValue)) return false;
            switch (itemGetType(object)) {
            case ITEM_TYPE_WEAPON:
                object->data.item.weapon.ammoQuantity = intValue;
                return true;
            case ITEM_TYPE_AMMO:
                object->data.item.ammo.quantity = intValue;
                return true;
            case ITEM_TYPE_MISC:
                object->data.item.misc.charges = intValue;
                return true;
            case ITEM_TYPE_KEY:
                object->data.item.key.keyCode = intValue;
                return true;
            default:
                return false;
            }
        case ObjectDataField::CurActionPoint:
            if (!intDataValue(data, intValue)) return false;
            if (itemGetType(object) != ITEM_TYPE_WEAPON) return false;
            object->data.item.weapon.ammoTypePid = intValue;
            return true;
        default:
            return false;
        }
    }

    bool setSceneryObjectData(Object* object, ObjectDataField field, const ProgramValue& data)
    {
        assert(object != nullptr);

        int intValue = 0;

        switch (field) {
        case ObjectDataField::MiscFlags:
            if (!intDataValue(data, intValue)) return false;
            object->data.flags = intValue;
            return true;
        case ObjectDataField::CurCharges:
            if (!intDataValue(data, intValue)) return false;
            object->data.scenery.door.openFlags = intValue;
            return true;
        default:
            return false;
        }
    }

    bool setOtherObjectData(Object* object, ObjectDataField field, const ProgramValue& data)
    {
        assert(object != nullptr);

        int intValue = 0;

        switch (field) {
        case ObjectDataField::MiscFlags:
            if (!intDataValue(data, intValue)) return false;
            object->data.flags = intValue;
            return true;
        default:
            return false;
        }
    }

    bool setObjectData(Object* object, ObjectDataField field, const ProgramValue& data)
    {
        assert(object != nullptr);

        bool handled = false;
        bool changed = setCommonObjectData(object, field, data, handled);
        if (handled) {
            return changed;
        }

        switch (ProtoId(object).objectType()) {
        case OBJ_TYPE_CRITTER:
            return setCritterObjectData(object, field, data);
        case OBJ_TYPE_ITEM:
            return setItemObjectData(object, field, data);
        case OBJ_TYPE_SCENERY:
            return setSceneryObjectData(object, field, data);
        default:
            return setOtherObjectData(object, field, data);
        }
    }

} // namespace

static Object* gSfallRealDude = nullptr;

static void mf_attack_is_aimed(OpcodeContext& ctx);
static void mf_car_gas_amount(OpcodeContext& ctx);
static void mf_combat_data(OpcodeContext& ctx);
static void mf_create_win(OpcodeContext& ctx);
static void mf_critter_inven_obj2(OpcodeContext& ctx);
static void mf_dialog_obj(OpcodeContext& ctx);
static void mf_dialog_message(OpcodeContext& ctx);
static void mf_display_stats(OpcodeContext& ctx);
static void mf_draw_image(OpcodeContext& ctx);
static void mf_draw_image_scaled(OpcodeContext& ctx);
static void mf_encounter_detection(OpcodeContext& ctx);
static void mf_get_combat_free_move(OpcodeContext& ctx);
static void mf_get_cursor_mode(OpcodeContext& ctx);
static void mf_get_flags(OpcodeContext& ctx);
static void mf_get_inven_ap_cost(OpcodeContext& ctx);
static void mf_get_object_ai_data(OpcodeContext& ctx);
static void mf_get_object_data(OpcodeContext& ctx);
static void mf_get_outline(OpcodeContext& ctx);
static void mf_get_sfall_arg_at(OpcodeContext& ctx);
static void mf_get_stat_max(OpcodeContext& ctx);
static void mf_get_stat_min(OpcodeContext& ctx);
static void mf_get_terrain_name(OpcodeContext& ctx);
static void mf_get_text_width(OpcodeContext& ctx);
static void mf_get_window_attribute(OpcodeContext& ctx);
static void mf_hide_window(OpcodeContext& ctx);
static void mf_interface_art_draw(OpcodeContext& ctx);
static void mf_interface_overlay(OpcodeContext& ctx);
static void mf_interface_print(OpcodeContext& ctx);
static void mf_add_trait(OpcodeContext& ctx);
static void mf_exec_map_update_scripts(OpcodeContext& ctx);
static void mf_get_current_inven_size(OpcodeContext& ctx);
static void mf_get_map_enter_position(OpcodeContext& ctx);
static void mf_set_dude_obj(OpcodeContext& ctx);
static void mf_set_map_enter_position(OpcodeContext& ctx);
static void mf_set_quest_failure_value(OpcodeContext& ctx);
static void mf_set_unjam_locks_time(OpcodeContext& ctx);
static void mf_set_worldmap_heal_time(OpcodeContext& ctx);
static void mf_intface_hide(OpcodeContext& ctx);
static void mf_intface_is_hidden(OpcodeContext& ctx);
static void mf_intface_redraw(OpcodeContext& ctx);
static void mf_intface_show(OpcodeContext& ctx);
static void mf_lock_is_jammed(OpcodeContext& ctx);
static void mf_unjam_lock(OpcodeContext& ctx);
static void mf_inventory_redraw(OpcodeContext& ctx);
static void mf_item_weight(OpcodeContext& ctx);
static void mf_loot_obj(OpcodeContext& ctx);
static void mf_message_box(OpcodeContext& ctx);
static void mf_add_extra_msg_file(OpcodeContext& ctx);
static void mf_add_g_timer_event(OpcodeContext& ctx);
static void mf_add_iface_tag(OpcodeContext& ctx);
static void mf_art_frame_data(OpcodeContext& ctx);
static void mf_art_cache_flush(OpcodeContext& ctx);
static void mf_metarule_exist(OpcodeContext& ctx);
static void mf_npc_engine_level_up(OpcodeContext& ctx);
static void mf_obj_is_openable(OpcodeContext& ctx);
static void mf_obj_under_cursor(OpcodeContext& ctx);
static void mf_objects_in_radius(OpcodeContext& ctx);
static void mf_opcode_exists(OpcodeContext& ctx);
static void mf_outlined_object(OpcodeContext& ctx);
static void mf_real_dude_obj(OpcodeContext& ctx);
static void mf_remove_timer_event(OpcodeContext& ctx);
static void mf_remove_wm_town_names(OpcodeContext& ctx);
static void mf_rest_option_msgs(OpcodeContext& ctx);
static void mf_set_car_intface_art(OpcodeContext& ctx);
static void mf_get_metarule_table(OpcodeContext& ctx);
static void mf_item_make_explosive(OpcodeContext& ctx);
static void mf_set_drugs_data(OpcodeContext& ctx);
static void mf_has_fake_perk_npc(OpcodeContext& ctx);
static void mf_has_fake_trait_npc(OpcodeContext& ctx);
static void mf_set_fake_perk_npc(OpcodeContext& ctx);
static void mf_set_fake_trait_npc(OpcodeContext& ctx);
static void mf_set_selectable_perk_npc(OpcodeContext& ctx);
static void mf_set_spray_settings(OpcodeContext& ctx);
static void mf_set_combat_free_move(OpcodeContext& ctx);
static void mf_set_cursor_mode(OpcodeContext& ctx);
static void mf_set_fo1_hit_chance(OpcodeContext& ctx);
static void mf_set_flags(OpcodeContext& ctx);
static void mf_set_iface_tag_text(OpcodeContext& ctx);
static void mf_set_reaction_thresholds(OpcodeContext& ctx);
static void mf_set_object_data(OpcodeContext& ctx);
static void mf_set_outline(OpcodeContext& ctx);
static void mf_set_party_member_cc_msg_ids(OpcodeContext& ctx);
static void mf_get_rest_on_map(OpcodeContext& ctx);
static void mf_set_rest_on_map(OpcodeContext& ctx);
static void mf_set_rest_mode(OpcodeContext& ctx);
static void mf_set_rest_heal_time(OpcodeContext& ctx);
static void mf_set_rest_option(OpcodeContext& ctx);
static void mf_set_scr_name(OpcodeContext& ctx);
static void mf_set_terrain_name(OpcodeContext& ctx);
static void mf_set_town_title(OpcodeContext& ctx);
static void mf_set_window_flag(OpcodeContext& ctx);
static void mf_set_unique_id(OpcodeContext& ctx);
static void mf_show_window(OpcodeContext& ctx);
static void mf_signal_close_game(OpcodeContext& ctx);
static void mf_spatial_radius(OpcodeContext& ctx);
static void mf_tile_by_position(OpcodeContext& ctx);
static void mf_tile_refresh_display(OpcodeContext& ctx);
static void mf_unwield_slot(OpcodeContext& ctx);
static void mf_win_fill_color(OpcodeContext& ctx);
static void mf_string_compare(OpcodeContext& ctx);
static void mf_string_find(OpcodeContext& ctx);
static void mf_string_to_case(OpcodeContext& ctx);
void mf_string_format(OpcodeContext& ctx);
static void mf_floor2(OpcodeContext& ctx);

// ref. https://github.com/sfall-team/sfall/blob/42556141127895c27476cd5242a73739cbb0fade/sfall/Modules/Scripting/Handlers/Metarule.cpp#L72

// TODO: reduce duplication further once this context is shared with opcode handlers too.
const MetaruleInfo kMetarules[] = {
    { "add_extra_msg_file", mf_add_extra_msg_file, 1, 2, -1, { ARG_STRING, ARG_INT } },
    { "add_g_timer_event", mf_add_g_timer_event, 2, 2, -1, { ARG_INT, ARG_INT } },
    { "add_iface_tag", mf_add_iface_tag, 0, 0 },
    { "add_trait", mf_add_trait, 1, 1, -1, { ARG_INT } },
    { "art_cache_clear", mf_art_cache_flush, 0, 0 },
    { "art_frame_data", mf_art_frame_data, 1, 3, 0, { ARG_INTSTR, ARG_INT, ARG_INT } },
    { "attack_is_aimed", mf_attack_is_aimed, 0, 0 },
    { "car_gas_amount", mf_car_gas_amount, 0, 0 },
    { "combat_data", mf_combat_data, 0, 0 },
    { "create_win", mf_create_win, 5, 6, -1, { ARG_STRING, ARG_INT, ARG_INT, ARG_INT, ARG_INT, ARG_INT } },
    { "critter_inven_obj2", mf_critter_inven_obj2, 2, 2, 0, { ARG_OBJECT, ARG_INT } },
    { "dialog_message", mf_dialog_message, 1, 1, -1, { ARG_STRING } },
    { "dialog_obj", mf_dialog_obj, 0, 0 },
    { "display_stats", mf_display_stats, 0, 0 }, // refresh
    { "draw_image", mf_draw_image, 1, 5, -1, { ARG_INTSTR, ARG_INT, ARG_INT, ARG_INT, ARG_INT } },
    { "draw_image_scaled", mf_draw_image_scaled, 1, 6, -1, { ARG_INTSTR, ARG_INT, ARG_INT, ARG_INT, ARG_INT, ARG_INT } },
    { "encounter_detection", mf_encounter_detection, 1, 1, -1, { ARG_INT } },
    { "exec_map_update_scripts", mf_exec_map_update_scripts, 0, 0 },
    { "floor2", mf_floor2, 1, 1, 0, { ARG_NUMBER } },
    { "get_can_rest_on_map", mf_get_rest_on_map, 2, 2, -1, { ARG_INT, ARG_INT } },
    { "get_combat_free_move", mf_get_combat_free_move, 0, 0 },
    { "get_current_inven_size", mf_get_current_inven_size, 1, 1, 0, { ARG_OBJECT } },
    { "get_cursor_mode", mf_get_cursor_mode, 0, 0 },
    { "get_flags", mf_get_flags, 1, 1, 0, { ARG_OBJECT } },
    { "get_ini_config", mf_get_ini_config, 2, 2, 0, { ARG_STRING, ARG_INT } },
    { "get_ini_section", mf_get_ini_section, 2, 2, -1, { ARG_STRING, ARG_STRING } },
    { "get_ini_sections", mf_get_ini_sections, 1, 1, -1, { ARG_STRING } },
    { "get_inven_ap_cost", mf_get_inven_ap_cost, 0, 0 },
    { "get_map_enter_position", mf_get_map_enter_position, 0, 0 },
    { "get_metarule_table", mf_get_metarule_table, 0, 0 },
    { "get_object_ai_data", mf_get_object_ai_data, 2, 2, -1, { ARG_OBJECT, ARG_INT } },
    { "get_object_data", mf_get_object_data, 2, 2, 0, { ARG_OBJECT, ARG_INT } },
    { "get_outline", mf_get_outline, 1, 1, 0, { ARG_OBJECT } },
    { "get_sfall_arg_at", mf_get_sfall_arg_at, 1, 1, 0, { ARG_INT } },
    { "get_stat_max", mf_get_stat_max, 1, 2, 0, { ARG_INT, ARG_INT } },
    { "get_stat_min", mf_get_stat_min, 1, 2, 0, { ARG_INT, ARG_INT } },
    // {"get_string_pointer",        mf_get_string_pointer,        1, 1,  0, {ARG_STRING}}, // note: deprecated; do not implement
    { "get_terrain_name", mf_get_terrain_name, 0, 2, -1, { ARG_INT, ARG_INT } },
    { "get_text_width", mf_get_text_width, 1, 1, 0, { ARG_STRING } },
    { "get_window_attribute", mf_get_window_attribute, 1, 2, -1, { ARG_INT, ARG_INT } },
    { "has_fake_perk_npc", mf_has_fake_perk_npc, 2, 2, 0, { ARG_OBJECT, ARG_STRING } },
    { "has_fake_trait_npc", mf_has_fake_trait_npc, 2, 2, 0, { ARG_OBJECT, ARG_STRING } },
    { "hide_window", mf_hide_window, 0, 1, -1, { ARG_STRING } },
    { "interface_art_draw", mf_interface_art_draw, 4, 6, -1, { ARG_INT, ARG_INTSTR, ARG_INT, ARG_INT, ARG_INT, ARG_INT } },
    { "interface_overlay", mf_interface_overlay, 2, 6, -1, { ARG_INT, ARG_INT, ARG_INT, ARG_INT, ARG_INT, ARG_INT } },
    { "interface_print", mf_interface_print, 5, 6, -1, { ARG_STRING, ARG_INT, ARG_INT, ARG_INT, ARG_INT, ARG_INT } },
    { "intface_hide", mf_intface_hide, 0, 0 },
    { "intface_is_hidden", mf_intface_is_hidden, 0, 0 },
    { "intface_redraw", mf_intface_redraw, 0, 1 },
    { "intface_show", mf_intface_show, 0, 0 },
    { "inventory_redraw", mf_inventory_redraw, 0, 1, -1, { ARG_INT } },
    { "item_make_explosive", mf_item_make_explosive, 3, 4, -1, { ARG_INT, ARG_INT, ARG_INT, ARG_INT } },
    { "item_weight", mf_item_weight, 1, 1, 0, { ARG_OBJECT } },
    { "lock_is_jammed", mf_lock_is_jammed, 1, 1, 0, { ARG_OBJECT } },
    { "loot_obj", mf_loot_obj, 0, 0 },
    { "message_box", mf_message_box, 1, 4, -1, { ARG_STRING, ARG_INT, ARG_INT, ARG_INT } },
    { "metarule_exist", mf_metarule_exist, 1, 1 },
    { "npc_engine_level_up", mf_npc_engine_level_up, 1, 1, -1, { ARG_INT } },
    { "obj_is_openable", mf_obj_is_openable, 1, 1, 0, { ARG_OBJECT } },
    { "obj_under_cursor", mf_obj_under_cursor, 2, 2, 0, { ARG_INT, ARG_INT } },
    { "objects_in_radius", mf_objects_in_radius, 3, 4, 0, { ARG_INT, ARG_INT, ARG_INT, ARG_INT } },
    { "outlined_object", mf_outlined_object, 0, 0 },
    { "real_dude_obj", mf_real_dude_obj, 0, 0 },
    { "remove_wm_town_names", mf_remove_wm_town_names, 1, 1, -1, { ARG_INT } },
    { "rest_option_msgs", mf_rest_option_msgs, 1, 1, -1, { ARG_INT } },
    { "reg_anim_animate_and_move", mf_reg_anim_animate_and_move, 4, 4, -1, { ARG_OBJECT, ARG_INT, ARG_INT, ARG_INT } },
    { "remove_timer_event", mf_remove_timer_event, 0, 1, -1, { ARG_INT } },
    { "set_spray_settings", mf_set_spray_settings, 4, 4, -1, { ARG_INT, ARG_INT, ARG_INT, ARG_INT } },
    { "set_can_rest_on_map", mf_set_rest_on_map, 3, 3, -1, { ARG_INT, ARG_INT, ARG_INT } },
    { "set_car_intface_art", mf_set_car_intface_art, 1, 1, -1, { ARG_INT } },
    { "set_combat_free_move", mf_set_combat_free_move, 1, 1, -1, { ARG_INT } },
    { "set_cursor_mode", mf_set_cursor_mode, 1, 1, -1, { ARG_INT } },
    { "set_drugs_data", mf_set_drugs_data, 3, 3, -1, { ARG_INT, ARG_INT, ARG_INT } },
    { "set_dude_obj", mf_set_dude_obj, 1, 1, -1, { ARG_ANY } },
    { "set_fake_perk_npc", mf_set_fake_perk_npc, 5, 5, -1, { ARG_OBJECT, ARG_STRING, ARG_INT, ARG_INT, ARG_STRING } },
    { "set_fake_trait_npc", mf_set_fake_trait_npc, 5, 5, -1, { ARG_OBJECT, ARG_STRING, ARG_INT, ARG_INT, ARG_STRING } },
    { "set_flags", mf_set_flags, 2, 2, -1, { ARG_OBJECT, ARG_INT } },
    { "set_fo1_hit_chance", mf_set_fo1_hit_chance, 1, 1, -1, { ARG_INT } },
    { "set_iface_tag_text", mf_set_iface_tag_text, 3, 3, -1, { ARG_INT, ARG_STRING, ARG_INT } },
    { "set_ini_setting", mf_set_ini_setting, 2, 2, -1, { ARG_STRING, ARG_INTSTR } },
    { "set_map_enter_position", mf_set_map_enter_position, 3, 3, -1, { ARG_INT, ARG_INT, ARG_INT } },
    { "set_reaction_thresholds", mf_set_reaction_thresholds, 2, 2, -1, { ARG_INT, ARG_INT } },
    { "set_object_data", mf_set_object_data, 3, 3, -1, { ARG_OBJECT, ARG_INT, ARG_ANY } },
    { "set_outline", mf_set_outline, 2, 2, -1, { ARG_OBJECT, ARG_INT } },
    { "set_party_member_cc_msg_ids", mf_set_party_member_cc_msg_ids, 3, 3, -1, { ARG_INT, ARG_INT, ARG_INT } },
    { "set_quest_failure_value", mf_set_quest_failure_value, 2, 2, -1, { ARG_INT, ARG_INT } },
    { "set_rest_heal_time", mf_set_rest_heal_time, 1, 1, -1, { ARG_INT } },
    { "set_worldmap_heal_time", mf_set_worldmap_heal_time, 1, 1, -1, { ARG_INT } },
    { "set_rest_mode", mf_set_rest_mode, 1, 1, -1, { ARG_INT } },
    { "set_rest_option", mf_set_rest_option, 2, 2, -1, { ARG_INT, ARG_INT } },
    { "set_scr_name", mf_set_scr_name, 0, 1, -1, { ARG_STRING } },
    { "set_selectable_perk_npc", mf_set_selectable_perk_npc, 5, 5, -1, { ARG_OBJECT, ARG_STRING, ARG_INT, ARG_INT, ARG_STRING } },
    { "set_terrain_name", mf_set_terrain_name, 3, 3, -1, { ARG_INT, ARG_INT, ARG_STRING } },
    { "set_town_title", mf_set_town_title, 2, 2, -1, { ARG_INT, ARG_STRING } },
    { "set_unique_id", mf_set_unique_id, 1, 2, -1, { ARG_OBJECT, ARG_INT } },
    { "set_unjam_locks_time", mf_set_unjam_locks_time, 1, 1, -1, { ARG_INT } },
    { "set_window_flag", mf_set_window_flag, 3, 3, -1, { ARG_INTSTR, ARG_INT, ARG_INT } },
    { "show_window", mf_show_window, 0, 1, -1, { ARG_STRING } },
    { "signal_close_game", mf_signal_close_game, 0, 0 },
    { "spatial_radius", mf_spatial_radius, 1, 1, 0, { ARG_OBJECT } },
    { "string_compare", mf_string_compare, 2, 3, 0, { ARG_STRING, ARG_STRING, ARG_INT } },
    { "string_find", mf_string_find, 2, 3, -1, { ARG_STRING, ARG_STRING, ARG_INT } },
    { "string_format", mf_string_format, 2, 8, 0, { ARG_STRING, ARG_ANY, ARG_ANY, ARG_ANY, ARG_ANY, ARG_ANY, ARG_ANY, ARG_ANY } },
    { "string_to_case", mf_string_to_case, 2, 2, -1, { ARG_STRING, ARG_INT } },
    { "tile_by_position", mf_tile_by_position, 2, 2, -1, { ARG_INT, ARG_INT } },
    { "tile_refresh_display", mf_tile_refresh_display, 0, 0 },
    { "unjam_lock", mf_unjam_lock, 1, 1, -1, { ARG_OBJECT } },
    { "unwield_slot", mf_unwield_slot, 2, 2, -1, { ARG_OBJECT, ARG_INT } },
    { "win_fill_color", mf_win_fill_color, 0, 5, -1, { ARG_INT, ARG_INT, ARG_INT, ARG_INT, ARG_INT } },
    { "opcode_exists", mf_opcode_exists, 1, 1, 0, { ARG_INT } },
};
const std::size_t kMetarulesCount = sizeof(kMetarules) / sizeof(kMetarules[0]);

constexpr int kMetarulesMax = sizeof(kMetarules) / sizeof(kMetarules[0]);

enum class InterfaceWindowLookupResult {
    Found,
    Missing,
    Invalid,
};

/*
// Valid window types for get_window_attribute
#define WINTYPE_INVENTORY    (0) // any inventory window (player/loot/use/barter)
#define WINTYPE_DIALOG       (1)
#define WINTYPE_PIPBOY       (2)
#define WINTYPE_WORLDMAP     (3)
#define WINTYPE_IFACEBAR     (4) // the interface bar
#define WINTYPE_CHARACTER    (5)
#define WINTYPE_SKILLDEX     (6)
#define WINTYPE_ESCMENU      (7) // escape menu
#define WINTYPE_AUTOMAP      (8)
*/
static InterfaceWindowLookupResult getInterfaceWindowByType(int winType, int& window)
{
    switch (winType) {
    case 0:
        window = inventoryGetWindow();
        break;
    case 1:
        window = gameDialogGetBackgroundWindow();
        break;
    case 2:
        window = pipboyGetWindow();
        break;
    case 3:
        window = worldmapGetWindow();
        break;
    case 4:
        window = windowGetWindow(gInterfaceBarWindow) != nullptr ? gInterfaceBarWindow : -1;
        break;
    case 5:
        window = characterEditorGetWindow();
        break;
    case 6:
        window = skilldexGetWindow();
        break;
    case 7:
        window = optionsGetWindow();
        break;
    case 8:
        window = automapGetWindow();
        break;
    default:
        window = -1;
        return InterfaceWindowLookupResult::Invalid;
    }

    return window != -1 ? InterfaceWindowLookupResult::Found : InterfaceWindowLookupResult::Missing;
}

static bool clampWindowFillRect(int windowWidth, int windowHeight, int& x, int& y, int& width, int& height)
{
    if (x < 0) {
        width += x;
        x = 0;
    }

    if (y < 0) {
        height += y;
        y = 0;
    }

    if (x >= windowWidth || y >= windowHeight) {
        width = 0;
        height = 0;
        return true;
    }

    bool truncated = false;
    if (x + width > windowWidth) {
        width = windowWidth - x;
        truncated = true;
    }

    if (y + height > windowHeight) {
        height = windowHeight - y;
        truncated = true;
    }

    return truncated;
}

void mf_art_cache_flush(OpcodeContext& ctx)
{
    artCacheFlush();
}

void mf_art_frame_data(OpcodeContext& ctx)
{
    int frame = ctx.numArgs() > 1 ? ctx.arg(1).asInt() : 0;
    Rotation rotation = ctx.numArgs() > 2 ? static_cast<Rotation>(ctx.arg(2).asInt()) : ROTATION_NE;

    if (ctx.arg(0).isInt() && ctx.arg(0).asInt() == -1) {
        ctx.setReturn(-1);
        return;
    }

    FrmImage image;
    if (ctx.arg(0).isInt()) {
        FrmId fid = FrmId(ctx.arg(0).asInt());
        if (!image.lock(fid, frame, rotation)) {
            ctx.printError("%s() - cannot load art by FID: %d", ctx.name(), fid.fid());
            ctx.setReturn(-1);
            return;
        }
    } else {
        const char* path = ctx.stringArg(0);
        if (!image.lock(path, frame, rotation)) {
            ctx.printError("%s() - cannot load art from file: %s", ctx.name(), path);
            ctx.setReturn(-1);
            return;
        }
    }

    if (image.getWidth() <= 0 || image.getHeight() <= 0) {
        ctx.setReturn(-1);
        return;
    }

    ArrayId arrayId = CreateTempArray(2, 0);
    SetArray(arrayId, ProgramValue(0), ProgramValue(image.getWidth()), false, ctx.program());
    SetArray(arrayId, ProgramValue(1), ProgramValue(image.getHeight()), false, ctx.program());
    ctx.setReturn(ProgramValue(arrayId));
}

void mf_add_iface_tag(OpcodeContext& ctx)
{
    int result = interfaceTagAdd();
    if (result == -1) {
        ctx.printError("%s() - cannot add new tag as the maximum limit has been reached.", ctx.name());
    }
    ctx.setReturn(result);
}

void mf_attack_is_aimed(OpcodeContext& ctx)
{
    HitMode hitMode;
    bool aiming;

    if (interfaceGetCurrentHitMode(&hitMode, &aiming) == -1) {
        ctx.setReturn(0);
    } else {
        ctx.setReturn(aiming ? 1 : 0);
    }
}

void mf_car_gas_amount(OpcodeContext& ctx)
{
    ctx.setReturn(wmCarGasAmount());
}

void mf_set_car_intface_art(OpcodeContext& ctx)
{
    wmSetCarInterfaceArt(static_cast<InterfaceFrameId>(ctx.arg(0).asInt()));
}

void mf_combat_data(OpcodeContext& ctx)
{
    if (isInCombat()) {
        ctx.setReturn(combat_get_data());
    } else {
        ctx.setReturn(nullptr);
    }
}

void mf_create_win(OpcodeContext& ctx)
{
    WindowFlags flags = ctx.numArgs() > 5
        ? static_cast<WindowFlags>(ctx.arg(5).asInt())
        : WINDOW_MOVE_ON_TOP;

    ColorWithFlags color = (flags & WINDOW_TRANSPARENT) != WINDOW_NONE ? (COLOR_FIRST | DRAW_TEXT_FLAG_NONE) : static_cast<ColorWithFlags>(256);
    if (scriptWindowCreate(ctx.stringArg(0),
            ctx.arg(1).asInt(),
            ctx.arg(2).asInt(),
            ctx.arg(3).asInt(),
            ctx.arg(4).asInt(),
            color,
            flags)
        == -1) {
        ctx.printError("%s() - couldn't create window.", ctx.name());
        ctx.setReturn(-1);
    }
}

void mf_display_stats(OpcodeContext& ctx)
{
    if (GameMode::isInGameMode(GameMode::kInventory)) {
        inventoryDisplayStats();
    } else if (GameMode::isInGameMode(GameMode::kEditor)) {
        characterEditorDisplayStats();
    }
}

void mf_critter_inven_obj2(OpcodeContext& ctx)
{
    Object* obj = ctx.arg(0).asObject();
    int slot = ctx.arg(1).asInt();

    switch (slot) {
    case 0:
        ctx.setReturn(critterGetArmor(obj));
        break;
    case 1:
        ctx.setReturn(critterGetItem2(obj));
        break;
    case 2:
        ctx.setReturn(critterGetItem1(obj));
        break;
    case -2:
        ctx.setReturn(obj->data.inventory.length);
        break;
    default:
        programFatalError("mf_critter_inven_obj2: invalid type");
    }
}

void mf_dialog_obj(OpcodeContext& ctx)
{
    if (GameMode::isInGameMode(GameMode::kDialog)) {
        ctx.setReturn(gGameDialogSpeaker);
    } else {
        ctx.setReturn(nullptr);
    }
}

void mf_dialog_message(OpcodeContext& ctx)
{
    if (GameMode::isInGameMode(GameMode::kDialog)
        && !GameMode::isInGameMode(GameMode::kDialogReview)) {
        gameDialogRenderSupplementaryMessage(ctx.stringArg(0));
    }
}

void mf_get_combat_free_move(OpcodeContext& ctx)
{
    ctx.setReturn(_combat_free_move);
}

void mf_get_inven_ap_cost(OpcodeContext& ctx)
{
    ctx.setReturn(inventoryGetInvenApCost());
}

void mf_get_cursor_mode(OpcodeContext& ctx)
{
    ctx.setReturn(gameMouseGetMode());
}

void mf_get_flags(OpcodeContext& ctx)
{
    Object* object = ctx.arg(0).asObject();
    ctx.setReturn(object->flags);
}

void mf_get_outline(OpcodeContext& ctx)
{
    Object* object = ctx.arg(0).asObject();
    ctx.setReturn(object->outline);
}

void mf_get_sfall_arg_at(OpcodeContext& ctx)
{
    const int argNum = ctx.arg(0).asInt();

    ProgramValue result(0);
    const auto hookCall = hookOpcodeGetCurrentCall(ctx.name());
    if (hookCall != nullptr) {
        if (argNum >= 0 && argNum < hookCall->numArgs()) {
            result = hookCall->getArgAt(argNum, ctx.program());
        } else {
            ctx.printError("%s: argNum %d out of range [0, %d]", ctx.name(), argNum, hookCall->numArgs() - 1);
        }
    }
    ctx.setReturn(result);
}

void mf_get_stat_max(OpcodeContext& ctx)
{
    Stat stat = static_cast<Stat>(ctx.arg(0).asInt());
    const bool npc = ctx.numArgs() > 1 && ctx.arg(1).asInt() != 0;
    ctx.setReturn(statGetConfiguredMaximum(stat, npc));
}

void mf_get_stat_min(OpcodeContext& ctx)
{
    Stat stat = static_cast<Stat>(ctx.arg(0).asInt());
    const bool npc = ctx.numArgs() > 1 && ctx.arg(1).asInt() != 0;
    ctx.setReturn(statGetConfiguredMinimum(stat, npc));
}

void mf_get_object_ai_data(OpcodeContext& ctx)
{
    Object* object = ctx.arg(0).asObject();
    const int aiParam = ctx.arg(1).asInt();

    ProgramValue result(-1);
    if (ProtoId(object).objectType() != OBJ_TYPE_CRITTER) {
        ctx.setReturn(result);
        return;
    }

    AiPacket* ai = aiGetPacket(object);
    if (ai == nullptr) {
        ctx.setReturn(result);
        return;
    }

    switch (aiParam) {
    case 0:
        result = ProgramValue(ai->aggression);
        break;
    case 1:
        result = ProgramValue(ai->area_attack_mode);
        break;
    case 2:
        result = ProgramValue(ai->attack_who);
        break;
    case 3:
        result = ProgramValue(ai->best_weapon);
        break;
    case 4:
        result = ProgramValue(ai->chem_use);
        break;
    case 5:
        result = ProgramValue(ai->disposition);
        break;
    case 6:
        result = ProgramValue(ai->distance);
        break;
    case 7:
        result = ProgramValue(ai->max_dist);
        break;
    case 8:
        result = ProgramValue(ai->min_hp);
        break;
    case 9:
        result = ProgramValue(ai->min_to_hit);
        break;
    case 10:
        result = ProgramValue(ai->hurt_too_much);
        break;
    case 11:
        result = ProgramValue(ai->run_away_mode);
        break;
    case 12:
        result = ProgramValue(ai->secondary_freq);
        break;
    case 13:
        result = ProgramValue(ai->called_freq);
        break;
    case 14: {
        constexpr int chemPrimaryDesireCount = sizeof(ai->chem_primary_desire) / sizeof(ai->chem_primary_desire[0]);
        ArrayId arrayId = CreateTempArray(chemPrimaryDesireCount, 0);
        for (int index = 0; index < chemPrimaryDesireCount; index++) {
            SetArray(arrayId, ProgramValue(index), ProgramValue(ai->chem_primary_desire[index]), false, ctx.program());
        }
        result = ProgramValue(arrayId);
        break;
    }
    default:
        ctx.printError("%s() - invalid aiParam number.", ctx.name());
        break;
    }

    ctx.setReturn(result);
}

void mf_get_object_data(OpcodeContext& ctx)
{
    const ProgramValue& dataPtr = ctx.arg(0);

    const int offset = ctx.arg(1).asInt();
    Attack* attack = activeAttackData(dataPtr);
    if (attack != nullptr) {
        if (!isInCombat()) {
            ctx.printError("%s() - attack data is only available in combat.", ctx.name());
            ctx.setReturn(0);
        } else {
            bool handled = false;
            ProgramValue result = getAttackData(attack, static_cast<AttackDataField>(offset), handled);
            if (!handled) {
                ctx.printError("%s() - unsupported offset.", ctx.name());
            }
            ctx.setReturn(result);
        }
        return;
    }

    Object* object = dataPtr.asObject();

    bool handled = false;
    ProgramValue result = getObjectData(object, static_cast<ObjectDataField>(offset), handled);
    if (!handled) {
        ctx.printError("%s() - unsupported offset.", ctx.name());
    }

    ctx.setReturn(result);
}

void mf_set_object_data(OpcodeContext& ctx)
{
    const ProgramValue& dataPtr = ctx.arg(0);

    const int offset = ctx.arg(1).asInt();
    bool changed = false;

    // If the pointer matches an active attack, we know it is an Attack*.  Otherwise, it is Object*
    Attack* attack = activeAttackData(dataPtr);
    if (attack != nullptr) {
        if (!isInCombat()) {
            ctx.printError("%s() - attack data is only available in combat.", ctx.name());
            ctx.setReturn(-1);
            return;
        }
        changed = setAttackData(attack, static_cast<AttackDataField>(offset), ctx.arg(2));
    } else {
        Object* object = dataPtr.asObject();
        changed = object != nullptr && setObjectData(object, static_cast<ObjectDataField>(offset), ctx.arg(2));
    }

    if (!changed) {
        ctx.printError("%s() - unsupported offset or value type.", ctx.name());
        ctx.setReturn(-1);
    }
}

void mf_get_text_width(OpcodeContext& ctx)
{
    ctx.setReturn(fontGetStringWidth(ctx.stringArg(0)));
}

void mf_get_window_attribute(OpcodeContext& ctx)
{
    int attrType = ctx.numArgs() > 1 ? ctx.arg(1).asInt() : 0;
    int window = -1;
    InterfaceWindowLookupResult lookup = getInterfaceWindowByType(ctx.arg(0).asInt(), window);
    if (lookup == InterfaceWindowLookupResult::Missing) {
        if (attrType != 0) {
            ctx.printError("%s() - failed to get the interface window.", ctx.name());
            ctx.setReturn(-1);
        } else {
            ctx.setReturn(0);
        }
        return;
    }

    if (lookup == InterfaceWindowLookupResult::Invalid) {
        ctx.printError("%s() - invalid window type number.", ctx.name());
        ctx.setReturn(-1);
        return;
    }

    Rect rect;
    if (windowGetRect(window, &rect) == -1) {
        ctx.setReturn(-1);
        return;
    }

    switch (attrType) {
    case -1: {
        ArrayId arrayId = CreateTempArray(-1, 0);
        SetArray(arrayId, programMakeString(ctx.program(), "left"), ProgramValue(rect.left), false, ctx.program());
        SetArray(arrayId, programMakeString(ctx.program(), "top"), ProgramValue(rect.top), false, ctx.program());
        SetArray(arrayId, programMakeString(ctx.program(), "right"), ProgramValue(rect.right), false, ctx.program());
        SetArray(arrayId, programMakeString(ctx.program(), "bottom"), ProgramValue(rect.bottom), false, ctx.program());
        ctx.setReturn(ProgramValue(arrayId));
        break;
    }
    case 0: // basically an existence check
        ctx.setReturn(1);
        break;
    case 1:
        ctx.setReturn(rect.left);
        break;
    case 2:
        ctx.setReturn(rect.top);
        break;
    case 3:
        ctx.setReturn(windowGetWidth(window));
        break;
    case 4:
        ctx.setReturn(windowGetHeight(window));
        break;
    case 5:
        ctx.setReturn(window);
        break;
    default:
        ctx.setReturn(0);
        break;
    }
}

static bool loadSfallArtImage(OpcodeContext& ctx, int artArg, int frame, Rotation rotation, FrmImage& image, int& fid)
{
    if (ctx.arg(artArg).isInt() && ctx.arg(artArg).asInt() == -1) {
        return false;
    }

    if (ctx.arg(artArg).isInt()) {
        fid = ctx.arg(artArg).asInt();
        Rotation frameRotation = ROTATION_NE;
        FrmId lockFrmId = FrmId(fid);
        if (lockFrmId.objectType() == OBJ_TYPE_CRITTER) {
            frameRotation = rotationIsValid(rotation) ? rotation : lockFrmId.rotation();
            if (rotationIsValid(rotation)) {
                lockFrmId = FrmId((rotation << 28) | (fid & 0x0FFFFFFF));
            }
        }

        if (!image.lock(lockFrmId, frame, frameRotation)) {
            ctx.printError("%s() - cannot load art by FID: %d", ctx.name(), fid);
            return false;
        }
    } else {
        const char* path = ctx.stringArg(artArg);
        Rotation frameRotation = rotationIsValid(rotation) ? rotation : ROTATION_NE;
        if (!image.lock(path, frame, frameRotation)) {
            ctx.printError("%s() - cannot load art from file: %s", ctx.name(), path);
            return false;
        }
    }

    return true;
}

static int drawSfallArtImage(OpcodeContext& ctx, int window, FrmImage& image, int x, int y, int width, int height, bool transparent, bool refresh)
{
    int windowWidth = windowGetWidth(window);
    int windowHeight = windowGetHeight(window);
    if (windowWidth <= 0 || windowHeight <= 0 || windowGetBuffer(window) == nullptr) {
        ctx.printError("%s() - no created or selected window.", ctx.name());
        return 0;
    }

    if (width <= 0 || height <= 0) {
        return 0;
    }

    // sfall clamps interface_art_draw left/top coordinates instead of clipping
    // the source image, but for draw_image does not clamp.  It's best to clamp
    // instead of potentially writing out of bounds, but if we're regularly
    // calling this with negative x/y we should implement intelligent clipping instead.
    if (x < 0) {
        x = 0;
    }

    if (y < 0) {
        y = 0;
    }

    if (x + width > windowWidth || y + height > windowHeight) {
        ctx.printError("%s() - attempt to draw beyond window bounds (%d, %d)", ctx.name(), windowWidth, windowHeight);
        return -1;
    }

    unsigned char* dest = windowGetBuffer(window) + windowWidth * y + x;
    if (width != image.getWidth() || height != image.getHeight()) {
        if (transparent) {
            blitBufferToBufferStretchTrans(image.getData(), image.getWidth(), image.getHeight(), image.getWidth(), dest, width, height, windowWidth);
        } else {
            blitBufferToBufferStretch(image.getData(), image.getWidth(), image.getHeight(), image.getWidth(), dest, width, height, windowWidth);
        }
    } else if (transparent) {
        blitBufferToBufferTrans(image.getData(), image.getWidth(), image.getHeight(), image.getWidth(), dest, windowWidth);
    } else {
        blitBufferToBuffer(image.getData(), image.getWidth(), image.getHeight(), image.getWidth(), dest, windowWidth);
    }

    if (refresh) {
        Rect rect = { x, y, x + width - 1, y + height - 1 };
        windowRefreshRect(window, &rect);
    }

    return 1;
}

static int drawSfallImageToScriptWindow(OpcodeContext& ctx, bool scaled)
{
    int window = scriptWindowGetWindow(ctx.program()->windowId);
    if (window == -1) {
        ctx.printError("%s() - no created or selected window.", ctx.name());
        return 0;
    }

    int frame = ctx.numArgs() > 1 ? ctx.arg(1).asInt() : 0;

    FrmImage image;
    int fid = -1;
    if (!loadSfallArtImage(ctx, 0, frame, ROTATION_INVALID, image, fid)) {
        return -1;
    }

    if (scaled && ctx.numArgs() < 3) {
        return drawSfallArtImage(ctx, window, image, 0, 0, windowGetWidth(window), windowGetHeight(window), false, true);
    }

    int x = ctx.numArgs() > 2 ? ctx.arg(2).asInt() : 0;
    int y = ctx.numArgs() > 3 ? ctx.arg(3).asInt() : 0;
    int width = image.getWidth();
    int height = image.getHeight();
    bool transparent = true;

    if (scaled) {
        if (ctx.numArgs() > 4) {
            width = ctx.arg(4).asInt();
            height = ctx.numArgs() > 5 ? ctx.arg(5).asInt() : -1;
        }

        if (width <= -1 && height > 0) {
            width = height * image.getWidth() / image.getHeight();
        } else if (height <= -1 && width > 0) {
            height = width * image.getHeight() / image.getWidth();
        }
    } else {
        x += image.getXOffset();
        y += image.getYOffset();
        transparent = ctx.numArgs() > 4 ? ctx.arg(4).asInt() == 0 : true;
    }

    return drawSfallArtImage(ctx, window, image, x, y, width, height, transparent, true);
}

static void mf_draw_image(OpcodeContext& ctx)
{
    ctx.setReturn(drawSfallImageToScriptWindow(ctx, false));
}

static void mf_draw_image_scaled(OpcodeContext& ctx)
{
    ctx.setReturn(drawSfallImageToScriptWindow(ctx, true));
}

static void mf_interface_art_draw(OpcodeContext& ctx)
{
    int window = -1;
    InterfaceWindowLookupResult lookup = getInterfaceWindowByType(ctx.arg(0).asInt() & 0xFF, window);
    if (lookup != InterfaceWindowLookupResult::Found) {
        ctx.printError("%s() - the game interface window is not created or invalid window type number.", ctx.name());
        ctx.setReturn(-1);
        return;
    }

    int frame = ctx.numArgs() > 4 ? ctx.arg(4).asInt() : 0;
    Rotation rotation = ROTATION_INVALID;
    int scaledWidth = -1;
    int scaledHeight = -1;
    if (ctx.numArgs() > 5) {
        int arrayId = ctx.arg(5).asInt();
        if (ArrayExists(arrayId)) {
            rotation = static_cast<Rotation>(GetArray(arrayId, ProgramValue(0), ctx.program()).asInt());

            int arrayLength = LenArray(arrayId);
            if (arrayLength > 1) {
                scaledWidth = GetArray(arrayId, ProgramValue(1), ctx.program()).asInt();
            }

            if (arrayLength > 2) {
                scaledHeight = GetArray(arrayId, ProgramValue(2), ctx.program()).asInt();
            }
        }
    }

    FrmImage image;
    int fid = -1;
    if (!loadSfallArtImage(ctx, 1, frame, rotation, image, fid)) {
        ctx.setReturn(-1);
        return;
    }

    int xOffset = 0;
    int yOffset = 0;
    if (ctx.arg(1).isInt() && FrmId(fid).objectType() == OBJ_TYPE_CRITTER && rotation >= ROTATION_FIRST) {
        xOffset = image.getXOffset();
        yOffset = image.getYOffset();
    }

    int x = std::max(ctx.arg(2).asInt() + xOffset, 0);
    int y = std::max(ctx.arg(3).asInt() + yOffset, 0);

    int width = scaledWidth >= 0 ? scaledWidth : image.getWidth();
    int height = scaledHeight >= 0 ? scaledHeight : image.getHeight();
    Window* win = windowGetWindow(window);
    unsigned char* savedBuffer = nullptr;
    if (win != nullptr && win->overlayBuffer != nullptr) {
        savedBuffer = win->buffer;
        win->buffer = win->overlayBuffer;
    }
    int result = drawSfallArtImage(ctx, window, image, x, y, width, height, true, (ctx.arg(0).asInt() & 0x1000000) == 0);
    if (savedBuffer != nullptr) {
        win->buffer = savedBuffer;
        if ((ctx.arg(0).asInt() & 0x1000000) == 0) {
            windowRefresh(window);
        }
    }
    ctx.setReturn(result);
}

static void mf_interface_print(OpcodeContext& ctx)
{
    int window = -1;
    InterfaceWindowLookupResult lookup = getInterfaceWindowByType(ctx.arg(1).asInt(), window);
    Window* win = lookup == InterfaceWindowLookupResult::Found ? windowGetWindow(window) : nullptr;
    if (win == nullptr) {
        ctx.printError("%s() - the game interface window is not created or invalid window type number.", ctx.name());
        ctx.setReturn(-1);
        return;
    }

    const char* text = ctx.stringArg(0);
    int x = std::max(0, ctx.arg(2).asInt());
    int y = std::max(0, ctx.arg(3).asInt());
    int color = ctx.arg(4).asInt();
    int width = ctx.numArgs() > 5 ? ctx.arg(5).asInt() : 0;

    int maxHeight = win->height - y;
    int maxWidth = win->width - x;
    if (width <= 0 || width > maxWidth) {
        width = maxWidth;
    }

    color ^= 0x2000000;
    if ((color & 0xFF) == 0) {
        color |= static_cast<unsigned char>(scriptWindowGetTextColor());
    }

    unsigned char* savedBuffer = nullptr;
    if (win->overlayBuffer != nullptr) {
        savedBuffer = win->buffer;
        win->buffer = win->overlayBuffer;
    }

    std::string mutableText(text != nullptr ? text : "");
    if ((color & 0x10000) != 0) {
        windowWrapLineWithSpacing(window, mutableText.data(), width, maxHeight, x, y, static_cast<ColorWithFlags>(0x201000F), TEXT_ALIGNMENT_LEFT, 0);
        color ^= 0x10000;
    }
    int lines = windowWrapLineWithSpacing(window, mutableText.data(), width, maxHeight, x, y, static_cast<ColorWithFlags>(color), TEXT_ALIGNMENT_LEFT, 0);

    if (savedBuffer != nullptr) {
        win->buffer = savedBuffer;
    }

    if ((color & 0x1000000) == 0) {
        windowRefresh(window);
    }
    ctx.setReturn(lines);
}

static void mf_interface_overlay(OpcodeContext& ctx)
{
    int window = -1;
    if (getInterfaceWindowByType(ctx.arg(0).asInt(), window) != InterfaceWindowLookupResult::Found) {
        return;
    }

    switch (ctx.arg(1).asInt()) {
    case 0:
        windowDestroyOverlay(window);
        break;
    case 1:
        windowCreateOverlay(window);
        break;
    case 2:
        if (ctx.numArgs() > 2) {
            int w = ctx.arg(4).asInt();
            int h = ctx.arg(5).asInt();
            int x = ctx.arg(2).asInt();
            int y = ctx.arg(3).asInt();
            if (w <= 0 || h <= 0 || x < 0 || y < 0) {
                return;
            }
            Rect rect = { x, y, w, h };
            windowClearOverlay(window, &rect);
        } else {
            windowClearOverlay(window, nullptr);
        }
        break;
    }
}

void mf_add_trait(OpcodeContext& ctx)
{
    int traitId = ctx.arg(0).asInt();
    if (traitId < TRAIT_FIRST || traitId >= TRAIT_COUNT) {
        ctx.printError("%s() - invalid trait id.", ctx.name());
        ctx.setReturn(-1);
        return;
    }
    if (gSfallRealDude != nullptr && gDude != gSfallRealDude) {
        ctx.printError("%s() - traits can be added only to the player.", ctx.name());
        ctx.setReturn(-1);
        return;
    }
    Trait t1 = static_cast<Trait>(-1);
    Trait t2 = static_cast<Trait>(-1);
    traitsGetSelected(&t1, &t2);
    if (static_cast<int>(t1) == traitId || static_cast<int>(t2) == traitId) {
        return;
    }
    if (static_cast<int>(t1) == -1) {
        t1 = static_cast<Trait>(traitId);
    } else if (static_cast<int>(t2) == -1) {
        t2 = static_cast<Trait>(traitId);
    } else {
        return;
    }
    traitsSetSelected(t1, t2);
    if (gDude != nullptr) {
        critterUpdateDerivedStats(gDude);
    }
}

// The player object before the first set_dude_obj call, nullptr while not swapped.

struct RealDudeSavedState {
    bool isSaved = false;
    std::string pcName;
    Trait traits[2] = { static_cast<Trait>(-1), static_cast<Trait>(-1) };
    Skill tagSkills[NUM_TAGGED_SKILLS] = { static_cast<Skill>(-1), static_cast<Skill>(-1), static_cast<Skill>(-1), static_cast<Skill>(-1) };
    int level = 1;
    int experience = 0;
    int unspentSkillPoints = 0;
    bool wasSneaking = false;
};

static RealDudeSavedState gRealDudeState;

static void saveRealDudeState()
{
    gRealDudeState.pcName = critterGetName(gDude);
    traitsGetSelected(&gRealDudeState.traits[0], &gRealDudeState.traits[1]);
    skillsGetTagged(gRealDudeState.tagSkills, NUM_TAGGED_SKILLS);
    gRealDudeState.level = pcGetStat(PC_STAT_LEVEL);
    gRealDudeState.experience = pcGetStat(PC_STAT_EXPERIENCE);
    gRealDudeState.unspentSkillPoints = pcGetStat(PC_STAT_UNSPENT_SKILL_POINTS);
    gRealDudeState.wasSneaking = dudeHasState(DUDE_STATE_SNEAKING);
    if (gRealDudeState.wasSneaking) {
        queueRemoveEventsByType(gDude, EVENT_TYPE_SNEAK);
    }
    gRealDudeState.isSaved = true;
}

static void applyControlledNpcState(Object* npc)
{
    Skill emptyTags[NUM_TAGGED_SKILLS] = { static_cast<Skill>(-1), static_cast<Skill>(-1), static_cast<Skill>(-1), static_cast<Skill>(-1) };
    skillsSetTagged(emptyTags, NUM_TAGGED_SKILLS);
    traitsSetSelected(static_cast<Trait>(-1), static_cast<Trait>(-1));
    int level = objectIsPartyMember(npc) ? partyMemberGetCurrentLevel(npc) : 0;
    pcSetStat(PC_STAT_LEVEL, level);
    pcSetStat(PC_STAT_EXPERIENCE, 0);
    pcSetStat(PC_STAT_UNSPENT_SKILL_POINTS, 0);
    dudeSetName(critterGetName(npc));
}

static void restoreRealDudeState()
{
    if (!gRealDudeState.isSaved) {
        return;
    }
    dudeSetName(gRealDudeState.pcName.c_str());
    traitsSetSelected(gRealDudeState.traits[0], gRealDudeState.traits[1]);
    skillsSetTagged(gRealDudeState.tagSkills, NUM_TAGGED_SKILLS);
    pcSetStat(PC_STAT_LEVEL, gRealDudeState.level);
    pcSetStat(PC_STAT_EXPERIENCE, gRealDudeState.experience);
    pcSetStat(PC_STAT_UNSPENT_SKILL_POINTS, gRealDudeState.unspentSkillPoints);
    if (gRealDudeState.wasSneaking && dudeHasState(DUDE_STATE_SNEAKING)) {
        sneakEventProcess(gDude, nullptr);
    }
    gRealDudeState.isSaved = false;
}

void mf_set_dude_obj(OpcodeContext& ctx)
{
    // An object, or 0 to return control. ARG_OBJECT would reject 0.
    const ProgramValue& value = ctx.arg(0);
    if (!value.isPointer() && !(value.isInt() && value.integerValue == 0)) {
        ctx.printError("%s() - argument #1 is not an object.", ctx.name());
        ctx.setReturn(-1);
        return;
    }
    Object* obj = value.asObject();
    if (obj != nullptr && ProtoId(obj).objectType() != OBJ_TYPE_CRITTER) {
        ctx.printError("%s() - the object is not a critter.", ctx.name());
        ctx.setReturn(-1);
        return;
    }

    if (obj == nullptr || obj == gSfallRealDude) {
        // 0 returns control to the real dude.
        if (gSfallRealDude != nullptr) {
            gDude = gSfallRealDude;
            gSfallRealDude = nullptr;
            restoreRealDudeState();
        }
    } else {
        if (gSfallRealDude == nullptr) {
            saveRealDudeState();
            gSfallRealDude = gDude;
        }
        gDude = obj;
        applyControlledNpcState(obj);
    }

    interfaceUpdateItems(false, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
    if (!interfaceBarIsHidden()) {
        interfaceBarRefresh();
    }
}

// Global variable number to the value from which its quests count as failed.
static std::unordered_map<int, int> gSfallQuestFailures;
static int gSfallWorldmapHealTime = 0; // minutes, 0 is vanilla, -1 disables
static int gSfallUnjamLocksTime = 24;

void mf_set_quest_failure_value(OpcodeContext& ctx)
{
    gSfallQuestFailures[ctx.arg(0).asInt()] = ctx.arg(1).asInt();
}

void mf_set_worldmap_heal_time(OpcodeContext& ctx)
{
    int minutes = ctx.arg(0).asInt();
    gSfallWorldmapHealTime = minutes >= 0 ? minutes : -1;
}

void mf_set_unjam_locks_time(OpcodeContext& ctx)
{
    int hours = ctx.arg(0).asInt();
    if (hours < 0 || hours > 127) {
        ctx.printError("%s() - time argument must be in the range of 0 to 127.", ctx.name());
        ctx.setReturn(-1);
        return;
    }
    gSfallUnjamLocksTime = hours;
}

void sfallMetarulesReset()
{
    // gDude is rebuilt by new game or load, so only forget the saved pointer.
    gSfallRealDude = nullptr;
    gRealDudeState = {};
    gSfallQuestFailures.clear();
    gSfallWorldmapHealTime = 0;
    gSfallUnjamLocksTime = 24;
}

int sfallGetUnjamLocksTime()
{
    return gSfallUnjamLocksTime;
}

int sfallGetWorldmapHealTime()
{
    return gSfallWorldmapHealTime;
}

bool sfallIsQuestFailed(int gvar, int value)
{
    const auto it = gSfallQuestFailures.find(gvar);
    return it != gSfallQuestFailures.end() && value >= it->second;
}

void mf_get_map_enter_position(OpcodeContext& ctx)
{
    MapElevation elevation;
    int tile;
    Rotation rotation;
    // The position the next map load will use, -1 where none is pending.
    mapGetEnteringLocation(&elevation, &tile, &rotation);

    ArrayId arrayId = CreateTempArray(3, 0);
    SetArray(arrayId, ProgramValue(0), ProgramValue(tile), false, ctx.program());
    SetArray(arrayId, ProgramValue(1), ProgramValue(static_cast<int>(elevation)), false, ctx.program());
    SetArray(arrayId, ProgramValue(2), ProgramValue(static_cast<int>(rotation)), false, ctx.program());
    ctx.setReturn(static_cast<int>(arrayId));
}

void mf_set_map_enter_position(OpcodeContext& ctx)
{
    int tile = ctx.arg(0).asInt();
    int elev = ctx.arg(1).asInt();
    int rot = ctx.arg(2).asInt();

    MapElevation elevation;
    int enteringTile;
    Rotation rotation;
    mapGetEnteringLocation(&elevation, &enteringTile, &rotation);

    // Out of range values leave that part as it was.
    if (tile >= 0 && tile < HEX_GRID_SIZE) {
        enteringTile = tile;
    }
    if (elev >= 0 && elev < ELEVATION_COUNT) {
        elevation = static_cast<MapElevation>(elev);
    }
    if (rot >= 0 && rot < ROTATION_COUNT) {
        rotation = static_cast<Rotation>(rot);
    }
    mapSetEnteringLocation(elevation, enteringTile, rotation);
}

void mf_exec_map_update_scripts(OpcodeContext& ctx)
{
    scriptsExecMapUpdateProc();
}

void mf_get_current_inven_size(OpcodeContext& ctx)
{
    Object* obj = ctx.arg(0).asObject();
    ctx.setReturn(obj != nullptr ? containerGetTotalSize(obj) : 0);
}

void mf_intface_hide(OpcodeContext& ctx)
{
    interfaceBarHide();
}

void mf_lock_is_jammed(OpcodeContext& ctx)
{
    Object* obj = ctx.arg(0).asObject();
    ctx.setReturn(obj != nullptr && objectIsJammed(obj) ? 1 : 0);
}

void mf_unjam_lock(OpcodeContext& ctx)
{
    Object* obj = ctx.arg(0).asObject();
    if (obj != nullptr) {
        objectUnjamLock(obj);
    }
}

void mf_intface_show(OpcodeContext& ctx)
{
    interfaceBarShow();
}

void mf_intface_is_hidden(OpcodeContext& ctx)
{
    ctx.setReturn(interfaceBarIsHidden() ? 1 : 0);
}

void mf_intface_redraw(OpcodeContext& ctx)
{
    if (ctx.numArgs() == 0) {
        interfaceBarRefresh();
    } else {
        int win = ctx.arg(0).asInt();
        if (win == -1) {
            windowRefreshAll(&_scr_size);
        } else if (win >= 0) {
            windowRefresh(win);
        }
    }
}

void mf_inventory_redraw(OpcodeContext& ctx)
{
    inventoryRedraw(ctx.numArgs() > 0 ? ctx.arg(0).asInt() : -1);
}

void mf_item_weight(OpcodeContext& ctx)
{
    Object* object = ctx.arg(0).asObject();
    if (ProtoId(object).objectType() != OBJ_TYPE_ITEM) {
        ctx.printError("%s() - expected item object.", ctx.name());
        ctx.setReturn(0);
        return;
    }

    ctx.setReturn(itemGetWeight(object));
}

void mf_loot_obj(OpcodeContext& ctx)
{
    if (GameMode::isInGameMode(GameMode::kLoot)) {
        ctx.setReturn(inventoryGetTargetObject());
    } else {
        ctx.setReturn(nullptr);
    }
}

void mf_metarule_exist(OpcodeContext& ctx)
{
    const char* metarule = ctx.stringArg(0);

    for (int index = 0; index < kMetarulesMax; index++) {
        if (strcmp(kMetarules[index].name, metarule) == 0) {
            ctx.setReturn(1);
            return;
        }
    }

    ctx.setReturn(0);
}

void mf_add_extra_msg_file(OpcodeContext& ctx)
{
    if (ctx.numArgs() == 2) {
        programFatalError("op_sfall_func: '%s': explicit fileNumber is not supported in Fallout 2 CE", ctx.name());
    }

    const char* fileName = ctx.stringArg(0);

    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "%s\\%s", "game", fileName);

    int result = messageListRepositoryAddExtra(path);
    switch (result) {
    case -2:
        ctx.printError("%s() - error loading message file.", ctx.name());
        break;
    case -3:
        ctx.printError("%s() - the limit of adding message files has been exceeded.", ctx.name());
        break;
    }

    ctx.setReturn(result);
}

void mf_opcode_exists(OpcodeContext& ctx)
{
    constexpr int kOpcodeStart = RAW_VALUE_TYPE_OPCODE; // 0x8000

    int opcode = ctx.arg(0).asInt();
    if (opcode < kOpcodeStart || opcode >= kOpcodeStart + OPCODE_MAX_COUNT) {
        ctx.setReturn(0);
        return;
    }

    int opcodeIndex = opcode - kOpcodeStart;
    auto opcodeHandler = gInterpreterOpcodeHandlers[opcodeIndex];
    int opcodeExists = opcodeHandler != nullptr ? 1 : 0;
    ctx.setReturn(opcodeExists);
}

void mf_add_g_timer_event(OpcodeContext& ctx)
{
    if (sfall_gl_scr_add_timer_event(ctx.program(), ctx.arg(0).asInt(), ctx.arg(1).asInt())) {
        return;
    }

    int sid = scriptGetSid(ctx.program());
    if (sid == -1) {
        return;
    }

    scriptAddTimerEvent(sid, ctx.arg(0).asInt(), ctx.arg(1).asInt());
}

void mf_remove_timer_event(OpcodeContext& ctx)
{
    if (ctx.numArgs() > 0) {
        if (sfall_gl_scr_remove_timer_events(ctx.program(), ctx.arg(0).asInt())) {
            return;
        }
    } else {
        if (sfall_gl_scr_remove_all_timer_events(ctx.program())) {
            return;
        }
    }

    int sid = scriptGetSid(ctx.program());
    if (sid == -1) {
        return;
    }

    if (ctx.numArgs() > 0) {
        scriptRemoveTimerEvents(sid, ctx.arg(0).asInt());
    } else {
        scriptRemoveAllTimerEvents(sid);
    }
}

void mf_spatial_radius(OpcodeContext& ctx)
{
    ctx.setReturn(scriptGetSpatialRadius(ctx.arg(0).asObject()));
}

void mf_obj_under_cursor(OpcodeContext& ctx)
{
    int onlyCritter = ctx.arg(0).asInt();
    int includeDude = ctx.arg(1).asInt();

    Object* object = gameMouseGetObjectUnderCursor(onlyCritter ? OBJ_TYPE_CRITTER : OBJ_TYPE_INVALID, includeDude, gElevation);

    ctx.setReturn(object);
}

void mf_npc_engine_level_up(OpcodeContext& ctx)
{
    partyMemberSetEngineLevelUpEnabled(ctx.arg(0).asInt() != 0);
}

void mf_obj_is_openable(OpcodeContext& ctx)
{
    ctx.setReturn(objectIsOpenable(ctx.arg(0).asObject()));
}

static int objectsInRadiusFirstTile(int sourceTile, int radius, int* endTile)
{
    int hexRadius = HEX_GRID_WIDTH * (radius + 1);

    *endTile = std::min(sourceTile + hexRadius + 1, HEX_GRID_SIZE);
    return std::max(sourceTile - hexRadius, 0);
}

static void mf_objects_in_radius(OpcodeContext& ctx)
{
    int sourceTile = ctx.arg(0).asInt();
    int radius = std::clamp(ctx.arg(1).asInt(), 0, 50);
    MapElevation elevation = std::clamp(static_cast<MapElevation>(ctx.arg(2).asInt()), ELEVATION_FIRST, ELEVATION_THIRD);
    ObjectType type = ctx.numArgs() > 3 ? static_cast<ObjectType>(ctx.arg(3).asInt()) : OBJ_TYPE_INVALID;

    ArrayId arrayId = CreateTempArray(0, 0);

    if (!hexGridTileIsValid(sourceTile)) {
        ctx.setReturn(arrayId);
        return;
    }

    int index = 0;
    int endTile;
    for (int tile = objectsInRadiusFirstTile(sourceTile, radius, &endTile); tile < endTile; tile++) {
        for (Object* object = objectFindFirstAtLocation(elevation, tile); object != nullptr; object = objectFindNextAtLocation()) {
            const ProtoId protoId = object;
            if (type != OBJ_TYPE_INVALID && (!protoId.valid() || protoId.objectType() != type)) {
                continue;
            }

            int extraRange = (object->flags & OBJECT_MULTIHEX) != OBJECT_NONE ? 1 : 0;
            if (tileDistanceBetween(sourceTile, object->tile) > radius + extraRange) {
                continue;
            }

            ResizeArray(arrayId, index + 1);
            SetArray(arrayId, ProgramValue(index), ProgramValue(object), false, ctx.program());
            index++;
        }
    }

    ctx.setReturn(arrayId);
}

void mf_outlined_object(OpcodeContext& ctx)
{
    ctx.setReturn(gmouse_get_outlined_object());
}

void mf_real_dude_obj(OpcodeContext& ctx)
{
    ctx.setReturn(gSfallRealDude != nullptr ? gSfallRealDude : gDude);
}

static void mf_get_metarule_table(OpcodeContext& ctx)
{
    ArrayId arrId = CreateTempArray(kMetarulesMax, 0);
    for (int index = 0; index < kMetarulesMax; index++) {
        SetArray(arrId, ProgramValue(index), programMakeString(ctx.program(), kMetarules[index].name), false, ctx.program());
    }
    ctx.setReturn(arrId);
}

static void mf_item_make_explosive(OpcodeContext& ctx)
{
    int pid = ctx.arg(0).asInt();
    int pidActive = ctx.arg(1).asInt();
    int minDmg = ctx.arg(2).asInt();
    int maxDmg = ctx.numArgs() == 4 ? ctx.arg(3).asInt() : minDmg;

    if (minDmg > maxDmg) {
        maxDmg = minDmg;
    }

    if (pid > 0 && pidActive > 0) {
        explosiveAdd(ProtoId(pid), ProtoId(pidActive), minDmg, maxDmg);
    } else {
        ctx.printError("%s() - invalid PID number.", ctx.name());
        ctx.setReturn(-1);
    }
}

static void mf_set_drugs_data(OpcodeContext& ctx)
{
    int type = ctx.arg(0).asInt();
    int pid = ctx.arg(1).asInt();
    int val = ctx.arg(2).asInt();
    int result = -1;
    switch (type) {
    case 0:
        result = drugSetNumEffects(pid, val);
        break;
    case 1:
        result = drugSetAddictTimeOff(pid, val);
        break;
    default:
        ctx.printError("%s() - invalid type number.", ctx.name());
        return;
    }
    if (result != 0) {
        ctx.printError("%s() - drug PID not found.", ctx.name());
        ctx.setReturn(-1);
    }
}

static int32_t getNpcFakePerkOwnerId(Object* obj)
{
    Object* realDude = gSfallRealDude != nullptr ? gSfallRealDude : gDude;
    return (obj == realDude || obj->id == 18000) ? 0 : obj->id;
}

static void mf_set_selectable_perk_npc(OpcodeContext& ctx)
{
    Object* obj = ctx.arg(0).asObject();
    if (obj != nullptr && ProtoId(obj).objectType() == OBJ_TYPE_CRITTER && objectIsPartyMember(obj)) {
        sfallPerksSetSelectablePerk(ctx.stringArg(1), ctx.arg(2).asInt(), ctx.arg(3).asInt(), ctx.stringArg(4), getNpcFakePerkOwnerId(obj));
    } else {
        ctx.setReturn(-1);
    }
}

static void mf_set_fake_perk_npc(OpcodeContext& ctx)
{
    Object* obj = ctx.arg(0).asObject();
    if (obj != nullptr && ProtoId(obj).objectType() == OBJ_TYPE_CRITTER && objectIsPartyMember(obj)) {
        sfallPerksSetFakePerk(ctx.stringArg(1), ctx.arg(2).asInt(), ctx.arg(3).asInt(), ctx.stringArg(4), getNpcFakePerkOwnerId(obj));
    } else {
        ctx.setReturn(-1);
    }
}

static void mf_set_fake_trait_npc(OpcodeContext& ctx)
{
    Object* obj = ctx.arg(0).asObject();
    if (obj != nullptr && ProtoId(obj).objectType() == OBJ_TYPE_CRITTER && objectIsPartyMember(obj)) {
        sfallPerksSetFakeTrait(ctx.stringArg(1), ctx.arg(2).asInt(), ctx.arg(3).asInt(), ctx.stringArg(4), getNpcFakePerkOwnerId(obj));
    } else {
        ctx.setReturn(-1);
    }
}

static void mf_has_fake_perk_npc(OpcodeContext& ctx)
{
    int result = 0;
    Object* obj = ctx.arg(0).asObject();
    if (obj != nullptr && ProtoId(obj).objectType() == OBJ_TYPE_CRITTER && objectIsPartyMember(obj)) {
        result = sfallPerksGetFakePerkRank(ctx.stringArg(1), getNpcFakePerkOwnerId(obj));
    }
    ctx.setReturn(result);
}

static void mf_has_fake_trait_npc(OpcodeContext& ctx)
{
    int result = 0;
    Object* obj = ctx.arg(0).asObject();
    if (obj != nullptr && ProtoId(obj).objectType() == OBJ_TYPE_CRITTER && objectIsPartyMember(obj)) {
        result = sfallPerksGetFakeTraitRank(ctx.stringArg(1), getNpcFakePerkOwnerId(obj));
    }
    ctx.setReturn(result);
}

static void mf_set_spray_settings(OpcodeContext& ctx)
{
    int centerMult = ctx.arg(0).asInt();
    int centerDiv = ctx.arg(1).asInt();
    int targetMult = ctx.arg(2).asInt();
    int targetDiv = ctx.arg(3).asInt();
    combatSetSpraySettings(centerMult, centerDiv, targetMult, targetDiv);
}

void mf_set_combat_free_move(OpcodeContext& ctx)
{
    int value = ctx.arg(0).asInt();
    if (value < 0) {
        value = 0;
    }

    _combat_free_move = value;

    if (isInCombat() && combat_get_data()->attacker == gDude) {
        interfaceRenderActionPoints(gDude->data.critter.combat.ap, _combat_free_move);
    }
}

void mf_set_cursor_mode(OpcodeContext& ctx)
{
    GameMouseMode mode = static_cast<GameMouseMode>(ctx.arg(0).asInt());
    gameMouseSetMode(mode);
}

void mf_set_fo1_hit_chance(OpcodeContext& ctx)
{
    combatSetFo1HitChance(ctx.arg(0).asInt() != 0);
}

void mf_set_flags(OpcodeContext& ctx)
{
    Object* object = ctx.arg(0).asObject();
    ObjectFlags flags = static_cast<ObjectFlags>(ctx.arg(1).asInt());

    object->flags = flags;
}

void mf_set_iface_tag_text(OpcodeContext& ctx)
{
    int boxTag = ctx.arg(0).asInt();

    if (boxTag > 4 && boxTag <= interfaceTagGetMax()) {
        interfaceTagSetText(boxTag, ctx.stringArg(1), ctx.arg(2).asInt());
    } else {
        ctx.printError("%s() - tag value must be in the range of 5 to %d.", ctx.name(), interfaceTagGetMax());
        ctx.setReturn(-1);
    }
}

void mf_set_reaction_thresholds(OpcodeContext& ctx)
{
    int neutralThreshold = ctx.arg(0).asInt();
    int goodThreshold = ctx.arg(1).asInt();

    reactionSetThresholds(neutralThreshold, goodThreshold);
}

void mf_set_outline(OpcodeContext& ctx)
{
    Object* object = ctx.arg(0).asObject();
    OutlineType outline = static_cast<OutlineType>(ctx.arg(1).asInt());
    object->outline = outline;
}

void mf_set_party_member_cc_msg_ids(OpcodeContext& ctx)
{
    int pid = ctx.arg(0).asInt();
    int startMsgId = ctx.arg(1).asInt();
    int endMsgId = ctx.arg(2).asInt();

    if (endMsgId < startMsgId) {
        ctx.printError("%s() - end msg id must be greater than or equal to start msg id.", ctx.name());
        ctx.setReturn(-1);
        return;
    }

    gameDialogSetPartyMemberCcMsgIds(ProtoId(pid), startMsgId, endMsgId);
}

void mf_set_window_flag(OpcodeContext& ctx)
{
    WindowFlags bitFlag = static_cast<WindowFlags>(ctx.arg(1).asInt());
    switch (bitFlag) {
    case WINDOW_DONT_MOVE_TOP:
    case WINDOW_MOVE_ON_TOP:
    case WINDOW_HIDDEN:
    case WINDOW_MODAL:
    case WINDOW_TRANSPARENT:
        break;
    default:
        return;
    }

    bool enabled = ctx.arg(2).asInt() != 0;
    if (ctx.arg(0).isString()) {
        const char* windowName = ctx.stringArg(0);
        if (!scriptWindowSetNamedFlag(windowName, bitFlag, enabled)) {
            ctx.printError("%s() - window '%s' is not found.", ctx.name(), windowName);
        }
        return;
    }

    int windowId = ctx.arg(0).asInt();
    if (windowId <= 0) {
        windowId = inventoryGetWindow();
    }

    if (windowId == -1 || windowGetWindow(windowId) == nullptr) {
        return;
    }

    scriptWindowSetFlag(windowId, bitFlag, enabled);
}

void mf_set_unique_id(OpcodeContext& ctx)
{
    Object* object = ctx.arg(0).asObject();
    if (ctx.numArgs() > 1 && ctx.arg(1).asInt() == -1) {
        // unassign unique_id only if it has one
        if (object->id > OBJECT_ID_UNIQUE_START) {
            object->id = scriptsNewObjectId();
            scriptsSyncObjectId(object);
        }
        ctx.setReturn(object->id);
        return;
    }

    ctx.setReturn(scriptsSetUniqueObjectId(object));
}

void mf_show_window(OpcodeContext& ctx)
{
    if (ctx.numArgs() == 0) {
        scriptWindowShow();
    } else if (ctx.numArgs() == 1) {
        const char* windowName = ctx.stringArg(0);
        if (!scriptWindowShowNamed(windowName)) {
            debugPrint("show_window: window '%s' is not found", windowName);
        }
    }
}

void mf_hide_window(OpcodeContext& ctx)
{
    if (ctx.numArgs() == 0) {
        scriptWindowHide();
    } else {
        const char* windowName = ctx.stringArg(0);
        if (!scriptWindowHideNamed(windowName)) {
            ctx.printError("%s() - window '%s' is not found.", ctx.name(), windowName);
        }
    }
}

void mf_win_fill_color(OpcodeContext& ctx)
{
    int window = scriptWindowGetWindow(ctx.program()->windowId);
    if (window == -1) {
        ctx.printError("%s() - no created or selected window.", ctx.name());
        ctx.setReturn(-1);
        return;
    }

    int windowWidth = windowGetWidth(window);
    int windowHeight = windowGetHeight(window);
    if (ctx.numArgs() == 0) {
        windowFill(window, 0, 0, windowWidth, windowHeight, COLOR_BLACK);
        windowRefresh(window);
        return;
    }

    if (ctx.numArgs() != 5) {
        ctx.printError("%s() - invalid number of arguments (%d), must be 0 or 5.", ctx.name(), ctx.numArgs());
        return;
    }

    int x = ctx.arg(0).asInt();
    int y = ctx.arg(1).asInt();
    int width = ctx.arg(2).asInt();
    int height = ctx.arg(3).asInt();
    Color color = static_cast<Color>(ctx.arg(4).asInt() & COLOR_LAST);
    bool truncated = clampWindowFillRect(windowWidth, windowHeight, x, y, width, height);
    if (width > 0 && height > 0) {
        windowFill(window, x, y, width, height, color);
        Rect rect = { x, y, x + width - 1, y + height - 1 };
        windowRefreshRect(window, &rect);
    }

    if (truncated) {
        ctx.printError("%s() - the fill area is truncated because it exceeds the current window.", ctx.name());
    }
}

void mf_tile_refresh_display(OpcodeContext& ctx)
{
    tileWindowRefresh();
}

void mf_unwield_slot(OpcodeContext& ctx)
{
    Object* critter = ctx.arg(0).asObject();
    int slot = ctx.arg(1).asInt();

    if (slot < static_cast<int>(InvenSlot::Armor) || slot > static_cast<int>(InvenSlot::LeftHand)) {
        ctx.printError("%s() - slot must be 0, 1, or 2.", ctx.name());
        ctx.setReturn(-1);
        return;
    }

    if (ProtoId(critter).objectType() != OBJ_TYPE_CRITTER) {
        ctx.printError("%s() - the object is not a critter.", ctx.name());
        ctx.setReturn(-1);
        return;
    }

    if (inventoryUnwieldSlot(critter, static_cast<InvenSlot>(slot)) == -1) {
        ctx.setReturn(-1);
    }
}

static const char* invalidSubtilePos = "%s() - invalid x/y coordinates for the sub-tile.";

static void mf_get_terrain_name(OpcodeContext& ctx)
{
    if (ctx.numArgs() == 0) {
        ctx.setReturn(wmGetCurrentTerrainName());
        return;
    }

    if (ctx.numArgs() == 1) {
        ctx.printError("%s() - invalid number of arguments (%d), must be 0 or 2.", ctx.name(), ctx.numArgs());
        ctx.setReturn(ctx.metaruleInfo()->errorReturn);
        return;
    }

    int x = ctx.arg(0).asInt();
    int y = ctx.arg(1).asInt();

    if (!wmTerrainNameIsValidSubtile(x, y)) {
        ctx.printError(invalidSubtilePos, ctx.name());
        ctx.setReturn("Error");
        return;
    }

    ctx.setReturn(wmGetTerrainName(x, y));
}

static void mf_set_terrain_name(OpcodeContext& ctx)
{
    int x = ctx.arg(0).asInt();
    int y = ctx.arg(1).asInt();

    if (!wmTerrainNameIsValidSubtile(x, y)) {
        ctx.printError(invalidSubtilePos, ctx.name());
        return;
    }

    wmSetTerrainName(x, y, ctx.stringArg(2));
}

static void mf_set_town_title(OpcodeContext& ctx)
{
    wmSetTownTitle(static_cast<City>(ctx.arg(0).asInt()), ctx.stringArg(1));
}

static void mf_remove_wm_town_names(OpcodeContext& ctx)
{
    wmRemoveTownNames(ctx.arg(0).asInt() != 0);
}

static void mf_rest_option_msgs(OpcodeContext& ctx)
{
    int baseMessageId = ctx.arg(0).asInt();

    if (!pipboyRestOptionMsgsSetBase(baseMessageId)) {
        ctx.printError("%s() - invalid base message id (%d).", ctx.name(), baseMessageId);
    }
}

static void mf_encounter_detection(OpcodeContext& ctx)
{
    wmSetEncounterDetection(ctx.arg(0).asInt() != 0);
}

static void mf_get_rest_on_map(OpcodeContext& ctx)
{
    int elevation = ctx.arg(1).asInt();
    if (elevation < 0 || elevation >= ELEVATION_COUNT) {
        ctx.printError("%s() - invalid map elevation.", ctx.name());
    }
    ctx.setReturn(wmGetRestOverride(ctx.arg(0).asInt(), elevation));
}

static void mf_set_rest_on_map(OpcodeContext& ctx)
{
    int map = ctx.arg(0).asInt();
    int elevation = ctx.arg(1).asInt();
    if (map < 0) {
        ctx.printError("%s() - invalid map number.", ctx.name());
        ctx.setReturn(-1);
    } else if (elevation < -1 || elevation >= ELEVATION_COUNT) {
        ctx.printError("%s() - invalid map elevation.", ctx.name());
        ctx.setReturn(-1);
    } else {
        wmSetRestOverride(map, elevation, ctx.arg(2).asInt() != 0);
    }
}

static void mf_set_rest_mode(OpcodeContext& ctx)
{
    wmSetRestMode(static_cast<RestModeFlag>(ctx.arg(0).asInt()));
}

static void mf_set_rest_heal_time(OpcodeContext& ctx)
{
    pipboySetRestHealTime(ctx.arg(0).asInt());
}

static void mf_set_rest_option(OpcodeContext& ctx)
{
    PipboyRestDuration restOption = static_cast<PipboyRestDuration>(ctx.arg(0).asInt());
    int value = ctx.arg(1).asInt();

    if (!pipboyRestOptionSet(restOption, value)) {
        ctx.printError("%s() - invalid rest option (%d) or wake hour (%d).", ctx.name(), restOption, value);
    }
}

static void mf_set_scr_name(OpcodeContext& ctx)
{
    int sid = scriptGetSid(ctx.program());
    if (sid == -1) {
        return;
    }

    sfallObjectNameSet(sid, ctx.numArgs() > 0 ? ctx.stringArg(0) : "");
}

void mf_tile_by_position(OpcodeContext& ctx)
{
    int x = ctx.arg(0).asInt();
    int y = ctx.arg(1).asInt();
    ctx.setReturn(tileFromScreenXY(x, y));
}

// compares strings case-insensitive with specifics for Fallout
// from sfall: https://github.com/sfall-team/sfall/blob/71ecec3d405bd5e945f157954618b169e60068fe/sfall/Modules/Scripting/Handlers/Utils.cpp#L34
static bool FalloutStringCompare(const char* str1, const char* str2, long codePage)
{
    while (true) {
        unsigned char c1 = *str1;
        unsigned char c2 = *str2;

        if (c1 == 0 && c2 == 0) return true; // end - strings are equal
        if (c1 == 0 || c2 == 0) return false; // strings are not equal
        str1++;
        str2++;
        if (c1 == c2) continue;

        if (codePage == 866) {
            // replace Russian 'x' with English (Fallout specific)
            if (c1 == 229) c1 -= 229 - 'x';
            if (c2 == 229) c2 -= 229 - 'x';
        }

        // 0 - 127 (standard ASCII)
        // upper to lower case
        if (c1 >= 'A' && c1 <= 'Z') c1 |= 32;
        if (c2 >= 'A' && c2 <= 'Z') c2 |= 32;
        if (c1 == c2) continue;
        if (c1 < 128 || c2 < 128) return false;

        // 128 - 255 (international/extended)
        switch (codePage) {
        case 866:
            if (c1 != 149 && c2 != 149) { // code used for the 'bullet' character in Fallout font (the Russian letter 'X' uses Latin letter)
                // upper to lower case
                if (c1 >= 128 && c1 <= 159) {
                    c1 |= 32;
                } else if (c1 >= 224 && c1 <= 239) {
                    c1 -= 48; // shift lower range
                } else if (c1 == 240) {
                    c1++;
                }
                if (c2 >= 128 && c2 <= 159) {
                    c2 |= 32;
                } else if (c2 >= 224 && c2 <= 239) {
                    c2 -= 48; // shift lower range
                } else if (c2 == 240) {
                    c2++;
                }
            }
            break;
        case 1251:
            // upper to lower case
            if (c1 >= 0xC0 && c1 <= 0xDF) c1 |= 32;
            if (c2 >= 0xC0 && c2 <= 0xDF) c2 |= 32;
            if (c1 == 0xA8) c1 += 16;
            if (c2 == 0xA8) c2 += 16;
            break;
        case 1250:
        case 1252:
            if (c1 != 0xD7 && c1 != 0xF7 && c2 != 0xD7 && c2 != 0xF7) {
                if (c1 >= 0xC0 && c1 <= 0xDE) c1 |= 32;
                if (c2 >= 0xC0 && c2 <= 0xDE) c2 |= 32;
            }
            break;
        }
        if (c1 != c2) return false; // strings are not equal
    }
}

void mf_signal_close_game(OpcodeContext&)
{
    mainMenuRequestExit();
    _game_user_wants_to_quit = GAME_QUIT_REQUEST_MAIN_MENU;
}

void mf_string_compare(OpcodeContext& ctx)
{
    // compare str1 to str3 case insensitively
    // if args == 3, use FalloutStringCompare
    const char* str1 = ctx.stringArg(0);
    const char* str2 = ctx.stringArg(1);
    int codePage = 0;
    if (ctx.numArgs() == 3) {
        codePage = ctx.arg(2).asInt();
    }
    bool result = false;
    if (ctx.numArgs() < 3) {
        // default case-insensitive comparison
        result = compat_stricmp(str1, str2) == 0;
    } else {
        // Fallout specific case-insensitive comparison
        result = FalloutStringCompare(str1, str2, codePage);
    }
    if (result) {
        ctx.setReturn(1); // strings are equal
    } else {
        ctx.setReturn(0); // strings are not equal
    }
}

void mf_string_find(OpcodeContext& ctx)
{
    const char* str = ctx.stringArg(0);
    const char* substr = ctx.stringArg(1);
    int startPos = 0;

    if (ctx.numArgs() == 3) {
        startPos = ctx.arg(2).asInt();
    }

    if (startPos < 0 || startPos >= strlen(str)) {
        debugPrint("string_find: invalid start position %d", startPos);
        ctx.setReturn(-1);
        return;
    }

    const char* found = strstr(str + startPos, substr);
    if (found) {
        ctx.setReturn(static_cast<int>(found - str));
    } else {
        ctx.setReturn(-1);
    }
}

void mf_string_to_case(OpcodeContext& ctx)
{
    auto buf = ctx.stringArg(0);
    std::string s(buf);
    auto caseType = ctx.arg(1).asInt();
    if (caseType == 1) {
        std::transform(s.begin(), s.end(), s.begin(), ::toupper);
    } else if (caseType == 0) {
        std::transform(s.begin(), s.end(), s.begin(), ::tolower);
    } else {
        debugPrint("string_to_case: invalid case type %d", caseType);
    }
    ctx.setReturn(s.c_str());
}

void mf_string_format(OpcodeContext& ctx)
{
    ProgramValue formatArgs[7];
    for (int index = 1; index < ctx.numArgs(); index++) {
        formatArgs[index - 1] = ctx.arg(index);
    }

    const char* format = ctx.stringArg(0);
    int args = ctx.numArgs();
    int fmtLen = static_cast<int>(strlen(format));
    if (fmtLen == 0) {
        ctx.setReturn("");
        return;
    }
    if (fmtLen > 1024) {
        debugPrint("%s(): format string exceeds maximum length of 1024 characters.", "string_format");
        ctx.setReturn("Error");
        return;
    }
    int newFmtLen = fmtLen;

    for (int i = 0; i < fmtLen; i++) {
        if (format[i] == '%') newFmtLen++;
    }

    auto newFmt = std::make_unique<char[]>(newFmtLen + 1);

    bool conversion = false;
    int j = 0;
    int valIdx = 0;

    char out[5120 + 1] = { 0 };
    int bufCount = sizeof(out) - 1;
    char* outBuf = out;

    int numArgs = args;

    for (int i = 0; i < fmtLen; i++) {
        char c = format[i];
        if (!conversion) {
            if (c == '%') conversion = true;
        } else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '%') {
            int partLen;
            if (c == '%') {
                newFmt[j] = '\0';
                strncpy(outBuf, newFmt.get(), std::min(j, bufCount - 1));
                partLen = j;
            } else {
                if (c == 'h' || c == 'l' || c == 'j' || c == 'z' || c == 't' || c == 'w' || c == 'L' || c == 'I') continue;
                if (++valIdx == numArgs) {
                    debugPrint("%s() - format string contains more conversions than passed arguments (%d): %s",
                        "string_format", numArgs - 1, format);
                }
                const auto& arg = formatArgs[std::min(valIdx - 1, numArgs - 2)];

                if (c == 'S' || c == 'Z') {
                    c = 's';
                }
                if ((c == 's' && !arg.isString()) || c == 'n') {
                    c = 'd';
                }
                newFmt[j++] = c;
                newFmt[j] = '\0';
                partLen = arg.isFloat()
                    ? snprintf(outBuf, bufCount, newFmt.get(), arg.floatValue)
                    : arg.isInt()    ? snprintf(outBuf, bufCount, newFmt.get(), arg.integerValue)
                    : arg.isString() ? snprintf(outBuf, bufCount, newFmt.get(), arg.asString(ctx.program()))
                                     : snprintf(outBuf, bufCount, newFmt.get(), "<UNSUPPORTED TYPE>");
            }
            outBuf += partLen;
            bufCount -= partLen;
            conversion = false;
            j = 0;
            if (bufCount <= 0) {
                break;
            }
            continue;
        }
        newFmt[j++] = c;
    }

    if (bufCount > 0) {
        newFmt[j] = '\0';
        if (strlen(newFmt.get()) < bufCount) {
            strcpy(outBuf, newFmt.get());
        } else {
            strncpy(outBuf, newFmt.get(), bufCount - 1);
            outBuf[bufCount - 1] = '\0';
        }
    }

    ctx.setReturn(out);
}

void mf_floor2(OpcodeContext& ctx)
{
    ctx.setReturn(static_cast<int>(floor(ctx.arg(0).asFloat())));
}

// message_box
void mf_message_box(OpcodeContext& ctx)
{
    static int dialogShowCount = 0;

    const char* string = ctx.stringArg(0);
    if (string == nullptr || string[0] == '\0') {
        ctx.setReturn(-1);
        return;
    }

    char* copy = internal_strdup(string);

    const char* body[4];
    int count = 0;

    char* pch = strchr(copy, '\n');
    while (pch != nullptr && count < 4) {
        *pch = '\0';
        body[count++] = pch + 1;
        pch = strchr(pch + 1, '\n');
    }

    DialogBoxOptions flags = DialogBoxOptions::Large | DialogBoxOptions::YesNoButtons;
    if (ctx.numArgs() > 1) {
        int flagParam = ctx.arg(1).asInt();
        if (flagParam != -1) {
            flags = static_cast<DialogBoxOptions>(flagParam);
        }
    }

    // note: most of the CE code uses colorTable indices, but this metarule expects palette values.
    // Default: amber/orange (145) = COLOR_AMBER
    ColorWithFlags color1 = COLOR_AMBER | DRAW_TEXT_FLAG_NONE, color2 = COLOR_AMBER | DRAW_TEXT_FLAG_NONE;
    if (ctx.numArgs() > 2) {
        color1 = static_cast<ColorWithFlags>(ctx.arg(2).asInt());
    }
    if (ctx.numArgs() > 3) {
        color2 = static_cast<ColorWithFlags>(ctx.arg(3).asInt());
    }

    dialogShowCount++;
    scriptsDisable();
    int rc = showDialogBox(copy, body, count, 192, 116, color1, nullptr, color2, flags);
    if (--dialogShowCount == 0) {
        scriptsEnable();
    }

    ctx.setReturn(rc);
    internal_free(copy);
}

void sfall_metarule(Program* program, int args)
{
    // TODO: make OpcodeContext handle the stack.  This will be easier once it is used for all opcodes.
    static ProgramValue values[METARULE_MAX_ARGS];

    for (int index = 0; index < args; index++) {
        values[index] = programStackPopValue(program);
    }

    ProgramValue metaruleName = programStackPopValue(program);
    if (!metaruleName.isString()) {
        programPrintError("op_sfall_func(name, ...) - name must be string.");
        programStackPushInteger(program, 0);
        return;
    }

    const char* metarule = programGetString(program, metaruleName.opcode, metaruleName.integerValue);

    const MetaruleInfo* metaruleInfo = nullptr;
    for (int index = 0; index < kMetarulesMax; index++) {
        if (strcmp(kMetarules[index].name, metarule) == 0) {
            metaruleInfo = &kMetarules[index];
            break;
        }
    }

    if (metaruleInfo == nullptr) {
        programPrintError("op_sfall_func(\"%s\", ...) - metarule function is unknown.", metarule);
        programStackPushInteger(program, 0);
        return;
    }

    OpcodeContext ctx(program, metaruleInfo, args, values);
    if (!ctx.validateArguments()) {
        ctx.setReturn(metaruleInfo->errorReturn);
        ctx.pushReturnValue();
        return;
    }

    metaruleInfo->handler(ctx);
    ctx.pushReturnValue();
}

} // namespace fallout
