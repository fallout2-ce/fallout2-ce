#include "combat.h"

#include <cmath>
#include <unordered_map>

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "actions.h"
#include "animation.h"
#include "animation_defs.h"
#include "art.h"
#include "color.h"
#include "combat_ai.h"
#include "content_config.h"
#include "critter.h"
#include "db.h"
#include "debug.h"
#include "display_monitor.h"
#include "draw.h"
#include "elevator.h"
#include "game.h"
#include "game_mouse.h"
#include "game_sound.h"
#include "input.h"
#include "interface.h"
#include "item.h"
#include "kb.h"
#include "loadsave.h"
#include "map.h"
#include "memory.h"
#include "message.h"
#include "object.h"
#include "party_member.h"
#include "perk.h"
#include "pipboy.h"
#include "platform_compat.h"
#include "proto.h"
#include "queue.h"
#include "random.h"
#include "scheduler.h"
#include "scripts.h"
#include "settings.h"
#include "sfall_callbacks.h"
#include "sfall_config.h"
#include "sfall_global_scripts.h"
#include "sfall_script_hooks.h"
#include "skill.h"
#include "stat.h"
#include "svga.h"
#include "test_agent.h"
#include "text_font.h"
#include "tile.h"
#include "trait.h"
#include "trait_defs.h"
#include "window_manager.h"

namespace fallout {

#define CALLED_SHOT_WINDOW_Y (20)
#define CALLED_SHOT_WINDOW_WIDTH (504)
#define CALLED_SHOT_WINDOW_HEIGHT (309)

enum DamageCalculationType : int {
    Vanilla = 0,
    Glovz = 1,
    GlovzWithDamageMultiplierTweak = 2,
    Yaam = 5,
};

typedef struct CombatAiInfo {
    Object* friendlyDead;
    Object* lastTarget;
    Object* lastItem;
    int lastMove;
} CombatAiInfo;

typedef struct UnarmedHitDescription {
    int requiredLevel;
    int requiredSkill;
    int requiredStats[PRIMARY_STAT_COUNT];
    int minDamage;
    int maxDamage;
    int bonusDamage;
    int bonusCriticalChance;
    int actionPointCost;
    bool isPenetrate;
    bool isSecondary;
} UnarmedHitDescription;

typedef struct DamageCalculationContext {
    Attack* attack;
    int* damagePtr;
    int ammoQuantity;
    int damageResistance;
    int damageThreshold;
    int damageBonus;
    int baseDamageMult;
    int difficultyDamagePercent;
} DamageCalculationContext;

static bool _combat_safety_invalidate_weapon_func(Object* attacker, Object* weapon, HitMode hitMode, Object* defender, int* safeDistancePtr, Object* attackerFriend);
static void _combatInitAIInfoList();
static int aiInfoCopy(int srcIndex, int destIndex);
static int _combatAIInfoSetLastMove(Object* object, int move);
static void _combat_begin(Object* attacker);
static void _combat_begin_extra(Object* attacker);
static void _combat_update_critters_in_los(bool enableOutline);
static void _combat_over();
static void combatResetHitChanceMods();
static void combatClearAttackHistory();
static bool _combat_add_noncoms();
static int _compare_faster(const void* critter1Ptr, const void* critter2Ptr);
static void _combat_sequence_init(Object* attacker, Object* defender);
static void _combat_sequence();
static void combatAttemptEnd();
static int _combat_input();
static void _combat_set_move(Object* object);
static int combatTurnHooked(Object* obj, bool reloadedDuringCombat);
static void queueGorisCombatBeginEndAnimation(Object* critter, CritterFrameId baseFrameId);
static void waitForGorisAnimation(Object* critter);
static int _combat_turn(Object* obj, bool reloadedDuringCombat);
static bool _combat_should_end();
static bool _check_ranged_miss(Attack* attack);
static int _shoot_along_path(Attack* attack, int endTile, int rounds, AnimationType anim);
static Roll _compute_spray(Attack* attack, int accuracy, int* roundsHitMainTargetPtr, int* roundsFiredPtr, AnimationType anim);
static int attackComputeEnhancedKnockout(Attack* attack);
static int attackCompute(Attack* attack);
static int attackComputeCriticalHit(Attack* a1);
static Dam _attackFindInvalidFlags(Object* critter, Object* item);
static int attackComputeCriticalFailure(Attack* attack);
static void _do_random_cripple(Dam* flagsPtr);
static int attackDetermineToHit(Object* attacker, int tile, Object* defender, HitLocation hitLocation, HitMode hitMode, bool useDistance);
static void attackComputeDamage(Attack* attack, int numRounds, int baseDamageMult);
static void _check_for_death(Object* object, int damage, Dam* flags);
static void _set_new_results(Object* critter, Dam flags);
static void _damage_object(Object* a1, int damage, bool animated, int a4, Object* a5);
static void combatCopyDamageAmountDescription(char* dest, size_t size, Object* critter_obj, int damage);
static void combatAppendText(char* dest, size_t size, const char* text);
static void combatAddDamageFlagsDescription(char* dest, size_t size, Dam flags, Object* critter);
static void _combat_standup(Object* a1);
static void _print_tohit(unsigned char* dest, int dest_pitch, int a3);
static char* hitLocationGetName(Object* critter, HitLocation hitLocation);
static void _draw_loc_off(int a1, int a2);
static void _draw_loc_on_(int a1, int a2);
static void _draw_loc_(int eventCode, Color color);
static int calledShotSelectHitLocation(Object* critter, HitLocation* hitLocation, HitMode hitMode);

static void criticalsInit();
static void criticalsReset();
static void criticalsExit();
static void burstModInit();
static int burstModComputeRounds(int totalRounds, int* centerRoundsPtr, int* leftRoundsPtr, int* rightRoundsPtr);
static void unarmedInit();
static void unarmedInitVanilla();
static void unarmedInitCustom();
static HitMode unarmedGetHitModeInRange(HitMode firstHitMode, HitMode lastHitMode, bool isSecondary);
static void damageModInit();
static void damageModCalculateGlovz(DamageCalculationContext* context);
static int damageModGlovzDivRound(int dividend, int divisor);
static void damageModCalculateYaam(DamageCalculationContext* context);

// 0x500B50 a_1
static char _a_1[] = ".";

// 0x51093C combat_turn_running
static int _combat_turn_running = 0;

// 0x510940 combatNumTurns
int _combatNumTurns = 0;

static int combatTurnHookResult = 0;

// 0x510944 combat_state
CombatState gCombatState = COMBAT_STATE_PLAYER_TURN;

// 0x510948 aiInfoList
static CombatAiInfo* _aiInfoList = nullptr;

// 0x51094C gcsd
static CombatStartData* _gcsd = nullptr;

// 0x510950 combat_call_display
static bool _combat_call_display = false;

// Accuracy modifiers for hit locations.
//
// 0x510954 hit_location_penalty
static int hit_location_penalty_default[HIT_LOCATION_COUNT] = {
    -40,
    -30,
    -30,
    0,
    -20,
    -20,
    -60,
    -30,
    0,
};

static int hit_location_penalty[HIT_LOCATION_COUNT];

static bool fo1HitChance = false;

// Critical hit tables for every kill type.
//
// 0x510978 crit_succ_eff
static CriticalHitDescription gCriticalHitTables[KILL_TYPE_OVERRIDE_COUNT][HIT_LOCATION_COUNT][CRITICAL_EFFECT_COUNT] = {
    // KILL_TYPE_MAN
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5002, 5003 },
            { 5, DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 5002, 5003 },
            { 5, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 5004, 5003 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_LUCK, 0, DAM_BLIND, 5005, 5006 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5007, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5008, 5000 },
            { 3, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5009, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, -3, DAM_CRIP_ARM_LEFT, 5010, 5011 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5012, 5000 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5012, 5000 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5013, 5000 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5008, 5000 },
            { 3, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5009, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, -3, DAM_CRIP_ARM_RIGHT, 5014, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5015, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5015, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5013, 5000 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5017, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5019, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5019, 5000 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5020, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5021, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5023, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 5023, 5024 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_CRIP_LEG_RIGHT, 5023, 5024 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5025, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5025, 5026 },
            { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5026, 5000 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5023, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 5023, 5024 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_CRIP_LEG_LEFT, 5023, 5024 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5025, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5025, 5026 },
            { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5026, 5000 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_LUCK, 4, DAM_BLIND, 5027, 5028 },
            { 4, DAM_BYPASS, STAT_LUCK, 3, DAM_BLIND, 5029, 5028 },
            { 6, DAM_BYPASS, STAT_LUCK, 2, DAM_BLIND, 5029, 5028 },
            { 6, DAM_BLIND | DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5030, 5000 },
            { 8, DAM_KNOCKED_OUT | DAM_BLIND | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5031, 5000 },
            { 8, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5032, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5033, 5000 },
            { 3, DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_DOWN, 5034, 5035 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 5035, 5036 },
            { 3, DAM_KNOCKED_OUT, STAT_INVALID, 0, DAM_NONE, 5036, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5035, 5036 },
            { 4, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5037, 5000 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5017, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5018, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5019, 5000 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5020, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5021, 5000 },
        },
    },
    // KILL_TYPE_WOMAN
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5101, 5100 },
            { 4, DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5102, 5103 },
            { 6, DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 5102, 5103 },
            { 6, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 5104, 5103 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_LUCK, 0, DAM_BLIND, 5105, 5106 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5107, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5108, 5100 },
            { 3, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5109, 5100 },
            { 4, DAM_NONE, STAT_ENDURANCE, -2, DAM_CRIP_ARM_LEFT, 5110, 5111 },
            { 4, DAM_NONE, STAT_ENDURANCE, -4, DAM_CRIP_ARM_LEFT, 5110, 5111 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5112, 5100 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5113, 5100 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5108, 5100 },
            { 3, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5109, 5100 },
            { 4, DAM_NONE, STAT_ENDURANCE, -2, DAM_CRIP_ARM_RIGHT, 5114, 5100 },
            { 4, DAM_NONE, STAT_ENDURANCE, -4, DAM_CRIP_ARM_RIGHT, 5114, 5100 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5115, 5100 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5113, 5100 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5116, 5100 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5117, 5100 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5119, 5100 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5119, 5100 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5120, 5100 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5121, 5100 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5123, 5100 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 5123, 5124 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_CRIP_LEG_RIGHT, 5123, 5124 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5125, 5100 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5125, 5126 },
            { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5126, 5100 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5123, 5100 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 5123, 5124 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_CRIP_LEG_LEFT, 5123, 5124 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5125, 5100 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5125, 5126 },
            { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5126, 5100 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_LUCK, 4, DAM_BLIND, 5127, 5128 },
            { 4, DAM_BYPASS, STAT_LUCK, 3, DAM_BLIND, 5129, 5128 },
            { 6, DAM_BYPASS, STAT_LUCK, 2, DAM_BLIND, 5129, 5128 },
            { 6, DAM_BLIND | DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5130, 5100 },
            { 8, DAM_KNOCKED_OUT | DAM_BLIND | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5131, 5100 },
            { 8, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5132, 5100 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5133, 5100 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_KNOCKED_DOWN, 5133, 5134 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5134, 5135 },
            { 3, DAM_KNOCKED_OUT, STAT_INVALID, 0, DAM_NONE, 5135, 5100 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5134, 5135 },
            { 4, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5135, 5100 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5116, 5100 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5117, 5100 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5119, 5100 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5119, 5100 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5120, 5100 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5121, 5100 },
        },
    },
    // KILL_TYPE_CHILD
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5200, 5201 },
            { 4, DAM_BYPASS, STAT_ENDURANCE, -2, DAM_KNOCKED_OUT, 5202, 5203 },
            { 4, DAM_BYPASS, STAT_ENDURANCE, -2, DAM_KNOCKED_OUT, 5202, 5203 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5203, 5000 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5203, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5204, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5205, 5000 },
            { 4, DAM_LOSE_TURN, STAT_ENDURANCE, 0, DAM_CRIP_ARM_LEFT, 5206, 5207 },
            { 4, DAM_LOSE_TURN, STAT_ENDURANCE, -2, DAM_CRIP_ARM_LEFT, 5206, 5207 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5208, 5000 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5208, 5000 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5208, 5000 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5209, 5000 },
            { 4, DAM_LOSE_TURN, STAT_ENDURANCE, 0, DAM_CRIP_ARM_RIGHT, 5206, 5207 },
            { 4, DAM_LOSE_TURN, STAT_ENDURANCE, -2, DAM_CRIP_ARM_RIGHT, 5206, 5207 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5208, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5208, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5208, 5000 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5210, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5211, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5212, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5212, 5000 },
            { 4, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5213, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5214, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5215, 5000 },
            { 3, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_CRIP_ARM_RIGHT | DAM_BLIND | DAM_ON_FIRE | DAM_EXPLODE, 5000, 0 },
            { 3, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_CRIP_ARM_RIGHT | DAM_BLIND | DAM_ON_FIRE | DAM_EXPLODE, 5000, 0 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5217, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5217, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5217, 5000 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5215, 5000 },
            { 3, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_CRIP_ARM_RIGHT | DAM_BLIND | DAM_ON_FIRE | DAM_EXPLODE, 5000, 0 },
            { 3, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_CRIP_ARM_RIGHT | DAM_BLIND | DAM_ON_FIRE | DAM_EXPLODE, 5000, 0 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5217, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5217, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5217, 5000 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_LUCK, 5, DAM_BLIND, 5218, 5219 },
            { 4, DAM_BYPASS, STAT_LUCK, 2, DAM_BLIND, 5220, 5221 },
            { 6, DAM_BYPASS, STAT_LUCK, -1, DAM_BLIND, 5220, 5221 },
            { 6, DAM_BLIND | DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5222, 5000 },
            { 8, DAM_KNOCKED_OUT | DAM_BLIND | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5223, 5000 },
            { 8, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5224, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5225, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5225, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5226, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5226, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5226, 5000 },
            { 4, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5226, 5000 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5210, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5211, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5211, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5212, 5000 },
            { 4, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5213, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5214, 5000 },
        },
    },
    // KILL_TYPE_SUPER_MUTANT
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5300, 5000 },
            { 4, DAM_BYPASS, STAT_ENDURANCE, -1, DAM_KNOCKED_DOWN, 5301, 5302 },
            { 5, DAM_BYPASS, STAT_ENDURANCE, -4, DAM_KNOCKED_DOWN, 5301, 5302 },
            { 5, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 5302, 5303 },
            { 6, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5302, 5303 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5304, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5300, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, 0, DAM_LOSE_TURN, 5300, 5306 },
            { 4, DAM_BYPASS | DAM_LOSE_TURN, STAT_ENDURANCE, -1, DAM_CRIP_ARM_LEFT, 5307, 5308 },
            { 4, DAM_BYPASS | DAM_LOSE_TURN, STAT_ENDURANCE, -3, DAM_CRIP_ARM_LEFT, 5307, 5308 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5308, 5000 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5308, 5000 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5300, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, 0, DAM_LOSE_TURN, 5300, 5006 },
            { 4, DAM_BYPASS | DAM_LOSE_TURN, STAT_ENDURANCE, -1, DAM_CRIP_ARM_RIGHT, 5307, 5309 },
            { 4, DAM_BYPASS | DAM_LOSE_TURN, STAT_ENDURANCE, -3, DAM_CRIP_ARM_RIGHT, 5307, 5309 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5309, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5309, 5000 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5300, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5301, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5302, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5302, 5000 },
            { 4, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5310, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5311, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5300, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, 0, DAM_KNOCKED_DOWN, 5300, 5312 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_CRIP_LEG_RIGHT, 5312, 5313 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 5313, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5314, 5000 },
            { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5315, 5000 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5300, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, 0, DAM_KNOCKED_DOWN, 5300, 5312 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_CRIP_LEG_LEFT, 5312, 5313 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 5313, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5314, 5000 },
            { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5315, 5000 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5300, 5000 },
            { 4, DAM_BYPASS, STAT_LUCK, 5, DAM_BLIND, 5316, 5317 },
            { 6, DAM_BYPASS, STAT_LUCK, 3, DAM_BLIND, 5316, 5317 },
            { 6, DAM_BYPASS | DAM_LOSE_TURN, STAT_LUCK, 0, DAM_BLIND, 5318, 5319 },
            { 8, DAM_KNOCKED_OUT | DAM_BLIND | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5320, 5000 },
            { 8, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5321, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5300, 5000 },
            { 3, DAM_NONE, STAT_LUCK, 0, DAM_BYPASS, 5300, 5017 },
            { 3, DAM_BYPASS, STAT_ENDURANCE, -2, DAM_KNOCKED_DOWN, 5301, 5302 },
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5312, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5302, 5303 },
            { 4, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5303, 5000 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5300, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5301, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5302, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5302, 5000 },
            { 4, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5310, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5311, 5000 },
        },
    },
    // KILL_TYPE_GHOUL
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5400, 5003 },
            { 5, DAM_BYPASS, STAT_ENDURANCE, -1, DAM_KNOCKED_OUT, 5400, 5003 },
            { 5, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, -2, DAM_KNOCKED_OUT, 5004, 5005 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_STRENGTH, 0, DAM_NONE, 5005, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5401, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, 0, DAM_DROP | DAM_LOSE_TURN, 5001, 5402 },
            { 4, DAM_DROP | DAM_LOSE_TURN, STAT_ENDURANCE, 0, DAM_CRIP_ARM_LEFT, 5402, 5012 },
            { 4, DAM_BYPASS | DAM_DROP | DAM_LOSE_TURN, STAT_ENDURANCE, 0, DAM_CRIP_ARM_LEFT, 5403, 5404 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS | DAM_DROP, STAT_INVALID, 0, DAM_NONE, 5404, 5000 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS | DAM_DROP, STAT_INVALID, 0, DAM_NONE, 5404, 5000 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, 0, DAM_DROP | DAM_LOSE_TURN, 5001, 5402 },
            { 4, DAM_DROP | DAM_LOSE_TURN, STAT_ENDURANCE, 0, DAM_CRIP_ARM_RIGHT, 5402, 5015 },
            { 4, DAM_BYPASS | DAM_DROP | DAM_LOSE_TURN, STAT_ENDURANCE, 0, DAM_CRIP_ARM_RIGHT, 5403, 5404 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS | DAM_DROP, STAT_INVALID, 0, DAM_NONE, 5404, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS | DAM_DROP, STAT_INVALID, 0, DAM_NONE, 5404, 5000 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5017, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5018, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5004, 5000 },
            { 4, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5003, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5007, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, 0, DAM_KNOCKED_DOWN, 5001, 5023 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 5023, 5024 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 5024, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5024, 5026 },
            { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5026, 5000 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, 0, DAM_KNOCKED_DOWN, 5001, 5023 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 5023, 5024 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 5024, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5024, 5026 },
            { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5026, 5000 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_LUCK, 3, DAM_BLIND, 5001, 5405 },
            { 4, DAM_BYPASS, STAT_LUCK, 0, DAM_BLIND, 5406, 5407 },
            { 6, DAM_BYPASS, STAT_LUCK, -3, DAM_BLIND, 5406, 5407 },
            { 6, DAM_BLIND | DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5030, 5000 },
            { 8, DAM_KNOCKED_OUT | DAM_BLIND | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5031, 5000 },
            { 8, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5408, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_LUCK, 0, DAM_BYPASS, 5001, 5033 },
            { 3, DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_DOWN, 5033, 5035 },
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5004, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5035, 5036 },
            { 4, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5036, 5000 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5017, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5018, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5004, 5000 },
            { 4, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5003, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5007, 5000 },
        },
    },
    // KILL_TYPE_BRAHMIN
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 5, DAM_NONE, STAT_ENDURANCE, 2, DAM_KNOCKED_DOWN, 5016, 5500 },
            { 5, DAM_NONE, STAT_ENDURANCE, STAT_INVALID, DAM_KNOCKED_DOWN, 5016, 5500 },
            { 6, DAM_KNOCKED_OUT, STAT_STRENGTH, 0, DAM_NONE, 5501, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5502, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 5016, 5503 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 5016, 5503 },
            { 4, DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 5503, 5000 },
            { 4, DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 5503, 5000 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 5016, 5503 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 5016, 5503 },
            { 4, DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 5503, 5000 },
            { 4, DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 5503, 5000 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5504, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5504, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5504, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5505, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5505, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5506, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 5016, 5503 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 5016, 5503 },
            { 4, DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 5503, 5000 },
            { 4, DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 5503, 5000 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 5016, 5503 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 5016, 5503 },
            { 4, DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 5503, 5000 },
            { 4, DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 5503, 5000 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_BYPASS, STAT_LUCK, 0, DAM_BLIND, 5029, 5507 },
            { 6, DAM_BYPASS, STAT_LUCK, -3, DAM_BLIND, 5029, 5507 },
            { 6, DAM_BLIND | DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5508, 5000 },
            { 8, DAM_KNOCKED_OUT | DAM_BLIND | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5509, 5000 },
            { 8, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5510, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5511, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5511, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5512, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5512, 5000 },
            { 6, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5513, 5000 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5504, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5504, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5504, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5505, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5505, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5506, 5000 },
        },
    },
    // KILL_TYPE_RADSCORPION
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, 3, DAM_KNOCKED_DOWN, 5001, 5600 },
            { 5, DAM_NONE, STAT_ENDURANCE, 0, DAM_KNOCKED_DOWN, 5001, 5600 },
            { 5, DAM_NONE, STAT_ENDURANCE, -3, DAM_KNOCKED_DOWN, 5001, 5600 },
            { 6, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5600, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5601, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_ARM_LEFT, 5016, 5602 },
            { 4, DAM_CRIP_ARM_LEFT, STAT_INVALID, 0, DAM_NONE, 5602, 5000 },
            { 4, DAM_CRIP_ARM_LEFT, STAT_INVALID, 0, DAM_NONE, 5602, 5000 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, 2, DAM_CRIP_ARM_RIGHT, 5016, 5603 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_ARM_RIGHT, 5016, 5603 },
            { 4, DAM_CRIP_ARM_RIGHT, STAT_INVALID, 0, DAM_NONE, 5603, 5000 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5604, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5605, 5000 },
            { 4, DAM_BYPASS, STAT_AGILITY, 0, DAM_KNOCKED_DOWN, 5605, 5606 },
            { 4, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5607, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, 2, DAM_NONE, 5001, 5600 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 5600, 5608 },
            { 4, DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5609, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5608, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5608, 5000 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, 2, DAM_NONE, 5001, 5600 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 5600, 5008 },
            { 4, DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5609, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5608, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5608, 5000 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_AGILITY, 3, DAM_BLIND, 5001, 5610 },
            { 6, DAM_NONE, STAT_AGILITY, 0, DAM_BLIND, 5016, 5610 },
            { 6, DAM_NONE, STAT_AGILITY, -3, DAM_BLIND, 5016, 5610 },
            { 8, DAM_NONE, STAT_AGILITY, -3, DAM_BLIND, 5611, 5612 },
            { 8, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5613, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5614, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5614, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5614, 5000 },
            { 4, DAM_KNOCKED_OUT, STAT_INVALID, 0, DAM_NONE, 5615, 5000 },
            { 4, DAM_KNOCKED_OUT, STAT_INVALID, 0, DAM_NONE, 5615, 5000 },
            { 4, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5616, 5000 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5604, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5605, 5000 },
            { 4, DAM_BYPASS, STAT_AGILITY, 0, DAM_KNOCKED_DOWN, 5605, 5606 },
            { 4, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5607, 5000 },
        },
    },
    // KILL_TYPE_RAT
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5700, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5700, 5000 },
            { 4, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5701, 5000 },
            { 4, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5701, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5701, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5701, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_CRIP_ARM_LEFT, STAT_INVALID, 0, DAM_NONE, 5703, 5000 },
            { 3, DAM_CRIP_ARM_LEFT, STAT_INVALID, 0, DAM_NONE, 5703, 5000 },
            { 3, DAM_CRIP_ARM_LEFT, STAT_INVALID, 0, DAM_NONE, 5703, 5000 },
            { 4, DAM_CRIP_ARM_LEFT, STAT_INVALID, 0, DAM_NONE, 5703, 5000 },
            { 4, DAM_CRIP_ARM_LEFT, STAT_INVALID, 0, DAM_NONE, 5703, 5000 },
            { 4, DAM_CRIP_ARM_LEFT, STAT_INVALID, 0, DAM_NONE, 5703, 5000 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_CRIP_ARM_RIGHT, STAT_INVALID, 0, DAM_NONE, 5705, 5000 },
            { 3, DAM_CRIP_ARM_RIGHT, STAT_INVALID, 0, DAM_NONE, 5705, 5000 },
            { 3, DAM_CRIP_ARM_RIGHT, STAT_INVALID, 0, DAM_NONE, 5705, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT, STAT_INVALID, 0, DAM_NONE, 5705, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT, STAT_INVALID, 0, DAM_NONE, 5705, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT, STAT_INVALID, 0, DAM_NONE, 5705, 5000 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5706, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5707, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5707, 5000 },
            { 4, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5707, 5000 },
            { 4, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5707, 5000 },
            { 4, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5708, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 5709, 5000 },
            { 3, DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 5709, 5000 },
            { 3, DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 5709, 5000 },
            { 4, DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 5709, 5000 },
            { 4, DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 5709, 5000 },
            { 4, DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 5709, 5000 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 5710, 5000 },
            { 3, DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 5710, 5000 },
            { 3, DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 5710, 5000 },
            { 4, DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 5710, 5000 },
            { 4, DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 5710, 5000 },
            { 4, DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 5710, 5000 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5711, 5000 },
            { 4, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5712, 5000 },
            { 4, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5712, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5712, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5712, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5712, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5711, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5711, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5712, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5712, 5000 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5706, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5707, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5707, 5000 },
            { 4, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5707, 5000 },
            { 4, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5707, 5000 },
            { 4, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5708, 5000 },
        },
    },
    // KILL_TYPE_FLOATER
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_AGILITY, 0, DAM_KNOCKED_DOWN, 5001, 5800 },
            { 5, DAM_NONE, STAT_AGILITY, -3, DAM_KNOCKED_DOWN, 5016, 5800 },
            { 5, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 5800, 5801 },
            { 6, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 5800, 5801 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5802, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_LOSE_TURN, 5001, 5803 },
            { 4, DAM_NONE, STAT_ENDURANCE, -2, DAM_LOSE_TURN, 5001, 5803 },
            { 3, DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5804, 5000 },
            { 4, DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5804, 5000 },
            { 4, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5805, 5000 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_LOSE_TURN, 5001, 5803 },
            { 4, DAM_NONE, STAT_ENDURANCE, -2, DAM_LOSE_TURN, 5001, 5803 },
            { 3, DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5804, 5000 },
            { 4, DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5804, 5000 },
            { 4, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5805, 5000 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, 0, DAM_KNOCKED_DOWN, 5001, 5800 },
            { 3, DAM_NONE, STAT_AGILITY, -2, DAM_KNOCKED_DOWN, 5001, 5800 },
            { 4, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5800, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5804, 5000 },
            { 4, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5805, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, 1, DAM_KNOCKED_DOWN, 5001, 5800 },
            { 4, DAM_NONE, STAT_AGILITY, -1, DAM_KNOCKED_DOWN, 5001, 5800 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -1, DAM_CRIP_LEG_LEFT | DAM_CRIP_LEG_RIGHT, 5800, 5806 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, -3, DAM_CRIP_LEG_LEFT | DAM_CRIP_LEG_RIGHT, 5804, 5806 },
            { 6, DAM_DEAD | DAM_ON_FIRE, STAT_INVALID, 0, DAM_NONE, 5807, 5000 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5803, 5000 },
            { 4, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5803, 5000 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_CRIP_ARM_RIGHT | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5808, 5000 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_CRIP_ARM_RIGHT | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5808, 5000 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5809, 5000 },
            { 5, DAM_NONE, STAT_ENDURANCE, 0, DAM_BLIND, 5016, 5810 },
            { 5, DAM_BYPASS, STAT_ENDURANCE, -3, DAM_BLIND, 5809, 5810 },
            { 6, DAM_BLIND | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5810, 5000 },
            { 6, DAM_KNOCKED_DOWN | DAM_BLIND | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5801, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_KNOCKED_DOWN, 5001, 5800 },
            { 3, DAM_NONE, STAT_ENDURANCE, -3, DAM_KNOCKED_DOWN, 5001, 5800 },
            { 3, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5800, 5000 },
            { 3, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5800, 5000 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, 0, DAM_KNOCKED_DOWN, 5001, 5800 },
            { 3, DAM_NONE, STAT_AGILITY, -2, DAM_KNOCKED_DOWN, 5001, 5800 },
            { 4, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5800, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5804, 5000 },
            { 4, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5805, 5000 },
        },
    },
    // KILL_TYPE_CENTAUR
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_KNOCKED_DOWN | DAM_LOSE_TURN, 5016, 5900 },
            { 5, DAM_NONE, STAT_ENDURANCE, -3, DAM_KNOCKED_DOWN | DAM_LOSE_TURN, 5016, 5900 },
            { 5, DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_DOWN | DAM_LOSE_TURN, 5901, 5900 },
            { 6, DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_DOWN | DAM_LOSE_TURN, 5901, 5900 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5902, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_LOSE_TURN, 5016, 5903 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_ARM_LEFT, 5016, 5904 },
            { 4, DAM_CRIP_ARM_LEFT, STAT_INVALID, 0, DAM_NONE, 5904, 5000 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5905, 5000 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_LOSE_TURN, 5016, 5903 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_ARM_RIGHT, 5016, 5904 },
            { 4, DAM_CRIP_ARM_RIGHT, STAT_INVALID, 0, DAM_NONE, 5904, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5905, 5000 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5901, 5000 },
            { 4, DAM_BYPASS, STAT_ENDURANCE, 2, DAM_NONE, 5901, 5900 },
            { 5, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5900, 5000 },
            { 5, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5902, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5900, 5000 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 5900, 5906 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 5906, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 5906, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5907, 5000 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 5900, 5000 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 5900, 5906 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 5906, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 5906, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5907, 5000 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, 1, DAM_BLIND, 5001, 5908 },
            { 6, DAM_BYPASS, STAT_ENDURANCE, -1, DAM_BLIND, 5901, 5908 },
            { 6, DAM_BLIND | DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5909, 5000 },
            { 8, DAM_KNOCKED_OUT | DAM_BLIND | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5910, 5000 },
            { 8, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5911, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 2, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5912, 5000 },
            { 2, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5912, 5000 },
            { 2, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5912, 5000 },
            { 2, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5912, 5000 },
            { 2, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5912, 5000 },
            { 2, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5912, 5000 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5901, 5000 },
            { 4, DAM_BYPASS, STAT_ENDURANCE, 2, DAM_NONE, 5901, 5900 },
            { 5, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5900, 5000 },
            { 5, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 5902, 5000 },
        },
    },
    // KILL_TYPE_ROBOT
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6000, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6000, 5000 },
            { 5, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6000, 5000 },
            { 5, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 6001, 5000 },
            { 6, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6002, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6003, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6000, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6000, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_ARM_LEFT, 6000, 6004 },
            { 3, DAM_NONE, STAT_ENDURANCE, -3, DAM_CRIP_ARM_LEFT, 6000, 6004 },
            { 4, DAM_CRIP_ARM_LEFT, STAT_INVALID, 0, DAM_NONE, 6004, 5000 },
            { 4, DAM_CRIP_ARM_LEFT, STAT_ENDURANCE, 0, DAM_CRIP_ARM_RIGHT, 6004, 6005 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6000, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6000, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_ARM_RIGHT, 6000, 6004 },
            { 3, DAM_NONE, STAT_ENDURANCE, -3, DAM_CRIP_ARM_RIGHT, 6000, 6004 },
            { 4, DAM_CRIP_ARM_RIGHT, STAT_INVALID, 0, DAM_NONE, 6004, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT, STAT_ENDURANCE, 0, DAM_CRIP_ARM_LEFT, 6004, 6005 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6000, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6006, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6007, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6008, 5000 },
            { 6, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6009, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6010, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6000, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6007, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 6000, 6004 },
            { 4, DAM_NONE, STAT_ENDURANCE, -4, DAM_CRIP_LEG_RIGHT, 6007, 6004 },
            { 4, DAM_CRIP_LEG_RIGHT, STAT_ENDURANCE, 0, DAM_KNOCKED_DOWN, 6004, 6011 },
            { 4, DAM_CRIP_LEG_RIGHT, STAT_ENDURANCE, -3, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT, 6004, 6012 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6000, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6007, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 6000, 6004 },
            { 4, DAM_NONE, STAT_ENDURANCE, -4, DAM_CRIP_LEG_LEFT, 6007, 6004 },
            { 4, DAM_CRIP_LEG_LEFT, STAT_ENDURANCE, 0, DAM_KNOCKED_DOWN, 6004, 6011 },
            { 4, DAM_CRIP_LEG_LEFT, STAT_ENDURANCE, -3, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT, 6004, 6012 },
        },
        // HIT_LOCATION_EYES
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6000, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_BLIND, 6000, 6013 },
            { 3, DAM_NONE, STAT_ENDURANCE, -2, DAM_BLIND, 6000, 6013 },
            { 3, DAM_NONE, STAT_ENDURANCE, -4, DAM_BLIND, 6000, 6013 },
            { 3, DAM_NONE, STAT_ENDURANCE, -6, DAM_BLIND, 6000, 6013 },
            { 3, DAM_BLIND, STAT_INVALID, 0, DAM_NONE, 6013, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6000, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6000, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, -1, DAM_KNOCKED_DOWN | DAM_LOSE_TURN, 6000, 6002 },
            { 3, DAM_NONE, STAT_ENDURANCE, -4, DAM_KNOCKED_DOWN | DAM_LOSE_TURN, 6000, 6002 },
            { 3, DAM_KNOCKED_DOWN | DAM_LOSE_TURN, STAT_ENDURANCE, 0, DAM_NONE, 6002, 6003 },
            { 3, DAM_KNOCKED_DOWN | DAM_LOSE_TURN, STAT_ENDURANCE, -4, DAM_NONE, 6002, 6003 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6000, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6006, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6007, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6008, 5000 },
            { 6, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6009, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6010, 5000 },
        },
    },
    // KILL_TYPE_DOG
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_KNOCKED_DOWN, 5016, 6100 },
            { 4, DAM_NONE, STAT_ENDURANCE, -3, DAM_KNOCKED_DOWN, 5016, 6100 },
            { 4, DAM_NONE, STAT_ENDURANCE, -6, DAM_CRIP_ARM_LEFT | DAM_CRIP_ARM_RIGHT, 5016, 6101 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 6100, 6102 },
            { 4, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6103, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, -1, DAM_CRIP_LEG_LEFT, 5001, 6104 },
            { 3, DAM_NONE, STAT_ENDURANCE, -3, DAM_CRIP_LEG_LEFT, 5001, 6104 },
            { 3, DAM_NONE, STAT_ENDURANCE, -5, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT, 5001, 6105 },
            { 3, DAM_CRIP_LEG_LEFT, STAT_AGILITY, -1, DAM_KNOCKED_DOWN, 6104, 6105 },
            { 3, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 6105, 5000 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, -1, DAM_CRIP_LEG_RIGHT, 5001, 6104 },
            { 3, DAM_NONE, STAT_ENDURANCE, -3, DAM_CRIP_LEG_RIGHT, 5001, 6104 },
            { 3, DAM_NONE, STAT_ENDURANCE, -5, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT, 5001, 6105 },
            { 3, DAM_CRIP_LEG_RIGHT, STAT_AGILITY, -1, DAM_KNOCKED_DOWN, 6104, 6105 },
            { 3, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 6105, 5000 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, -1, DAM_KNOCKED_DOWN, 5001, 6100 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 4, DAM_NONE, STAT_AGILITY, -3, DAM_KNOCKED_DOWN, 5016, 6100 },
            { 4, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 6100, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6103, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_NONE, STAT_ENDURANCE, 1, DAM_CRIP_LEG_RIGHT, 5001, 6104 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 5001, 6104 },
            { 3, DAM_NONE, STAT_ENDURANCE, -2, DAM_CRIP_LEG_RIGHT, 5001, 6104 },
            { 3, DAM_NONE, STAT_ENDURANCE, -4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT, 5001, 6105 },
            { 3, DAM_CRIP_LEG_RIGHT, STAT_AGILITY, -1, DAM_KNOCKED_DOWN, 6104, 6105 },
            { 3, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 6105, 5000 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_NONE, STAT_ENDURANCE, 1, DAM_CRIP_LEG_LEFT, 5001, 6104 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 5001, 6104 },
            { 3, DAM_NONE, STAT_ENDURANCE, -2, DAM_CRIP_LEG_LEFT, 5001, 6104 },
            { 3, DAM_NONE, STAT_ENDURANCE, -4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT, 5001, 6105 },
            { 3, DAM_CRIP_LEG_LEFT, STAT_AGILITY, -1, DAM_KNOCKED_DOWN, 6104, 6105 },
            { 3, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 6105, 5000 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5018, 5000 },
            { 6, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5018, 5000 },
            { 6, DAM_BYPASS, STAT_ENDURANCE, 3, DAM_BLIND, 5018, 6106 },
            { 8, DAM_BYPASS, STAT_ENDURANCE, 0, DAM_BLIND, 5018, 6106 },
            { 8, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6107, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, -2, DAM_KNOCKED_DOWN, 5001, 6100 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 4, DAM_NONE, STAT_AGILITY, -5, DAM_KNOCKED_DOWN, 5016, 6100 },
            { 4, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 6100, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6103, 5000 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_AGILITY, -1, DAM_KNOCKED_DOWN, 5001, 6100 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 4, DAM_NONE, STAT_AGILITY, -3, DAM_KNOCKED_DOWN, 5016, 6100 },
            { 4, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 6100, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6103, 5000 },
        },
    },
    // KILL_TYPE_MANTIS
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_KNOCKED_DOWN, 5001, 6200 },
            { 5, DAM_NONE, STAT_ENDURANCE, -3, DAM_KNOCKED_DOWN, 5016, 6200 },
            { 5, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -1, DAM_KNOCKED_OUT, 6200, 6201 },
            { 6, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 6200, 6201 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6202, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_ARM_LEFT, 5001, 6203 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_ARM_LEFT, 5001, 6203 },
            { 3, DAM_NONE, STAT_ENDURANCE, -2, DAM_CRIP_ARM_LEFT, 5001, 6203 },
            { 4, DAM_NONE, STAT_ENDURANCE, -4, DAM_CRIP_ARM_LEFT, 5016, 6203 },
            { 4, DAM_NONE, STAT_ENDURANCE, -4, DAM_CRIP_ARM_LEFT, 5016, 6203 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 6204, 5000 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_ARM_RIGHT, 5001, 6203 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_ARM_RIGHT, 5001, 6203 },
            { 3, DAM_NONE, STAT_ENDURANCE, -2, DAM_CRIP_ARM_RIGHT, 5001, 6203 },
            { 4, DAM_NONE, STAT_ENDURANCE, -4, DAM_CRIP_ARM_RIGHT, 5016, 6203 },
            { 4, DAM_NONE, STAT_ENDURANCE, -4, DAM_CRIP_ARM_RIGHT, 5016, 6203 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 6204, 5000 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 1000, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_BYPASS, 5001, 6205 },
            { 3, DAM_NONE, STAT_ENDURANCE, -2, DAM_BYPASS, 5001, 6205 },
            { 4, DAM_NONE, STAT_ENDURANCE, -2, DAM_BYPASS, 5016, 6205 },
            { 4, DAM_NONE, STAT_ENDURANCE, -4, DAM_BYPASS, 5016, 6205 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6206, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_NONE, STAT_AGILITY, 0, DAM_KNOCKED_DOWN, 5001, 6201 },
            { 3, DAM_NONE, STAT_AGILITY, -2, DAM_KNOCKED_DOWN, 5001, 6201 },
            { 4, DAM_NONE, STAT_AGILITY, -4, DAM_KNOCKED_DOWN, 5001, 6201 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 6201, 6203 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_CRIP_LEG_RIGHT, 6201, 6203 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 6207, 5000 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_NONE, STAT_AGILITY, 0, DAM_KNOCKED_DOWN, 5001, 6201 },
            { 3, DAM_NONE, STAT_AGILITY, -3, DAM_KNOCKED_DOWN, 5001, 6201 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -2, DAM_CRIP_LEG_LEFT, 6201, 6208 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -2, DAM_CRIP_LEG_LEFT, 6201, 6208 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -5, DAM_CRIP_LEG_LEFT, 6201, 6208 },
            { 3, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 6208, 5000 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_BYPASS, STAT_ENDURANCE, 0, DAM_LOSE_TURN, 6205, 6209 },
            { 6, DAM_BYPASS, STAT_ENDURANCE, -3, DAM_LOSE_TURN, 6205, 6209 },
            { 6, DAM_BYPASS | DAM_LOSE_TURN, STAT_ENDURANCE, -3, DAM_BLIND, 6209, 6210 },
            { 8, DAM_KNOCKED_DOWN | DAM_BYPASS | DAM_LOSE_TURN, STAT_ENDURANCE, -3, DAM_BLIND, 6209, 6210 },
            { 8, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6202, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6205, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6209, 5000 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 1000, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_BYPASS, 5001, 6205 },
            { 3, DAM_NONE, STAT_ENDURANCE, -2, DAM_BYPASS, 5001, 6205 },
            { 4, DAM_NONE, STAT_ENDURANCE, -2, DAM_BYPASS, 5016, 6205 },
            { 4, DAM_NONE, STAT_ENDURANCE, -4, DAM_BYPASS, 5016, 6205 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6206, 5000 },
        },
    },
    // KILL_TYPE_DEATH_CLAW
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, 0, DAM_KNOCKED_DOWN, 5016, 5023 },
            { 5, DAM_NONE, STAT_ENDURANCE, -3, DAM_KNOCKED_DOWN, 5016, 5023 },
            { 5, DAM_NONE, STAT_ENDURANCE, -5, DAM_KNOCKED_DOWN, 5016, 5023 },
            { 6, DAM_NONE, STAT_ENDURANCE, -4, DAM_KNOCKED_DOWN | DAM_LOSE_TURN, 5016, 5004 },
            { 6, DAM_NONE, STAT_ENDURANCE, -5, DAM_KNOCKED_DOWN | DAM_LOSE_TURN, 5016, 5004 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_ARM_LEFT, 5001, 5011 },
            { 3, DAM_NONE, STAT_ENDURANCE, -2, DAM_CRIP_ARM_LEFT, 5001, 5011 },
            { 3, DAM_NONE, STAT_ENDURANCE, -4, DAM_CRIP_ARM_LEFT, 5001, 5011 },
            { 3, DAM_NONE, STAT_ENDURANCE, -6, DAM_CRIP_ARM_LEFT, 5001, 5011 },
            { 3, DAM_NONE, STAT_ENDURANCE, -8, DAM_CRIP_ARM_LEFT, 5001, 5011 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_ARM_RIGHT, 5001, 5014 },
            { 3, DAM_NONE, STAT_ENDURANCE, -2, DAM_CRIP_ARM_RIGHT, 5001, 5014 },
            { 3, DAM_NONE, STAT_ENDURANCE, -4, DAM_CRIP_ARM_RIGHT, 5001, 5014 },
            { 3, DAM_NONE, STAT_ENDURANCE, -6, DAM_CRIP_ARM_RIGHT, 5001, 5014 },
            { 3, DAM_NONE, STAT_ENDURANCE, -8, DAM_CRIP_ARM_RIGHT, 5001, 5014 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, -1, DAM_BYPASS, 5001, 6300 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, -1, DAM_BYPASS, 5016, 6300 },
            { 5, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5004, 5000 },
            { 5, DAM_KNOCKED_DOWN | DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5005, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_NONE, STAT_AGILITY, 0, DAM_KNOCKED_DOWN, 5001, 5004 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 5001, 5004 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -2, DAM_CRIP_LEG_RIGHT, 5001, 5004 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -4, DAM_CRIP_LEG_RIGHT, 5016, 5022 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -5, DAM_CRIP_LEG_RIGHT, 5023, 5024 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -6, DAM_CRIP_LEG_RIGHT, 5023, 5024 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_NONE, STAT_AGILITY, 0, DAM_KNOCKED_DOWN, 5001, 5004 },
            { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 5001, 5004 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -2, DAM_CRIP_LEG_RIGHT, 5001, 5004 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -4, DAM_CRIP_LEG_RIGHT, 5016, 5022 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -5, DAM_CRIP_LEG_RIGHT, 5023, 5024 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -6, DAM_CRIP_LEG_RIGHT, 5023, 5024 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, -3, DAM_LOSE_TURN, 5001, 6301 },
            { 6, DAM_BYPASS, STAT_ENDURANCE, -6, DAM_LOSE_TURN, 6300, 6301 },
            { 6, DAM_BYPASS, STAT_ENDURANCE, -2, DAM_BLIND, 6301, 6302 },
            { 8, DAM_BLIND | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6302, 5000 },
            { 8, DAM_BLIND | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6302, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 5, DAM_NONE, STAT_AGILITY, 0, DAM_KNOCKED_DOWN, 5016, 5004 },
            { 5, DAM_NONE, STAT_AGILITY, -3, DAM_KNOCKED_DOWN, 5016, 5004 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5001, 5000 },
            { 3, DAM_NONE, STAT_ENDURANCE, -1, DAM_BYPASS, 5001, 6300 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 5016, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, -1, DAM_BYPASS, 5016, 6300 },
            { 5, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 5004, 5000 },
            { 5, DAM_KNOCKED_DOWN | DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 5005, 5000 },
        },
    },
    // KILL_TYPE_PLANT
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6400, 5000 },
            { 5, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6401, 5000 },
            { 5, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6402, 5000 },
            { 6, DAM_BYPASS, STAT_ENDURANCE, -3, DAM_LOSE_TURN, 6402, 6403 },
            { 6, DAM_BYPASS, STAT_ENDURANCE, -6, DAM_LOSE_TURN, 6402, 6403 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6400, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6401, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6401, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6402, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6400, 5000 },
            { 5, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6401, 5000 },
            { 5, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6402, 5000 },
            { 6, DAM_BYPASS, STAT_ENDURANCE, -4, DAM_BLIND, 6402, 6406 },
            { 6, DAM_BLIND | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6406, 6404 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6402, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6402, 5000 },
            { 5, DAM_BYPASS, STAT_ENDURANCE, -3, DAM_LOSE_TURN, 6402, 6403 },
            { 5, DAM_BYPASS, STAT_ENDURANCE, -6, DAM_LOSE_TURN, 6402, 6403 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6405, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6400, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6401, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6401, 5000 },
            { 4, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6402, 5000 },
        },
    },
    // KILL_TYPE_GECKO
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6701, 5000 },
            { 4, DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 6700, 5003 },
            { 5, DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 6700, 5003 },
            { 5, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 6700, 5003 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_LUCK, 0, DAM_BLIND, 6700, 5006 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6700, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6702, 5000 },
            { 3, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 6702, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, -3, DAM_CRIP_ARM_LEFT, 6702, 5011 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6702, 5000 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6702, 5000 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6702, 5000 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6702, 5000 },
            { 3, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 6702, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, -3, DAM_CRIP_ARM_RIGHT, 6702, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6702, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6702, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6702, 5000 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6701, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6701, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6704, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6704, 5000 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6704, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6704, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 6705, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 6705, 5024 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_CRIP_LEG_RIGHT, 6705, 5024 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6705, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 6705, 5026 },
            { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6705, 5000 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 6705, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 6705, 5024 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_CRIP_LEG_LEFT, 6705, 5024 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6705, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 6705, 5026 },
            { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6705, 5000 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_LUCK, 4, DAM_BLIND, 6700, 5028 },
            { 4, DAM_BYPASS, STAT_LUCK, 3, DAM_BLIND, 6700, 5028 },
            { 6, DAM_BYPASS, STAT_LUCK, 2, DAM_BLIND, 6700, 5028 },
            { 6, DAM_BLIND | DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 6700, 5000 },
            { 8, DAM_KNOCKED_OUT | DAM_BLIND | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6700, 5000 },
            { 8, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6700, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6703, 5000 },
            { 3, DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_DOWN, 6703, 5035 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 6703, 5036 },
            { 3, DAM_KNOCKED_OUT, STAT_INVALID, 0, DAM_NONE, 6703, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 6703, 5036 },
            { 4, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6703, 5000 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6700, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6700, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6700, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6700, 5000 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6700, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6700, 5000 },
        },
    },
    // KILL_TYPE_ALIEN
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6801, 5000 },
            { 4, DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 6800, 5003 },
            { 5, DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 6800, 5003 },
            { 5, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 6803, 5003 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_LUCK, 0, DAM_BLIND, 6804, 5006 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6804, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6806, 5000 },
            { 3, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 6806, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, -3, DAM_CRIP_ARM_LEFT, 6806, 5011 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6806, 5000 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6806, 5000 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6806, 5000 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6806, 5000 },
            { 3, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 6806, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, -3, DAM_CRIP_ARM_RIGHT, 6806, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6806, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6806, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6806, 5000 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6800, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6800, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6800, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6800, 5000 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6800, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6800, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 6805, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 6805, 5024 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_CRIP_LEG_RIGHT, 6805, 5024 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6805, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 6805, 5026 },
            { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6805, 5000 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 6805, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 6805, 5024 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_CRIP_LEG_LEFT, 6805, 5024 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6805, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 6805, 5026 },
            { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6805, 5000 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_LUCK, 4, DAM_BLIND, 6803, 5028 },
            { 4, DAM_BYPASS, STAT_LUCK, 3, DAM_BLIND, 6803, 5028 },
            { 6, DAM_BYPASS, STAT_LUCK, 2, DAM_BLIND, 6803, 5028 },
            { 6, DAM_BLIND | DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 6803, 5000 },
            { 8, DAM_KNOCKED_OUT | DAM_BLIND | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6803, 5000 },
            { 8, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6804, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6801, 5000 },
            { 3, DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_DOWN, 6801, 5035 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 6801, 5036 },
            { 3, DAM_KNOCKED_OUT, STAT_INVALID, 0, DAM_NONE, 6801, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 6804, 5036 },
            { 4, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6804, 5000 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6800, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6800, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6800, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6800, 5000 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6800, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6800, 5000 },
        },
    },
    // KILL_TYPE_GIANT_ANT
    {
        // HIT_LOCATION_HEAD
        {
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6901, 5000 },
            { 4, DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 6901, 5003 },
            { 5, DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 6902, 5003 },
            { 5, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 6902, 5003 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_LUCK, 0, DAM_BLIND, 6902, 5006 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6902, 5000 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6906, 5000 },
            { 3, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 6906, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, -3, DAM_CRIP_ARM_LEFT, 6906, 5011 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6906, 5000 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6906, 5000 },
            { 4, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6906, 5000 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6906, 5000 },
            { 3, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 6906, 5000 },
            { 4, DAM_NONE, STAT_ENDURANCE, -3, DAM_CRIP_ARM_RIGHT, 6906, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6906, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6906, 5000 },
            { 4, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6906, 5000 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6900, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6900, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6904, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6904, 5000 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6904, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6904, 5000 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 6905, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 6905, 5024 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_CRIP_LEG_RIGHT, 6905, 5024 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6905, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 6905, 5026 },
            { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6905, 5000 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 6905, 5000 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 6905, 5024 },
            { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_CRIP_LEG_LEFT, 6905, 5024 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6905, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 6905, 5026 },
            { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6905, 5000 },
        },
        // HIT_LOCATION_EYES
        {
            { 4, DAM_NONE, STAT_LUCK, 4, DAM_BLIND, 6900, 5028 },
            { 4, DAM_BYPASS, STAT_LUCK, 3, DAM_BLIND, 6906, 5028 },
            { 6, DAM_BYPASS, STAT_LUCK, 2, DAM_BLIND, 6901, 5028 },
            { 6, DAM_BLIND | DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 6901, 5000 },
            { 8, DAM_KNOCKED_OUT | DAM_BLIND | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6901, 5000 },
            { 8, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6901, 5000 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6900, 5000 },
            { 3, DAM_BYPASS, STAT_ENDURANCE, -3, DAM_KNOCKED_DOWN, 6900, 5035 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_KNOCKED_OUT, 6900, 5036 },
            { 3, DAM_KNOCKED_OUT, STAT_INVALID, 0, DAM_NONE, 6903, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_OUT, 6903, 5036 },
            { 4, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6903, 5000 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6900, 5000 },
            { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6900, 5000 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6904, 5000 },
            { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6904, 5000 },
            { 6, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6904, 5000 },
            { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6904, 5000 },
        },
    },
    // KILL_TYPE_BIG_BAD_BOSS
    {
        // HIT_LOCATION_HEAD
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7101, 7100 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7102, 7103 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7102, 7103 },
            { 4, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 7104, 7103 },
            { 5, DAM_KNOCKED_DOWN, STAT_LUCK, 0, DAM_BLIND, 7105, 7106 },
            { 6, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 7105, 7100 },
        },
        // HIT_LOCATION_LEFT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 3, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 7106, 7011 },
            { 4, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 4, DAM_CRIP_ARM_LEFT, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 4, DAM_CRIP_ARM_LEFT, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
        },
        // HIT_LOCATION_RIGHT_ARM
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 3, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 4, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 4, DAM_CRIP_ARM_RIGHT, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 4, DAM_CRIP_ARM_RIGHT, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
        },
        // HIT_LOCATION_TORSO
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 4, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 5, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
        },
        // HIT_LOCATION_RIGHT_LEG
        {
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 7106, 7106 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_CRIP_LEG_RIGHT, 7060, 7106 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 7106, 7106 },
            { 4, DAM_CRIP_LEG_RIGHT, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
        },
        // HIT_LOCATION_LEFT_LEG
        {
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 7106, 7024 },
            { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, -3, DAM_CRIP_LEG_LEFT, 7106, 7024 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 7106, 7106 },
            { 4, DAM_CRIP_LEG_LEFT, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
        },
        // HIT_LOCATION_EYES
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7106 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7106 },
            { 4, DAM_NONE, STAT_LUCK, 2, DAM_BLIND, 7106, 7106 },
            { 4, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 5, DAM_BLIND | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 5, DAM_BLIND | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
        },
        // HIT_LOCATION_GROIN
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 3, DAM_NONE, STAT_ENDURANCE, -3, DAM_KNOCKED_DOWN, 7106, 7106 },
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 7106, 7106 },
            { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7106 },
            { 4, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
        },
        // HIT_LOCATION_UNCALLED
        {
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 4, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 5, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
            { 5, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 7106, 7100 },
        },
    },
};

