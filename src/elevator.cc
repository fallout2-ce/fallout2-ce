#include "elevator.h"

#include <string.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <string_view>

#include <SDL.h>

#include "art.h"
#include "cycle.h"
#include "dbox.h"
#include "debug.h"
#include "draw.h"
#include "game_mouse.h"
#include "game_sound.h"
#include "geometry.h"
#include "input.h"
#include "interface.h"
#include "kb.h"
#include "map.h"
#include "pipboy.h"
#include "scheduler.h"
#include "scripts.h"
#include "settings.h"
#include "sfall_config.h"
#include "svga.h"
#include "touch.h"
#include "window_manager.h"
#include "worldmap.h"

namespace fallout {

// The maximum number of elevator levels.
#define ELEVATOR_LEVEL_MAX (4)

// Max number of elevators that can be loaded from elevators.ini. This limit is
// emposed by Sfall.
#define ELEVATORS_MAX 50

typedef enum ElevatorFrm {
    ELEVATOR_FRM_BUTTON_DOWN,
    ELEVATOR_FRM_BUTTON_UP,
    ELEVATOR_FRM_GAUGE,
    ELEVATOR_FRM_COUNT,
} ElevatorFrm;

typedef struct ElevatorBackground {
    InterfaceFrameId backgroundFrmId;
    InterfaceFrameId panelFrmId;
} ElevatorBackground;

typedef struct ElevatorDescription {
    Map map;
    int elevation;
    int tile;
} ElevatorDescription;

static int elevatorWindowInit(int elevator);
static void elevatorWindowFree();
static int elevatorGetLevelFromKeyCode(int elevator, int keyCode);
static int elevatorGetLevelFromEscKey(int elevator, int map);

// 0x43E950 grph_id_2
static constexpr InterfaceFrmId kElevatorFrmIds[ELEVATOR_FRM_COUNT] = {
    InterfaceFrameId::MapElevatorButtonIn,
    InterfaceFrameId::MapElevatorButtonOut,
    InterfaceFrameId::MapElevatorGaj000,
};

// 0x43E95C intotal
static constexpr std::array<ElevatorBackground, ELEVATORS_MAX> defaultElevatorBackgrounds = { {
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorMast1, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorMast1, InterfaceFrameId::MapElevatorMast2 },
    { InterfaceFrameId::MapElevatorMil1, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorMil1, InterfaceFrameId::MapElevatorMil2 },
    { InterfaceFrameId::MapElevatorMil1, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorMil1, InterfaceFrameId::MapElevatorMil3 },
    { InterfaceFrameId::MapElevatorVault, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorMil1, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorMil1, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorMil1, InterfaceFrameId::MapElevatorMil2 },
    { InterfaceFrameId::MapElevatorSierraBase, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorVault, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorVault, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorVault, InterfaceFrameId::Invalid },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
    { InterfaceFrameId::MapElevatorBos, InterfaceFrameId::MapElevatorBos2 },
} };

// Number of levels for eleveators.
//
// 0x43EA1C btncnt
static constexpr std::array<int, ELEVATORS_MAX> defaultElevatorLevels = { {
    4,
    2,
    3,
    2,
    3,
    2,
    3,
    3,
    3,
    3,
    3,
    2,
    4,
    2,
    3,
    3,
    3,
    2,
    2,
    2,
    2,
    2,
    2,
    2,
} };

