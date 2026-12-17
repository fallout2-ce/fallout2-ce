#include "random.h"
#include "sfall_script_hooks.h"

#include <limits.h>
#include <stdlib.h>

#include <random>

#include "combat.h"
#include "debug.h"
#include "platform_compat.h"
#include "scripts.h"

namespace fallout {

static int _roll_reset_();
static Roll randomTranslateRoll(int delta, int criticalSuccessModifier);
static int getRandom(int max);
static int randomInt32();
static void randomSeedPrerandomInternal(int seed);
static unsigned int randomGetSeed();
static void randomValidatePrerandom();

// 0x50D4BA
// Chi-square critical value at alpha=0.05 with 24 degrees of freedom.
static const double kChiSquared95Threshold = 36.42;

// 0x50D4C2
static const double kExpectedBucketHits = 4000;

// 0x51C694 iy
static int _iy = 0;

// 0x6648D0 iv
static int _iv[32];

// 0x664950 idum
static int _idum;

// 0x4A2FE0 roll_init
void randomInit()
{
    unsigned int randomSeed = randomGetSeed();
    std::srand(randomSeed);

    int pseudorandomSeed = randomInt32();
    randomSeedPrerandomInternal(pseudorandomSeed);

    randomValidatePrerandom();
}

// Note: Collapsed.
//
// 0x4A2FFC
static int _roll_reset_()
{
    return 0;
}

// NOTE: Uncollapsed 0x4A2FFC.
void randomReset()
{
    _roll_reset_();
}

// NOTE: Uncollapsed 0x4A2FFC.
void randomExit()
{
    _roll_reset_();
}

// NOTE: Uncollapsed 0x4A2FFC.
int randomSave(File* stream)
{
    return _roll_reset_();
}

// NOTE: Uncollapsed 0x4A2FFC.
int randomLoad(File* stream)
{
    return _roll_reset_();
}

// Rolls d% against [difficulty].
//
// 0x4A3000 roll_check
Roll randomRoll(int difficulty, int criticalSuccessModifier, int* howMuchPtr, RollCheckEvent rollCheckEvent)
{
    int rollVal = randomBetween(1, 100);
    int delta = difficulty - rollVal;
    Roll result = randomTranslateRoll(delta, criticalSuccessModifier);
    if (rollCheckEvent != RollCheckEvent::None) {
        // Hook arg4 is the random chance: difficulty - d%.
        result = scriptHooks_RollCheck(static_cast<int>(rollCheckEvent), result, difficulty, criticalSuccessModifier, delta);
    }

    if (howMuchPtr != nullptr) {
        *howMuchPtr = delta;
    }

    return result;
}

// Translates raw d% result into [Roll] constants, possibly upgrading to
// criticals (starting from day 2).
//
// 0x4A3030 roll_check_critical
static Roll randomTranslateRoll(int delta, int criticalSuccessModifier)
{
    unsigned int gameTime = gameTimeGetTime();

    Roll roll;
    if (delta < 0) {
        roll = Roll::Failure;

        if (criticalsNoTimeLimits() || (gameTime / GAME_TIME_TICKS_PER_DAY) >= 1) {
            // 10% to become critical failure.
            if (randomBetween(1, 100) <= -delta / 10) {
                roll = Roll::CriticalFailure;
            }
        }
    } else {
        roll = Roll::Success;

        if (criticalsNoTimeLimits() || (gameTime / GAME_TIME_TICKS_PER_DAY) >= 1) {
            // 10% + modifier to become critical success.
            if (randomBetween(1, 100) <= delta / 10 + criticalSuccessModifier) {
                roll = Roll::CriticalSuccess;
            }
        }
    }

    return roll;
}

// 0x4A30C0 roll_random
int randomBetween(int min, int max)
{
    int result;

    if (min <= max) {
        result = min + getRandom(max - min + 1);
    } else {
        result = max + getRandom(min - max + 1);
    }

    if (result < min || result > max) {
        debugPrint("Random number %d is not in range %d to %d", result, min, max);
        result = min;
    }

    return result;
}

// 0x4A30FC ran1
static int getRandom(int max)
{
    int seed = 16807 * (_idum % 127773) - 2836 * (_idum / 127773);

    if (seed < 0) {
        seed += 0x7FFFFFFF;
    }

    if (seed < 0) {
        seed += 0x7FFFFFFF;
    }

    int idx = _iy & 0x1F;
    int value = _iv[idx];
    _iv[idx] = seed;
    _iy = value;
    _idum = seed;

    return value % max;
}

// 0x4A31A0 roll_set_seed
void randomSeedPrerandom(int seed)
{
    if (seed == -1) {
        // NOTE: Uninline.
        seed = randomInt32();
    }

    randomSeedPrerandomInternal(seed);
}

// 0x4A31C4 random_seed
static int randomInt32()
{
    return std::rand();
}

// 0x4A31E0 seed_generator
static void randomSeedPrerandomInternal(int seed)
{
    int num = seed;
    if (num < 1) {
        num = 1;
    }

    for (int index = 39; index >= 0; index--) {
        num = 16807 * (num % 127773) - 2836 * (num / 127773);

        if (num < 0) {
            num += INT_MAX;
        }

        if (index < 32) {
            _iv[index] = num;
        }
    }

    _iy = _iv[0];
    _idum = num;
}

// Provides seed for random number generator.
//
// 0x4A3258 timer_read
static unsigned int randomGetSeed()
{
    return compat_timeGetTime();
}

// 0x4A3264 check_chi_squared
static void randomValidatePrerandom()
{
    int results[25];

    for (int index = 0; index < 25; index++) {
        results[index] = 0;
    }

    for (int attempt = 0; attempt < 100000; attempt++) {
        int value = randomBetween(1, 25);
        if (value - 1 < 0) {
            debugPrint("I made a negative number %d\n", value - 1);
        }

        results[value - 1]++;
    }

    double chiSquared = 0.0;

    for (int index = 0; index < 25; index++) {
        double contrib = ((double)results[index] - kExpectedBucketHits) * ((double)results[index] - kExpectedBucketHits) / kExpectedBucketHits;
        chiSquared += contrib;
    }

    debugPrint("Chi squared is %f, P = %f at 0.05\n", chiSquared, kExpectedBucketHits);

    if (chiSquared < kChiSquared95Threshold) {
        debugPrint("Sequence is random, 95%% confidence.\n");
    } else {
        debugPrint("Warning! Sequence is not random, 95%% confidence.\n");
    }
}

} // namespace fallout