// Player's criticals effects.
//
// 0x5179B0 pc_crit_succ_eff
static CriticalHitDescription gPlayerCriticalHitTable[HIT_LOCATION_COUNT][CRITICAL_EFFECT_COUNT] = {
    {
        { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6500, 5000 },
        { 3, DAM_BYPASS, STAT_ENDURANCE, 3, DAM_KNOCKED_DOWN, 6501, 6503 },
        { 3, DAM_BYPASS, STAT_ENDURANCE, 0, DAM_KNOCKED_DOWN, 6501, 6503 },
        { 3, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_ENDURANCE, 2, DAM_KNOCKED_OUT, 6503, 6502 },
        { 3, DAM_KNOCKED_OUT | DAM_BYPASS, STAT_LUCK, 2, DAM_BLIND, 6502, 6504 },
        { 6, DAM_BYPASS, STAT_ENDURANCE, -2, DAM_DEAD, 6501, 6505 },
    },
    {
        { 2, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6506, 5000 },
        { 2, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 6507, 5000 },
        { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_ARM_LEFT, 6508, 6509 },
        { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6501, 5000 },
        { 3, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6510, 5000 },
        { 3, DAM_CRIP_ARM_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6510, 5000 },
    },
    {
        { 2, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6506, 5000 },
        { 2, DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 6507, 5000 },
        { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_CRIP_ARM_RIGHT, 6508, 6509 },
        { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6501, 5000 },
        { 3, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6511, 5000 },
        { 3, DAM_CRIP_ARM_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6511, 5000 },
    },
    {
        { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6512, 5000 },
        { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6512, 5000 },
        { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6508, 5000 },
        { 3, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6503, 5000 },
        { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6503, 5000 },
        { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_LUCK, 2, DAM_DEAD, 6503, 6513 },
    },
    {
        { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6512, 5000 },
        { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 6514, 5000 },
        { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_RIGHT, 6514, 6515 },
        { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6516, 5000 },
        { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6516, 5000 },
        { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_RIGHT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6517, 5000 },
    },
    {
        { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6512, 5000 },
        { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 6514, 5000 },
        { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 0, DAM_CRIP_LEG_LEFT, 6514, 6515 },
        { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6516, 5000 },
        { 4, DAM_KNOCKED_DOWN | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6516, 5000 },
        { 4, DAM_KNOCKED_OUT | DAM_CRIP_LEG_LEFT | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6517, 5000 },
    },
    {
        { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6518, 5000 },
        { 3, DAM_NONE, STAT_LUCK, 3, DAM_BLIND, 6518, 6519 },
        { 3, DAM_BYPASS, STAT_LUCK, 3, DAM_BLIND, 6501, 6519 },
        { 4, DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 6520, 5000 },
        { 4, DAM_BLIND | DAM_BYPASS | DAM_LOSE_TURN, STAT_INVALID, 0, DAM_NONE, 6521, 5000 },
        { 6, DAM_DEAD, STAT_INVALID, 0, DAM_NONE, 6522, 5000 },
    },
    {
        { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6523, 5000 },
        { 3, DAM_NONE, STAT_ENDURANCE, 0, DAM_KNOCKED_DOWN, 6523, 6524 },
        { 3, DAM_KNOCKED_DOWN, STAT_INVALID, 0, DAM_NONE, 6524, 5000 },
        { 3, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 4, DAM_KNOCKED_OUT, 6524, 6525 },
        { 4, DAM_KNOCKED_DOWN, STAT_ENDURANCE, 2, DAM_KNOCKED_OUT, 6524, 6525 },
        { 4, DAM_KNOCKED_OUT, STAT_INVALID, 0, DAM_NONE, 6526, 5000 },
    },
    {
        { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6512, 5000 },
        { 3, DAM_NONE, STAT_INVALID, 0, DAM_NONE, 6512, 5000 },
        { 3, DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6508, 5000 },
        { 3, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6503, 5000 },
        { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_INVALID, 0, DAM_NONE, 6503, 5000 },
        { 4, DAM_KNOCKED_DOWN | DAM_BYPASS, STAT_LUCK, 2, DAM_DEAD, 6503, 6513 },
    },
};

// 0x517F98 combat_end_due_to_load
static int _combat_end_due_to_load = 0;

// 0x517F9C combat_cleanup_enabled
static bool _combat_cleanup_enabled = false;

// Provides effects caused by failing weapons.
//
// 0x517FA0 cf_table
static const Dam _cf_table[WEAPON_CRITICAL_FAILURE_TYPE_COUNT][WEAPON_CRITICAL_FAILURE_EFFECT_COUNT] = {
    { DAM_NONE, DAM_LOSE_TURN, DAM_LOSE_TURN, DAM_HURT_SELF | DAM_KNOCKED_DOWN, DAM_CRIP_RANDOM },
    { DAM_NONE, DAM_LOSE_TURN, DAM_DROP, DAM_RANDOM_HIT, DAM_HIT_SELF },
    { DAM_NONE, DAM_LOSE_AMMO, DAM_DROP, DAM_RANDOM_HIT, DAM_DESTROY },
    { DAM_LOSE_TURN, DAM_LOSE_TURN | DAM_LOSE_AMMO, DAM_DROP | DAM_LOSE_TURN, DAM_RANDOM_HIT, DAM_EXPLODE | DAM_LOSE_TURN },
    { DAM_DUD, DAM_DROP, DAM_DROP | DAM_HURT_SELF, DAM_RANDOM_HIT, DAM_EXPLODE },
    { DAM_LOSE_TURN, DAM_DUD, DAM_DESTROY, DAM_RANDOM_HIT, DAM_EXPLODE | DAM_LOSE_TURN | DAM_KNOCKED_DOWN },
    { DAM_NONE, DAM_LOSE_TURN, DAM_RANDOM_HIT, DAM_DESTROY, DAM_EXPLODE | DAM_LOSE_TURN | DAM_ON_FIRE },
};

// 0x51802C call_ty
static const int _call_ty[4] = {
    122,
    188,
    251,
    316,
};

// 0x51803C hit_loc_left
static const HitLocation _hit_loc_left[4] = {
    HIT_LOCATION_HEAD,
    HIT_LOCATION_EYES,
    HIT_LOCATION_RIGHT_ARM,
    HIT_LOCATION_RIGHT_LEG,
};

// 0x51804C hit_loc_right
static const HitLocation _hit_loc_right[4] = {
    HIT_LOCATION_TORSO,
    HIT_LOCATION_GROIN,
    HIT_LOCATION_LEFT_ARM,
    HIT_LOCATION_LEFT_LEG,
};

// 0x56D2B0 main_ctd
static Attack _main_ctd;

// combat.msg
//
// 0x56D368 combat_message_file
static MessageList gCombatMessageList;

// 0x56D370 call_target
static Object* gCalledShotCritter;

// 0x56D374 call_win
static int gCalledShotWindow;
static bool gCalledShotSelecting = false;

// 0x56D378 combat_elev
static MapElevation _combat_elev;

// 0x56D37C list_total
static int _list_total;

// Probably last who_hit_me of obj_dude
//
// 0x56D380 combat_ending_guy
static Object* _combat_ending_guy;

// 0x56D384 list_noncom
static int _list_noncom;

// 0x56D388 combat_turn_obj
static Object* _combat_turn_obj;

// target_highlight
//
// 0x56D38C combat_highlight
static int _combat_highlight;

// 0x56D390 combat_list
static Object** _combat_list;

// 0x56D394 list_com
static int _list_com;

// Experience received for killing critters during current combat.
//
// 0x56D398 combat_exps
static int _combat_exps;

// bonus action points from BONUS_MOVE perk.
//
// 0x56D39C combat_free_move
int _combat_free_move;

// SFALL: Fix for Bonus Move APs being replenished when you save and load the
// game in combat: the free move points a game in combat was saved with, for
// the player's turn resumed after loading it (-1 - none). Kept apart because
// the turn the loading interrupted ends by clearing them.
static int combatFreeMoveLoaded = -1;

// 0x56D3A0 shoot_ctd
static Attack _shoot_ctd;

// 0x56D458 explosion_ctd
static Attack _explosion_ctd;

static CriticalHitDescription gBaseCriticalHitTables[KILL_TYPE_OVERRIDE_COUNT][HIT_LOCATION_COUNT][CRITICAL_EFFECT_COUNT];
static CriticalHitDescription gBasePlayerCriticalHitTable[HIT_LOCATION_COUNT][CRITICAL_EFFECT_COUNT];

static const char* gCritDataMemberKeys[CRIT_DATA_MEMBER_COUNT] = {
    "DamageMultiplier",
    "EffectFlags",
    "StatCheck",
    "StatMod",
    "FailureEffect",
    "Message",
    "FailMessage",
};