// 0x43EA7C retvals
static constexpr std::array<std::array<ElevatorDescription, ELEVATOR_LEVEL_MAX>, ELEVATORS_MAX> defaultElevatorDescriptions = { {
    { {
        { MAP_KLAMATH_GRAZE, ELEVATION_FIRST, 18940 },
        { MAP_KLAMATH_GRAZE, ELEVATION_SECOND, 18936 },
        { MAP_VAULTCITY_COURTYARD, ELEVATION_FIRST, 21340 },
        { MAP_VAULTCITY_COURTYARD, ELEVATION_SECOND, 21340 },
    } },
    { {
        { MAP_KLAMATH_TRAPCAVES, ELEVATION_FIRST, 20502 },
        { MAP_KLAMATH_GRAZE, ELEVATION_FIRST, 14912 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_GECKO_JUNKYARD, ELEVATION_FIRST, 12498 },
        { MAP_GECKO_JUNKYARD, ELEVATION_SECOND, 20094 },
        { MAP_GECKO_ACCESS_TUNNELS, ELEVATION_FIRST, 17312 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_GECKO_ACCESS_TUNNELS, ELEVATION_FIRST, 16140 },
        { MAP_GECKO_ACCESS_TUNNELS, ELEVATION_SECOND, 16140 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_MILITARY_BASE_12, ELEVATION_FIRST, 14920 },
        { MAP_MILITARY_BASE_12, ELEVATION_SECOND, 15120 },
        { MAP_MILITARY_BASE_34, ELEVATION_FIRST, 12944 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_MILITARY_BASE_34, ELEVATION_FIRST, 24520 },
        { MAP_MILITARY_BASE_34, ELEVATION_SECOND, 25316 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_NCR_DOWNTOWN, ELEVATION_FIRST, 22526 },
        { MAP_NCR_DOWNTOWN, ELEVATION_SECOND, 22526 },
        { MAP_NCR_DOWNTOWN, ELEVATION_THIRD, 22526 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_NCR_DOWNTOWN, ELEVATION_THIRD, 14086 },
        { MAP_NCR_COUNCIL_1, ELEVATION_FIRST, 14086 },
        { MAP_NCR_COUNCIL_1, ELEVATION_THIRD, 14086 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_VAULT_13, ELEVATION_FIRST, 14104 },
        { MAP_VAULT_13, ELEVATION_SECOND, 22504 },
        { MAP_VAULT_13, ELEVATION_THIRD, 17312 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_KLAMATH_1, ELEVATION_FIRST, 13704 },
        { MAP_KLAMATH_1, ELEVATION_SECOND, 23302 },
        { MAP_KLAMATH_1, ELEVATION_THIRD, 17308 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_SIERRA_123, ELEVATION_FIRST, 19300 },
        { MAP_SIERRA_123, ELEVATION_SECOND, 19300 },
        { MAP_SIERRA_123, ELEVATION_THIRD, 20110 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_SIERRA_123, ELEVATION_THIRD, 20118 },
        { MAP_SIERRA_4, ELEVATION_FIRST, 21710 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_SIERRA_123, ELEVATION_FIRST, 20122 },
        { MAP_SIERRA_123, ELEVATION_SECOND, 20124 },
        { MAP_SIERRA_123, ELEVATION_THIRD, 20940 },
        { MAP_SIERRA_4, ELEVATION_FIRST, 22540 },
    } },
    { {
        { MAP_KLAMATH_TOXICCAVES, ELEVATION_SECOND, 16052 },
        { MAP_KLAMATH_TOXICCAVES, ELEVATION_THIRD, 14480 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_DEN_ENTRANCE, ELEVATION_FIRST, 14104 },
        { MAP_DEN_ENTRANCE, ELEVATION_SECOND, 22504 },
        { MAP_DEN_ENTRANCE, ELEVATION_THIRD, 17312 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_VAULT_CITY_VAULT, ELEVATION_FIRST, 14104 },
        { MAP_VAULT_CITY_VAULT, ELEVATION_SECOND, 22504 },
        { MAP_VAULT_CITY_VAULT, ELEVATION_THIRD, 17312 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_VAULT_15, ELEVATION_FIRST, 13704 },
        { MAP_VAULT_15, ELEVATION_SECOND, 23302 },
        { MAP_VAULT_15, ELEVATION_THIRD, 17308 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_VAULT_15_EAST_ENTRANCE, ELEVATION_FIRST, 17285 },
        { MAP_VAULT_15, ELEVATION_FIRST, 19472 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_NAVARRO_ENTRANCE, ELEVATION_THIRD, 10701 },
        { MAP_NAVARRO_ENTRANCE, ELEVATION_SECOND, 10705 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_NAVARRO_ENTRANCE, ELEVATION_THIRD, 14697 },
        { MAP_NAVARRO_ENTRANCE, ELEVATION_SECOND, 15099 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_NAVARRO_ENTRANCE, ELEVATION_THIRD, 23877 },
        { MAP_NAVARRO_ENTRANCE, ELEVATION_SECOND, 25481 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_NAVARRO_ENTRANCE, ELEVATION_THIRD, 26130 },
        { MAP_NAVARRO_ENTRANCE, ELEVATION_SECOND, 24721 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_SAN_FRAN_CHINATOWN, ELEVATION_FIRST, 23953 },
        { MAP_SHI_TEMPLE, ELEVATION_SECOND, 16526 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
    { {
        { MAP_REDDING_WANAMINGO_ENT, ELEVATION_FIRST, 13901 },
        { MAP_REDDING_WANAMINGO_12, ELEVATION_SECOND, 17923 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
        { MAP_RND_DESERT_1, ELEVATION_FIRST, -1 },
    } },
} };

// NOTE: These values are also used as key bindings.
//
// 0x43EEFC keytable
static constexpr std::array<std::array<char, ELEVATOR_LEVEL_MAX>, ELEVATORS_MAX> defaultElevatorLevelLabels = { {
    { '1', '2', '3', '4' },
    { 'G', '1', '\0', '\0' },
    { '1', '2', '3', '\0' },
    { '3', '4', '\0', '\0' },
    { '1', '2', '3', '\0' },
    { '3', '4', '\0', '\0' },
    { '1', '2', '3', '\0' },
    { '3', '4', '6', '\0' },
    { '1', '2', '3', '\0' },
    { '1', '2', '3', '\0' },
    { '1', '2', '3', '\0' },
    { '3', '4', '\0', '\0' },
    { '1', '2', '3', '4' },
    { '1', '2', '\0', '\0' },
    { '1', '2', '3', '\0' },
    { '1', '2', '3', '\0' },
    { '1', '2', '3', '\0' },
    { '1', '2', '\0', '\0' },
    { '1', '2', '\0', '\0' },
    { '1', '2', '\0', '\0' },
    { '1', '2', '\0', '\0' },
    { '1', '2', '\0', '\0' },
    { '1', '2', '\0', '\0' },
    { '1', '2', '\0', '\0' },
} };

static auto gElevatorBackgrounds = defaultElevatorBackgrounds;
static auto gElevatorLevels = defaultElevatorLevels;
static auto gElevatorDescriptions = defaultElevatorDescriptions;
static auto gElevatorLevelLabels = defaultElevatorLevelLabels;

// 0x51862C sfxtable
static const char* gElevatorSoundEffects[ELEVATOR_LEVEL_MAX - 1][ELEVATOR_LEVEL_MAX] = {
    {
        "ELV1_1",
        "ELV1_1",
        "ERROR",
        "ERROR",
    },
    {
        "ELV1_2",
        "ELV1_2",
        "ELV1_1",
        "ERROR",
    },
    {
        "ELV1_3",
        "ELV1_3",
        "ELV2_3",
        "ELV1_1",
    },
};

// 0x570A54 elev_win
static int gElevatorWindow;

// 0x570A6C win_buf_2
static unsigned char* gElevatorWindowBuffer;

// 0x570A70 bk_enable_2
static bool gElevatorWindowIsoWasEnabled;

static FrmImage _elevatorFrmImages[ELEVATOR_FRM_COUNT];
static FrmImage _elevatorBackgroundFrmImage;
static FrmImage _elevatorPanelFrmImage;

// Custom elevators identify the starting button by map and elevation. A unique
// map match is the fallback; ambiguous or absent matches use the first button.
static int elevatorFindStartingLevel(int elevator, Map map, int elevation)
{
    int mapLevel = 0;
    int mapMatches = 0;
    for (int level = 0; level < gElevatorLevels[elevator]; level++) {
        const auto& destination = gElevatorDescriptions[elevator][level];
        if (destination.map != map) {
            continue;
        }
        if (destination.elevation == elevation) {
            return level;
        }
        mapLevel = level;
        mapMatches++;
    }
    if (mapMatches == 1) {
        return mapLevel;
    }
    debugPrint("\nElevator select: custom elevator %d has no destination for map=%d elevation=%d; starting at first button",
        elevator, static_cast<int>(map), elevation);
    return 0;
}

static float elevatorAdvanceGauge(float position, float target, float step)
{
    // Snap to the destination before drawing when the final step crosses it.
    return step < 0.0f ? std::max(position + step, target) : std::min(position + step, target);
}

// Presents elevator dialog for player to pick a desired level.
//
// 0x43EF5C elevator_select
int elevatorSelectLevel(int elevator, Map* mapPtr, int* elevationPtr, int* tilePtr)
{
    if (elevator < 0 || elevator >= ELEVATORS_MAX) {
        return -1;
    }

    if (gElevatorLevels[elevator] < 2 || gElevatorLevels[elevator] > ELEVATOR_LEVEL_MAX) {
        char message[80];
        snprintf(message, sizeof(message), "Elevator type %d not found.", elevator);
        const char* body = "Check configuration";
        showDialogBox(message, &body, 1, 192, 135, COLOR_AMBER, nullptr, COLOR_AMBER, DialogBoxOptions::Large);
        debugPrint("\nElevator select: invalid button count type=%d buttonCount=%d",
            elevator,
            gElevatorLevels[elevator]);
        return -1;
    }

    // SFALL
    if (elevatorWindowInit(elevator) == -1) {
        return -1;
    }

    const auto& elevatorDescription = gElevatorDescriptions[elevator];
    touch_set_touchscreen_mode(true);

    if (elevator >= ELEVATOR_COUNT) {
        *elevationPtr = elevatorFindStartingLevel(elevator, *mapPtr, gElevation);
    } else {
        int index;
        for (index = 0; index < ELEVATOR_LEVEL_MAX; index++) {
            if (elevatorDescription[index].map == *mapPtr) {
                break;
            }
        }

        if (index < ELEVATOR_LEVEL_MAX) {
            int adjustedIndex = *elevationPtr + index;
            if (adjustedIndex >= 0 && adjustedIndex < ELEVATOR_LEVEL_MAX && elevatorDescription[adjustedIndex].tile != -1) {
                *elevationPtr = adjustedIndex;
            }
        }

        if (elevator == ELEVATOR_SIERRA_2) {
            if (*elevationPtr <= 2) {
                *elevationPtr -= 2;
            } else {
                *elevationPtr -= 3;
            }
        } else if (elevator == ELEVATOR_MILITARY_BASE_LOWER) {
            if (*elevationPtr >= 2) {
                *elevationPtr -= 2;
            }
        } else if (elevator == ELEVATOR_MILITARY_BASE_UPPER && *elevationPtr == 4) {
            *elevationPtr -= 2;
        }

        if (*elevationPtr > 3) {
            *elevationPtr -= 3;
        }
    }

    int clampedElevation = std::clamp(*elevationPtr, 0, gElevatorLevels[elevator] - 1);
    if (clampedElevation != *elevationPtr) {
        *elevationPtr = clampedElevation;
    }

    debugPrint("\n the start elev level %d\n", *elevationPtr);

    int gaugeSliceSize = (_elevatorFrmImages[ELEVATOR_FRM_GAUGE].getWidth() * _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getHeight()) / 13;
    float gaugeUnitsPerLevel = 12.0f / (float)(gElevatorLevels[elevator] - 1);
    blitBufferToBuffer(
        _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getData() + gaugeSliceSize * (int)((float)(*elevationPtr) * gaugeUnitsPerLevel),
        _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getWidth(),
        _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getHeight() / 13,
        _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getWidth(),
        gElevatorWindowBuffer + _elevatorBackgroundFrmImage.getWidth() * 41 + 121,
        _elevatorBackgroundFrmImage.getWidth());
    windowRefresh(gElevatorWindow);

    bool done = false;
    bool skipGauge = false;
    int keyCode;
    while (!done) {
        keyCode = inputGetInput();
        if (keyCode == KEY_ESCAPE) {
            keyCode = elevatorGetLevelFromEscKey(elevator, *mapPtr);
            skipGauge = true;
            done = true;
        }

        if (keyCode >= 500 && keyCode < 500 + gElevatorLevels[elevator]) {
            done = true;
        }

        if (keyCode > 0 && keyCode < 500) {
            int level = elevatorGetLevelFromKeyCode(elevator, keyCode);
            if (level != 0) {
                keyCode = 500 + level - 1;
                done = true;
            }
        }

        scheduler.finishUpdate();
    }

    if (!skipGauge) {
        keyCode -= 500;

        if (*elevationPtr != keyCode) {
            float levelStep = (float)(gElevatorLevels[elevator] - 1) / 12.0f;

            const auto delay = static_cast<unsigned int>(std::max(static_cast<int>(levelStep * 276.92307f / settings.ui.anim_speed), 1));

            if (keyCode < *elevationPtr) {
                levelStep = -levelStep;
            }

            int numberOfLevelsTravelled = keyCode - *elevationPtr;
            if (numberOfLevelsTravelled < 0) {
                numberOfLevelsTravelled = -numberOfLevelsTravelled;
            }

            soundPlayFile(gElevatorSoundEffects[gElevatorLevels[elevator] - 2][numberOfLevelsTravelled]);

            float targetGaugePosition = (float)keyCode * gaugeUnitsPerLevel;
            float currentGaugePosition = (float)(*elevationPtr) * gaugeUnitsPerLevel;
            do {
                unsigned int tick = getTicks();
                currentGaugePosition = elevatorAdvanceGauge(currentGaugePosition, targetGaugePosition, levelStep);
                blitBufferToBuffer(
                    _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getData() + gaugeSliceSize * (int)currentGaugePosition,
                    _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getWidth(),
                    _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getHeight() / 13,
                    _elevatorFrmImages[ELEVATOR_FRM_GAUGE].getWidth(),
                    gElevatorWindowBuffer + _elevatorBackgroundFrmImage.getWidth() * 41 + 121,
                    _elevatorBackgroundFrmImage.getWidth());

                windowRefresh(gElevatorWindow);

                _GNW95_process_message();
                const auto elapsed = getTicks() - tick;
                if (elapsed < delay) {
                    scheduler.presentFor(std::chrono::milliseconds(delay - elapsed));
                }
                _GNW95_process_message();

                scheduler.finishUpdate();
            } while (currentGaugePosition != targetGaugePosition);

            inputPauseForTocks(200);
        }
    }

    elevatorWindowFree();
    touch_set_touchscreen_mode(false);

    if (keyCode >= 0 && keyCode < gElevatorLevels[elevator]) {
        const ElevatorDescription* description = &(elevatorDescription[keyCode]);
        *mapPtr = description->map;
        *elevationPtr = description->elevation;
        *tilePtr = description->tile;
    }

    return 0;
}

// 0x43F324 elevator_start
static int elevatorWindowInit(int elevator)
{
    gElevatorWindowIsoWasEnabled = isoDisable();
    colorCycleDisable();

    gameMouseSetCursor(MOUSE_CURSOR_ARROW);
    gameMouseObjectsHide();

    gameMouseSetCursor(MOUSE_CURSOR_ARROW);
    scriptsDisable();

    int index;
    for (index = 0; index < ELEVATOR_FRM_COUNT; index++) {
        if (!_elevatorFrmImages[index].lock(kElevatorFrmIds[index])) {
            break;
        }
    }

    if (index != ELEVATOR_FRM_COUNT) {
        for (int reversedIndex = index - 1; reversedIndex >= 0; reversedIndex--) {
            _elevatorFrmImages[reversedIndex].unlock();
        }

        if (gElevatorWindowIsoWasEnabled) {
            isoEnable();
        }

        colorCycleEnable();
        gameMouseSetCursor(MOUSE_CURSOR_ARROW);
        return -1;
    }

    const ElevatorBackground* elevatorBackground = &(gElevatorBackgrounds[elevator]);
    bool backgroundsLoaded = true;

    const InterfaceFrmId backgroundFrmId = elevatorBackground->backgroundFrmId;
    if (_elevatorBackgroundFrmImage.lock(backgroundFrmId)) {
        if (elevatorBackground->panelFrmId != InterfaceFrameId::Invalid) {
            const InterfaceFrmId panelFrmId = elevatorBackground->panelFrmId;
            if (!_elevatorPanelFrmImage.lock(panelFrmId)) {
                backgroundsLoaded = false;
            }
        }
    } else {
        backgroundsLoaded = false;
    }

    if (!backgroundsLoaded) {
        _elevatorBackgroundFrmImage.unlock();
        _elevatorPanelFrmImage.unlock();

        for (int index = 0; index < ELEVATOR_FRM_COUNT; index++) {
            _elevatorFrmImages[index].unlock();
        }

        if (gElevatorWindowIsoWasEnabled) {
            isoEnable();
        }

        colorCycleEnable();
        gameMouseSetCursor(MOUSE_CURSOR_ARROW);
        return -1;
    }

    int elevatorWindowX = (screenGetWidth() - _elevatorBackgroundFrmImage.getWidth()) / 2;
    int elevatorWindowY = (screenGetHeight() - INTERFACE_BAR_HEIGHT - 1 - _elevatorBackgroundFrmImage.getHeight()) / 2;
    gElevatorWindow = windowCreate(
        elevatorWindowX,
        elevatorWindowY,
        _elevatorBackgroundFrmImage.getWidth(),
        _elevatorBackgroundFrmImage.getHeight(),
        static_cast<ColorWithFlags>(256),
        WINDOW_MODAL | WINDOW_DONT_MOVE_TOP);
    if (gElevatorWindow == -1) {
        _elevatorBackgroundFrmImage.unlock();
        _elevatorPanelFrmImage.unlock();

        for (int index = 0; index < ELEVATOR_FRM_COUNT; index++) {
            _elevatorFrmImages[index].unlock();
        }

        if (gElevatorWindowIsoWasEnabled) {
            isoEnable();
        }

        colorCycleEnable();
        gameMouseSetCursor(MOUSE_CURSOR_ARROW);
        return -1;
    }

    gElevatorWindowBuffer = windowGetBuffer(gElevatorWindow);
    memcpy(gElevatorWindowBuffer, _elevatorBackgroundFrmImage.getData(), static_cast<size_t>(_elevatorBackgroundFrmImage.getWidth()) * _elevatorBackgroundFrmImage.getHeight());

    if (_elevatorPanelFrmImage.isLocked()) {
        blitBufferToBuffer(_elevatorPanelFrmImage.getData(),
            _elevatorPanelFrmImage.getWidth(),
            _elevatorPanelFrmImage.getHeight(),
            _elevatorPanelFrmImage.getWidth(),
            gElevatorWindowBuffer + static_cast<size_t>(_elevatorBackgroundFrmImage.getWidth()) * (_elevatorBackgroundFrmImage.getHeight() - _elevatorPanelFrmImage.getHeight()),
            _elevatorBackgroundFrmImage.getWidth());
    }

    int y = 40;
    for (int level = 0; level < gElevatorLevels[elevator]; level++) {
        int btn = buttonCreate(gElevatorWindow,
            13,
            y,
            _elevatorFrmImages[ELEVATOR_FRM_BUTTON_DOWN].getWidth(),
            _elevatorFrmImages[ELEVATOR_FRM_BUTTON_DOWN].getHeight(),
            -1,
            -1,
            -1,
            500 + level,
            _elevatorFrmImages[ELEVATOR_FRM_BUTTON_UP].getData(),
            _elevatorFrmImages[ELEVATOR_FRM_BUTTON_DOWN].getData(),
            nullptr,
            BUTTON_FLAG_TRANSPARENT);
        if (btn != -1) {
            buttonSetCallbacks(btn, _gsound_red_butt_press, nullptr);
        }
        y += 60;
    }

    return 0;
}

// 0x43F6D0 elevator_end
static void elevatorWindowFree()
{
    windowDestroy(gElevatorWindow);

    _elevatorBackgroundFrmImage.unlock();
    _elevatorPanelFrmImage.unlock();

    for (int index = 0; index < ELEVATOR_FRM_COUNT; index++) {
        _elevatorFrmImages[index].unlock();
    }

    scriptsEnable();

    if (gElevatorWindowIsoWasEnabled) {
        isoEnable();
    }

    colorCycleEnable();

    gameMouseSetCursor(MOUSE_CURSOR_ARROW);
}

// 0x43F73C Check4Keys
static int elevatorGetLevelFromKeyCode(int elevator, int keyCode)
{
    if (keyCode <= KEY_SPACE || keyCode > KEY_TILDE) {
        return 0;
    }

    int shortcut = SDL_toupper(keyCode);
    for (int index = 0; index < ELEVATOR_LEVEL_MAX; index++) {
        char c = gElevatorLevelLabels[elevator][index];
        if (c == '\0') {
            break;
        }

        if (c == shortcut) {
            return index + 1;
        }
    }
    return 0;
}

static int elevatorGetLevelFromEscKey(int elevator, int map)
{
    const auto& exits = gElevatorDescriptions[elevator];
    for (int index = 0; index < ELEVATOR_LEVEL_MAX; index++) {
        if (exits[index].map == map && exits[index].elevation == gElevation) {
            return index;
        }
    }
    return -1;
}

static void elevatorLoadButtonKeys(Config* config, const char* section, int elevator)
{
    char* value;
    if (!configGetString(config, section, "ButtonKeys", &value)) {
        return;
    }

    std::string_view keys(value);
    int keyCount = keys.empty() ? 0 : 1 + static_cast<int>(std::count(keys.begin(), keys.end(), ','));
    if (keyCount != gElevatorLevels[elevator]) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
            "Elevator [%s]: ignoring ButtonKeys with %d entries, expected %d for the configured levels.",
            section, keyCount, gElevatorLevels[elevator]);
        return;
    }

    std::array<char, ELEVATOR_LEVEL_MAX> shortcuts {};
    for (int index = 0; index < keyCount; index++) {
        auto comma = keys.find(',');
        auto key = keys.substr(0, comma);
        keys.remove_prefix(comma == std::string_view::npos ? keys.size() : comma + 1);

        auto first = key.find_first_not_of(" \t");
        if (first == std::string_view::npos || first != key.find_last_not_of(" \t")
            || key[first] <= KEY_SPACE || key[first] > KEY_TILDE) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                "Elevator [%s]: ignoring ButtonKeys because each button needs a printable character.",
                section);
            return;
        }

        char shortcut = static_cast<char>(SDL_toupper(key[first]));
        if (std::find(shortcuts.begin(), shortcuts.begin() + index, shortcut) != shortcuts.begin() + index) {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                "Elevator [%s]: ignoring ButtonKeys because '%c' is assigned to more than one button.",
                section, shortcut);
            return;
        }
        shortcuts[index] = shortcut;
    }
    gElevatorLevelLabels[elevator] = shortcuts;
}