static bool gBurstModEnabled = false;
static bool gBurstModScriptOverride = false;
static int gBurstModCenterMultiplier = 1;
static int gBurstModCenterDivisor = 3;
static int gBurstModTargetMultiplier = 1;
static int gBurstModTargetDivisor = 2;
static int gBurstModCenterMultiplierDef = 1;
static int gBurstModCenterDivisorDef = 3;
static int gBurstModTargetMultiplierDef = 1;
static int gBurstModTargetDivisorDef = 2;
static UnarmedHitDescription gUnarmedHitDescriptions[HIT_MODE_COUNT];
static DamageCalculationType gDamageCalculationType;
static bool gBonusHthDamageFix;
static bool gRemoveCriticalTimeLimits;
static bool gDisplayBonusDamage;

// combat_init
// 0x420CC0
int combatInit()
{
    int max_action_points;
    char path[COMPAT_MAX_PATH];

    _combat_turn_running = 0;
    combatSetBlocked(false);
    combatSetHitChanceMax(95);
    combatResetHitChanceMods();
    _combatNumTurns = 0;
    combatTurnHookResult = 0;
    _combat_list = nullptr;
    _aiInfoList = nullptr;
    _list_com = 0;
    _list_noncom = 0;
    _list_total = 0;
    _gcsd = nullptr;
    _combat_call_display = 0;
    gCombatState = COMBAT_STATE_PLAYER_TURN;

    max_action_points = critterGetStat(gDude, STAT_MAXIMUM_ACTION_POINTS);

    _combat_free_move = 0;
    combatFreeMoveLoaded = -1;
    _combat_ending_guy = nullptr;
    _combat_end_due_to_load = 0;

    gDude->data.critter.combat.ap = max_action_points;

    _combat_cleanup_enabled = 0;

    if (!messageListInit(&gCombatMessageList)) {
        return -1;
    }

    snprintf(path, sizeof(path), "%s%s", gGameMsgPath, "combat.msg");

    if (!messageListLoad(&gCombatMessageList, path)) {
        return -1;
    }

    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_COMBAT, &gCombatMessageList);

    // SFALL
    criticalsInit();
    burstModInit();
    unarmedInit();
    damageModInit();
    combat_reset_hit_location_penalty();

    return 0;
}

// 0x420DA0
void combatReset()
{
    int max_action_points;

    _combat_turn_running = 0;
    combatSetBlocked(false);
    combatSetHitChanceMax(95);
    combatResetHitChanceMods();
    _combatNumTurns = 0;
    combatTurnHookResult = 0;
    _combat_list = nullptr;
    _aiInfoList = nullptr;
    _list_com = 0;
    _list_noncom = 0;
    _list_total = 0;
    _gcsd = nullptr;
    _combat_call_display = 0;
    gCombatState = COMBAT_STATE_PLAYER_TURN;

    max_action_points = critterGetStat(gDude, STAT_MAXIMUM_ACTION_POINTS);

    _combat_free_move = 0;
    combatFreeMoveLoaded = -1;
    _combat_ending_guy = nullptr;

    gDude->data.critter.combat.ap = max_action_points;

    // SFALL
    criticalsReset();
    combat_reset_hit_location_penalty();
}

// 0x420E14
void combatExit()
{
    messageListRepositorySetStandardMessageList(STANDARD_MESSAGE_LIST_COMBAT, nullptr);
    messageListFree(&gCombatMessageList);

    // SFALL
    criticalsExit();
}

// 0x420E24
int _find_cid(int a1, int cid, Object** critterList, int critterListLength)
{
    int index;

    for (index = a1; index < critterListLength; index++) {
        if (critterList[index]->cid == cid) {
            break;
        }
    }

    return index;
}

static void combatClearWhoHitMeOutsideCombatList(Object** combatList, int combatListLength)
{
    for (Object* obj = objectFindFirst(); obj != nullptr; obj = objectFindNext()) {
        if (ProtoId(obj).objectType() != OBJ_TYPE_CRITTER) {
            continue;
        }

        int index;
        for (index = 0; index < combatListLength; index++) {
            if (combatList[index] == obj) {
                break;
            }
        }

        if (index == combatListLength) {
            obj->data.critter.combat.whoHitMe = nullptr;
        }
    }
}

// 0x420E4C
int combatLoad(File* stream)
{
    if (fileReadUInt32(stream, reinterpret_cast<unsigned int*>(&gCombatState)) == -1) return -1;

    if (!isInCombat()) {
        // Saved whoHitMe values are CIDs, not pointers. Without an active
        // combat list there is nothing to resolve them against.
        combatClearWhoHitMeOutsideCombatList(nullptr, 0);
        return 0;
    }

    if (fileReadInt32(stream, &_combat_turn_running) == -1) return -1;
    if (fileReadInt32(stream, &_combat_free_move) == -1) return -1;

    // SFALL: Free move points to resume the player's turn with.
    if (perkGetRank(gDude, PERK_BONUS_MOVE) != 0) {
        combatFreeMoveLoaded = _combat_free_move;
    }
    if (fileReadInt32(stream, &_combat_exps) == -1) return -1;
    if (fileReadInt32(stream, &_list_com) == -1) return -1;
    if (fileReadInt32(stream, &_list_noncom) == -1) return -1;
    if (fileReadInt32(stream, &_list_total) == -1) return -1;

    if (objectListCreate(-1, gElevation, OBJ_TYPE_CRITTER, &_combat_list) != _list_total) {
        objectListFree(_combat_list);
        return -1;
    }

    if (fileReadInt32(stream, &(gDude->cid)) == -1) return -1;

    for (int index = 0; index < _list_total; index++) {
        if (_combat_list[index]->data.critter.combat.whoHitMeCid == -1) {
            _combat_list[index]->data.critter.combat.whoHitMe = nullptr;
        } else {
            // NOTE: Uninline.
            int found = _find_cid(0, _combat_list[index]->data.critter.combat.whoHitMeCid, _combat_list, _list_total);
            if (found == _list_total) {
                _combat_list[index]->data.critter.combat.whoHitMe = nullptr;
            } else {
                _combat_list[index]->data.critter.combat.whoHitMe = _combat_list[found];
            }
        }
    }

    // objectListCreate excludes hidden critters and critters on other
    // elevations. Their saved CIDs must not remain in the pointer member of
    // the whoHitMe union.
    combatClearWhoHitMeOutsideCombatList(_combat_list, _list_total);

    for (int index = 0; index < _list_total; index++) {
        int cid;
        if (fileReadInt32(stream, &cid) == -1) return -1;

        // NOTE: Uninline.
        int found = _find_cid(index, cid, _combat_list, _list_total);
        if (found == _list_total) {
            return -1;
        }

        Object* obj = _combat_list[index];
        _combat_list[index] = _combat_list[found];
        _combat_list[found] = obj;
    }

    for (int index = 0; index < _list_total; index++) {
        _combat_list[index]->cid = index;
    }

    if (_aiInfoList != nullptr) {
        internal_free(_aiInfoList);
    }

    _aiInfoList = (CombatAiInfo*)internal_malloc(sizeof(*_aiInfoList) * _list_total);
    if (_aiInfoList == nullptr) {
        return -1;
    }

    for (int index = 0; index < _list_total; index++) {
        CombatAiInfo* aiInfo = &(_aiInfoList[index]);

        int friendlyId;
        if (fileReadInt32(stream, &friendlyId) == -1) return -1;

        if (friendlyId == -1) {
            aiInfo->friendlyDead = nullptr;
        } else {
            // SFALL: Fix incorrect object type search when loading a game in
            // combat mode.
            aiInfo->friendlyDead = objectTypedFindById(friendlyId, OBJ_TYPE_CRITTER);
            if (aiInfo->friendlyDead == nullptr) return -1;
        }

        int targetId;
        if (fileReadInt32(stream, &targetId) == -1) return -1;

        if (targetId == -1) {
            aiInfo->lastTarget = nullptr;
        } else {
            // SFALL: Fix incorrect object type search when loading a game in
            // combat mode.
            aiInfo->lastTarget = objectTypedFindById(targetId, OBJ_TYPE_CRITTER);
            if (aiInfo->lastTarget == nullptr) return -1;
        }

        int itemId;
        if (fileReadInt32(stream, &itemId) == -1) return -1;

        if (itemId == -1) {
            aiInfo->lastItem = nullptr;
        } else {
            // SFALL: Fix incorrect object type search when loading a game in
            // combat mode.
            aiInfo->lastItem = objectTypedFindById(itemId, OBJ_TYPE_ITEM);
            if (aiInfo->lastItem == nullptr) return -1;
        }

        if (fileReadInt32(stream, &(aiInfo->lastMove)) == -1) return -1;
    }

    _combat_begin_extra(gDude);

    return 0;
}

// 0x421244
int combatSave(File* stream)
{
    if (fileWriteInt32(stream, gCombatState) == -1) return -1;
    if (!isInCombat()) return 0;

    if (fileWriteInt32(stream, _combat_turn_running) == -1) return -1;
    if (fileWriteInt32(stream, _combat_free_move) == -1) return -1;
    if (fileWriteInt32(stream, _combat_exps) == -1) return -1;

    int valid_total = 0;
    int valid_noncom = 0;
    int valid_com = 0;

    for (int index = 0; index < _list_com; index++) {
        if (objectIsSavable(_combat_list[index])) {
            valid_com++;
            valid_total++;
        }
    }
    for (int index = _list_com; index < _list_total; index++) {
        if (objectIsSavable(_combat_list[index])) {
            valid_noncom++;
            valid_total++;
        }
    }

    if (fileWriteInt32(stream, valid_com) == -1) return -1;
    if (fileWriteInt32(stream, valid_noncom) == -1) return -1;
    if (fileWriteInt32(stream, valid_total) == -1) return -1;
    if (fileWriteInt32(stream, gDude->cid) == -1) return -1;

    if (_aiInfoList == nullptr) return -1;

    for (int index = 0; index < _list_total; index++) {
        Object* obj = _combat_list[index];
        if (objectIsSavable(obj)) {
            if (fileWriteInt32(stream, obj->cid) == -1) return -1;
        }
    }

    for (int index = 0; index < _list_total; index++) {
        Object* obj = _combat_list[index];
        if (!objectIsSavable(obj)) continue;

        int friendlyId = -1;
        int targetId = -1;
        int itemId = -1;
        int lastMove = 0;

        CombatAiInfo* aiInfo = &(_aiInfoList[index]);

        friendlyId = objectIsSavable(aiInfo->friendlyDead) ? aiInfo->friendlyDead->id : -1;
        targetId = objectIsSavable(aiInfo->lastTarget) ? aiInfo->lastTarget->id : -1;

        itemId = aiInfo->lastItem != nullptr ? aiInfo->lastItem->id : -1;
        lastMove = aiInfo->lastMove;

        if (fileWriteInt32(stream, friendlyId) == -1) return -1;
        if (fileWriteInt32(stream, targetId) == -1) return -1;
        if (fileWriteInt32(stream, itemId) == -1) return -1;
        if (fileWriteInt32(stream, lastMove) == -1) return -1;
    }

    return 0;
}

// 0x4213E8
bool _combat_safety_invalidate_weapon(Object* attacker, Object* weapon, HitMode hitMode, Object* defender, int* safeDistancePtr)
{
    return _combat_safety_invalidate_weapon_func(attacker, weapon, hitMode, defender, safeDistancePtr, nullptr);
}

// SFALL: Fix to reduce friendly fire in burst attacks (sfall's
// `AIHelpers::CheckShootAndFriendlyInLineOfFire`): the first critter of
// [team] or other blocking object in the line of fire from [object] to
// [targetTile]; critters of other teams are shot through.
static Object* combatShootAndFriendlyInLineOfFire(Object* object, int targetTile, int team)
{
    if (object != nullptr && ProtoId(object).objectType() == OBJ_TYPE_CRITTER && object->data.critter.combat.team != team) {
        int objectTile = object->tile;
        if (objectTile == targetTile) {
            return nullptr;
        }

        if ((object->flags & OBJECT_MULTIHEX) != OBJECT_NONE) {
            Rotation rotation = tileGetRotationTo(objectTile, targetTile);
            objectTile = tileGetTileInDirection(objectTile, rotation, 1);
            if (objectTile == targetTile) {
                return nullptr;
            }
        }

        // The object itself (multihex) is ignored on the rest of the line.
        Object* obstacle = object;
        _make_straight_path_func(object, objectTile, targetTile, nullptr, &obstacle, 32, _obj_shoot_blocking_at);
        object = combatShootAndFriendlyInLineOfFire(obstacle, targetTile, team);
    }

    return object;
}

// SFALL: Fix to reduce friendly fire in burst attacks: a critter of the
// attacker's team in the straight line of fire stops the burst if the
// attacker notices it (Intelligence against 1d10).
static bool combatRollFriendlyFire(Object* attacker, Object* defender)
{
    Object* obstacle = nullptr;
    _make_straight_path_func(attacker, attacker->tile, defender->tile, nullptr, &obstacle, 32, _obj_shoot_blocking_at);
    obstacle = combatShootAndFriendlyInLineOfFire(obstacle, defender->tile, attacker->data.critter.combat.team);
    if (obstacle == nullptr || ProtoId(obstacle).objectType() != OBJ_TYPE_CRITTER) {
        return false;
    }

    int roll = randomBetween(1, 10);
    return critterGetStat(attacker, STAT_INTELLIGENCE) >= roll;
}

// 0x4213FC
static bool _combat_safety_invalidate_weapon_func(Object* attacker, Object* weapon, HitMode hitMode, Object* defender, int* safeDistancePtr, Object* attackerFriend)
{
    if (safeDistancePtr != nullptr) {
        *safeDistancePtr = 0;
    }

    if (ProtoId(attacker) == CritterProtoTypeId::AutoCannon) {
        return false;
    }

    int intelligence = critterGetStat(attacker, STAT_INTELLIGENCE);
    int team = attacker->data.critter.combat.team;
    int damageRadius = weaponGetDamageRadius(weapon, hitMode);
    int maxDamage;
    weaponGetDamageMinMax(weapon, nullptr, &maxDamage);
    DamageType damageType = weaponGetDamageType(attacker, weapon);

    if (damageRadius > 0) {
        if (intelligence < 5) {
            damageRadius -= 5 - intelligence;
            if (damageRadius < 0) {
                damageRadius = 0;
            }
        }

        if (attackerFriend != nullptr) {
            if (objectGetDistanceBetween(defender, attackerFriend) < damageRadius) {
                debugPrint("Friendly was in the way!");
                return true;
            }
        }

        for (int index = 0; index < _list_total; index++) {
            Object* candidate = _combat_list[index];
            if (candidate->data.critter.combat.team == team
                && candidate != attacker
                && candidate != defender
                && !critterIsDead(candidate)) {
                int v14 = objectGetDistanceBetween(defender, candidate);
                if (v14 < damageRadius && candidate != candidate->data.critter.combat.whoHitMe) {
                    int damageThreshold = critterGetStat(candidate, STAT_DAMAGE_THRESHOLD + damageType);
                    int damageResistance = critterGetStat(candidate, STAT_DAMAGE_RESISTANCE + damageType);
                    if (damageResistance * (maxDamage - damageThreshold) / 100 > 0) {
                        return true;
                    }
                }
            }
        }

        if (objectGetDistanceBetween(defender, attacker) <= damageRadius) {
            if (safeDistancePtr != nullptr) {
                // SFALL: Fix for ai_move_away_ engine function not working
                // correctly in cases when needing to move a distance away
                // from the target: the distance to move away, negative (see
                // `_ai_move_away`).
                *safeDistancePtr = objectGetDistanceBetween(defender, attacker) - damageRadius - 1;
                return false;
            }

            return true;
        }

        return false;
    }

    AnimationType anim = weaponGetAnimationForHitMode(weapon, hitMode);
    if (anim != ANIM_FIRE_BURST && anim != ANIM_FIRE_CONTINUOUS) {
        return false;
    }

    // SFALL: Fix to reduce friendly fire in burst attacks.
    if (combatRollFriendlyFire(attacker, defender)) {
        debugPrint("Friendly was in the way!");
        return true;
    }

    Attack attack;
    attackInit(&attack, attacker, defender, hitMode, HIT_LOCATION_TORSO);

    int accuracy = attackDetermineToHit(attacker, attacker->tile, defender, HIT_LOCATION_TORSO, hitMode, true);
    int roundsHitMainTarget;
    int roundsFired;
    _compute_spray(&attack, accuracy, &roundsHitMainTarget, &roundsFired, anim);

    if (attackerFriend != nullptr) {
        for (int index = 0; index < attack.extrasLength; index++) {
            if (attack.extras[index] == attackerFriend) {
                debugPrint("Friendly was in the way!");
                return true;
            }
        }
    }

    for (int index = 0; index < attack.extrasLength; index++) {
        Object* candidate = attack.extras[index];
        if (candidate->data.critter.combat.team == team
            && candidate != attacker
            && candidate != defender
            && !critterIsDead(candidate)
            && candidate != candidate->data.critter.combat.whoHitMe) {
            int damageThreshold = critterGetStat(candidate, STAT_DAMAGE_THRESHOLD + damageType);
            int damageResistance = critterGetStat(candidate, STAT_DAMAGE_RESISTANCE + damageType);
            if (damageResistance * (maxDamage - damageThreshold) / 100 > 0) {
                return true;
            }
        }
    }

    return false;
}

// 0x4217BC
bool _combatTestIncidentalHit(Object* attacker, Object* defender, Object* attackerFriend, Object* weapon)
{
    return _combat_safety_invalidate_weapon_func(attacker, weapon, HIT_MODE_RIGHT_WEAPON_PRIMARY, defender, nullptr, attackerFriend);
}

int combatGetCombatantCount()
{
    return isInCombat() ? _list_com : 0;
}

// 0x4217D4
Object* _combat_whose_turn()
{
    if (isInCombat()) {
        return _combat_turn_obj;
    } else {
        return nullptr;
    }
}

// 0x4217E8
void _combat_data_init(Object* obj)
{
    obj->data.critter.combat.damageLastTurn = 0;
    obj->data.critter.combat.results = DAM_NONE;
}

// NOTE: Inlined.
//
// 0x4217FC
static void _combatInitAIInfoList()
{
    int index;

    for (index = 0; index < _list_total; index++) {
        _aiInfoList[index].friendlyDead = nullptr;
        _aiInfoList[index].lastTarget = nullptr;
        _aiInfoList[index].lastItem = nullptr;
        _aiInfoList[index].lastMove = 0;
    }
}

// 0x421850
static int aiInfoCopy(int srcIndex, int destIndex)
{
    CombatAiInfo* src = &_aiInfoList[srcIndex];
    CombatAiInfo* dest = &_aiInfoList[destIndex];

    dest->friendlyDead = src->friendlyDead;
    dest->lastTarget = src->lastTarget;
    dest->lastItem = src->lastItem;
    dest->lastMove = src->lastMove;

    return 0;
}

// 0x421880
Object* aiInfoGetFriendlyDead(Object* obj)
{
    if (!isInCombat()) {
        return nullptr;
    }

    if (obj == nullptr) {
        return nullptr;
    }

    if (obj->cid == -1) {
        return nullptr;
    }

    return _aiInfoList[obj->cid].friendlyDead;
}

// 0x4218AC
int aiInfoSetFriendlyDead(Object* a1, Object* a2)
{
    if (!isInCombat()) {
        return 0;
    }

    if (a1 == nullptr) {
        return -1;
    }

    if (a1->cid == -1) {
        return -1;
    }

    if (a1 == a2) {
        return -1;
    }

    _aiInfoList[a1->cid].friendlyDead = a2;

    return 0;
}

// 0x4218EC
Object* aiInfoGetLastTarget(Object* obj)
{
    if (!isInCombat()) {
        return nullptr;
    }

    if (obj == nullptr) {
        return nullptr;
    }

    if (obj->cid == -1) {
        return nullptr;
    }

    return _aiInfoList[obj->cid].lastTarget;
}

// 0x421918
int aiInfoSetLastTarget(Object* a1, Object* a2)
{
    if (!isInCombat()) {
        return 0;
    }

    if (a1 == nullptr) {
        return -1;
    }

    if (a1->cid == -1) {
        return -1;
    }

    if (a1 == a2) {
        return -1;
    }

    if (critterIsDead(a2)) {
        a2 = nullptr;
    }

    _aiInfoList[a1->cid].lastTarget = a2;

    return 0;
}

// 0x42196C
Object* aiInfoGetLastItem(Object* obj)
{
    int v1;

    if (!isInCombat()) {
        return nullptr;
    }

    if (obj == nullptr) {
        return nullptr;
    }

    v1 = obj->cid;
    if (v1 == -1) {
        return nullptr;
    }

    return _aiInfoList[v1].lastItem;
}

// 0x421998
int aiInfoSetLastItem(Object* obj, Object* a2)
{
    int v2;

    if (!isInCombat()) {
        return 0;
    }

    if (obj == nullptr) {
        return -1;
    }

    v2 = obj->cid;
    if (v2 == -1) {
        return -1;
    }

    _aiInfoList[v2].lastItem = nullptr;

    return 0;
}

// NOTE: Inlined.
//
// 0x421A00
static int _combatAIInfoSetLastMove(Object* object, int move)
{
    if (!isInCombat()) {
        return 0;
    }

    if (object == nullptr) {
        return -1;
    }

    if (object->cid == -1) {
        return -1;
    }

    _aiInfoList[object->cid].lastMove = move;

    return 0;
}

struct CritterHitChanceMod {
    int maxPercentage = 95;
    int mod = 0;
};

static bool gCombatBlocked = false;
static int gCombatHitChanceMax = 95;
static int gCombatBaseHitChanceMod = 0;
static std::unordered_map<Object*, CritterHitChanceMod> gCritterHitChanceMods;

// Who attacked whom last in this combat, for sfall's get_last_target and
// get_last_attacker.
static std::unordered_map<Object*, Object*> gLastTargets;
static std::unordered_map<Object*, Object*> gLastAttackers;

static void combatClearAttackHistory()
{
    gLastTargets.clear();
    gLastAttackers.clear();
}

Object* combatGetLastTarget(Object* attacker)
{
    const auto it = gLastTargets.find(attacker);
    return it != gLastTargets.end() ? it->second : nullptr;
}

Object* combatGetLastAttacker(Object* target)
{
    const auto it = gLastAttackers.find(target);
    return it != gLastAttackers.end() ? it->second : nullptr;
}

struct KnockbackModifier {
    int type;
    double value;
};

static std::unordered_map<Object*, KnockbackModifier> gWeaponKnockbackMods;
static std::unordered_map<Object*, KnockbackModifier> gTargetKnockbackMods;
static std::unordered_map<Object*, KnockbackModifier> gAttackerKnockbackMods;

static double applyKnockbackModifier(const std::unordered_map<Object*, KnockbackModifier>& mods, Object* object, double val)
{
    auto it = mods.find(object);
    if (it == mods.end()) {
        return val;
    }
    switch (it->second.type) {
    case 0:
        return it->second.value;
    case 1:
        return val * it->second.value;
    default:
        return val;
    }
}

void combatSetKnockbackMod(Object* object, int type, double value, int mode)
{
    if (object == nullptr) {
        return;
    }
    switch (mode) {
    case 0:
        gWeaponKnockbackMods[object] = { type, value };
        break;
    case 1:
        gTargetKnockbackMods[object] = { type, value };
        break;
    case 2:
        gAttackerKnockbackMods[object] = { type, value };
        break;
    }
}

void combatRemoveKnockbackMod(Object* object, int mode)
{
    if (object == nullptr) {
        return;
    }
    switch (mode) {
    case 0:
        gWeaponKnockbackMods.erase(object);
        break;
    case 1:
        gTargetKnockbackMods.erase(object);
        break;
    case 2:
        gAttackerKnockbackMods.erase(object);
        break;
    }
}

int combatCalcKnockbackMod(int knockValue, int damage, Object* weapon, Object* attacker, Object* target)
{
    double result = static_cast<double>(damage) / static_cast<double>(knockValue);
    if (weapon != nullptr) {
        result = applyKnockbackModifier(gWeaponKnockbackMods, weapon, result);
    }
    if (attacker != nullptr) {
        result = applyKnockbackModifier(gAttackerKnockbackMods, attacker, result);
    }
    if (target != nullptr) {
        result = applyKnockbackModifier(gTargetKnockbackMods, target, result);
    }
    return static_cast<int>(std::floor(result));
}

void combatSetSpraySettings(int centerMult, int centerDiv, int targetMult, int targetDiv)
{
    if (centerDiv < 1) {
        centerDiv = 1;
    }
    if (centerMult < 1) {
        centerMult = 1;
    } else if (centerMult > centerDiv) {
        centerMult = centerDiv;
    }
    if (targetDiv < 1) {
        targetDiv = 1;
    }
    if (targetMult < 1) {
        targetMult = 1;
    } else if (targetMult > targetDiv) {
        targetMult = targetDiv;
    }

    gBurstModCenterMultiplier = centerMult;
    gBurstModCenterDivisor = centerDiv;
    gBurstModTargetMultiplier = targetMult;
    gBurstModTargetDivisor = targetDiv;
    gBurstModScriptOverride = true;
}

void combatResetSpraySettings()
{
    if (!gBurstModScriptOverride) {
        return;
    }
    gBurstModCenterMultiplier = gBurstModCenterMultiplierDef;
    gBurstModCenterDivisor = gBurstModCenterDivisorDef;
    gBurstModTargetMultiplier = gBurstModTargetMultiplierDef;
    gBurstModTargetDivisor = gBurstModTargetDivisorDef;
    gBurstModScriptOverride = false;
}

static void combatResetHitChanceMods()
{
    gCombatHitChanceMax = 95;
    gCombatBaseHitChanceMod = 0;
    gCritterHitChanceMods.clear();
    gWeaponKnockbackMods.clear();
    gTargetKnockbackMods.clear();
    gAttackerKnockbackMods.clear();
    combatResetSpraySettings();
}

void combatSetBlocked(bool blocked)
{
    gCombatBlocked = blocked;
}

bool combatIsBlocked()
{
    return gCombatBlocked;
}

void combatSetHitChanceMax(int percentage)
{
    // sfall replaces the base maximum and clears the base modifier.
    gCombatHitChanceMax = std::clamp(percentage, 0, 999);
    gCombatBaseHitChanceMod = 0;
}

void combatSetBaseHitChanceMod(int maxPercentage, int mod)
{
    gCombatHitChanceMax = maxPercentage;
    gCombatBaseHitChanceMod = mod;
}

void combatSetCritterHitChanceMod(Object* critter, int maxPercentage, int mod)
{
    if (critter == nullptr) {
        return;
    }
    gCritterHitChanceMods[critter] = { maxPercentage, mod };
}

// 0x421A34
static void _combat_begin(Object* attacker)
{
    combatClearAttackHistory();
    _combat_turn_running = 0;
    animationStop();
    tickersRemove(_dude_fidget);
    _combat_elev = gElevation;

    if (!isInCombat()) {
        _combatNumTurns = 0;
        _combat_exps = 0;
        _combat_list = nullptr;
        _list_total = objectListCreate(-1, _combat_elev, OBJ_TYPE_CRITTER, &_combat_list);
        _list_noncom = _list_total;
        _list_com = 0;
        _aiInfoList = (CombatAiInfo*)internal_malloc(sizeof(*_aiInfoList) * _list_total);
        if (_aiInfoList == nullptr) {
            return;
        }

        // NOTE: Uninline.
        _combatInitAIInfoList();

        Object* goris = nullptr;
        for (int index = 0; index < _list_total; index++) {
            Object* critter = _combat_list[index];
            CritterCombatData* combatData = &(critter->data.critter.combat);
            combatData->maneuver &= CRITTER_MANEUVER_ENGAGING;
            combatData->damageLastTurn = 0;
            combatData->whoHitMe = nullptr;
            combatData->ap = 0;
            critter->cid = index;

            // NOTE: Uninline.
            _combatAIInfoSetLastMove(critter, 0);

            scriptSetObjects(critter->sid, nullptr, nullptr);
            scriptSetFixedParam(critter->sid, 0);
            if (ProtoId(critter) == CritterProtoTypeId::Goris && !critterIsDead(critter)) {
                goris = critter;
            }
        }

        gCombatState |= COMBAT_STATE_IN_COMBAT;

        tileWindowRefresh();
        gameUiDisable(0);
        gameMouseSetCursor(MOUSE_CURSOR_WAIT_WATCH);
        _combat_ending_guy = nullptr;
        if (goris != nullptr && !_isLoadingGame()) {
            queueGorisCombatBeginEndAnimation(goris, kGorisCombatBaseFrameId);
        }
        _combat_begin_extra(attacker);
        _caiTeamCombatInit(_combat_list, _list_total);
        interfaceBarEndButtonsShow(true);
        if (goris != nullptr && !_isLoadingGame()) {
            waitForGorisAnimation(goris);
        }
        _gmouse_enable_scrolling();
        sfallOnCombatStart();
    }
}

// 0x421C8C
static void _combat_begin_extra(Object* attacker)
{
    for (int index = 0; index < _list_total; index++) {
        _combat_update_critter_outline_for_los(_combat_list[index], 0);
    }

    attackInit(&_main_ctd, attacker, nullptr, HIT_MODE_PUNCH, HIT_LOCATION_TORSO);

    _combat_turn_obj = attacker;

    _combat_ai_begin(_list_total, _combat_list);

    _combat_highlight = settings.preferences.target_highlight;
}

// NOTE: Inlined.
//
// 0x421D18
static void _combat_update_critters_in_los(bool enableOutline)
{
    int index;

    for (index = 0; index < _list_total; index++) {
        _combat_update_critter_outline_for_los(_combat_list[index], enableOutline);
    }
}

// Something with outlining.
//
// 0x421D50
void _combat_update_critter_outline_for_los(Object* critter, bool enableOutline)
{
    if (ProtoId(critter).objectType() != OBJ_TYPE_CRITTER) {
        return;
    }

    if (critter == gDude) {
        return;
    }

    if (critterIsDead(critter)) {
        return;
    }

    if (!_combat_is_shot_blocked(gDude, gDude->tile, critter->tile, critter, nullptr)) {
        OutlineType outlineType = critter->outline & OUTLINE_TYPE_MAX;
        if (outlineType != OUTLINE_TYPE_HOSTILE && outlineType != OUTLINE_TYPE_FRIENDLY) {
            OutlineType newOutlineType = gDude->data.critter.combat.team == critter->data.critter.combat.team
                ? OUTLINE_TYPE_FRIENDLY
                : OUTLINE_TYPE_HOSTILE;
            objectDisableOutline(critter, nullptr);
            objectClearOutline(critter, nullptr);
            objectSetOutline(critter, newOutlineType, nullptr);
            if (enableOutline) {
                objectEnableOutline(critter, nullptr);
            } else {
                objectDisableOutline(critter, nullptr);
            }
        } else {
            if (critter->outline != OUTLINE_TYPE_NONE && (critter->outline & OUTLINE_DISABLED) == OUTLINE_TYPE_NONE) {
                if (!enableOutline) {
                    objectDisableOutline(critter, nullptr);
                }
            } else {
                if (enableOutline) {
                    objectEnableOutline(critter, nullptr);
                }
            }
        }
    } else {
        int distanceBetween = objectGetDistanceBetween(gDude, critter);
        int dudePerceptionModifier = critterGetStat(gDude, STAT_PERCEPTION) * 5;
        if ((critter->flags & OBJECT_TRANS_GLASS) != OBJECT_NONE) {
            dudePerceptionModifier /= 2;
        }

        OutlineType outlineType = critter->outline & OUTLINE_TYPE_MAX;
        if (outlineType != OUTLINE_TYPE_BLOCKED) {
            objectDisableOutline(critter, nullptr);
            objectClearOutline(critter, nullptr);

            if (distanceBetween <= dudePerceptionModifier) {
                objectSetOutline(critter, OUTLINE_TYPE_BLOCKED, nullptr);

                if (enableOutline) {
                    objectEnableOutline(critter, nullptr);
                } else {
                    objectDisableOutline(critter, nullptr);
                }
            }
        } else {
            if (critter->outline != OUTLINE_TYPE_NONE && (critter->outline & OUTLINE_DISABLED) == OUTLINE_TYPE_NONE) {
                if (!enableOutline) {
                    objectDisableOutline(critter, nullptr);
                }
            } else {
                if (enableOutline) {
                    objectEnableOutline(critter, nullptr);
                }
            }
        }
    }
}

// Probably complete combat sequence.
//
// 0x421EFC
static void _combat_over()
{
    // Before the fleeing and knocked out states are cleared below.
    testAgentHandleCombat(false, _combat_list, _list_noncom + _list_com);
    combatClearAttackHistory();

    if (_game_user_wants_to_quit == GAME_QUIT_REQUEST_NONE
        || _game_user_wants_to_quit == GAME_QUIT_REQUEST_END_COMBAT) {
        for (int index = 0; index < _list_com; index++) {
            Object* critter = _combat_list[index];
            if (critter != gDude) {
                // SFALL: Fix to prevent dead NPCs from reloading their weapons.
                if ((critter->data.critter.combat.results & DAM_DEAD) == DAM_NONE) {
                    aiAttemptWeaponReload(critter, 0);
                }
            }
        }
    }

    tickersAdd(_dude_fidget);

    for (int index = 0; index < _list_noncom + _list_com; index++) {
        Object* critter = _combat_list[index];
        critter->data.critter.combat.damageLastTurn = 0;
        critter->data.critter.combat.maneuver = CRITTER_MANEUVER_NONE;
    }

    for (int index = 0; index < _list_total; index++) {
        Object* critter = _combat_list[index];
        critter->data.critter.combat.ap = 0;
        objectClearOutline(critter, nullptr);
        critter->data.critter.combat.whoHitMe = nullptr;

        scriptSetObjects(critter->sid, nullptr, nullptr);
        scriptSetFixedParam(critter->sid, 0);

        if (ProtoId(critter) == CritterProtoTypeId::Goris && !critterIsDead(critter) && !_isLoadingGame()) {
            waitForGorisAnimation(critter);
        }

        // SFALL: Fix for knocked down critters not playing stand up animation
        // when the combat ends (when DAM_LOSE_TURN and DAM_KNOCKED_DOWN flags
        // are set); one woken from a knockout outside its turn stands up a
        // moment later (its wake up event).
        Dam results = critter->data.critter.combat.results;
        critter->data.critter.combat.results &= ~(DAM_LOSE_TURN | DAM_KNOCKOUT_WOKEN);
        if ((results & (DAM_DEAD | DAM_KNOCKED_OUT)) == DAM_NONE && (results & DAM_KNOCKED_DOWN) != DAM_NONE) {
            if ((results & DAM_KNOCKOUT_WOKEN) != DAM_NONE) {
                queueAddEvent(1, critter, nullptr, EVENT_TYPE_KNOCKOUT);
            } else {
                _dude_standup(critter);
            }
        }
    }

    tileWindowRefresh();

    InterfaceItemAction leftItemAction;
    InterfaceItemAction rightItemAction;
    interfaceGetItemActions(&leftItemAction, &rightItemAction);
    interfaceUpdateItems(true, leftItemAction, rightItemAction);

    gDude->data.critter.combat.ap = critterGetStat(gDude, STAT_MAXIMUM_ACTION_POINTS);

    interfaceRenderActionPoints(0, 0);

    if (_game_user_wants_to_quit == GAME_QUIT_REQUEST_NONE
        || _game_user_wants_to_quit == GAME_QUIT_REQUEST_END_COMBAT) {
        _combat_give_exps(_combat_exps);
    }

    _combat_exps = 0;

    gCombatState &= ~(COMBAT_STATE_IN_COMBAT | COMBAT_STATE_PLAYER_TURN);
    gCombatState |= COMBAT_STATE_PLAYER_TURN;

    if (_list_total != 0) {
        objectListFree(_combat_list);

        if (_aiInfoList != nullptr) {
            internal_free(_aiInfoList);
        }
        _aiInfoList = nullptr;
    }

    _list_total = 0;

    _combat_ai_over();
    gameUiEnable();
    gameMouseSetMode(GAME_MOUSE_MODE_MOVE);
    interfaceRenderArmorClass(true);

    if (critterIsProne(gDude) && !critterIsDead(gDude) && _combat_ending_guy == nullptr) {
        queueRemoveEventsByType(gDude, EVENT_TYPE_KNOCKOUT);
        knockoutEventProcess(gDude, nullptr);
    }

    sfallOnCombatEnd();
}

// 0x422194
void _combat_over_from_load()
{
    _combat_over();
    gCombatState = COMBAT_STATE_OUT_COMBAT;
    _combat_end_due_to_load = 1;
}

// Give exp for destroying critter.
//
// 0x4221B4
void _combat_give_exps(int exp_points)
{
    MessageListItem v7;
    MessageListItem v9;
    int current_hp;
    int max_hp;
    char text[132];

    if (exp_points <= 0) {
        return;
    }

    if (critterIsDead(gDude)) {
        return;
    }

    // SFALL: Display actual xp received.
    int xpGained;
    pcAddExperience(exp_points, &xpGained);

    v7.num = 621; // %s you earn %d exp. points.
    if (!messageListGetItem(&gProtoMessageList, &v7)) {
        return;
    }

    v9.num = randomBetween(0, 3) + 622; // generate prefix for message

    current_hp = critterGetStat(gDude, STAT_CURRENT_HIT_POINTS);
    max_hp = critterGetStat(gDude, STAT_MAXIMUM_HIT_POINTS);
    if (current_hp == max_hp && randomBetween(0, 100) > 65) {
        v9.num = 626; // Best possible prefix: For destroying your enemies without taking a scratch,
    }

    if (!messageListGetItem(&gProtoMessageList, &v9)) {
        return;
    }

    snprintf(text, sizeof(text), v7.text, v9.text, xpGained);
    displayMonitorAddMessage(text);
}

// 0x4222A8
// Returns true if hook signals that combat should end immediately.
static bool _combat_add_noncoms()
{
    _combatai_notify_friends(gDude);

    for (int index = _list_com; index < _list_com + _list_noncom; index++) {
        Object* obj = _combat_list[index];
        if (_combatai_want_to_join(obj)) {
            obj->data.critter.combat.maneuver = CRITTER_MANEUVER_NONE;

            Object** objectPtr1 = &(_combat_list[index]);
            Object** objectPtr2 = &(_combat_list[_list_com]);
            Object* t = *objectPtr1;
            *objectPtr1 = *objectPtr2;
            *objectPtr2 = t;

            _list_com += 1;
            _list_noncom -= 1;

            int actionPoints = 0;
            if (obj != gDude) {
                actionPoints = critterGetStat(obj, STAT_MAXIMUM_ACTION_POINTS);
            }

            if (_gcsd != nullptr) {
                actionPoints += _gcsd->actionPointsBonus;
            }

            obj->data.critter.combat.ap = actionPoints;

            if (combatTurnHooked(obj, false) == -1) {
                // Sfall only zeros _list_com.  CE defensively resets both to maintain the
                // non-combat invariant _list_com + _list_noncom == _list_total.
                _list_com = 0;
                _list_noncom = _list_total;
                return true;
            }
        }
    }

    return false;
}

// Compares critters by sequence.
//
// 0x4223C8
static int _compare_faster(const void* critter1Ptr, const void* critter2Ptr)
{
    Object* critter1 = *(Object**)critter1Ptr;
    Object* critter2 = *(Object**)critter2Ptr;

    int sequence1 = critterGetStat(critter1, STAT_SEQUENCE);
    int sequence2 = critterGetStat(critter2, STAT_SEQUENCE);
    if (sequence1 > sequence2) {
        return -1;
    } else if (sequence1 < sequence2) {
        return 1;
    }

    int luck1 = critterGetStat(critter1, STAT_LUCK);
    int luck2 = critterGetStat(critter2, STAT_LUCK);
    if (luck1 > luck2) {
        return -1;
    } else if (luck1 < luck2) {
        return 1;
    }

    return 0;
}

// Initializes combat sequence for the first round.
//
// 0x42243C
static void _combat_sequence_init(Object* attacker, Object* defender)
{
    // Always place attacker first (swap with critter at 0 index).
    int next = 0;
    if (attacker != nullptr) {
        for (int index = 0; index < _list_total; index++) {
            Object* obj = _combat_list[index];
            if (obj == attacker) {
                Object* temp = _combat_list[next];
                _combat_list[index] = temp;
                _combat_list[next] = obj;
                next += 1;
                break;
            }
        }
    }

    // Place defender second.
    if (defender != nullptr) {
        for (int index = 0; index < _list_total; index++) {
            Object* obj = _combat_list[index];
            if (obj == defender) {
                Object* temp = _combat_list[next];
                _combat_list[index] = temp;
                _combat_list[next] = obj;
                next += 1;
                break;
            }
        }
    }

    // Place dude third, if he's neither attacker, nor defender.
    if (attacker != gDude && defender != gDude) {
        for (int index = 0; index < _list_total; index++) {
            Object* obj = _combat_list[index];
            if (obj == gDude) {
                Object* temp = _combat_list[next];
                _combat_list[index] = temp;
                _combat_list[next] = obj;
                next += 1;
                break;
            }
        }
    }

    _list_com = next;
    _list_noncom -= next;

    if (attacker != nullptr) {
        critterSetWhoHitMe(attacker, defender);
    }

    if (defender != nullptr) {
        critterSetWhoHitMe(defender, attacker);
    }
}

// Updates combat sequence for the next round.
//
// 0x422580
static void _combat_sequence()
{
    if (_combat_add_noncoms()) {
        return;
    }

    int count = _list_com;

    // Remove dead critters from the combatant list.
    for (int index = 0; index < count; index++) {
        Object* critter = _combat_list[index];
        if ((critter->data.critter.combat.results & DAM_DEAD) != DAM_NONE) {
            _combat_list[index] = _combat_list[count - 1];
            _combat_list[count - 1] = critter;

            _combat_list[count - 1] = _combat_list[_list_noncom + count - 1];
            _combat_list[_list_noncom + count - 1] = critter;

            index -= 1;
            count -= 1;
        }
    }

    // Move knocked out and disengaged critters to non-combatant list.
    for (int index = 0; index < count; index++) {
        Object* critter = _combat_list[index];
        if (critter != gDude) {
            if ((critter->data.critter.combat.results & DAM_KNOCKED_OUT) != DAM_NONE
                || critter->data.critter.combat.maneuver == CRITTER_MANEUVER_DISENGAGING) {
                critter->data.critter.combat.maneuver &= ~CRITTER_MANEUVER_ENGAGING;
                _list_noncom += 1;

                _combat_list[index] = _combat_list[count - 1];
                _combat_list[count - 1] = critter;

                count -= 1;
                index -= 1;
            }
        }
    }

    // Sort combatant list based on Sequence stat.
    if (count != 0) {
        _list_com = count;
        qsort(_combat_list, count, sizeof(*_combat_list), _compare_faster);
        count = _list_com;
    }

    _list_com = count;

    gameTimeAddSeconds(5);
}

// 0x422694
static void combatAttemptEnd()
{
    if (_combat_elev == gDude->elevation) {
        MessageListItem messageListItem;
        int dudeTeam = gDude->data.critter.combat.team;

        for (int index = 0; index < _list_com; index++) {
            Object* critter = _combat_list[index];
            if (critter != gDude) {
                int critterTeam = critter->data.critter.combat.team;
                Object* critterWhoHitMe = critter->data.critter.combat.whoHitMe;
                if (critterTeam != dudeTeam || (critterWhoHitMe != nullptr && critterWhoHitMe->data.critter.combat.team == critterTeam)) {
                    if (!_combatai_want_to_stop(critter)) {
                        messageListItem.num = 103;
                        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
                            displayMonitorAddMessage(messageListItem.text);
                        }
                        return;
                    }
                }
            }
        }

        for (int index = _list_com; index < _list_com + _list_noncom; index++) {
            Object* critter = _combat_list[index];
            if (critter != gDude) {
                int critterTeam = critter->data.critter.combat.team;
                Object* critterWhoHitMe = critter->data.critter.combat.whoHitMe;
                if (critterTeam != dudeTeam || (critterWhoHitMe != nullptr && critterWhoHitMe->data.critter.combat.team == critterTeam)) {
                    if (_combatai_want_to_join(critter)) {
                        messageListItem.num = 103;
                        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
                            displayMonitorAddMessage(messageListItem.text);
                        }
                        return;
                    }
                }
            }
        }
    }

    gCombatState |= COMBAT_STATE_EXIT_REQUESTED;
    _caiTeamCombatExit();
}

// 0x4227DC
void _combat_turn_run()
{
    while (_combat_turn_running > 0) {
        _process_bk();

        scheduler.finishUpdate();
    }
}

// 0x4227F4
static int _combat_input()
{
    ScopedGameMode gm(GameMode::kPlayerTurn);

    while ((gCombatState & COMBAT_STATE_PLAYER_TURN) != 0) {
        if ((gCombatState & COMBAT_STATE_EXIT_REQUESTED) != 0) {
            break;
        }

        if ((gDude->data.critter.combat.results & (DAM_KNOCKED_OUT | DAM_DEAD | DAM_LOSE_TURN)) != 0) {
            break;
        }

        if (_game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
            break;
        }

        if (_combat_end_due_to_load != 0) {
            break;
        }

        int keyCode = inputGetInput();

        // SFALL: CombatLoopHook.
        sfall_gl_scr_process_main();

        if (_action_explode_running()) {
            // NOTE: Uninline.
            _combat_turn_run();
        }

        if (gDude->data.critter.combat.ap <= 0 && _combat_free_move <= 0) {
            break;
        }

        if (keyCode == KEY_SPACE) {
            break;
        }

        if (keyCode == KEY_RETURN) {
            combatAttemptEnd();
        } else {
            _scripts_check_state_in_combat();
            gameHandleKey(keyCode, true);
        }

        scheduler.finishUpdate();
    }

    GameQuitRequest gameQuitRequest = _game_user_wants_to_quit;
    if (_game_user_wants_to_quit == GAME_QUIT_REQUEST_END_COMBAT) {
        _game_user_wants_to_quit = GAME_QUIT_REQUEST_NONE;
    }

    if ((gCombatState & COMBAT_STATE_EXIT_REQUESTED) != 0) {
        gCombatState &= ~COMBAT_STATE_EXIT_REQUESTED;
        return -1;
    }

    if (_game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE || gameQuitRequest != GAME_QUIT_REQUEST_NONE || _combat_end_due_to_load != 0) {
        return -1;
    }

    _scripts_check_state_in_combat();

    return 0;
}

// SFALL: Fix for incorrect initialization of action points at the beginning
// of each turn: a critter gets its action points when its turn comes, so what
// changed its maximum during the round (drugs, perks, scripts) counts. It was
// `combat_set_move_all` (0x422914) for every combatant at the start of the
// round.
static void _combat_set_move(Object* object)
{
    int actionPoints = critterGetStat(object, STAT_MAXIMUM_ACTION_POINTS);

    if (_gcsd) {
        actionPoints += _gcsd->actionPointsBonus;
    }

    object->data.critter.combat.ap = actionPoints;

    // NOTE: Uninline.
    _combatAIInfoSetLastMove(object, 0);
}

// 0x42299C
static int _combat_turn(Object* obj, bool reloadedDuringCombat)
{
    _combat_turn_obj = obj;

    attackInit(&_main_ctd, obj, nullptr, HIT_MODE_PUNCH, HIT_LOCATION_TORSO);

    if ((obj->data.critter.combat.results & (DAM_KNOCKED_OUT | DAM_DEAD | DAM_LOSE_TURN)) != 0) {
        obj->data.critter.combat.results &= ~DAM_LOSE_TURN;
    } else {
        if (obj == gDude) {
            keyboardReset();
            inputEventQueueReset();
            interfaceRenderArmorClass(true);

            // SFALL: The turn resumed after loading keeps the free move
            // points the game was saved with.
            if (combatFreeMoveLoaded != -1) {
                _combat_free_move = combatFreeMoveLoaded;
                combatFreeMoveLoaded = -1;
            } else {
                _combat_free_move = 2 * perkGetRank(gDude, PERK_BONUS_MOVE);
            }

            interfaceRenderActionPoints(gDude->data.critter.combat.ap, _combat_free_move);
        } else {
            soundContinueAll();
        }

        bool scriptOverrides = false;
        if (obj->sid != -1) {
            scriptSetObjects(obj->sid, nullptr, nullptr);
            scriptSetFixedParam(obj->sid, 4);
            scriptExecProc(obj->sid, SCRIPT_PROC_COMBAT);

            Script* scr;
            if (scriptGetScript(obj->sid, &scr) != -1) {
                scriptOverrides = scr->scriptOverrides;
            }

            if (_game_user_wants_to_quit == GAME_QUIT_REQUEST_END_COMBAT) {
                return -1;
            }
        }

        if (!scriptOverrides) {
            if (!reloadedDuringCombat && critterIsProne(obj)) {
                _combat_standup(obj);
            }

            if (obj == gDude) {
                gameUiEnable();
                _gmouse_3d_refresh();

                if (_gcsd != nullptr) {
                    _combat_attack_this(_gcsd->defender);
                }

                if (!reloadedDuringCombat) {
                    gCombatState |= COMBAT_STATE_PLAYER_TURN;
                }

                interfaceBarEndButtonsRenderGreenLights();

                // NOTE: Uninline.
                _combat_update_critters_in_los(false);

                if (_combat_highlight != 0) {
                    _combat_outline_on();
                }

                if (_combat_input() == -1) {
                    if (_combat_end_due_to_load == 0) {
                        gameUiDisable(1);
                        gameMouseSetCursor(MOUSE_CURSOR_WAIT_WATCH);
                        obj->data.critter.combat.damageLastTurn = 0;
                        interfaceBarEndButtonsRenderRedLights();
                        _combat_outline_off();
                        interfaceRenderActionPoints(-1, -1);
                        interfaceRenderArmorClass(true);
                    }
                    _combat_free_move = 0;
                    return -1;
                }
            } else {
                Rect rect;
                if (objectEnableOutline(obj, &rect) == 0) {
                    tileWindowRefreshRect(&rect, obj->elevation);
                }

                int retryMinAp = settings.combat_ai.npcs_try_to_spend_extra_ap;
                int lastRetryAp = 0;
                Object* target = _gcsd != nullptr ? _gcsd->defender : nullptr;
                while (true) {
                    _combat_ai(obj, target);
                    if (retryMinAp <= 0) {
                        break;
                    }
                    _combat_turn_run();
                    int remainingAp = obj->data.critter.combat.ap;
                    if ((obj->data.critter.combat.results & DAM_DEAD) != DAM_NONE
                        || remainingAp < retryMinAp
                        || remainingAp == lastRetryAp) {
                        break;
                    }
                    lastRetryAp = remainingAp;
                    target = nullptr;
                }
            }
        }

        // NOTE: Uninline.
        _combat_turn_run();

        if (obj == gDude) {
            gameUiDisable(1);
            gameMouseSetCursor(MOUSE_CURSOR_WAIT_WATCH);
            interfaceBarEndButtonsRenderRedLights();
            _combat_outline_off();
            interfaceRenderActionPoints(-1, -1);
            _combat_turn_obj = nullptr;
            interfaceRenderArmorClass(true);
            _combat_turn_obj = gDude;
        } else {
            Rect rect;
            if (objectDisableOutline(obj, &rect) == 0) {
                tileWindowRefreshRect(&rect, obj->elevation);
            }
        }
    }

    if ((gDude->data.critter.combat.results & DAM_DEAD) != DAM_NONE) {
        return -1;
    }

    if (obj != gDude || _combat_elev == gDude->elevation) {
        _combat_free_move = 0;
        return 0;
    }

    return -1;
}

static int combatTurnHooked(Object* obj, bool reloadedDuringCombat)
{
    if (scriptHooks_CombatTurnStart(obj, reloadedDuringCombat)) {
        _combat_turn_obj = obj;
        combatTurnHookResult = 0;
        return combatTurnHookResult;
    }

    combatTurnHookResult = _combat_turn(obj, reloadedDuringCombat);

    if (_combat_end_due_to_load != 0 && combatTurnHookResult == -1) {
        // don't call end combat hook on the "synthetic" player turn after reloading during combat
        return combatTurnHookResult;
    }

    if (scriptHooks_CombatTurnEnd(obj, combatTurnHookResult, reloadedDuringCombat)) {
        // Matches sfall: if the end-of-turn HOOK_COMBATTURN callback forces
        // combat termination, other hook scripts do not get a follow-up
        // arg0 == -1 notification. The only end-of-turn callback they saw was
        // the original engine result in `combatTurnHookResult`. If we want
        // cleaner semantics later, a possible follow-up is to emit an
        // additional HOOK_COMBATTURN call with arg0 == -1 here, but that would
        // be a deliberate compatibility deviation from sfall.
        combatTurnHookResult = -1;
    }
    return combatTurnHookResult;
}

static void queueGorisCombatBeginEndAnimation(Object* critter, CritterFrameId baseFrameId)
{
    reg_anim_clear(critter);
    reg_anim_begin(ANIMATION_REQUEST_RESERVED);
    animationRegisterAnimate(critter, ANIM_UP_STAIRS_RIGHT, -1);
    animationRegisterSetFrmId(critter, critterBuildGorisFrmId(critter, baseFrameId), -1);
    reg_anim_end();
}

static void waitForGorisAnimation(Object* critter)
{
    while (animationIsBusy(critter)) {
        _process_bk();
        scheduler.finishUpdate();
    }
}

// 0x422C60
static bool _combat_should_end()
{
    if (_list_com <= 1) {
        return true;
    }

    int index;
    for (index = 0; index < _list_com; index++) {
        if (_combat_list[index] == gDude) {
            break;
        }
    }

    if (index == _list_com) {
        return true;
    }

    int team = gDude->data.critter.combat.team;

    for (index = 0; index < _list_com; index++) {
        Object* critter = _combat_list[index];
        Object* critterWhoHitMe = critter->data.critter.combat.whoHitMe;
        if (critterWhoHitMe == nullptr) {
            continue;
        }

        // CE: Knocked-out targets leave the active combatant list and cannot
        // keep combat running through another critter's stale target pointer.
        if ((critterWhoHitMe->data.critter.combat.results & DAM_KNOCKED_OUT) != DAM_NONE) {
            continue;
        }

        // Match sfall's combat_should_end_check_fix: a different team alone
        // does not establish hostility. Check the critter's current target.
        bool targetAlive = (critterWhoHitMe->data.critter.combat.results & DAM_DEAD) == DAM_NONE;
        if (critter->data.critter.combat.team == team) {
            if ((critterWhoHitMe->data.critter.combat.maneuver & CRITTER_MANEUVER_DISENGAGING) == CRITTER_MANEUVER_NONE
                && targetAlive) {
                break;
            }
        } else {
            if (critterWhoHitMe->data.critter.combat.team == team || targetAlive) {
                break;
            }
        }
    }

    if (index == _list_com) {
        return true;
    }

    return false;
}

// 0x422D2C
void _combat(CombatStartData* csd)
{
    ScopedGameMode gm(GameMode::kCombat);
    testAgentHandleCombat(true, nullptr, 0);

    if (csd == nullptr
        || (csd->attacker == nullptr || csd->attacker->elevation == gElevation)
        || (csd->defender == nullptr || csd->defender->elevation == gElevation)) {
        bool wasInCombat = isInCombat();

        _combat_begin(nullptr);

        int curIndex;

        // If we loaded a save in combat, we need to force dude turn and then continue with the next combatant.
        if (wasInCombat) {
            if (combatTurnHooked(gDude, true) == -1) {
                curIndex = -1;
            } else {
                int index;
                for (index = 0; index < _list_com; index++) {
                    if (_combat_list[index] == gDude) {
                        break;
                    }
                }
                curIndex = index + 1;
            }
            _gcsd = nullptr;
        } else {
            Object* defender;
            Object* attacker;
            if (csd != nullptr) {
                defender = csd->defender;
                attacker = csd->attacker;
            } else {
                defender = nullptr;
                attacker = nullptr;
            }
            _combat_sequence_init(attacker, defender);
            _gcsd = csd;
            curIndex = 0;
        }

        do {
            if (curIndex == -1) {
                break;
            }

            for (; curIndex < _list_com; curIndex++) {
                _combat_set_move(_combat_list[curIndex]);

                // SFALL: The woken mark lasts until the critter's turn (see
                // `DAM_KNOCKOUT_WOKEN`).
                _combat_list[curIndex]->data.critter.combat.results &= ~DAM_KNOCKOUT_WOKEN;

                if (combatTurnHooked(_combat_list[curIndex], false) == -1) {
                    break;
                }

                if (_combat_ending_guy != nullptr) {
                    break;
                }

                _gcsd = nullptr;
            }

            if (curIndex < _list_com) {
                break;
            }

            _combat_sequence();
            curIndex = 0;
            _combatNumTurns += 1;
        } while (!_combat_should_end());

        if (_combat_end_due_to_load) {
            gameUiEnable();
            gameMouseSetMode(GAME_MOUSE_MODE_MOVE);
        } else {
            // CE: start Goris animation before iface animations to reduce wait time
            for (int index = 0; index < _list_total; index++) {
                Object* critter = _combat_list[index];
                if (ProtoId(critter) == CritterProtoTypeId::Goris && !critterIsDead(critter) && !_isLoadingGame()) {
                    if (animationIsBusy(critter)) {
                        waitForGorisAnimation(critter);
                    }

                    queueGorisCombatBeginEndAnimation(critter, kGorisRobeBaseFrameId);
                    break;
                }
            }
            _gmouse_disable_scrolling();
            interfaceBarEndButtonsHide(true);
            _gmouse_enable_scrolling();
            if (combatTurnHookResult >= 0) {
                scriptHooks_CombatTurnCombatEnd(_combat_turn_obj);
            }
            _combat_over();
            scriptsExecMapUpdateProc();
        }

        _combat_end_due_to_load = 0;

        if (_game_user_wants_to_quit == GAME_QUIT_REQUEST_END_COMBAT) {
            _game_user_wants_to_quit = GAME_QUIT_REQUEST_NONE;
        }
    }
}

// 0x422EC4
void attackInit(Attack* attack, Object* attacker, Object* defender, HitMode hitMode, HitLocation hitLocation)
{
    attack->attacker = attacker;
    attack->hitMode = hitMode;
    attack->weapon = critterGetWeaponForHitMode(attacker, hitMode);
    attack->attackHitLocation = HIT_LOCATION_TORSO;
    attack->attackerDamage = 0;
    attack->attackerFlags = DAM_NONE;
    attack->ammoQuantity = 0;
    attack->criticalMessageId = -1;
    attack->defender = defender;
    attack->tile = defender != nullptr ? defender->tile : -1;
    attack->defenderHitLocation = hitLocation;
    attack->defenderDamage = 0;
    attack->defenderFlags = DAM_NONE;
    attack->defenderKnockback = 0;
    attack->extrasLength = 0;
    attack->intendedTarget = defender;
}

// 0x422F3C
int _combat_attack(Object* attacker, Object* defender, HitMode hitMode, HitLocation hitLocation)
{
    gLastTargets[attacker] = defender;
    gLastAttackers[defender] = attacker;

    if (attacker != gDude && hitMode == HIT_MODE_PUNCH && randomBetween(1, 4) == 1) {
        const FrmId frmId = FrmId(attacker, ANIM_KICK_LEG);
        if (frmId.exist()) {
            hitMode = HIT_MODE_KICK;
        }
    }

    attackInit(&_main_ctd, attacker, defender, hitMode, hitLocation);
    debugPrint("computing attack...\n");

    if (attackCompute(&_main_ctd) == -1) {
        return -1;
    }

    if (_gcsd != nullptr) {
        _main_ctd.defenderDamage += _gcsd->damageBonus;

        if (_main_ctd.defenderDamage < _gcsd->minDamage) {
            _main_ctd.defenderDamage = _gcsd->minDamage;
        }

        if (_main_ctd.defenderDamage > _gcsd->maxDamage) {
            _main_ctd.defenderDamage = _gcsd->maxDamage;
        }

        if (_gcsd->overrideAttackResults) {
            // FIXME: looks like a bug, two different fields are used to set
            // one field.
            _main_ctd.defenderFlags = _gcsd->attackerResults;
            _main_ctd.defenderFlags = _gcsd->targetResults;
        }
    }

    bool aiming;
    if (_main_ctd.defenderHitLocation == HIT_LOCATION_TORSO || _main_ctd.defenderHitLocation == HIT_LOCATION_UNCALLED) {
        if (attacker == gDude) {
            interfaceGetCurrentHitMode(&hitMode, &aiming);
        } else {
            aiming = false;
        }
    } else {
        aiming = true;
    }

    int actionPoints = weaponGetActionPointCost(attacker, _main_ctd.hitMode, aiming);
    debugPrint("sequencing attack...\n");

    if (_action_attack(&_main_ctd) == -1) {
        return -1;
    }

    if (actionPoints > attacker->data.critter.combat.ap) {
        attacker->data.critter.combat.ap = 0;
    } else {
        attacker->data.critter.combat.ap -= actionPoints;
    }

    if (attacker == gDude) {
        interfaceRenderActionPoints(attacker->data.critter.combat.ap, _combat_free_move);
        critterSetWhoHitMe(attacker, defender);
    }

    // SFALL
    explosionSettingsReset();
    combatResetSpraySettings();

    _combat_call_display = 1;
    _combat_cleanup_enabled = 1;
    aiInfoSetLastTarget(attacker, defender);
    debugPrint("running attack...\n");

    return 0;
}

// Returns tile one step closer from [attacker] to [target]
//
// 0x423104
int _combat_bullet_start(const Object* attacker, const Object* target)
{
    Rotation rotation = tileGetRotationTo(attacker->tile, target->tile);
    return tileGetTileInDirection(attacker->tile, rotation, 1);
}

// 0x423128
static bool _check_ranged_miss(Attack* attack)
{
    int range = weaponGetRange(attack->attacker, attack->hitMode);
    int to = _tile_num_beyond(attack->attacker->tile, attack->defender->tile, range);

    Roll roll = Roll::Failure;
    Object* critter = attack->attacker;
    if (critter != nullptr) {
        int curr = attack->attacker->tile;
        while (curr != to) {
            _make_straight_path_func(attack->attacker, curr, to, nullptr, &critter, 32, objectShootBlockingAtHooked);
            if (critter != nullptr) {
                if ((critter->flags & OBJECT_SHOOT_THRU) == OBJECT_NONE) {
                    if (FrmId(critter).objectType() != OBJ_TYPE_CRITTER) {
                        roll = Roll::Success;
                        break;
                    }

                    if (critter != attack->defender) {
                        int v6 = attackDetermineToHit(attack->attacker, attack->attacker->tile, critter, attack->defenderHitLocation, attack->hitMode, true) / 3;
                        if (critterIsDead(critter)) {
                            v6 = 5;
                        }

                        if (randomBetween(1, 100) <= v6) {
                            roll = Roll::Success;
                            break;
                        }
                    }

                    curr = critter->tile;
                }
            }

            if (critter == nullptr) {
                break;
            }
        }
    }

    attack->defenderHitLocation = HIT_LOCATION_TORSO;

    if (rollIsFailure(roll) || critter == nullptr || (critter->flags & OBJECT_SHOOT_THRU) == OBJECT_NONE) {
        return false;
    }

    attack->defender = critter;
    attack->tile = critter->tile;
    attack->attackerFlags |= DAM_HIT;
    attack->defenderHitLocation = HIT_LOCATION_TORSO;
    attackComputeDamage(attack, 1, 2);
    return true;
}