static void elevatorsLoadConfig(Config* elevatorsConfig)
{
    gElevatorBackgrounds = defaultElevatorBackgrounds;
    gElevatorLevels = defaultElevatorLevels;
    gElevatorDescriptions = defaultElevatorDescriptions;
    gElevatorLevelLabels = defaultElevatorLevelLabels;
    if (elevatorsConfig == nullptr) {
        return;
    }

    auto configuredBackgrounds = defaultElevatorBackgrounds;
    auto configuredLevels = defaultElevatorLevels;
    char sectionKey[4];
    char key[32];
    int imageTypes[ELEVATORS_MAX];
    for (int index = 0; index < ELEVATORS_MAX; index++) {
        snprintf(sectionKey, sizeof(sectionKey), "%d", index);

        int type = index < ELEVATOR_COUNT ? index : 0;
        configGetInt(elevatorsConfig, sectionKey, "Image", &type);
        type = std::clamp(type, 0, ELEVATORS_MAX - 1);
        imageTypes[index] = type;

        if (index >= ELEVATOR_COUNT) {
            // Match sfall's ascending load order: inherit the target's configured
            // count if already processed, otherwise its default (including self).
            int levels = configuredLevels[type];
            configGetInt(elevatorsConfig, sectionKey, "ButtonCount", &levels);
            configuredLevels[index] = std::clamp(levels, 2, ELEVATOR_LEVEL_MAX);
        }

        configGetEnum<InterfaceFrameId>(elevatorsConfig, sectionKey, "MainFrm", &(configuredBackgrounds[index].backgroundFrmId));
        configGetEnum<InterfaceFrameId>(elevatorsConfig, sectionKey, "ButtonsFrm", &(configuredBackgrounds[index].panelFrmId));

        for (int level = 0; level < ELEVATOR_LEVEL_MAX; level++) {
            snprintf(key, sizeof(key), "ID%d", level + 1);
            configGetEnum<Map>(elevatorsConfig, sectionKey, key, &(gElevatorDescriptions[index][level].map));

            snprintf(key, sizeof(key), "Elevation%d", level + 1);
            configGetInt(elevatorsConfig, sectionKey, key, &(gElevatorDescriptions[index][level].elevation));

            snprintf(key, sizeof(key), "Tile%d", level + 1);
            configGetInt(elevatorsConfig, sectionKey, key, &(gElevatorDescriptions[index][level].tile));
        }
    }

    // Resolve Image from definitions, without following the target's Image.
    for (int index = 0; index < ELEVATORS_MAX; index++) {
        int type = imageTypes[index];
        gElevatorBackgrounds[index] = configuredBackgrounds[type];
        gElevatorLevels[index] = configuredLevels[type];
        gElevatorLevelLabels[index] = defaultElevatorLevelLabels[type];
        if (index >= ELEVATOR_COUNT) {
            snprintf(sectionKey, sizeof(sectionKey), "%d", index);
            elevatorLoadButtonKeys(elevatorsConfig, sectionKey, index);
        }
    }
}

void elevatorsInit()
{
    char* elevatorsFileName = nullptr;
    configGetString(&gSfallConfig, SFALL_CONFIG_MISC_KEY, SFALL_CONFIG_ELEVATORS_FILE_KEY, &elevatorsFileName);
    if (elevatorsFileName == nullptr || *elevatorsFileName == '\0') {
        debugPrint("\nElevators init: no ElevatorsFile configured, custom elevators disabled");
        elevatorsLoadConfig(nullptr);
        return;
    }

    ScopedConfig elevatorsConfig(elevatorsFileName, false);
    if (!elevatorsConfig) {
        debugPrint("\nElevators init: failed to load %s", elevatorsFileName);
        elevatorsLoadConfig(nullptr);
        return;
    }

    elevatorsLoadConfig(elevatorsConfig.get());
}

} // namespace fallout