// 0x423284
static int _shoot_along_path(Attack* attack, int endTile, int rounds, AnimationType anim)
{
    int remainingRounds = rounds;
    int roundsHitMainTarget = 0;
    int currentTile = attack->attacker->tile;

    Object* critter = attack->attacker;
    while (critter != nullptr) {
        if ((remainingRounds <= 0 && anim != ANIM_FIRE_CONTINUOUS) || currentTile == endTile || attack->extrasLength >= 6) {
            break;
        }

        _make_straight_path_func(attack->attacker, currentTile, endTile, nullptr, &critter, 32, objectShootBlockingAtHooked);

        if (critter != nullptr) {
            if (FrmId(critter).objectType() != OBJ_TYPE_CRITTER) {
                break;
            }

            int accuracy = attackDetermineToHit(attack->attacker, attack->attacker->tile, critter, HIT_LOCATION_TORSO, attack->hitMode, true);
            if (anim == ANIM_FIRE_CONTINUOUS) {
                remainingRounds = 1;
            }

            int roundsHit = 0;
            while (randomBetween(1, 100) <= accuracy && remainingRounds > 0) {
                remainingRounds -= 1;
                roundsHit += 1;
            }

            if (roundsHit != 0) {
                if (critter == attack->defender) {
                    roundsHitMainTarget += roundsHit;
                } else {
                    int index;
                    for (index = 0; index < attack->extrasLength; index += 1) {
                        if (critter == attack->extras[index]) {
                            break;
                        }
                    }

                    attack->extrasHitLocation[index] = HIT_LOCATION_TORSO;
                    attack->extras[index] = critter;
                    attackInit(&_shoot_ctd, attack->attacker, critter, attack->hitMode, HIT_LOCATION_TORSO);
                    _shoot_ctd.attackerFlags |= DAM_HIT;
                    attackComputeDamage(&_shoot_ctd, roundsHit, 2);

                    if (index == attack->extrasLength) {
                        attack->extrasDamage[index] = _shoot_ctd.defenderDamage;
                        attack->extrasFlags[index] = _shoot_ctd.defenderFlags;
                        attack->extrasKnockback[index] = _shoot_ctd.defenderKnockback;
                        attack->extrasLength++;
                    } else {
                        if (anim == ANIM_FIRE_BURST) {
                            attack->extrasDamage[index] += _shoot_ctd.defenderDamage;
                            attack->extrasFlags[index] |= _shoot_ctd.defenderFlags;
                            attack->extrasKnockback[index] += _shoot_ctd.defenderKnockback;
                        }
                    }
                }
            }

            currentTile = critter->tile;
        }
    }

    if (anim == ANIM_FIRE_CONTINUOUS) {
        roundsHitMainTarget = 0;
    }

    return roundsHitMainTarget;
}

// 0x423488 compute_spray
static Roll _compute_spray(Attack* attack, int accuracy, int* roundsHitMainTargetPtr, int* roundsFiredPtr, AnimationType anim)
{
    *roundsHitMainTargetPtr = 0;

    int currentAmmo = ammoGetQuantity(attack->weapon);
    int burstRounds = weaponGetBurstRounds(attack->weapon);
    int ammoCostPerRound = scriptHooks_AmmoCost(attack->weapon, burstRounds, 1, AMMO_COST_HOOK_BURST_ROUNDS);

    if (ammoCostPerRound == 0) {
        *roundsFiredPtr = currentAmmo > 0 ? burstRounds : 0;
    } else {
        int roundsFired = currentAmmo / ammoCostPerRound;
        if (roundsFired > burstRounds) {
            roundsFired = burstRounds;
        }

        if (roundsFired == 0 && currentAmmo > 0) {
            // In theory this means there's not enough ammo for a shot, but it's "too late" to stop the attack,
            // so we fire anyway.  if check_weapon_ammo_cost=1 (default), the attack will be prevented before
            // getting here.
            roundsFired = 1;
        }

        *roundsFiredPtr = roundsFired;
    }

    int ammoQuantity = *roundsFiredPtr;

    int criticalChance = critterGetStat(attack->attacker, STAT_CRITICAL_CHANCE);
    Roll roll = randomRoll(accuracy, criticalChance, nullptr, RollCheckEvent::AttackHit);

    if (roll == Roll::CriticalFailure) {
        return roll;
    }

    if (roll == Roll::CriticalSuccess) {
        accuracy += 20;
    }

    int leftRounds;
    int mainTargetRounds;
    int centerRounds;
    int rightRounds;
    if (anim == ANIM_FIRE_BURST) {
        // SFALL: Burst mod.
        if (gBurstModEnabled || gBurstModScriptOverride) {
            mainTargetRounds = burstModComputeRounds(ammoQuantity, &centerRounds, &leftRounds, &rightRounds);
        } else {
            centerRounds = ammoQuantity / 3;
            if (centerRounds == 0) {
                centerRounds = 1;
            }

            leftRounds = ammoQuantity / 3;
            rightRounds = ammoQuantity - centerRounds - leftRounds;
            mainTargetRounds = centerRounds / 2;
            if (mainTargetRounds == 0) {
                mainTargetRounds = 1;
                centerRounds -= 1;
            }
        }
    } else {
        leftRounds = 1;
        mainTargetRounds = 1;
        centerRounds = 1;
        rightRounds = 1;
    }

    for (int index = 0; index < mainTargetRounds; index += 1) {
        if (rollIsSuccess(randomRoll(accuracy, 0, nullptr, RollCheckEvent::BurstBulletHit))) {
            *roundsHitMainTargetPtr += 1;
        }
    }

    if (*roundsHitMainTargetPtr == 0 && _check_ranged_miss(attack)) {
        *roundsHitMainTargetPtr = 1;
    }

    int range = weaponGetRange(attack->attacker, attack->hitMode);
    int mainTargetEndTile = _tile_num_beyond(attack->attacker->tile, attack->defender->tile, range);
    *roundsHitMainTargetPtr += _shoot_along_path(attack, mainTargetEndTile, centerRounds - *roundsHitMainTargetPtr, anim);

    int centerTile;
    if (objectGetDistanceBetween(attack->attacker, attack->defender) <= 3) {
        centerTile = _tile_num_beyond(attack->attacker->tile, attack->defender->tile, 3);
    } else {
        centerTile = attack->defender->tile;
    }

    Rotation rotation = tileGetRotationTo(centerTile, attack->attacker->tile);

    int leftTile = tileGetTileInDirection(centerTile, (rotation + 1) % ROTATION_COUNT, 1);
    int leftEndTile = _tile_num_beyond(attack->attacker->tile, leftTile, range);
    *roundsHitMainTargetPtr += _shoot_along_path(attack, leftEndTile, leftRounds, anim);

    int rightTile = tileGetTileInDirection(centerTile, (rotation + 5) % ROTATION_COUNT, 1);
    int rightEndTile = _tile_num_beyond(attack->attacker->tile, rightTile, range);
    *roundsHitMainTargetPtr += _shoot_along_path(attack, rightEndTile, rightRounds, anim);

    if (roll != Roll::Failure || (*roundsHitMainTargetPtr <= 0 && attack->extrasLength <= 0)) {
        if (rollIsSuccess(roll) && *roundsHitMainTargetPtr == 0 && attack->extrasLength == 0) {
            roll = Roll::Failure;
        }
    } else {
        roll = Roll::Success;
    }

    return roll;
}

// 0x423714
static int attackComputeEnhancedKnockout(Attack* attack)
{
    if (weaponGetPerk(attack->weapon) == PERK_WEAPON_ENHANCED_KNOCKOUT) {
        int difficulty = critterGetStat(attack->attacker, STAT_STRENGTH) - 8;
        int chance = randomBetween(1, 100);
        if (chance <= difficulty) {
            Object* weapon = nullptr;
            if (attack->defender != gDude) {
                weapon = critterGetWeaponForHitMode(attack->defender, HIT_MODE_RIGHT_WEAPON_PRIMARY);
            }

            if ((_attackFindInvalidFlags(attack->defender, weapon) & DAM_KNOCKED_OUT) == DAM_NONE) {
                attack->defenderFlags |= DAM_KNOCKED_OUT;
            }
        }
    }

    return 0;
}

// 0x42378C
static int attackCompute(Attack* attack)
{
    int range = weaponGetRange(attack->attacker, attack->hitMode);
    int distance = objectGetDistanceBetween(attack->attacker, attack->defender);

    if (range < distance) {
        return -1;
    }

    AnimationType anim = critterGetAnimationForHitMode(attack->attacker, attack->hitMode);
    int accuracy = attackDetermineToHit(attack->attacker, attack->attacker->tile, attack->defender, attack->defenderHitLocation, attack->hitMode, true);

    bool isGrenade = false;
    DamageType damageType = weaponGetDamageType(attack->attacker, attack->weapon);
    // SFALL
    if (anim == ANIM_THROW_ANIM && (damageType == explosionGetDamageType() || damageType == DAMAGE_TYPE_PLASMA || damageType == DAMAGE_TYPE_EMP)) {
        isGrenade = true;
    }

    if (attack->defenderHitLocation == HIT_LOCATION_UNCALLED) {
        attack->defenderHitLocation = HIT_LOCATION_TORSO;
    }

    AttackType attackType = weaponGetAttackTypeForHitMode(attack->weapon, attack->hitMode);
    int roundsHitMainTarget = 1;
    int damageMultiplier = 2;
    int roundsFired = 1;

    Roll roll;

    if (anim == ANIM_FIRE_BURST || anim == ANIM_FIRE_CONTINUOUS) {
        roll = _compute_spray(attack, accuracy, &roundsHitMainTarget, &roundsFired, anim);
    } else {
        int chance = critterGetStat(attack->attacker, STAT_CRITICAL_CHANCE);
        roll = randomRoll(accuracy, chance - hit_location_penalty[attack->defenderHitLocation], nullptr, RollCheckEvent::AttackHit);
    }

    if (roll == Roll::Failure) {
        if (traitIsSelectedAndActive(TRAIT_JINXED) || perkHasRank(gDude, PERK_JINXED)) {
            if (randomBetween(0, 1) == 1) {
                roll = Roll::CriticalFailure;
            }
        }
    }

    if (roll == Roll::Success) {
        if ((attackType == ATTACK_TYPE_MELEE || attackType == ATTACK_TYPE_UNARMED) && attack->attacker == gDude) {
            if (perkHasRank(attack->attacker, PERK_SLAYER)) {
                roll = Roll::CriticalSuccess;
            }

            if (perkHasRank(gDude, PERK_SILENT_DEATH)
                && !_is_hit_from_front(gDude, attack->defender)
                && dudeHasState(DUDE_STATE_SNEAKING)
                && gDude != attack->defender->data.critter.combat.whoHitMe) {
                damageMultiplier = 4;
            }

            // SFALL
            int bonusCriticalChance = unarmedGetBonusCriticalChance(attack->hitMode);
            if (bonusCriticalChance != 0) {
                if (randomBetween(1, 100) <= bonusCriticalChance) {
                    roll = Roll::CriticalSuccess;
                }
            }
        }
    }

    if (attackType == ATTACK_TYPE_RANGED && roll == Roll::Success && attack->attacker == gDude) {
        if (perkGetRank(gDude, PERK_SNIPER) != 0) {
            int d10 = randomBetween(1, 10);
            int luck = critterGetStat(gDude, STAT_LUCK);
            if (d10 <= luck) {
                roll = Roll::CriticalSuccess;
            }
        }
    }

    roll = scriptHooks_AfterHitRoll(attack->attacker, &(attack->defender), &(attack->defenderHitLocation), accuracy, roll);

    if (ammoGetCapacity(attack->weapon) > 0) {
        int rounds = 1;
        AmmoCostHookType hookType = AMMO_COST_HOOK_SINGLE_SHOT;

        if (anim == ANIM_FIRE_BURST || anim == ANIM_FIRE_CONTINUOUS) {
            rounds = roundsFired;
            hookType = AMMO_COST_HOOK_BURST_SHOT;
        }

        attack->ammoQuantity = rounds;

        if (weaponComputeAmmoCost(attack->weapon, &(attack->ammoQuantity)) == -1) {
            return -1;
        }

        attack->ammoQuantity = scriptHooks_AmmoCost(attack->weapon, rounds, attack->ammoQuantity, hookType);
    } else if (attackType == ATTACK_TYPE_RANGED) {
        attack->ammoQuantity = roundsFired;
    }

    switch (roll) {
    case Roll::CriticalSuccess:
        damageMultiplier = attackComputeCriticalHit(attack);

        // SFALL: Fix Silent Death bonus not being applied to critical hits.
        if ((attackType == ATTACK_TYPE_MELEE || attackType == ATTACK_TYPE_UNARMED) && attack->attacker == gDude) {
            if (perkHasRank(gDude, PERK_SILENT_DEATH)
                && !_is_hit_from_front(gDude, attack->defender)
                && dudeHasState(DUDE_STATE_SNEAKING)
                && gDude != attack->defender->data.critter.combat.whoHitMe) {
                damageMultiplier *= 2;
            }
        }
        // FALLTHROUGH
    case Roll::Success:
        attack->attackerFlags |= DAM_HIT;
        attackComputeEnhancedKnockout(attack);
        attackComputeDamage(attack, roundsHitMainTarget, damageMultiplier);
        break;
    case Roll::Failure:
        if (attackType == ATTACK_TYPE_RANGED || attackType == ATTACK_TYPE_THROW) {
            _check_ranged_miss(attack);
        }
        break;
    case Roll::CriticalFailure:
        attackComputeCriticalFailure(attack);
        break;
    }

    if (attackType == ATTACK_TYPE_RANGED || attackType == ATTACK_TYPE_THROW) {
        if ((attack->attackerFlags & (DAM_HIT | DAM_CRITICAL)) == 0) {
            int tile;
            if (isGrenade) {
                int throwDistance = randomBetween(1, distance / 2);
                if (throwDistance == 0) {
                    throwDistance = 1;
                }

                Rotation rotation = static_cast<Rotation>(randomBetween(ROTATION_FIRST, ROTATION_LAST));
                tile = tileGetTileInDirection(attack->defender->tile, rotation, throwDistance);
            } else {
                tile = _tile_num_beyond(attack->attacker->tile, attack->defender->tile, range);
            }

            attack->tile = tile;

            Object* accidentalTarget = attack->defender;
            _make_straight_path_func(accidentalTarget, attack->defender->tile, attack->tile, nullptr, &accidentalTarget, 32, objectShootBlockingAtHooked);
            if (accidentalTarget != nullptr && accidentalTarget != attack->defender) {
                attack->tile = accidentalTarget->tile;
            } else {
                accidentalTarget = _obj_blocking_at(nullptr, attack->tile, attack->defender->elevation);
            }

            if (accidentalTarget != nullptr && (accidentalTarget->flags & OBJECT_SHOOT_THRU) == OBJECT_NONE) {
                attack->attackerFlags |= DAM_HIT;
                attack->defender = accidentalTarget;
                attackComputeDamage(attack, 1, 2);
            }
        }
    }

    // SFALL
    if ((damageType == explosionGetDamageType() || isGrenade) && ((attack->attackerFlags & DAM_HIT) != DAM_NONE || (attack->attackerFlags & DAM_CRITICAL) == DAM_NONE)) {
        _compute_explosion_on_extras(attack, 0, isGrenade, 0);
    } else {
        if ((attack->attackerFlags & DAM_EXPLODE) != DAM_NONE) {
            _compute_explosion_on_extras(attack, 1, isGrenade, 0);
        }
    }

    attackComputeDeathFlags(attack);

    return 0;
}

// compute_explosion_on_extras
// 0x423C10
void _compute_explosion_on_extras(Attack* attack, bool isFromAttacker, bool isGrenade, bool noDamage, int hookEvent)
{
    Object* targetObj;

    if (isFromAttacker) {
        targetObj = attack->attacker;
    } else {
        if ((attack->attackerFlags & DAM_HIT) != DAM_NONE) {
            targetObj = attack->defender;
        } else {
            targetObj = nullptr;
        }
    }

    int explosionTile;
    if (targetObj != nullptr) {
        explosionTile = targetObj->tile;
    } else {
        explosionTile = attack->tile;
    }

    if (explosionTile == -1) {
        debugPrint("\nError: compute_explosion_on_extras: Called with bad target/tileNum");
        return;
    }

    int ringTileIdx;
    int radius = 0;
    Rotation rotation = ROTATION_FIRST;
    int tile = -1;
    int ringFirstTile = explosionTile;

    // SFALL
    int maxTargets = explosionGetMaxTargets();
    // Check adjacent tiles for possible targets, going ring-by-ring
    while (attack->extrasLength < maxTargets) {
        if (radius != 0 && (tile == -1 || (tile = tileGetTileInDirection(tile, rotation, 1)) != ringFirstTile)) {
            ringTileIdx++;
            if (ringTileIdx % radius == 0) { // the larger the radius, the slower we rotate
                rotation = rotation + 1;
                if (rotation == ROTATION_COUNT) {
                    rotation = ROTATION_NE;
                }
            }
        } else {
            radius++; // go to the next ring
            if (isGrenade && weaponGetGrenadeExplosionRadius(attack->weapon) < radius) {
                tile = -1;
            } else if (isGrenade || weaponGetRocketExplosionRadius(attack->weapon) >= radius) {
                tile = tileGetTileInDirection(ringFirstTile, ROTATION_NE, 1);
            } else {
                tile = -1;
            }

            ringFirstTile = tile;
            rotation = ROTATION_SE;
            ringTileIdx = 0;
        }

        if (tile == -1) {
            break;
        }

        Object* obstacle = _obj_blocking_at(targetObj, tile, attack->attacker->elevation);
        if (hookEvent >= 0) {
            obstacle = scriptHooks_OnExplosion(hookEvent, attack->attacker, attack->tile, tile, obstacle, targetObj, isGrenade);
        }
        if (obstacle != nullptr
            && FrmId(obstacle).objectType() == OBJ_TYPE_CRITTER
            && (obstacle->data.critter.combat.results & DAM_DEAD) == DAM_NONE
            && (obstacle->flags & OBJECT_SHOOT_THRU) == OBJECT_NONE
            && !_combat_is_shot_blocked(obstacle, obstacle->tile, explosionTile, nullptr, nullptr)) {
            if (obstacle == attack->attacker) {
                attack->attackerFlags &= ~DAM_HIT;
                attackComputeDamage(attack, 1, 2);
                attack->attackerFlags |= DAM_HIT;
                attack->attackerFlags |= DAM_BACKWASH;
            } else {
                int index;
                for (index = 0; index < attack->extrasLength; index++) {
                    if (attack->extras[index] == obstacle) {
                        break;
                    }
                }

                if (index == attack->extrasLength) {
                    attack->extrasHitLocation[index] = HIT_LOCATION_TORSO;
                    attack->extras[index] = obstacle;
                    attackInit(&_explosion_ctd, attack->attacker, obstacle, attack->hitMode, HIT_LOCATION_TORSO);
                    if (!noDamage) {
                        _explosion_ctd.attackerFlags |= DAM_HIT;
                        attackComputeDamage(&_explosion_ctd, 1, 2);
                    }

                    attack->extrasDamage[index] = _explosion_ctd.defenderDamage;
                    attack->extrasFlags[index] = _explosion_ctd.defenderFlags;
                    attack->extrasKnockback[index] = _explosion_ctd.defenderKnockback;
                    attack->extrasLength += 1;
                }
            }
        }
    }
}

// 0x423EB4
static int attackComputeCriticalHit(Attack* attack)
{
    Object* defender = attack->defender;
    const ProtoId& defenderProtoId = defender;
    if (defender != nullptr && critterFlagCheck(defenderProtoId, CRITTER_INVULNERABLE)) {
        return 2;
    }

    if (defender != nullptr && defenderProtoId.objectType() != OBJ_TYPE_CRITTER) {
        return 2;
    }

    attack->attackerFlags |= DAM_CRITICAL;

    int chance = randomBetween(1, 100);

    chance += critterGetStat(attack->attacker, STAT_BETTER_CRITICALS);

    CriticalEffect effect;
    if (chance <= 20)
        effect = CRITICAL_EFFECT_1;
    else if (chance <= 45)
        effect = CRITICAL_EFFECT_2;
    else if (chance <= 70)
        effect = CRITICAL_EFFECT_3;
    else if (chance <= 90)
        effect = CRITICAL_EFFECT_4;
    else if (chance <= 100)
        effect = CRITICAL_EFFECT_5;
    else
        effect = CRITICAL_EFFECT_6;

    CriticalHitDescription* criticalHitDescription;
    if (defender == gDude) {
        criticalHitDescription = &(gPlayerCriticalHitTable[attack->defenderHitLocation][effect]);
    } else {
        KillType killType = critterGetKillType(defender);
        criticalHitDescription = &(gCriticalHitTables[killType][attack->defenderHitLocation][effect]);
    }

    attack->defenderFlags |= criticalHitDescription->flags;

    // NOTE: Original code is slightly different, it does not set message in
    // advance, instead using "else" statement.
    attack->criticalMessageId = criticalHitDescription->messageId;

    if (criticalHitDescription->massiveCriticalStat != -1) {
        if (rollIsFailure(statRoll(defender, criticalHitDescription->massiveCriticalStat, criticalHitDescription->massiveCriticalStatModifier, nullptr))) {
            attack->defenderFlags |= criticalHitDescription->massiveCriticalFlags;
            attack->criticalMessageId = criticalHitDescription->massiveCriticalMessageId;
        }
    }

    if ((attack->defenderFlags & DAM_CRIP_RANDOM) != DAM_NONE) {
        // NOTE: Uninline.
        _do_random_cripple(&(attack->defenderFlags));
    }

    if (weaponGetPerk(attack->weapon) == PERK_WEAPON_ENHANCED_KNOCKOUT) {
        attack->defenderFlags |= DAM_KNOCKED_OUT;
    }

    Object* weapon = nullptr;
    if (defender != gDude) {
        weapon = critterGetWeaponForHitMode(defender, HIT_MODE_RIGHT_WEAPON_PRIMARY);
    }

    Dam flags = _attackFindInvalidFlags(defender, weapon);
    attack->defenderFlags &= ~flags;

    return criticalHitDescription->damageMultiplier;
}

// 0x424088
static Dam _attackFindInvalidFlags(Object* critter, Object* item)
{
    Dam flags = DAM_NONE;
    const ProtoId& critterProtoId = critter;
    if (critterProtoId.objectType() == OBJ_TYPE_CRITTER && critterFlagCheck(critterProtoId, CRITTER_NO_DROP)) {
        flags |= DAM_DROP;
    }

    if (item != nullptr && itemIsHidden(item)) {
        flags |= DAM_DROP;
    }

    return flags;
}

// 0x4240DC
static int attackComputeCriticalFailure(Attack* attack)
{
    attack->attackerFlags &= ~DAM_HIT;

    if (attack->attacker != nullptr && critterFlagCheck(attack->attacker, CRITTER_INVULNERABLE)) {
        return 0;
    }

    if (attack->attacker == gDude) {
        unsigned int gameTime = gameTimeGetTime();
        if (!gRemoveCriticalTimeLimits && gameTime / GAME_TIME_TICKS_PER_DAY < 6) {
            return 0;
        }
    }

    AttackType attackType = weaponGetAttackTypeForHitMode(attack->weapon, attack->hitMode);
    int criticalFailureTableIndex = weaponGetCriticalFailureType(attack->weapon);
    if (criticalFailureTableIndex == -1) {
        criticalFailureTableIndex = 0;
    }

    int chance = randomBetween(1, 100) - 5 * (critterGetStat(attack->attacker, STAT_LUCK) - 5);

    int effect;
    if (chance <= 20)
        effect = 0;
    else if (chance <= 50)
        effect = 1;
    else if (chance <= 75)
        effect = 2;
    else if (chance <= 95)
        effect = 3;
    else
        effect = 4;

    Dam flags = _cf_table[criticalFailureTableIndex][effect];
    if (flags == DAM_NONE) {
        return 0;
    }

    attack->attackerFlags |= DAM_CRITICAL;
    attack->attackerFlags |= flags;

    Dam invalidFlags = _attackFindInvalidFlags(attack->attacker, attack->weapon);
    attack->attackerFlags &= ~invalidFlags;

    if ((attack->attackerFlags & DAM_HIT_SELF) != DAM_NONE) {
        int rounds = attackType == ATTACK_TYPE_RANGED ? attack->ammoQuantity : 1;
        attackComputeDamage(attack, rounds, 2);
    } else if ((attack->attackerFlags & DAM_EXPLODE) != DAM_NONE) {
        attackComputeDamage(attack, 1, 2);
    }

    if ((attack->attackerFlags & DAM_HURT_SELF) != DAM_NONE) {
        attack->attackerDamage += randomBetween(1, 5);
    }

    if ((attack->attackerFlags & DAM_LOSE_TURN) != DAM_NONE) {
        attack->attacker->data.critter.combat.ap = 0;
    }

    if ((attack->attackerFlags & DAM_LOSE_AMMO) != DAM_NONE) {
        if (attackType == ATTACK_TYPE_RANGED) {
            attack->ammoQuantity = ammoGetQuantity(attack->weapon);
        } else {
            attack->attackerFlags &= ~DAM_LOSE_AMMO;
        }
    }

    if ((attack->attackerFlags & DAM_CRIP_RANDOM) != DAM_NONE) {
        // NOTE: Uninline.
        _do_random_cripple(&(attack->attackerFlags));
    }

    if ((attack->attackerFlags & DAM_RANDOM_HIT) != DAM_NONE) {
        attack->defender = _combat_ai_random_target(attack);
        if (attack->defender != nullptr) {
            attack->attackerFlags |= DAM_HIT;
            attack->defenderHitLocation = HIT_LOCATION_TORSO;
            attack->attackerFlags &= ~DAM_CRITICAL;

            int rounds = attackType == ATTACK_TYPE_RANGED ? attack->ammoQuantity : 1;
            attackComputeDamage(attack, rounds, 2);
        } else {
            attack->defender = attack->intendedTarget;
        }

        if (attack->defender != nullptr) {
            attack->tile = attack->defender->tile;
        }
    }

    return 0;
}

// 0x42432C
static void _do_random_cripple(Dam* flagsPtr)
{
    *flagsPtr &= ~DAM_CRIP_RANDOM;

    switch (randomBetween(0, 3)) {
    case 0:
        *flagsPtr |= DAM_CRIP_LEG_LEFT;
        break;
    case 1:
        *flagsPtr |= DAM_CRIP_LEG_RIGHT;
        break;
    case 2:
        *flagsPtr |= DAM_CRIP_ARM_LEFT;
        break;
    case 3:
        *flagsPtr |= DAM_CRIP_ARM_RIGHT;
        break;
    }
}

// 0x42436C
int _determine_to_hit(Object* attacker, Object* defender, HitLocation hitLocation, HitMode hitMode)
{
    return attackDetermineToHit(attacker, attacker->tile, defender, hitLocation, hitMode, true);
}

// 0x424380
int _determine_to_hit_no_range(Object* attacker, Object* defender, HitLocation hitLocation, HitMode hitMode, unsigned char* a5)
{
    return attackDetermineToHit(attacker, attacker->tile, defender, hitLocation, hitMode, false);
}

// 0x424394
int _determine_to_hit_from_tile(Object* attacker, int tile, Object* defender, HitLocation hitLocation, HitMode hitMode)
{
    return attackDetermineToHit(attacker, tile, defender, hitLocation, hitMode, true);
}

// determine_to_hit
// 0x4243A8
static int attackDetermineToHit(Object* attacker, int tile, Object* defender, HitLocation hitLocation, HitMode hitMode, bool useDistance)
{
    Object* weapon = critterGetWeaponForHitMode(attacker, hitMode);

    bool targetIsCritter = defender != nullptr
        ? FrmId(defender).objectType() == OBJ_TYPE_CRITTER
        : false;

    bool isRangedWeapon = false;

    int toHit;
    if (weapon == nullptr || isUnarmedHitMode(hitMode)) {
        toHit = skillGetValue(attacker, SKILL_UNARMED);
    } else {
        toHit = weaponGetSkillValue(attacker, hitMode);

        AttackType attackType = weaponGetAttackTypeForHitMode(weapon, hitMode);
        if (attackType == ATTACK_TYPE_RANGED || attackType == ATTACK_TYPE_THROW) {
            isRangedWeapon = true;

            int perceptionBonusMult = 0;
            int minEffectiveDist = 0;

            Perk weaponPerk = weaponGetPerk(weapon);
            switch (weaponPerk) {
            case PERK_WEAPON_LONG_RANGE:
                perceptionBonusMult = perkGetWeaponLongRangeBonus();
                break;
            case PERK_WEAPON_SCOPE_RANGE:
                perceptionBonusMult = perkGetWeaponScopeRangeBonus();
                minEffectiveDist = perkGetWeaponScopeRangePenalty();
                break;
            default:
                perceptionBonusMult = 2;
                break;
            }

            int perception = critterGetStat(attacker, STAT_PERCEPTION);

            // SFALL: Fix Sharpshooter.
            if (attacker == gDude) {
                perception += 2 * perkGetRank(gDude, PERK_SHARPSHOOTER);
            }

            int distanceMod = 0;
            // SFALL: Fix for `determine_to_hit_func` function taking distance
            // into account when called from `determine_to_hit_no_range`.
            if (defender != nullptr && useDistance) {
                distanceMod = objectGetDistanceBetweenTiles(attacker, tile, defender, defender->tile);
            } else {
                distanceMod = 0;
            }

            if (distanceMod >= minEffectiveDist) {
                int perceptionBonus = attacker == gDude && !fo1HitChance
                    ? perceptionBonusMult * (perception - 2)
                    : perceptionBonusMult * perception;

                distanceMod -= perceptionBonus;
            } else {
                distanceMod += minEffectiveDist;
            }

            if (distanceMod < -2 * perception) {
                distanceMod = -2 * perception;
            }

            if (distanceMod >= 0) {
                if ((attacker->data.critter.combat.results & DAM_BLIND) != DAM_NONE) {
                    distanceMod *= -12;
                } else {
                    distanceMod *= -4;
                }
            } else {
                distanceMod *= -4;
            }

            if (useDistance || distanceMod > 0) {
                toHit += distanceMod;
            }

            int numCrittersInLof = 0;

            if (defender != nullptr && useDistance) {
                _combat_is_shot_blocked(attacker, tile, defender->tile, defender, &numCrittersInLof);
            }

            toHit -= 10 * numCrittersInLof;
        }

        if (attacker == gDude && traitIsSelectedAndActive(TRAIT_ONE_HANDER)) {
            if (weaponIsTwoHanded(weapon)) {
                toHit -= 40;
            } else {
                toHit += 20;
            }
        }

        int minStrength = weaponGetMinStrengthRequired(weapon);
        int minStrengthMod = minStrength - critterGetStat(attacker, STAT_STRENGTH);
        if (attacker == gDude && perkGetRank(gDude, PERK_WEAPON_HANDLING) != 0) {
            minStrengthMod -= perkGetWeaponHandlingBonus();
        }

        if (minStrengthMod > 0) {
            toHit -= 20 * minStrengthMod;
        }

        if (weaponGetPerk(weapon) == PERK_WEAPON_ACCURATE) {
            toHit += perkGetWeaponAccurateBonus();
        }
    }

    if (targetIsCritter && defender != nullptr) {
        int armorClass = critterGetStat(defender, STAT_ARMOR_CLASS);
        armorClass += weaponGetAmmoArmorClassModifier(weapon);
        if (armorClass < 0) {
            armorClass = 0;
        }

        toHit -= armorClass;
    }

    if (isRangedWeapon) {
        toHit += hit_location_penalty[hitLocation];
    } else {
        toHit += hit_location_penalty[hitLocation] / 2;
    }

    if (defender != nullptr && (defender->flags & OBJECT_MULTIHEX) != OBJECT_NONE) {
        toHit += 15;
    }

    if (attacker == gDude) {
        int lightIntensity;
        if (defender != nullptr) {
            lightIntensity = objectGetLightIntensity(defender);
            if (weaponGetPerk(weapon) == PERK_WEAPON_NIGHT_SIGHT) {
                lightIntensity = 65536;
            }
        } else {
            lightIntensity = 0;
        }

        if (lightIntensity <= 26214)
            toHit -= 40;
        else if (lightIntensity <= 39321)
            toHit -= 25;
        else if (lightIntensity <= 52428)
            toHit -= 10;
    }

    if (_gcsd != nullptr) {
        toHit += _gcsd->accuracyBonus;
    }

    if ((attacker->data.critter.combat.results & DAM_BLIND) != DAM_NONE) {
        toHit -= 25;
    }

    if (targetIsCritter && defender != nullptr && (defender->data.critter.combat.results & (DAM_KNOCKED_OUT | DAM_KNOCKED_DOWN)) != DAM_NONE) {
        toHit += 40;
    }

    if (attacker->data.critter.combat.team != gDude->data.critter.combat.team) {
        switch (settings.preferences.combat_difficulty) {
        case COMBAT_DIFFICULTY_EASY:
            toHit -= 20;
            break;
        case COMBAT_DIFFICULTY_HARD:
            toHit += 20;
            break;
        case COMBAT_DIFFICULTY_NORMAL:
            break;
        }
    }

    int hitChanceMax = gCombatHitChanceMax;
    int hitChanceMod = gCombatBaseHitChanceMod;
    auto hcIt = gCritterHitChanceMods.find(attacker);
    if (hcIt != gCritterHitChanceMods.end()) {
        hitChanceMax = hcIt->second.maxPercentage;
        hitChanceMod = hcIt->second.mod;
    }
    toHit += hitChanceMod;

    int toHitUncapped = toHit;
    if (toHit > hitChanceMax) {
        toHit = hitChanceMax;
    }

    if (toHit < -100) {
        debugPrint("Whoa! Bad skill value in determine_to_hit!\n");
    }

    toHit = scriptHooks_ToHit(attacker, defender, tile, hitMode, hitLocation, toHit, toHitUncapped, useDistance);
    return toHit;
}

// 0x4247B8
static void attackComputeDamage(Attack* attack, int numRounds, int baseDamageMult)
{
    int* damagePtr;
    Object* critter;
    Dam* flagsPtr;
    int* knockbackDistancePtr;

    if ((attack->attackerFlags & DAM_HIT) != DAM_NONE) {
        damagePtr = &(attack->defenderDamage);
        critter = attack->defender;
        flagsPtr = &(attack->defenderFlags);
        knockbackDistancePtr = &(attack->defenderKnockback);
    } else {
        damagePtr = &(attack->attackerDamage);
        critter = attack->attacker;
        flagsPtr = &(attack->attackerFlags);
        knockbackDistancePtr = nullptr;
    }

    *damagePtr = 0;

    if (FrmId(critter).objectType() != OBJ_TYPE_CRITTER) {
        // This is to match sfall behavior as it wraps attackComputeDamage call and always invokes hook, even in this case.
        scriptHooks_ComputeDamage(attack, numRounds, baseDamageMult);
        return;
    }

    DamageType damageType = weaponGetDamageType(attack->attacker, attack->weapon);
    int damageThreshold = critterGetStat(critter, STAT_DAMAGE_THRESHOLD + damageType);
    int damageResistance = critterGetStat(critter, STAT_DAMAGE_RESISTANCE + damageType);

    if ((*flagsPtr & DAM_BYPASS) != 0 && damageType != DAMAGE_TYPE_EMP) {
        damageThreshold = 20 * damageThreshold / 100;
        damageResistance = 20 * damageResistance / 100;
    } else {
        // SFALL
        if (weaponGetPerk(attack->weapon) == PERK_WEAPON_PENETRATE
            || unarmedIsPenetrating(attack->hitMode)) {
            damageThreshold = 20 * damageThreshold / 100;
        }

        if (attack->attacker == gDude && traitIsSelectedAndActive(TRAIT_FINESSE)) {
            damageResistance += 30;
        }
    }

    int damageBonus;
    if (attack->attacker == gDude && weaponGetAttackTypeForHitMode(attack->weapon, attack->hitMode) == ATTACK_TYPE_RANGED) {
        damageBonus = 2 * perkGetRank(gDude, PERK_BONUS_RANGED_DAMAGE);
    } else {
        damageBonus = 0;
    }

    int difficultyDamagePercent = 100;
    if (attack->attacker->data.critter.combat.team != gDude->data.critter.combat.team) {
        switch (settings.preferences.combat_difficulty) {
        case COMBAT_DIFFICULTY_EASY:
            difficultyDamagePercent = 75;
            break;
        case COMBAT_DIFFICULTY_HARD:
            difficultyDamagePercent = 125;
            break;
        case COMBAT_DIFFICULTY_NORMAL:
            break;
        }
    }

    // SFALL: Damage mod.
    DamageCalculationContext context = {};
    context.attack = attack;
    context.damagePtr = damagePtr;
    context.ammoQuantity = numRounds;
    context.damageResistance = damageResistance;
    context.damageThreshold = damageThreshold;
    context.damageBonus = damageBonus;
    context.baseDamageMult = baseDamageMult;
    context.difficultyDamagePercent = difficultyDamagePercent;

    // SFALL: HOOK_SUBCOMBATDAMAGE replaces the default formula below. In sfall,
    // DamageFormula 1/2/5 bypasses that hook.
    int hookDamageResistance = damageResistance;
    int hookDamage = 0;
    bool damageFromHook = false;
    if (gDamageCalculationType != DamageCalculationType::Glovz
        && gDamageCalculationType != DamageCalculationType::GlovzWithDamageMultiplierTweak
        && gDamageCalculationType != DamageCalculationType::Yaam) {
        damageFromHook = scriptHooks_SubCombatDamage(attack, critter, numRounds, hookDamageResistance, damageThreshold, damageBonus, baseDamageMult, difficultyDamagePercent, &hookDamage);
    }

    if (damageFromHook) {
        *damagePtr = hookDamage;
    } else if (gDamageCalculationType == DamageCalculationType::Glovz || gDamageCalculationType == DamageCalculationType::GlovzWithDamageMultiplierTweak) {
        damageModCalculateGlovz(&context);
    } else if (gDamageCalculationType == DamageCalculationType::Yaam) {
        damageModCalculateYaam(&context);
    } else {
        damageResistance += weaponGetAmmoDamageResistanceModifier(attack->weapon);
        if (damageResistance > 100) {
            damageResistance = 100;
        } else if (damageResistance < 0) {
            damageResistance = 0;
        }

        int damageMultiplier = baseDamageMult * weaponGetAmmoDamageMultiplier(attack->weapon);
        int damageDivisor = weaponGetAmmoDamageDivisor(attack->weapon);

        for (int index = 0; index < numRounds; index++) {
            int damage = weaponGetDamage(attack->attacker, attack->hitMode);

            damage += damageBonus;

            damage *= damageMultiplier;

            if (damageDivisor != 0) {
                damage /= damageDivisor;
            }

            // TODO: Why we're halving it?
            damage /= 2;

            damage *= difficultyDamagePercent;
            damage /= 100;

            damage -= damageThreshold;

            if (damage > 0) {
                damage -= damage * damageResistance / 100;
            }

            if (damage > 0) {
                *damagePtr += damage;
            }
        }
    }

    if (attack->attacker == gDude) {
        if (perkGetRank(attack->attacker, PERK_LIVING_ANATOMY) != 0) {
            KillType killType = critterGetKillType(attack->defender);
            if (killType != KILL_TYPE_ROBOT && killType != KILL_TYPE_ALIEN) {
                *damagePtr += perkGetLivingAnatomyBonus();
            }
        }

        if (perkGetRank(attack->attacker, PERK_PYROMANIAC) != 0) {
            if (weaponGetDamageType(attack->attacker, attack->weapon) == DAMAGE_TYPE_FIRE) {
                *damagePtr += perkGetPyromaniacBonus();
            }
        }
    }

    const ProtoId& critterProtoId = critter;
    if (knockbackDistancePtr != nullptr
        && (critter->flags & OBJECT_MULTIHEX) == OBJECT_NONE
        && (damageType == DAMAGE_TYPE_EXPLOSION || attack->weapon == nullptr || weaponGetAttackTypeForHitMode(attack->weapon, attack->hitMode) == ATTACK_TYPE_MELEE)
        && critterProtoId.objectType() == OBJ_TYPE_CRITTER
        && !critterFlagCheck(critterProtoId, CRITTER_NO_KNOCKBACK)) {
        bool shouldKnockback = true;
        bool hasStonewall = false;
        if (critter == gDude) {
            if (perkGetRank(critter, PERK_STONEWALL) != 0) {
                int chance = randomBetween(0, 100);
                hasStonewall = true;
                if (chance < perkGetStonewallPercent()) {
                    shouldKnockback = false;
                }
            }
        }

        if (shouldKnockback) {
            int knockbackDistanceDivisor = weaponGetPerk(attack->weapon) == PERK_WEAPON_KNOCKBACK ? 5 : 10;

            *knockbackDistancePtr = combatCalcKnockbackMod(knockbackDistanceDivisor, *damagePtr, attack->weapon, attack->attacker, critter);

            if (hasStonewall) {
                *knockbackDistancePtr /= 2;
            }
        }
    }

    scriptHooks_ComputeDamage(attack, numRounds, baseDamageMult);
}

// 0x424BAC
void attackComputeDeathFlags(Attack* attack)
{
    _check_for_death(attack->attacker, attack->attackerDamage, &(attack->attackerFlags));
    _check_for_death(attack->defender, attack->defenderDamage, &(attack->defenderFlags));

    for (int index = 0; index < attack->extrasLength; index++) {
        _check_for_death(attack->extras[index], attack->extrasDamage[index], &(attack->extrasFlags[index]));
    }
}

// 0x424C04
void _apply_damage(Attack* attack, bool animated)
{
    Object* attacker = attack->attacker;
    bool attackerIsCritter = attacker != nullptr && FrmId(attacker).objectType() == OBJ_TYPE_CRITTER;
    bool hitUnintendedTarget = attack->defender != attack->intendedTarget;

    if (attackerIsCritter && (attacker->data.critter.combat.results & DAM_DEAD) == DAM_NONE) {
        _set_new_results(attacker, attack->attackerFlags);
        _damage_object(attacker, attack->attackerDamage, animated, hitUnintendedTarget, attacker);
    }

    // bystanders might flee
    if (attack->intendedTarget != nullptr && hitUnintendedTarget) {
        _combatai_notify_onlookers(attack->intendedTarget);
    }

    Object* defender = attack->defender;
    bool defenderIsCritter = defender != nullptr && FrmId(defender).objectType() == OBJ_TYPE_CRITTER;

    if (!defenderIsCritter && !hitUnintendedTarget) {
        bool shouldRunDamageProc = !objectIsPartyMember(attack->defender) || !objectIsPartyMember(attack->attacker);
        if (shouldRunDamageProc) {
            // SFALL: Fix for damage_p_proc being called for misses if the
            // target is not a critter.
            if (defender != nullptr && defender->sid != -1 && (attack->attackerFlags & DAM_HIT) != DAM_NONE) {
                scriptSetFixedParam(defender->sid, attack->attackerDamage);
                scriptSetObjects(defender->sid, attack->attacker, attack->weapon);
                scriptExecProc(defender->sid, SCRIPT_PROC_DAMAGE);
            }
        }
    }

    if (defenderIsCritter && (defender->data.critter.combat.results & DAM_DEAD) == DAM_NONE) {
        _set_new_results(defender, attack->defenderFlags);

        if ((defender->data.critter.combat.results & (DAM_DEAD | DAM_KNOCKED_OUT)) != 0) {
            if (!hitUnintendedTarget || defender != gDude) {
                critterSetWhoHitMe(defender, attack->attacker);
            }
        } else if (attackerIsCritter && (defender == attack->intendedTarget || defender->data.critter.combat.team != attack->attacker->data.critter.combat.team)) {
            _combatai_check_retaliation(defender, attack->attacker);
        }

        scriptSetObjects(defender->sid, attack->attacker, attack->weapon);
        _damage_object(defender, attack->defenderDamage, animated, hitUnintendedTarget, attacker);
        _combatai_notify_onlookers(defender);

        if (attack->defenderDamage >= 0 && (attack->attackerFlags & DAM_HIT) != DAM_NONE) {
            scriptSetObjects(attack->attacker->sid, nullptr, attack->defender);
            scriptSetFixedParam(attack->attacker->sid, 2);
            scriptExecProc(attack->attacker->sid, SCRIPT_PROC_COMBAT);
        }
    }

    testAgentHandleAttack(attack);

    for (int index = 0; index < attack->extrasLength; index++) {
        Object* obj = attack->extras[index];
        if (FrmId(obj).objectType() == OBJ_TYPE_CRITTER && (obj->data.critter.combat.results & DAM_DEAD) == DAM_NONE) {
            _set_new_results(obj, attack->extrasFlags[index]);

            if (defenderIsCritter) {
                if ((obj->data.critter.combat.results & (DAM_DEAD | DAM_KNOCKED_OUT)) != 0) {
                    critterSetWhoHitMe(obj, attack->attacker);
                } else if (attackerIsCritter && obj->data.critter.combat.team != attack->attacker->data.critter.combat.team) {
                    _combatai_check_retaliation(obj, attack->attacker);
                }
            }

            scriptSetObjects(obj->sid, attack->attacker, attack->weapon);
            _damage_object(obj, attack->extrasDamage[index], animated, hitUnintendedTarget, attack->attacker);
            _combatai_notify_onlookers(obj);

            if (attack->extrasDamage[index] >= 0) {
                if ((attack->attackerFlags & DAM_HIT) != DAM_NONE) {
                    scriptSetObjects(attack->attacker->sid, nullptr, obj);
                    scriptSetFixedParam(attack->attacker->sid, 2);
                    scriptExecProc(attack->attacker->sid, SCRIPT_PROC_COMBAT);
                }
            }
        }
    }
}

// 0x424EE8
static void _check_for_death(Object* object, int damage, Dam* flags)
{
    const ProtoId& protoId = object;
    if (object == nullptr || !critterFlagCheck(protoId, CRITTER_INVULNERABLE)) {
        if (object == nullptr || protoId.objectType() == OBJ_TYPE_CRITTER) {
            if (damage > 0) {
                if (critterGetHitPoints(object) - damage <= 0) {
                    *flags |= DAM_DEAD;
                }
            }
        }
    }
}

// 0x424F2C
static void _set_new_results(Object* critter, Dam flags)
{
    if (critter == nullptr) {
        return;
    }

    if (FrmId(critter).objectType() != OBJ_TYPE_CRITTER) {
        return;
    }

    const ProtoId& critterProtoId = critter;
    if (critterFlagCheck(critterProtoId, CRITTER_INVULNERABLE)) {
        return;
    }

    if (critterProtoId.objectType() != OBJ_TYPE_CRITTER) {
        return;
    }

    if ((flags & DAM_DEAD) != DAM_NONE) {
        queueRemoveEvents(critter);
    } else if ((flags & DAM_KNOCKED_OUT) != DAM_NONE) {
        // SFALL: Fix multiple knockout events.
        queueRemoveEventsByType(critter, EVENT_TYPE_KNOCKOUT);

        int endurance = critterGetStat(critter, STAT_ENDURANCE);
        queueAddEvent(10 * (35 - 3 * endurance), critter, nullptr, EVENT_TYPE_KNOCKOUT);
    }

    if (critter == gDude && (flags & DAM_CRIP_ARM_ANY) != DAM_NONE) {
        critter->data.critter.combat.results |= flags & (DAM_KNOCKED_OUT | DAM_KNOCKED_DOWN | DAM_CRIP | DAM_DEAD | DAM_LOSE_TURN);

        InterfaceItemAction leftItemAction;
        InterfaceItemAction rightItemAction;
        interfaceGetItemActions(&leftItemAction, &rightItemAction);
        interfaceUpdateItems(true, leftItemAction, rightItemAction);
    } else {
        critter->data.critter.combat.results |= flags & (DAM_KNOCKED_OUT | DAM_KNOCKED_DOWN | DAM_CRIP | DAM_DEAD | DAM_LOSE_TURN);
    }
}

// 0x425020 damage_object
static void _damage_object(Object* target, int damage, bool animated, int hitUnintendedTarget, Object* damageSource)
{
    if (target == nullptr) {
        return;
    }

    if (FrmId(target).objectType() != OBJ_TYPE_CRITTER) {
        return;
    }

    if (critterFlagCheck(target, CRITTER_INVULNERABLE)) {
        return;
    }

    if (damage <= 0) {
        return;
    }

    critterAdjustHitPoints(target, -damage);

    if (target == gDude) {
        interfaceRenderHitPoints(animated);
    }

    target->data.critter.combat.damageLastTurn += damage;

    if (!hitUnintendedTarget) {
        // TODO: Not sure about this one.
        if (!objectIsPartyMember(target) || !objectIsPartyMember(damageSource)) {
            scriptSetFixedParam(target->sid, damage);
            scriptExecProc(target->sid, SCRIPT_PROC_DAMAGE);
        }
    }

    if ((target->data.critter.combat.results & DAM_DEAD) != DAM_NONE) {
        scriptSetObjects(target->sid, target->data.critter.combat.whoHitMe, nullptr);
        scriptExecProc(target->sid, SCRIPT_PROC_DESTROY);
        itemDestroyAllHidden(target);

        if (target != gDude) {
            Object* whoHitMe = target->data.critter.combat.whoHitMe;
            if (whoHitMe == gDude || (whoHitMe != nullptr && whoHitMe->data.critter.combat.team == gDude->data.critter.combat.team)) {
                bool scriptOverrides = false;
                Script* scr;
                if (scriptGetScript(target->sid, &scr) != -1) {
                    scriptOverrides = scr->scriptOverrides;
                }

                if (!scriptOverrides) {
                    _combat_exps += critterGetExp(target);
                    killsIncByType(critterGetKillType(target));
                }
            }
        }

        if (target->sid != -1) {
            scriptRemove(target->sid);
            target->sid = -1;
        }

        partyMemberRemove(target);
        scriptHooks_OnDeath(target);
    }
}

// Print attack description to monitor.
//
// 0x425170
void _combat_display(Attack* attack)
{
    MessageListItem messageListItem;

    if (attack->attacker == gDude) {
        Object* weapon = critterGetWeaponForHitMode(attack->attacker, attack->hitMode);
        int strengthRequired = weaponGetMinStrengthRequired(weapon);

        if (perkGetRank(attack->attacker, PERK_WEAPON_HANDLING) != 0) {
            strengthRequired -= perkGetWeaponHandlingBonus();
        }

        if (weapon != nullptr) {
            if (strengthRequired > critterGetStat(gDude, STAT_STRENGTH)) {
                // You are not strong enough to use this weapon properly.
                messageListItem.num = 107;
                if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
                    displayMonitorAddMessage(messageListItem.text);
                }
            }
        }
    }

    Object* mainCritter;
    if ((attack->attackerFlags & DAM_HIT) != DAM_NONE) {
        mainCritter = attack->defender;
    } else {
        mainCritter = attack->attacker;
    }

    char* mainCritterName = _a_1;

    char you[20] = {};
    if (critterGetStat(gDude, STAT_GENDER) == GENDER_MALE) {
        // You (male)
        messageListItem.num = 506;
    } else {
        // You (female)
        messageListItem.num = 556;
    }

    if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
        snprintf(you, sizeof(you), "%s", messageListItem.text);
    }

    int baseMessageId;
    if (mainCritter == gDude) {
        mainCritterName = you;
        if (critterGetStat(gDude, STAT_GENDER) == GENDER_MALE) {
            baseMessageId = 500;
        } else {
            baseMessageId = 550;
        }
    } else if (mainCritter != nullptr) {
        mainCritterName = objectGetName(mainCritter);
        if (critterGetStat(mainCritter, STAT_GENDER) == GENDER_MALE) {
            baseMessageId = 600;
        } else {
            baseMessageId = 700;
        }
    }

    char text[280] = {};
    if (attack->defender != nullptr
        && attack->intendedTarget != nullptr
        && attack->defender != attack->intendedTarget
        && (attack->attackerFlags & DAM_HIT) != DAM_NONE) {
        if (FrmId(attack->defender).objectType() == OBJ_TYPE_CRITTER) {
            if (attack->intendedTarget == gDude) {
                // 608 (male) - Oops! %s was hit instead of you!
                // 708 (female) - Oops! %s was hit instead of you!
                messageListItem.num = baseMessageId + 8;
                if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
                    snprintf(text, sizeof(text), messageListItem.text, mainCritterName);
                }
            } else {
                // 509 (male) - Oops! %s were hit instead of %s!
                // 559 (female) - Oops! %s were hit instead of %s!
                const char* name = objectGetName(attack->intendedTarget);
                messageListItem.num = baseMessageId + 9;
                if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
                    snprintf(text, sizeof(text), messageListItem.text, mainCritterName, name);
                }
            }
        } else {
            if (attack->attacker == gDude) {
                if (critterGetStat(attack->attacker, STAT_GENDER) == GENDER_MALE) {
                    // (male) %s missed
                    messageListItem.num = 515;
                } else {
                    // (female) %s missed
                    messageListItem.num = 565;
                }

                if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
                    snprintf(text, sizeof(text), messageListItem.text, you);
                }
            } else {
                const char* name = objectGetName(attack->attacker);
                if (critterGetStat(attack->attacker, STAT_GENDER) == GENDER_MALE) {
                    // (male) %s missed
                    messageListItem.num = 615;
                } else {
                    // (female) %s missed
                    messageListItem.num = 715;
                }

                if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
                    snprintf(text, sizeof(text), messageListItem.text, name);
                }
            }
        }

        combatAppendText(text, sizeof(text), ".");

        displayMonitorAddMessage(text);
    }

    if ((attack->attackerFlags & DAM_HIT) != DAM_NONE) {
        Object* v21 = attack->defender;
        if (v21 != nullptr && (v21->data.critter.combat.results & DAM_DEAD) == DAM_NONE) {
            text[0] = '\0';

            if (FrmId(v21).objectType() == OBJ_TYPE_CRITTER) {
                if (attack->defenderHitLocation == HIT_LOCATION_TORSO) {
                    if ((attack->attackerFlags & DAM_CRITICAL) != DAM_NONE) {
                        switch (attack->defenderDamage) {
                        case 0:
                            // 528 - %s were critically hit for no damage
                            messageListItem.num = baseMessageId + 28;
                            break;
                        case 1:
                            // 524 - %s were critically hit for 1 hit point
                            messageListItem.num = baseMessageId + 24;
                            break;
                        default:
                            // 520 - %s were critically hit for %d hit points
                            messageListItem.num = baseMessageId + 20;
                            break;
                        }

                        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
                            if (attack->defenderDamage <= 1) {
                                snprintf(text, sizeof(text), messageListItem.text, mainCritterName);
                            } else {
                                snprintf(text, sizeof(text), messageListItem.text, mainCritterName, attack->defenderDamage);
                            }
                        }
                    } else {
                        combatCopyDamageAmountDescription(text, sizeof(text), v21, attack->defenderDamage);
                    }
                } else {
                    const char* hitLocationName = hitLocationGetName(v21, attack->defenderHitLocation);
                    if (hitLocationName != nullptr) {
                        if ((attack->attackerFlags & DAM_CRITICAL) != DAM_NONE) {
                            switch (attack->defenderDamage) {
                            case 0:
                                // 525 - %s were critically hit in %s for no damage
                                messageListItem.num = baseMessageId + 25;
                                break;
                            case 1:
                                // 521 - %s were critically hit in %s for 1 damage
                                messageListItem.num = baseMessageId + 21;
                                break;
                            default:
                                // 511 - %s were critically hit in %s for %d hit points
                                messageListItem.num = baseMessageId + 11;
                                break;
                            }
                        } else {
                            switch (attack->defenderDamage) {
                            case 0:
                                // 526 - %s were hit in %s for no damage
                                messageListItem.num = baseMessageId + 26;
                                break;
                            case 1:
                                // 522 - %s were hit in %s for 1 damage
                                messageListItem.num = baseMessageId + 22;
                                break;
                            default:
                                // 512 - %s were hit in %s for %d hit points
                                messageListItem.num = baseMessageId + 12;
                                break;
                            }
                        }

                        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
                            if (attack->defenderDamage <= 1) {
                                snprintf(text, sizeof(text), messageListItem.text, mainCritterName, hitLocationName);
                            } else {
                                snprintf(text, sizeof(text), messageListItem.text, mainCritterName, hitLocationName, attack->defenderDamage);
                            }
                        }
                    }
                }

                if (settings.preferences.combat_messages && (attack->attackerFlags & DAM_CRITICAL) != DAM_NONE && attack->criticalMessageId != -1) {
                    messageListItem.num = attack->criticalMessageId;
                    if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
                        combatAppendText(text, sizeof(text), messageListItem.text);
                    }

                    if ((attack->defenderFlags & DAM_DEAD) != DAM_NONE) {
                        combatAppendText(text, sizeof(text), ".");
                        displayMonitorAddMessage(text);

                        if (attack->defender == gDude) {
                            if (critterGetStat(attack->defender, STAT_GENDER) == GENDER_MALE) {
                                // were killed
                                messageListItem.num = 207;
                            } else {
                                // were killed
                                messageListItem.num = 257;
                            }
                        } else {
                            if (critterGetStat(attack->defender, STAT_GENDER) == GENDER_MALE) {
                                // was killed
                                messageListItem.num = 307;
                            } else {
                                // was killed
                                messageListItem.num = 407;
                            }
                        }

                        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
                            snprintf(text, sizeof(text), "%s %s", mainCritterName, messageListItem.text);
                        }
                    }
                } else {
                    combatAddDamageFlagsDescription(text, sizeof(text), attack->defenderFlags, attack->defender);
                }

                combatAppendText(text, sizeof(text), ".");

                displayMonitorAddMessage(text);
            }
        }
    }

    if (attack->attacker != nullptr && (attack->attacker->data.critter.combat.results & DAM_DEAD) == DAM_NONE) {
        if ((attack->attackerFlags & DAM_HIT) == DAM_NONE) {
            if ((attack->attackerFlags & DAM_CRITICAL) != DAM_NONE) {
                switch (attack->attackerDamage) {
                case 0:
                    // 514 - %s critically missed
                    messageListItem.num = baseMessageId + 14;
                    break;
                case 1:
                    // 533 - %s critically missed and took 1 hit point
                    messageListItem.num = baseMessageId + 33;
                    break;
                default:
                    // 534 - %s critically missed and took %d hit points
                    messageListItem.num = baseMessageId + 34;
                    break;
                }
            } else {
                // 515 - %s missed
                messageListItem.num = baseMessageId + 15;
            }

            if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
                if (attack->attackerDamage <= 1) {
                    snprintf(text, sizeof(text), messageListItem.text, mainCritterName);
                } else {
                    snprintf(text, sizeof(text), messageListItem.text, mainCritterName, attack->attackerDamage);
                }
            }

            combatAddDamageFlagsDescription(text, sizeof(text), attack->attackerFlags, attack->attacker);

            combatAppendText(text, sizeof(text), ".");

            displayMonitorAddMessage(text);
        }

        if ((attack->attackerFlags & DAM_HIT) != DAM_NONE || (attack->attackerFlags & DAM_CRITICAL) == DAM_NONE) {
            if (attack->attackerDamage > 0) {
                combatCopyDamageAmountDescription(text, sizeof(text), attack->attacker, attack->attackerDamage);
                combatAddDamageFlagsDescription(text, sizeof(text), attack->attackerFlags, attack->attacker);
                combatAppendText(text, sizeof(text), ".");
                displayMonitorAddMessage(text);
            }
        }
    }

    for (int index = 0; index < attack->extrasLength; index++) {
        Object* critter = attack->extras[index];
        if ((critter->data.critter.combat.results & DAM_DEAD) == DAM_NONE) {
            combatCopyDamageAmountDescription(text, sizeof(text), critter, attack->extrasDamage[index]);
            combatAddDamageFlagsDescription(text, sizeof(text), attack->extrasFlags[index], critter);
            combatAppendText(text, sizeof(text), ".");

            displayMonitorAddMessage(text);
        }
    }
}

// 0x425A9C
static void combatCopyDamageAmountDescription(char* dest, size_t size, Object* critter, int damage)
{
    MessageListItem messageListItem;
    char text[40];
    char* name;

    int messageId;
    if (critter == gDude) {
        text[0] = '\0';

        if (critterGetStat(gDude, STAT_GENDER) == GENDER_MALE) {
            messageId = 500;
        } else {
            messageId = 550;
        }

        // 506 - You
        messageListItem.num = messageId + 6;
        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
            snprintf(text, sizeof(text), "%s", messageListItem.text);
        }

        name = text;
    } else {
        name = objectGetName(critter);

        if (critterGetStat(critter, STAT_GENDER) == GENDER_MALE) {
            messageId = 600;
        } else {
            messageId = 700;
        }
    }

    switch (damage) {
    case 0:
        // 627 - %s was hit for no damage
        messageId += 27;
        break;
    case 1:
        // 623 - %s was hit for 1 hit point
        messageId += 23;
        break;
    default:
        // 613 - %s was hit for %d hit points
        messageId += 13;
        break;
    }

    messageListItem.num = messageId;
    if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
        if (damage <= 1) {
            snprintf(dest, size, messageListItem.text, name);
        } else {
            snprintf(dest, size, messageListItem.text, name, damage);
        }
    }
}

// 0x425BA4
static void combatAppendText(char* dest, size_t size, const char* text)
{
    size_t length = strlen(dest);
    if (length < size) {
        snprintf(dest + length, size - length, "%s", text);
    }
}

// 0x425BA4
static void combatAddDamageFlagsDescription(char* dest, size_t size, Dam flags, Object* critter)
{
    MessageListItem messageListItem;

    int num;
    if (critter == gDude) {
        if (critterGetStat(critter, STAT_GENDER) == GENDER_MALE) {
            num = 200;
        } else {
            num = 250;
        }
    } else {
        if (critterGetStat(critter, STAT_GENDER) == GENDER_MALE) {
            num = 300;
        } else {
            num = 400;
        }
    }

    if (flags == DAM_NONE) {
        return;
    }

    if ((flags & DAM_DEAD) != DAM_NONE) {
        // " and "
        messageListItem.num = 108;
        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
            combatAppendText(dest, size, messageListItem.text);
        }

        // were killed
        messageListItem.num = num + 7;
        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
            combatAppendText(dest, size, messageListItem.text);
        }

        return;
    }

    int bit = 1;
    int flagsListLength = 0;
    int flagsList[32];
    for (int index = 0; index < 32; index++) {
        if (bit != DAM_CRITICAL && bit != DAM_HIT && (bit & flags) != DAM_NONE) {
            flagsList[flagsListLength++] = index;
        }
        bit <<= 1;
    }

    if (flagsListLength != 0) {
        for (int index = 0; index < flagsListLength - 1; index++) {
            combatAppendText(dest, size, ", ");

            messageListItem.num = num + flagsList[index];
            if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
                combatAppendText(dest, size, messageListItem.text);
            }
        }

        // " and "
        messageListItem.num = 108;
        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
            combatAppendText(dest, size, messageListItem.text);
        }

        messageListItem.num = num + flagsList[flagsListLength - 1];
        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
            combatAppendText(dest, size, messageListItem.text);
        }
    }
}

// 0x425E3C
void _combat_anim_begin()
{
    if (++_combat_turn_running == 1 && gDude == _main_ctd.attacker) {
        gameUiDisable(1);
        gameMouseSetCursor(MOUSE_CURSOR_WAIT_WATCH);
        if (_combat_highlight == 2) {
            _combat_outline_off();
        }
    }
}

// 0x425E80
void _combat_anim_finished()
{
    _combat_turn_running -= 1;
    if (_combat_turn_running != 0) {
        return;
    }

    if (gDude == _main_ctd.attacker) {
        gameUiEnable();
    }

    if (_combat_cleanup_enabled) {
        _combat_cleanup_enabled = false;

        Object* weapon = critterGetWeaponForHitMode(_main_ctd.attacker, _main_ctd.hitMode);
        if (weapon != nullptr) {
            if (ammoGetCapacity(weapon) > 0) {
                int ammoQuantity = ammoGetQuantity(weapon);
                ammoSetQuantity(weapon, ammoQuantity - _main_ctd.ammoQuantity);

                if (_main_ctd.attacker == gDude) {
                    _intface_update_ammo_lights();
                }
            }
        }

        if (_combat_call_display) {
            _combat_display(&_main_ctd);
            _combat_call_display = false;
        }

        _apply_damage(&_main_ctd, true);

        Object* attacker = _main_ctd.attacker;
        if (attacker == gDude && _combat_highlight == 2) {
            _combat_outline_on();
        }

        if (_scr_end_combat()) {
            if ((gDude->data.critter.combat.results & DAM_KNOCKED_OUT) != DAM_NONE) {
                if (attacker->data.critter.combat.team == gDude->data.critter.combat.team) {
                    _combat_ending_guy = gDude->data.critter.combat.whoHitMe;
                } else {
                    _combat_ending_guy = attacker;
                }
            }
        }

        attackInit(&_main_ctd, _main_ctd.attacker, nullptr, HIT_MODE_PUNCH, HIT_LOCATION_TORSO);

        if ((attacker->data.critter.combat.results & (DAM_KNOCKED_OUT | DAM_KNOCKED_DOWN)) != DAM_NONE) {
            if ((attacker->data.critter.combat.results & (DAM_KNOCKED_OUT | DAM_DEAD | DAM_LOSE_TURN)) == DAM_NONE) {
                _combat_standup(attacker);
            }
        }
    }
}

// 0x425FBC
static void _combat_standup(Object* a1)
{
    int v2;

    v2 = 3;
    if (a1 == gDude && perkGetRank(a1, PERK_QUICK_RECOVERY)) {
        v2 = 1;
    }

    if (v2 > a1->data.critter.combat.ap) {
        a1->data.critter.combat.ap = 0;
    } else {
        a1->data.critter.combat.ap -= v2;
    }

    if (a1 == gDude) {
        interfaceRenderActionPoints(gDude->data.critter.combat.ap, _combat_free_move);
    }

    _dude_standup(a1);

    // NOTE: Uninline.
    _combat_turn_run();
}

// Render two digits.
//
// 0x42603C
static void _print_tohit(unsigned char* dest, int destPitch, int accuracy)
{
    FrmImage numbersFrmImage;
    if (!numbersFrmImage.lock(InterfaceFrameId::HitPointsNumbers)) {
        return;
    }

    if (accuracy >= 0) {
        blitBufferToBuffer(numbersFrmImage.getData() + 9 * (accuracy % 10), 9, 17, 360, dest + 9, destPitch);
        blitBufferToBuffer(numbersFrmImage.getData() + 9 * (accuracy / 10), 9, 17, 360, dest, destPitch);
    } else {
        blitBufferToBuffer(numbersFrmImage.getData() + 108, 6, 17, 360, dest + 9, destPitch);
        blitBufferToBuffer(numbersFrmImage.getData() + 108, 6, 17, 360, dest, destPitch);
    }
}

// 0x42612C
static char* hitLocationGetName(Object* critter, HitLocation hitLocation)
{
    MessageListItem messageListItem;
    messageListItem.num = 1000 + 10 * static_cast<int>(_art_alias_num(FrmId(critter).frameId<CritterFrameId>())) + hitLocation;
    if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
        return messageListItem.text;
    }

    return nullptr;
}

// 0x4261B4
static void _draw_loc_off(int a1, int a2)
{
    _draw_loc_(a2, COLOR_GREEN);
}

// 0x4261C0
static void _draw_loc_on_(int a1, int a2)
{
    _draw_loc_(a2, COLOR_RED);
}

// 0x4261CC
static void _draw_loc_(int eventCode, Color color)
{
    ColorWithFlags colorWithFlags = color | (DRAW_TEXT_FLAG_REFRESH | DRAW_TEXT_FLAG_NO_BG);

    if (eventCode >= 4) {
        char* name = hitLocationGetName(gCalledShotCritter, _hit_loc_right[eventCode - 4]);
        int width = fontGetStringWidth(name);
        windowDrawText(gCalledShotWindow, name, 0, 431 - width, _call_ty[eventCode - 4] - 86, colorWithFlags);
    } else {
        char* name = hitLocationGetName(gCalledShotCritter, _hit_loc_left[eventCode]);
        windowDrawText(gCalledShotWindow, name, 0, 74, _call_ty[eventCode] - 86, colorWithFlags);
    }
}

// 0x426218
static int calledShotSelectHitLocation(Object* critter, HitLocation* hitLocation, HitMode hitMode)
{
    *hitLocation = HIT_LOCATION_TORSO;

    if (critter == nullptr) {
        *hitLocation = HIT_LOCATION_HEAD;
        return 0;
    }

    if (ProtoId(critter).objectType() != OBJ_TYPE_CRITTER) {
        return 0;
    }

    gCalledShotCritter = critter;

    // The default value is 68, which centers called shot window given it's
    // width (68 - 504 - 68).
    int calledShotWindowX = (screenGetWidth() - CALLED_SHOT_WINDOW_WIDTH) / 2;
    // Center vertically for HRP, otherwise maintain original location (20).
    int calledShotWindowY = screenGetHeight() != 480
        ? (screenGetHeight() - INTERFACE_BAR_HEIGHT - 1 - CALLED_SHOT_WINDOW_HEIGHT) / 2
        : CALLED_SHOT_WINDOW_Y;
    gCalledShotWindow = windowCreate(calledShotWindowX,
        calledShotWindowY,
        CALLED_SHOT_WINDOW_WIDTH,
        CALLED_SHOT_WINDOW_HEIGHT,
        COLOR_BLACK,
        WINDOW_MODAL);
    if (gCalledShotWindow == -1) {
        return -1;
    }

    unsigned char* windowBuffer = windowGetBuffer(gCalledShotWindow);

    FrmImage backgroundFrm;
    if (!backgroundFrm.lock(InterfaceFrameId::CalledShotWindow)) {
        windowDestroy(gCalledShotWindow);
        return -1;
    }

    blitBufferToBuffer(backgroundFrm.getData(),
        CALLED_SHOT_WINDOW_WIDTH,
        CALLED_SHOT_WINDOW_HEIGHT,
        CALLED_SHOT_WINDOW_WIDTH,
        windowBuffer,
        CALLED_SHOT_WINDOW_WIDTH);

    FrmImage critterFrm;
    const FrmId critterFrmId = FrmId(critter, ANIM_CALLED_SHOT_PIC, WeaponAnimation::None, ROTATION_NE);
    if (critterFrm.lock(critterFrmId)) {
        blitBufferToBuffer(critterFrm.getData(),
            170,
            225,
            170,
            windowBuffer + CALLED_SHOT_WINDOW_WIDTH * 31 + 168,
            CALLED_SHOT_WINDOW_WIDTH);
    }

    FrmImage cancelButtonNormalFrmImage;
    if (!cancelButtonNormalFrmImage.lock(InterfaceFrameId::LittleRedButtonUp)) {
        windowDestroy(gCalledShotWindow);
        return -1;
    }

    FrmImage cancelButtonPressedFrmImage;
    if (!cancelButtonPressedFrmImage.lock(InterfaceFrameId::LittleRedButtonDown)) {
        windowDestroy(gCalledShotWindow);
        return -1;
    }

    // Cancel button
    int cancelBtn = buttonCreate(gCalledShotWindow,
        210,
        268,
        15,
        16,
        -1,
        -1,
        -1,
        KEY_ESCAPE,
        cancelButtonNormalFrmImage.getData(),
        cancelButtonPressedFrmImage.getData(),
        nullptr,
        BUTTON_FLAG_TRANSPARENT);
    if (cancelBtn != -1) {
        buttonSetCallbacks(cancelBtn, _gsound_red_butt_press, _gsound_red_butt_release);
    }

    int oldFont = fontGetCurrent();
    fontSetCurrent(101);

    for (int index = 0; index < 4; index++) {
        int probability;
        int btn;

        probability = _determine_to_hit(gDude, critter, _hit_loc_left[index], hitMode);
        _print_tohit(windowBuffer + CALLED_SHOT_WINDOW_WIDTH * (_call_ty[index] - 86) + 33, CALLED_SHOT_WINDOW_WIDTH, probability);

        btn = buttonCreate(gCalledShotWindow, 33, _call_ty[index] - 90, 128, 20, index, index, -1, index, nullptr, nullptr, nullptr, BUTTON_FLAG_NONE);
        buttonSetMouseCallbacks(btn, _draw_loc_on_, _draw_loc_off, nullptr, nullptr);
        _draw_loc_(index, COLOR_GREEN);

        probability = _determine_to_hit(gDude, critter, _hit_loc_right[index], hitMode);
        _print_tohit(windowBuffer + CALLED_SHOT_WINDOW_WIDTH * (_call_ty[index] - 86) + 453, CALLED_SHOT_WINDOW_WIDTH, probability);

        btn = buttonCreate(gCalledShotWindow, 341, _call_ty[index] - 90, 128, 20, index + 4, index + 4, -1, index + 4, nullptr, nullptr, nullptr, BUTTON_FLAG_NONE);
        buttonSetMouseCallbacks(btn, _draw_loc_on_, _draw_loc_off, nullptr, nullptr);
        _draw_loc_(index + 4, COLOR_GREEN);
    }

    windowRefresh(gCalledShotWindow);

    bool gameUiWasDisabled = gameUiIsDisabled();
    if (gameUiWasDisabled) {
        gameUiEnable();
    }

    _gmouse_disable(0);
    gameMouseSetCursor(MOUSE_CURSOR_ARROW);

    int eventCode;
    gCalledShotSelecting = true;
    while (true) {
        eventCode = inputGetInput();

        if (eventCode == KEY_ESCAPE) {
            break;
        }

        if (eventCode >= 0 && eventCode < HIT_LOCATION_COUNT) {
            break;
        }

        if (_game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE) {
            break;
        }

        scheduler.finishUpdate();
    }
    gCalledShotSelecting = false;

    _gmouse_enable();

    if (gameUiWasDisabled) {
        gameUiDisable(0);
    }

    fontSetCurrent(oldFont);

    windowDestroy(gCalledShotWindow);

    if (eventCode == KEY_ESCAPE) {
        return -1;
    }

    *hitLocation = eventCode < 4 ? _hit_loc_left[eventCode] : _hit_loc_right[eventCode - 4];

    soundPlayFile("icsxxxx1");

    return 0;
}

bool combatIsSelectingHitLocation()
{
    return gCalledShotSelecting;
}

// check for possibility of performing attacking
// 0x426614
CombatBadShot _combat_check_bad_shot(Object* attacker, Object* defender, HitMode hitMode, bool aiming)
{
    int range = 1;
    int tile = -1;
    if (defender != nullptr) {
        tile = defender->tile;
        range = objectGetDistanceBetween(attacker, defender);
        if ((defender->data.critter.combat.results & DAM_DEAD) != DAM_NONE) {
            return COMBAT_BAD_SHOT_ALREADY_DEAD;
        }
    }

    Object* weapon = critterGetWeaponForHitMode(attacker, hitMode);
    if (weapon != nullptr) {
        if ((attacker->data.critter.combat.results & DAM_CRIP_ARM_LEFT) != DAM_NONE
            && (attacker->data.critter.combat.results & DAM_CRIP_ARM_RIGHT) != DAM_NONE) {
            return COMBAT_BAD_SHOT_BOTH_ARMS_CRIPPLED;
        }

        if ((attacker->data.critter.combat.results & DAM_CRIP_ARM_ANY) != DAM_NONE) {
            if (weaponIsTwoHanded(weapon)) {
                return COMBAT_BAD_SHOT_ARM_CRIPPLED;
            }
        }
    }

    if (weaponGetActionPointCost(attacker, hitMode, aiming) > attacker->data.critter.combat.ap) {
        return COMBAT_BAD_SHOT_NOT_ENOUGH_AP;
    }

    if (weaponGetRange(attacker, hitMode) < range) {
        return COMBAT_BAD_SHOT_OUT_OF_RANGE;
    }

    AttackType attackType = weaponGetAttackTypeForHitMode(weapon, hitMode);

    if (ammoGetCapacity(weapon) > 0) {
        if (!weaponHasAmmoForAttack(weapon, hitMode)) {
            return COMBAT_BAD_SHOT_NO_AMMO;
        }
    }

    if (attackType == ATTACK_TYPE_RANGED
        || attackType == ATTACK_TYPE_THROW
        || weaponGetRange(attacker, hitMode) > 1) {
        if (_combat_is_shot_blocked(attacker, attacker->tile, tile, defender, nullptr)) {
            return COMBAT_BAD_SHOT_AIM_BLOCKED;
        }
    }

    return COMBAT_BAD_SHOT_OK;
}

// 0x426744
bool _combat_to_hit(Object* target, int* accuracy)
{
    HitMode hitMode;
    bool aiming;
    if (interfaceGetCurrentHitMode(&hitMode, &aiming) == -1) {
        return false;
    }

    bool valid = _combat_check_bad_shot(gDude, target, hitMode, aiming) == COMBAT_BAD_SHOT_OK;
    target = scriptHooks_TargetObject(0, valid, target);
    if (target == nullptr) {
        return false;
    }

    *accuracy = attackDetermineToHit(gDude, gDude->tile, target, HIT_LOCATION_UNCALLED, hitMode, true);

    return true;
}

// 0x4267CC
void _combat_attack_this(Object* target)
{
    if (target == nullptr) {
        return;
    }

    if ((gCombatState & COMBAT_STATE_PLAYER_TURN) == 0) {
        return;
    }

    HitMode hitMode;
    bool aiming;
    if (interfaceGetCurrentHitMode(&hitMode, &aiming) == -1) {
        return;
    }

    MessageListItem messageListItem;
    Object* item;
    char formattedText[80];
    const char* sfx;

    CombatBadShot rc = _combat_check_bad_shot(gDude, target, hitMode, aiming);
    // The script can replace the target or block the attack. A bad shot still shows its message below.
    Object* hookTarget = scriptHooks_TargetObject(1, rc == COMBAT_BAD_SHOT_OK, target);
    if (rc == COMBAT_BAD_SHOT_OK) {
        if (hookTarget == nullptr) {
            return;
        }
        target = hookTarget;
    }
    switch (rc) {
    case COMBAT_BAD_SHOT_NO_AMMO:
        item = critterGetWeaponForHitMode(gDude, hitMode);
        messageListItem.num = 101; // Out of ammo.
        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
            displayMonitorAddMessage(messageListItem.text);
        }

        sfx = sfxBuildWeaponName(WeaponSoundEffect::OutOfAmmo, item, hitMode, nullptr);
        soundPlayFile(sfx);
        return;
    case COMBAT_BAD_SHOT_OUT_OF_RANGE:
        messageListItem.num = 102; // Target out of range.
        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
            displayMonitorAddMessage(messageListItem.text);
        }
        return;
    case COMBAT_BAD_SHOT_NOT_ENOUGH_AP:
        item = critterGetWeaponForHitMode(gDude, hitMode);
        messageListItem.num = 100; // You need %d action points.
        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
            int actionPointsRequired = weaponGetActionPointCost(gDude, hitMode, aiming);
            snprintf(formattedText, sizeof(formattedText), messageListItem.text, actionPointsRequired);
            displayMonitorAddMessage(formattedText);
        }
        return;
    case COMBAT_BAD_SHOT_ALREADY_DEAD:
        return;
    case COMBAT_BAD_SHOT_AIM_BLOCKED:
        messageListItem.num = 104; // Your aim is blocked.
        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
            displayMonitorAddMessage(messageListItem.text);
        }
        return;
    case COMBAT_BAD_SHOT_ARM_CRIPPLED:
        messageListItem.num = 106; // You cannot use two-handed weapons with a crippled arm.
        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
            displayMonitorAddMessage(messageListItem.text);
        }
        return;
    case COMBAT_BAD_SHOT_BOTH_ARMS_CRIPPLED:
        messageListItem.num = 105; // You cannot use weapons with both arms crippled.
        if (messageListGetItem(&gCombatMessageList, &messageListItem)) {
            displayMonitorAddMessage(messageListItem.text);
        }
        return;
    default:
        break;
    }

    if (!isInCombat()) {
        CombatStartData combat;
        combat.attacker = gDude;
        combat.defender = target;
        combat.actionPointsBonus = 0;
        combat.accuracyBonus = 0;
        combat.damageBonus = 0;
        combat.minDamage = 0;
        combat.maxDamage = INT_MAX;
        combat.overrideAttackResults = 0;
        _combat(&combat);
        return;
    }

    if (!aiming) {
        _combat_attack(gDude, target, hitMode, HIT_LOCATION_UNCALLED);
        return;
    }

    if (aiming != 1) {
        debugPrint("Bad called shot value %d\n", aiming);
    }

    HitLocation hitLocation;
    if (calledShotSelectHitLocation(target, &hitLocation, hitMode) != -1) {
        _combat_attack(gDude, target, hitMode, hitLocation);
    }
}

// Highlights critters.
//
// 0x426AA8
void _combat_outline_on()
{
    if (settings.preferences.target_highlight == TARGET_HIGHLIGHT_OFF) {
        return;
    }

    if (gameMouseGetMode() != GAME_MOUSE_MODE_CROSSHAIR) {
        return;
    }

    if (isInCombat()) {
        for (int index = 0; index < _list_total; index++) {
            _combat_update_critter_outline_for_los(_combat_list[index], 1);
        }
    } else {
        Object** critterList;
        int critterListLength = objectListCreate(-1, gElevation, OBJ_TYPE_CRITTER, &critterList);
        for (int index = 0; index < critterListLength; index++) {
            Object* critter = critterList[index];
            if (critter != gDude && (critter->data.critter.combat.results & DAM_DEAD) == DAM_NONE) {
                _combat_update_critter_outline_for_los(critter, 1);
            }
        }

        if (critterListLength != 0) {
            objectListFree(critterList);
        }
    }

    // NOTE: Uninline.
    _combat_update_critters_in_los(true);

    tileWindowRefresh();
}

// 0x426BC0
void _combat_outline_off()
{
    int i;
    int v5;
    Object** v9;

    if (isInCombat()) {
        for (i = 0; i < _list_total; i++) {
            objectDisableOutline(_combat_list[i], nullptr);
        }
    } else {
        v5 = objectListCreate(-1, gElevation, OBJ_TYPE_CRITTER, &v9);
        for (i = 0; i < v5; i++) {
            objectDisableOutline(v9[i], nullptr);
            objectClearOutline(v9[i], nullptr);
        }
        if (v5) {
            objectListFree(v9);
        }
    }

    tileWindowRefresh();
}

// 0x426C64
void _combat_highlight_change()
{
    int targetHighlight = settings.preferences.target_highlight;
    if (targetHighlight != _combat_highlight && isInCombat()) {
        if (targetHighlight != 0) {
            if (_combat_highlight == 0) {
                _combat_outline_on();
            }
        } else {
            _combat_outline_off();
        }
    }

    _combat_highlight = targetHighlight;
}

// Checks if line of fire to the target object is blocked or not. Optionally calculate number of critters on the line of fire.
//
// 0x426CC4
bool _combat_is_shot_blocked(Object* sourceObj, int from, int to, Object* targetObj, int* numCrittersOnLof)
{
    if (numCrittersOnLof != nullptr) {
        *numCrittersOnLof = 0;
    }

    Object* obstacle = sourceObj;
    int current = from;
    while (obstacle != nullptr && current != to) {
        _make_straight_path_func(sourceObj, current, to, nullptr, &obstacle, 32, objectShootBlockingAtHooked);
        if (obstacle != nullptr) {
            if (FrmId(obstacle).objectType() != OBJ_TYPE_CRITTER && obstacle != targetObj) {
                return true;
            }

            if (numCrittersOnLof != nullptr && obstacle != targetObj && targetObj != nullptr) {
                // SFALL: Fix for combat_is_shot_blocked_ engine
                // function not taking the flags of critters in the
                // line of fire into account when calculating the hit
                // chance penalty of ranged attacks in
                // determine_to_hit_func_ engine function.
                if ((obstacle->data.critter.combat.results & (DAM_DEAD | DAM_KNOCKED_DOWN | DAM_KNOCKED_OUT)) == 0) {
                    *numCrittersOnLof += 1;

                    if ((obstacle->flags & OBJECT_MULTIHEX) != OBJECT_NONE) {
                        *numCrittersOnLof += 1;
                    }
                }
            }

            if ((obstacle->flags & OBJECT_MULTIHEX) != OBJECT_NONE) {
                // SFALL: Fix obtaining the next tile from a multihex object.
                // This bug does not cause any noticeable error in the function.
                current = obstacle->tile;
                if (current != to) {
                    Rotation rotation = tileGetRotationTo(current, to);
                    current = tileGetTileInDirection(current, rotation, 1);
                }
            } else {
                current = obstacle->tile;
            }
        }
    }

    return false;
}

// 0x426D94
int _combat_player_knocked_out_by()
{
    if ((gDude->data.critter.combat.results & DAM_DEAD) != DAM_NONE) {
        return -1;
    }

    if (_combat_ending_guy == nullptr) {
        return -1;
    }

    return _combat_ending_guy->data.critter.combat.team;
}

// 0x426DB8
int _combat_explode_scenery(Object* a1, Object* a2)
{
    _scr_explode_scenery(a1, a1->tile, weaponGetRocketExplosionRadius(nullptr), a1->elevation);
    return 0;
}

// 0x426DDC
void _combat_delete_critter(Object* obj)
{
    // TODO: Check entire function.
    if (!isInCombat()) {
        return;
    }

    if (_list_total == 0) {
        return;
    }

    int i;
    for (i = 0; i < _list_total; i++) {
        if (obj == _combat_list[i]) {
            break;
        }
    }

    if (i == _list_total) {
        return;
    }

    while (i < (_list_total - 1)) {
        _combat_list[i] = _combat_list[i + 1];
        aiInfoCopy(i + 1, i);
        i++;
    }

    _list_total--;

    _combat_list[_list_total] = obj;

    if (i >= _list_com) {
        if (i < (_list_noncom + _list_com)) {
            _list_noncom--;
        }
    } else {
        _list_com--;
    }

    obj->data.critter.combat.ap = 0;
    objectClearOutline(obj, nullptr);

    obj->data.critter.combat.whoHitMe = nullptr;
    _combatai_delete_critter(obj);
}

// 0x426EC4
void _combatKillCritterOutsideCombat(Object* critter_obj, char* msg)
{
    if (critter_obj != gDude) {
        displayMonitorAddMessage(msg);
        scriptExecProc(critter_obj->sid, SCRIPT_PROC_DESTROY);
        critterKill(critter_obj, ANIM_INVALID, 1);
    }
}

int combatGetTargetHighlight()
{
    return _combat_highlight;
}

static void criticalsInit()
{
    configGetBool(&gContentConfig, CONTENT_CONFIG_COMBAT_SECTION, "remove_critical_time_limits", &gRemoveCriticalTimeLimits, false);

    int mode = 2;
    configGetInt(&gSfallConfig, SFALL_CONFIG_MISC_KEY, SFALL_CONFIG_OVERRIDE_CRITICALS_MODE_KEY, &mode);
    if (mode < 0 || mode > 3) {
        mode = 0;
    }

    if (mode == 2 || mode == 3) {
        // Men
        // SFALL: Right arm messages as for the left arm: the crippled arm's
        // message only when it's crippled (sfall cfcc66ad, 2023-12).
        criticalsSetValue(KILL_TYPE_MAN, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MESSAGE_ID, 5010);
        criticalsSetValue(KILL_TYPE_MAN, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 5014);

        criticalsSetValue(KILL_TYPE_MAN, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_FLAGS, DAM_KNOCKED_DOWN | DAM_BYPASS);
        criticalsSetValue(KILL_TYPE_MAN, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MESSAGE_ID, 5019);

        // Women
        criticalsSetValue(KILL_TYPE_WOMAN, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MESSAGE_ID, 5110);
        criticalsSetValue(KILL_TYPE_WOMAN, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 5114);

        criticalsSetValue(KILL_TYPE_WOMAN, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_4, CRIT_DATA_MEMBER_MESSAGE_ID, 5110);
        criticalsSetValue(KILL_TYPE_WOMAN, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_4, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 5114);

        // Children
        criticalsSetValue(KILL_TYPE_CHILD, HIT_LOCATION_RIGHT_LEG, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_FLAGS, 0);
        criticalsSetValue(KILL_TYPE_CHILD, HIT_LOCATION_RIGHT_LEG, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MESSAGE_ID, 5216);
        criticalsSetValue(KILL_TYPE_CHILD, HIT_LOCATION_RIGHT_LEG, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 5000);

        criticalsSetValue(KILL_TYPE_CHILD, HIT_LOCATION_RIGHT_LEG, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_FLAGS, 0);
        criticalsSetValue(KILL_TYPE_CHILD, HIT_LOCATION_RIGHT_LEG, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MESSAGE_ID, 5216);
        criticalsSetValue(KILL_TYPE_CHILD, HIT_LOCATION_RIGHT_LEG, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 5000);

        criticalsSetValue(KILL_TYPE_CHILD, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_FLAGS, 0);
        criticalsSetValue(KILL_TYPE_CHILD, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MESSAGE_ID, 5216);
        criticalsSetValue(KILL_TYPE_CHILD, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 5000);

        criticalsSetValue(KILL_TYPE_CHILD, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_FLAGS, 0);
        criticalsSetValue(KILL_TYPE_CHILD, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MESSAGE_ID, 5216);
        criticalsSetValue(KILL_TYPE_CHILD, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 5000);

        criticalsSetValue(KILL_TYPE_CHILD, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_DAMAGE_MULTIPLIER, 4);
        criticalsSetValue(KILL_TYPE_CHILD, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_FLAGS, DAM_KNOCKED_DOWN | DAM_BYPASS);
        criticalsSetValue(KILL_TYPE_CHILD, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MESSAGE_ID, 5212);

        // Super Mutants
        // SFALL: The right arm's (as the left arm), not the left leg's, where
        // it replaced the knockdown message (sfall c0f11b7a, 2024-02).
        criticalsSetValue(KILL_TYPE_SUPER_MUTANT, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 5306);

        // Ghouls
        criticalsSetValue(KILL_TYPE_GHOUL, HIT_LOCATION_HEAD, CRITICAL_EFFECT_5, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_STAT, -1);

        // Brahmin
        criticalsSetValue(KILL_TYPE_BRAHMIN, HIT_LOCATION_HEAD, CRITICAL_EFFECT_5, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_STAT, -1);

        // Radscorpions
        criticalsSetValue(KILL_TYPE_RADSCORPION, HIT_LOCATION_RIGHT_LEG, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_FLAGS, DAM_KNOCKED_DOWN);

        criticalsSetValue(KILL_TYPE_RADSCORPION, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_FLAGS, DAM_KNOCKED_DOWN);
        criticalsSetValue(KILL_TYPE_RADSCORPION, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 5608);

        // Centaurs
        criticalsSetValue(KILL_TYPE_CENTAUR, HIT_LOCATION_TORSO, CRITICAL_EFFECT_4, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_FLAGS, DAM_KNOCKED_DOWN);

        criticalsSetValue(KILL_TYPE_CENTAUR, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_4, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_FLAGS, DAM_KNOCKED_DOWN);

        // Deathclaws
        criticalsSetValue(KILL_TYPE_DEATH_CLAW, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_FLAGS, DAM_CRIP_LEG_LEFT);
        criticalsSetValue(KILL_TYPE_DEATH_CLAW, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_FLAGS, DAM_CRIP_LEG_LEFT);
        criticalsSetValue(KILL_TYPE_DEATH_CLAW, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_4, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_FLAGS, DAM_CRIP_LEG_LEFT);
        criticalsSetValue(KILL_TYPE_DEATH_CLAW, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_5, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_FLAGS, DAM_CRIP_LEG_LEFT);
        criticalsSetValue(KILL_TYPE_DEATH_CLAW, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_6, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_FLAGS, DAM_CRIP_LEG_LEFT);

        // Geckos
        criticalsSetValue(KILL_TYPE_GECKO, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 5014);

        criticalsSetValue(KILL_TYPE_GECKO, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_1, CRIT_DATA_MEMBER_MESSAGE_ID, 6701);
        criticalsSetValue(KILL_TYPE_GECKO, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MESSAGE_ID, 6701);
        criticalsSetValue(KILL_TYPE_GECKO, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_FLAGS, DAM_KNOCKED_DOWN | DAM_BYPASS);
        criticalsSetValue(KILL_TYPE_GECKO, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MESSAGE_ID, 6704);
        criticalsSetValue(KILL_TYPE_GECKO, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_4, CRIT_DATA_MEMBER_MESSAGE_ID, 6704);
        criticalsSetValue(KILL_TYPE_GECKO, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_5, CRIT_DATA_MEMBER_MESSAGE_ID, 6704);
        criticalsSetValue(KILL_TYPE_GECKO, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_6, CRIT_DATA_MEMBER_MESSAGE_ID, 6704);

        // Aliens
        criticalsSetValue(KILL_TYPE_ALIEN, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 5014);

        criticalsSetValue(KILL_TYPE_ALIEN, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_FLAGS, DAM_KNOCKED_DOWN | DAM_BYPASS);

        // Giant Ants
        criticalsSetValue(KILL_TYPE_GIANT_ANT, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 5014);

        criticalsSetValue(KILL_TYPE_GIANT_ANT, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_FLAGS, DAM_KNOCKED_DOWN | DAM_BYPASS);

        // Big Bad Boss
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_HEAD, CRITICAL_EFFECT_1, CRIT_DATA_MEMBER_MESSAGE_ID, 5001);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_HEAD, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MESSAGE_ID, 5001);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_HEAD, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MESSAGE_ID, 5001);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_HEAD, CRITICAL_EFFECT_4, CRIT_DATA_MEMBER_MESSAGE_ID, 7105);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_HEAD, CRITICAL_EFFECT_5, CRIT_DATA_MEMBER_MESSAGE_ID, 7101);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_HEAD, CRITICAL_EFFECT_5, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 7104);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_HEAD, CRITICAL_EFFECT_6, CRIT_DATA_MEMBER_MESSAGE_ID, 7101);

        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_LEFT_ARM, CRITICAL_EFFECT_1, CRIT_DATA_MEMBER_MESSAGE_ID, 5008);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_LEFT_ARM, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MESSAGE_ID, 5008);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_LEFT_ARM, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MESSAGE_ID, 5009);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_LEFT_ARM, CRITICAL_EFFECT_4, CRIT_DATA_MEMBER_MESSAGE_ID, 5009);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_LEFT_ARM, CRITICAL_EFFECT_5, CRIT_DATA_MEMBER_MESSAGE_ID, 7102);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_LEFT_ARM, CRITICAL_EFFECT_6, CRIT_DATA_MEMBER_MESSAGE_ID, 7102);

        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_1, CRIT_DATA_MEMBER_MESSAGE_ID, 5008);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MESSAGE_ID, 5008);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MESSAGE_ID, 5009);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_4, CRIT_DATA_MEMBER_MESSAGE_ID, 5009);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_5, CRIT_DATA_MEMBER_MESSAGE_ID, 7102);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_RIGHT_ARM, CRITICAL_EFFECT_6, CRIT_DATA_MEMBER_MESSAGE_ID, 7102);

        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_TORSO, CRITICAL_EFFECT_5, CRIT_DATA_MEMBER_MESSAGE_ID, 7101);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_TORSO, CRITICAL_EFFECT_6, CRIT_DATA_MEMBER_MESSAGE_ID, 7101);

        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_RIGHT_LEG, CRITICAL_EFFECT_1, CRIT_DATA_MEMBER_MESSAGE_ID, 5023);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_RIGHT_LEG, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MESSAGE_ID, 7101);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_RIGHT_LEG, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 7103);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_RIGHT_LEG, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MESSAGE_ID, 7101);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_RIGHT_LEG, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 7103);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_RIGHT_LEG, CRITICAL_EFFECT_4, CRIT_DATA_MEMBER_MESSAGE_ID, 7103);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_RIGHT_LEG, CRITICAL_EFFECT_5, CRIT_DATA_MEMBER_MESSAGE_ID, 7103);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_RIGHT_LEG, CRITICAL_EFFECT_6, CRIT_DATA_MEMBER_MESSAGE_ID, 7103);

        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_1, CRIT_DATA_MEMBER_MESSAGE_ID, 5023);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MESSAGE_ID, 7101);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 7103);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MESSAGE_ID, 7101);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 7103);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_4, CRIT_DATA_MEMBER_MESSAGE_ID, 7103);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_5, CRIT_DATA_MEMBER_MESSAGE_ID, 7103);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_LEFT_LEG, CRITICAL_EFFECT_6, CRIT_DATA_MEMBER_MESSAGE_ID, 7103);

        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_EYES, CRITICAL_EFFECT_1, CRIT_DATA_MEMBER_MESSAGE_ID, 5027);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_EYES, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MESSAGE_ID, 5027);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_EYES, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MESSAGE_ID, 5027);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_EYES, CRITICAL_EFFECT_4, CRIT_DATA_MEMBER_MESSAGE_ID, 5027);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_EYES, CRITICAL_EFFECT_5, CRIT_DATA_MEMBER_MESSAGE_ID, 7104);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_EYES, CRITICAL_EFFECT_6, CRIT_DATA_MEMBER_MESSAGE_ID, 7104);

        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_GROIN, CRITICAL_EFFECT_1, CRIT_DATA_MEMBER_MESSAGE_ID, 5033);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_GROIN, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MESSAGE_ID, 5027);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_GROIN, CRITICAL_EFFECT_2, CRIT_DATA_MEMBER_MASSIVE_CRITICAL_MESSAGE_ID, 7101);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_GROIN, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_MESSAGE_ID, 7101);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_GROIN, CRITICAL_EFFECT_4, CRIT_DATA_MEMBER_MESSAGE_ID, 7101);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_GROIN, CRITICAL_EFFECT_5, CRIT_DATA_MEMBER_MESSAGE_ID, 7101);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_GROIN, CRITICAL_EFFECT_6, CRIT_DATA_MEMBER_MESSAGE_ID, 7101);

        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_3, CRIT_DATA_MEMBER_DAMAGE_MULTIPLIER, 3);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_5, CRIT_DATA_MEMBER_DAMAGE_MULTIPLIER, 4);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_5, CRIT_DATA_MEMBER_MESSAGE_ID, 7101);
        criticalsSetValue(KILL_TYPE_BIG_BAD_BOSS, HIT_LOCATION_UNCALLED, CRITICAL_EFFECT_6, CRIT_DATA_MEMBER_MESSAGE_ID, 7101);
    }

    if (mode == 1 || mode == 3) {
        char* criticalsConfigFilePath;
        configGetString(&gSfallConfig, SFALL_CONFIG_MISC_KEY, SFALL_CONFIG_OVERRIDE_CRITICALS_FILE_KEY, &criticalsConfigFilePath);
        if (criticalsConfigFilePath != nullptr && *criticalsConfigFilePath == '\0') {
            criticalsConfigFilePath = nullptr;
        }

        ScopedConfig criticalsConfig(criticalsConfigFilePath, false);
        if (criticalsConfig) {
            if (mode == 1) {
                char sectionKey[16];

                // Read original kill types (19) plus one for the player.
                for (KillType killType = KILL_TYPE_FIRST; killType < KILL_TYPE_DEFAULT_COUNT + 1; killType++) {
                    for (HitLocation hitLocation = HIT_LOCATION_FIRST; hitLocation < HIT_LOCATION_COUNT; hitLocation++) {
                        for (CriticalEffect effect = CRITICAL_EFFECT_FIRST; effect < CRITICAL_EFFECT_COUNT; effect++) {
                            snprintf(sectionKey, sizeof(sectionKey), "c_%02d_%d_%d", killType, hitLocation, effect);

                            // Update player kill type if needed.
                            KillType newKillType = killType == KILL_TYPE_DEFAULT_COUNT ? KILL_TYPE_PLAYER : killType;
                            for (CriticalHitDataMember dataMember = CRIT_DATA_MEMBER_FIRST; dataMember < CRIT_DATA_MEMBER_COUNT; dataMember++) {
                                int value = criticalsGetValue(newKillType, hitLocation, effect, dataMember);
                                if (configGetInt(criticalsConfig.get(), sectionKey, gCritDataMemberKeys[dataMember], &value)) {
                                    criticalsSetValue(newKillType, hitLocation, effect, dataMember, value);
                                }
                            }
                        }
                    }
                }
            } else if (mode == 3) {
                char ktSectionKey[32];
                char hitLocationSectionKey[32];
                char key[32];

                // Read Sfall kill types (38) plus one for the player.
                for (KillType killType = KILL_TYPE_FIRST; killType < KILL_TYPE_OVERRIDE_COUNT + 1; killType++) {
                    snprintf(ktSectionKey, sizeof(ktSectionKey), "c_%02d", killType);

                    int enabled = 0;
                    configGetInt(criticalsConfig.get(), ktSectionKey, "Enabled", &enabled);
                    if (enabled == 0) {
                        continue;
                    }

                    for (HitLocation hitLocation = HIT_LOCATION_FIRST; hitLocation < HIT_LOCATION_COUNT; hitLocation++) {
                        if (enabled < 2) {
                            bool hitLocationChanged = false;

                            snprintf(key, sizeof(key), "Part_%d", hitLocation);
                            configGetBool(criticalsConfig.get(), ktSectionKey, key, &hitLocationChanged);

                            if (!hitLocationChanged) {
                                continue;
                            }
                        }

                        snprintf(hitLocationSectionKey, sizeof(hitLocationSectionKey), "c_%02d_%d", killType, hitLocation);

                        for (CriticalEffect effect = CRITICAL_EFFECT_FIRST; effect < CRITICAL_EFFECT_COUNT; effect++) {
                            for (CriticalHitDataMember dataMember = CRIT_DATA_MEMBER_FIRST; dataMember < CRIT_DATA_MEMBER_COUNT; dataMember++) {
                                int value = criticalsGetValue(killType, hitLocation, effect, dataMember);
                                snprintf(key, sizeof(key), "e%d_%s", effect, gCritDataMemberKeys[dataMember]);
                                if (configGetInt(criticalsConfig.get(), hitLocationSectionKey, key, &value)) {
                                    criticalsSetValue(killType, hitLocation, effect, dataMember, value);
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    memcpy(gBaseCriticalHitTables, gCriticalHitTables, sizeof(gCriticalHitTables));
    memcpy(gBasePlayerCriticalHitTable, gPlayerCriticalHitTable, sizeof(gPlayerCriticalHitTable));
}

static void criticalsReset()
{
    memcpy(gCriticalHitTables, gBaseCriticalHitTables, sizeof(gBaseCriticalHitTables));
    memcpy(gPlayerCriticalHitTable, gBasePlayerCriticalHitTable, sizeof(gBasePlayerCriticalHitTable));
}

static void criticalsExit()
{
    criticalsReset();
}

int criticalsGetValue(KillType killType, HitLocation hitLocation, CriticalEffect effect, CriticalHitDataMember dataMember)
{
    if (killType == KILL_TYPE_PLAYER) {
        return gPlayerCriticalHitTable[hitLocation][effect].values[dataMember];
    } else {
        return gCriticalHitTables[killType][hitLocation][effect].values[dataMember];
    }
}

void criticalsSetValue(KillType killType, HitLocation hitLocation, CriticalEffect effect, CriticalHitDataMember dataMember, int value)
{
    if (killType == KILL_TYPE_PLAYER) {
        gPlayerCriticalHitTable[hitLocation][effect].values[dataMember] = value;
    } else {
        gCriticalHitTables[killType][hitLocation][effect].values[dataMember] = value;
    }
}

void criticalsResetValue(KillType killType, HitLocation hitLocation, CriticalEffect effect, CriticalHitDataMember dataMember)
{
    if (killType == KILL_TYPE_PLAYER) {
        gPlayerCriticalHitTable[hitLocation][effect].values[dataMember] = gBasePlayerCriticalHitTable[hitLocation][effect].values[dataMember];
    } else {
        gCriticalHitTables[killType][hitLocation][effect].values[dataMember] = gBaseCriticalHitTables[killType][hitLocation][effect].values[dataMember];
    }
}

bool criticalsNoTimeLimits()
{
    return gRemoveCriticalTimeLimits;
}

static void burstModInit()
{
    configGetBool(&gContentConfig, CONTENT_CONFIG_COMBAT_SECTION, "burst_enabled", &gBurstModEnabled);

    configGetInt(&gContentConfig, CONTENT_CONFIG_COMBAT_SECTION, "burst_center_mult", &gBurstModCenterMultiplier, 1);
    configGetInt(&gContentConfig, CONTENT_CONFIG_COMBAT_SECTION, "burst_center_div", &gBurstModCenterDivisor, 3);
    if (gBurstModCenterDivisor < 1) {
        gBurstModCenterDivisor = 1;
    }
    if (gBurstModCenterMultiplier > gBurstModCenterDivisor) {
        gBurstModCenterMultiplier = gBurstModCenterDivisor;
    }

    configGetInt(&gContentConfig, CONTENT_CONFIG_COMBAT_SECTION, "burst_target_mult", &gBurstModTargetMultiplier, 1);
    configGetInt(&gContentConfig, CONTENT_CONFIG_COMBAT_SECTION, "burst_target_div", &gBurstModTargetDivisor, 2);
    if (gBurstModTargetDivisor < 1) {
        gBurstModTargetDivisor = 1;
    }
    if (gBurstModTargetMultiplier > gBurstModTargetDivisor) {
        gBurstModTargetMultiplier = gBurstModTargetDivisor;
    }

    gBurstModCenterMultiplierDef = gBurstModCenterMultiplier;
    gBurstModCenterDivisorDef = gBurstModCenterDivisor;
    gBurstModTargetMultiplierDef = gBurstModTargetMultiplier;
    gBurstModTargetDivisorDef = gBurstModTargetDivisor;
    gBurstModScriptOverride = false;
}

static int burstModComputeRounds(int totalRounds, int* centerRoundsPtr, int* leftRoundsPtr, int* rightRoundsPtr)
{
    int totalRoundsMultiplied = totalRounds * gBurstModCenterMultiplier;
    int centerRounds = totalRoundsMultiplied / gBurstModCenterDivisor;
    if ((totalRoundsMultiplied % gBurstModCenterDivisor) != 0) {
        centerRounds++;
    }

    if (centerRounds == 0) {
        centerRounds++;
    }
    *centerRoundsPtr = centerRounds;

    int leftRounds = (totalRounds - centerRounds) / 2;
    int rightRounds = totalRounds - centerRounds - leftRounds;
    if (leftRounds != rightRounds && randomBetween(0, 1)) {
        leftRounds++;
        rightRounds--;
    }
    *leftRoundsPtr = leftRounds;
    *rightRoundsPtr = rightRounds;

    int centerRoundsMultiplied = centerRounds * gBurstModTargetMultiplier;
    int mainTargetRounds = centerRoundsMultiplied / gBurstModTargetDivisor;
    if ((centerRoundsMultiplied % gBurstModTargetDivisor) != 0) {
        mainTargetRounds++;
    }

    return mainTargetRounds;
}

static void unarmedInit()
{
    unarmedInitVanilla();
    unarmedInitCustom();
}

static void unarmedInitVanilla()
{
    UnarmedHitDescription* hitDescription;

    // Punch
    hitDescription = &(gUnarmedHitDescriptions[HIT_MODE_PUNCH]);
    hitDescription->minDamage = 1;
    hitDescription->maxDamage = 2;
    hitDescription->actionPointCost = 3;

    // Strong Punch
    hitDescription = &(gUnarmedHitDescriptions[HIT_MODE_STRONG_PUNCH]);
    hitDescription->requiredSkill = 55;
    hitDescription->requiredStats[STAT_AGILITY] = 6;
    hitDescription->minDamage = 1;
    hitDescription->maxDamage = 2;
    hitDescription->bonusDamage = 3;
    hitDescription->actionPointCost = 3;
    hitDescription->isPenetrate = false;
    hitDescription->isSecondary = false;

    // Hammer Punch
    hitDescription = &(gUnarmedHitDescriptions[HIT_MODE_HAMMER_PUNCH]);
    hitDescription->requiredLevel = 6;
    hitDescription->requiredSkill = 75;
    hitDescription->requiredStats[STAT_STRENGTH] = 5;
    hitDescription->requiredStats[STAT_AGILITY] = 6;
    hitDescription->minDamage = 1;
    hitDescription->maxDamage = 2;
    hitDescription->bonusDamage = 5;
    hitDescription->bonusCriticalChance = 5;
    hitDescription->actionPointCost = 3;

    // Lightning Punch
    hitDescription = &(gUnarmedHitDescriptions[HIT_MODE_HAYMAKER]);
    hitDescription->requiredLevel = 9;
    hitDescription->requiredSkill = 100;
    hitDescription->requiredStats[STAT_STRENGTH] = 5;
    hitDescription->requiredStats[STAT_AGILITY] = 7;
    hitDescription->minDamage = 1;
    hitDescription->maxDamage = 2;
    hitDescription->bonusDamage = 7;
    hitDescription->bonusCriticalChance = 15;
    hitDescription->actionPointCost = 3;

    // Chop Punch
    hitDescription = &(gUnarmedHitDescriptions[HIT_MODE_JAB]);
    hitDescription->requiredLevel = 5;
    hitDescription->requiredSkill = 75;
    hitDescription->requiredStats[STAT_STRENGTH] = 5;
    hitDescription->requiredStats[STAT_AGILITY] = 7;
    hitDescription->minDamage = 1;
    hitDescription->maxDamage = 2;
    hitDescription->bonusDamage = 3;
    hitDescription->bonusCriticalChance = 10;
    hitDescription->actionPointCost = 3;
    hitDescription->isSecondary = true;

    // Dragon Punch
    hitDescription = &(gUnarmedHitDescriptions[HIT_MODE_PALM_STRIKE]);
    hitDescription->requiredLevel = 12;
    hitDescription->requiredSkill = 115;
    hitDescription->requiredStats[STAT_STRENGTH] = 5;
    hitDescription->requiredStats[STAT_AGILITY] = 7;
    hitDescription->minDamage = 1;
    hitDescription->maxDamage = 2;
    hitDescription->bonusDamage = 7;
    hitDescription->bonusCriticalChance = 20;
    hitDescription->actionPointCost = 6;
    hitDescription->isPenetrate = true;
    hitDescription->isSecondary = true;

    // Force Punch
    hitDescription = &(gUnarmedHitDescriptions[HIT_MODE_PIERCING_STRIKE]);
    hitDescription->requiredLevel = 16;
    hitDescription->requiredSkill = 130;
    hitDescription->requiredStats[STAT_STRENGTH] = 5;
    hitDescription->requiredStats[STAT_AGILITY] = 7;
    hitDescription->minDamage = 1;
    hitDescription->maxDamage = 2;
    hitDescription->bonusDamage = 10;
    hitDescription->bonusCriticalChance = 40;
    hitDescription->actionPointCost = 8;
    hitDescription->isPenetrate = true;
    hitDescription->isSecondary = true;

    // Kick
    hitDescription = &(gUnarmedHitDescriptions[HIT_MODE_KICK]);
    hitDescription->minDamage = 1;
    hitDescription->maxDamage = 2;
    hitDescription->actionPointCost = 3;

    // Strong Kick
    hitDescription = &(gUnarmedHitDescriptions[HIT_MODE_STRONG_KICK]);
    hitDescription->requiredSkill = 40;
    hitDescription->requiredStats[STAT_AGILITY] = 6;
    hitDescription->minDamage = 1;
    hitDescription->maxDamage = 2;
    hitDescription->bonusDamage = 5;
    hitDescription->actionPointCost = 4;

    // Snap Kick
    hitDescription = &(gUnarmedHitDescriptions[HIT_MODE_SNAP_KICK]);
    hitDescription->requiredLevel = 6;
    hitDescription->requiredSkill = 60;
    hitDescription->requiredStats[STAT_AGILITY] = 6;
    hitDescription->minDamage = 1;
    hitDescription->maxDamage = 2;
    hitDescription->bonusDamage = 7;
    hitDescription->actionPointCost = 4;

    // Roundhouse Kick
    hitDescription = &(gUnarmedHitDescriptions[HIT_MODE_POWER_KICK]);
    hitDescription->requiredLevel = 9;
    hitDescription->requiredSkill = 80;
    hitDescription->requiredStats[STAT_STRENGTH] = 6;
    hitDescription->requiredStats[STAT_AGILITY] = 6;
    hitDescription->minDamage = 1;
    hitDescription->maxDamage = 2;
    hitDescription->bonusDamage = 9;
    hitDescription->bonusCriticalChance = 5;
    hitDescription->actionPointCost = 4;

    // Kip Kick
    hitDescription = &(gUnarmedHitDescriptions[HIT_MODE_HIP_KICK]);
    hitDescription->requiredLevel = 6;
    hitDescription->requiredSkill = 60;
    hitDescription->requiredStats[STAT_STRENGTH] = 6;
    hitDescription->requiredStats[STAT_AGILITY] = 7;
    hitDescription->minDamage = 1;
    hitDescription->maxDamage = 2;
    hitDescription->bonusDamage = 7;
    hitDescription->actionPointCost = 7;
    hitDescription->isSecondary = true;

    // Jump Kick
    hitDescription = &(gUnarmedHitDescriptions[HIT_MODE_HOOK_KICK]);
    hitDescription->requiredLevel = 12;
    hitDescription->requiredSkill = 100;
    hitDescription->requiredStats[STAT_STRENGTH] = 6;
    hitDescription->requiredStats[STAT_AGILITY] = 7;
    hitDescription->minDamage = 1;
    hitDescription->maxDamage = 2;
    hitDescription->bonusDamage = 9;
    hitDescription->bonusCriticalChance = 10;
    hitDescription->actionPointCost = 7;
    hitDescription->isPenetrate = true;
    hitDescription->isSecondary = true;

    // Death Blossom Kick
    hitDescription = &(gUnarmedHitDescriptions[HIT_MODE_PIERCING_KICK]);
    hitDescription->requiredLevel = 15;
    hitDescription->requiredSkill = 125;
    hitDescription->requiredStats[STAT_STRENGTH] = 6;
    hitDescription->requiredStats[STAT_AGILITY] = 8;
    hitDescription->minDamage = 1;
    hitDescription->maxDamage = 2;
    hitDescription->bonusDamage = 12;
    hitDescription->bonusCriticalChance = 50;
    hitDescription->actionPointCost = 9;
    hitDescription->isPenetrate = true;
    hitDescription->isSecondary = true;
}

static void unarmedInitCustom()
{
    char* unarmedFileName = nullptr;
    configGetString(&gSfallConfig, SFALL_CONFIG_MISC_KEY, SFALL_CONFIG_UNARMED_FILE_KEY, &unarmedFileName);
    if (unarmedFileName == nullptr || *unarmedFileName == '\0') {
        return;
    }

    ScopedConfig unarmedConfig(unarmedFileName, false);
    if (!unarmedConfig) {
        return;
    }

    char section[4];
    char statKey[6];

    for (HitMode hitMode = HIT_MODE_FIRST; hitMode < HIT_MODE_COUNT; hitMode++) {
        if (!isUnarmedHitMode(hitMode)) {
            continue;
        }

        UnarmedHitDescription* hitDescription = &(gUnarmedHitDescriptions[hitMode]);
        snprintf(section, sizeof(section), "%d", hitMode);

        configGetInt(unarmedConfig.get(), section, "ReqLevel", &(hitDescription->requiredLevel));
        configGetInt(unarmedConfig.get(), section, "SkillLevel", &(hitDescription->requiredSkill));
        configGetInt(unarmedConfig.get(), section, "MinDamage", &(hitDescription->minDamage));
        configGetInt(unarmedConfig.get(), section, "MaxDamage", &(hitDescription->maxDamage));
        configGetInt(unarmedConfig.get(), section, "BonusDamage", &(hitDescription->bonusDamage));
        configGetInt(unarmedConfig.get(), section, "BonusCrit", &(hitDescription->bonusCriticalChance));
        configGetInt(unarmedConfig.get(), section, "APCost", &(hitDescription->actionPointCost));
        configGetBool(unarmedConfig.get(), section, "BonusDamage", &(hitDescription->isPenetrate));
        configGetBool(unarmedConfig.get(), section, "Secondary", &(hitDescription->isSecondary));

        for (Stat stat = STAT_FIRST; stat < PRIMARY_STAT_COUNT; stat++) {
            snprintf(statKey, sizeof(statKey), "Stat%d", stat);
            configGetInt(unarmedConfig.get(), section, statKey, &(hitDescription->requiredStats[stat]));
        }
    }
}

int unarmedGetDamage(HitMode hitMode, int* minDamagePtr, int* maxDamagePtr)
{
    UnarmedHitDescription* hitDescription = &(gUnarmedHitDescriptions[hitMode]);
    *minDamagePtr = hitDescription->minDamage;
    *maxDamagePtr = hitDescription->maxDamage;
    return hitDescription->bonusDamage;
}

int unarmedGetBonusCriticalChance(HitMode hitMode)
{
    UnarmedHitDescription* hitDescription = &(gUnarmedHitDescriptions[hitMode]);
    return hitDescription->bonusCriticalChance;
}

int unarmedGetActionPointCost(HitMode hitMode)
{
    UnarmedHitDescription* hitDescription = &(gUnarmedHitDescriptions[hitMode]);
    return hitDescription->actionPointCost;
}

bool unarmedIsPenetrating(HitMode hitMode)
{
    UnarmedHitDescription* hitDescription = &(gUnarmedHitDescriptions[hitMode]);
    return hitDescription->isPenetrate;
}

HitMode unarmedGetPunchHitMode(bool isSecondary)
{
    HitMode hitMode = unarmedGetHitModeInRange(FIRST_ADVANCED_PUNCH_HIT_MODE, LAST_ADVANCED_PUNCH_HIT_MODE, isSecondary);
    if (hitMode == HIT_MODE_INVALID) {
        hitMode = HIT_MODE_PUNCH;
    }
    return hitMode;
}

HitMode unarmedGetKickHitMode(bool isSecondary)
{
    HitMode hitMode = unarmedGetHitModeInRange(FIRST_ADVANCED_KICK_HIT_MODE, LAST_ADVANCED_KICK_HIT_MODE, isSecondary);
    if (hitMode == HIT_MODE_INVALID) {
        hitMode = HIT_MODE_KICK;
    }
    return hitMode;
}

static HitMode unarmedGetHitModeInRange(HitMode firstHitMode, HitMode lastHitMode, bool isSecondary)
{
    HitMode hitMode = HIT_MODE_INVALID;

    int unarmed = skillGetValue(gDude, SKILL_UNARMED);
    int level = pcGetStat(PC_STAT_LEVEL);
    int stats[PRIMARY_STAT_COUNT];
    for (Stat stat = STAT_FIRST; stat < PRIMARY_STAT_COUNT; stat++) {
        stats[stat] = critterGetStat(gDude, stat);
    }

    for (HitMode candidateHitMode = firstHitMode; candidateHitMode <= lastHitMode; candidateHitMode++) {
        UnarmedHitDescription* hitDescription = &(gUnarmedHitDescriptions[candidateHitMode]);
        if (isSecondary != hitDescription->isSecondary) {
            continue;
        }

        if (unarmed < hitDescription->requiredSkill) {
            continue;
        }

        if (level < hitDescription->requiredLevel) {
            continue;
        }

        bool missingStats = false;
        for (Stat stat = STAT_FIRST; stat < PRIMARY_STAT_COUNT; stat++) {
            if (stats[stat] < hitDescription->requiredStats[stat]) {
                missingStats = true;
                break;
            }
        }
        if (missingStats) {
            continue;
        }

        hitMode = candidateHitMode;
    }

    return hitMode;
}

static void damageModInit()
{
    gDamageCalculationType = DamageCalculationType::Vanilla;
    configGetEnum<DamageCalculationType>(&gContentConfig, CONTENT_CONFIG_COMBAT_SECTION, "damage_formula", &gDamageCalculationType, DamageCalculationType::Vanilla);

    gBonusHthDamageFix = true;
    configGetBool(&gContentConfig, CONTENT_CONFIG_COMBAT_SECTION, "bonus_hth_damage_fix", &gBonusHthDamageFix);

    gDisplayBonusDamage = settings.ui.display_bonus_damage;
}

bool damageModGetBonusHthDamageFix()
{
    return gBonusHthDamageFix;
}

bool damageModGetDisplayBonusDamage()
{
    return gDisplayBonusDamage;
}

static void damageModCalculateGlovz(DamageCalculationContext* context)
{
    int ammoX = weaponGetAmmoDamageMultiplier(context->attack->weapon);
    if (ammoX <= 0) {
        ammoX = 1;
    }

    int ammoY = weaponGetAmmoDamageDivisor(context->attack->weapon);
    if (ammoY <= 0) {
        ammoY = 1;
    }

    int ammoDamageResistance = weaponGetAmmoDamageResistanceModifier(context->attack->weapon);
    if (ammoDamageResistance > 0) {
        ammoDamageResistance = -ammoDamageResistance;
    }

    int calculatedDamageThreshold = context->damageThreshold;
    if (calculatedDamageThreshold > 0) {
        calculatedDamageThreshold = damageModGlovzDivRound(calculatedDamageThreshold, ammoY);
    }

    int calculatedDamageResistance = context->damageResistance;
    if (calculatedDamageResistance > 0) {
        if (context->difficultyDamagePercent > 100) {
            calculatedDamageResistance -= 20;
        } else if (context->difficultyDamagePercent < 100) {
            calculatedDamageResistance += 20;
        }

        calculatedDamageResistance += ammoDamageResistance;

        calculatedDamageResistance = damageModGlovzDivRound(calculatedDamageResistance, ammoX);

        if (calculatedDamageResistance >= 100) {
            return;
        }
    }

    for (int index = 0; index < context->ammoQuantity; index++) {
        int damage = weaponGetDamage(context->attack->attacker, context->attack->hitMode);

        damage += context->damageBonus;
        if (damage <= 0) {
            continue;
        }

        if (context->damageThreshold > 0) {
            damage -= calculatedDamageThreshold;
            if (damage <= 0) {
                continue;
            }
        }

        if (context->damageResistance > 0) {
            damage -= damageModGlovzDivRound(damage * calculatedDamageResistance, 100);
            if (damage <= 0) {
                continue;
            }
        }

        if (context->damageThreshold <= 0 && context->damageResistance <= 0) {
            if (ammoX > 1 && ammoY > 1) {
                damage += damageModGlovzDivRound(damage * 15, 100);
            } else if (ammoX > 1) {
                damage += damageModGlovzDivRound(damage * 20, 100);
            } else if (ammoY > 1) {
                damage += damageModGlovzDivRound(damage * 10, 100);
            }
        }

        if (gDamageCalculationType == DamageCalculationType::GlovzWithDamageMultiplierTweak) {
            damage += damageModGlovzDivRound(damage * context->baseDamageMult * 25, 100);
        } else {
            damage = damage * context->baseDamageMult / 2;
        }

        if (damage > 0) {
            *context->damagePtr += damage;
        }
    }
}

static int damageModGlovzDivRound(int dividend, int divisor)
{
    if (dividend < divisor) {
        return dividend != divisor && dividend * 2 <= divisor ? 0 : 1;
    }

    int quotient = dividend / divisor;
    dividend %= divisor;

    if (dividend == 0) {
        return quotient;
    }

    dividend *= 2;

    if (dividend > divisor || (dividend == divisor && (quotient & 1) != 0)) {
        quotient += 1;
    }

    return quotient;
}

static void damageModCalculateYaam(DamageCalculationContext* context)
{
    int damageMultiplier = context->baseDamageMult * weaponGetAmmoDamageMultiplier(context->attack->weapon);
    int damageDivisor = weaponGetAmmoDamageDivisor(context->attack->weapon);

    int ammoDamageResistance = weaponGetAmmoDamageResistanceModifier(context->attack->weapon);

    int calculatedDamageThreshold = context->damageThreshold - ammoDamageResistance;
    int damageResistance = calculatedDamageThreshold;

    if (calculatedDamageThreshold >= 0) {
        damageResistance = 0;
    } else {
        calculatedDamageThreshold = 0;
        damageResistance *= 10;
    }

    int calculatedDamageResistance = context->damageResistance + damageResistance;
    if (calculatedDamageResistance < 0) {
        calculatedDamageResistance = 0;
    } else if (calculatedDamageResistance >= 100) {
        return;
    }

    for (int index = 0; index < context->ammoQuantity; index++) {
        int damage = weaponGetDamage(context->attack->attacker, context->attack->hitMode);
        damage += context->damageBonus;

        damage -= calculatedDamageThreshold;
        if (damage <= 0) {
            continue;
        }

        damage *= damageMultiplier;
        if (damageDivisor != 0) {
            damage /= damageDivisor;
        }

        damage /= 2;
        damage *= context->difficultyDamagePercent;
        damage /= 100;

        damage -= damage * calculatedDamageResistance / 100;

        if (damage > 0) {
            *context->damagePtr += damage;
        }
    }
}

int combat_get_hit_location_penalty(HitLocation hitLocation)
{
    if (hitLocationIsValid(hitLocation)) {
        return hit_location_penalty[hitLocation];
    }

    return 0;
}

void combat_set_hit_location_penalty(HitLocation hitLocation, int penalty)
{
    if (hitLocationIsValid(hitLocation)) {
        hit_location_penalty[hitLocation] = penalty;
    }
}

void combat_reset_hit_location_penalty()
{
    for (HitLocation hitLocation = HIT_LOCATION_FIRST; hitLocation < HIT_LOCATION_COUNT; hitLocation++) {
        hit_location_penalty[hitLocation] = hit_location_penalty_default[hitLocation];
    }
}

void combatSetFo1HitChance(bool enabled)
{
    fo1HitChance = enabled;
}

void combatResetFo1HitChance()
{
    fo1HitChance = false;
}

Attack* combat_get_data()
{
    return &_main_ctd;
}

} // namespace fallout
