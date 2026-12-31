#include "interface.h"

#include "platform/ios/quick_toolbar.h"

#include <algorithm>
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "animation.h"
#include "art.h"
#include "color.h"
#include "combat.h"
#include "config.h"
#include "critter.h"
#include "cycle.h"
#include "debug.h"
#include "display_monitor.h"
#include "draw.h"
#include "endgame.h"
#include "game.h"
#include "game_mouse.h"
#include "game_sound.h"
#include "geometry.h"
#include "input.h"
#include "inventory.h"
#include "item.h"
#include "kb.h"
#include "map.h"
#include "memory.h"
#include "mouse.h"
#include "object.h"
#include "platform_compat.h"
#include "proto.h"
#include "proto_instance.h"
#include "proto_types.h"
#include "scheduler.h"
#include "settings.h"
#include "skill.h"
#include "stat.h"
#include "string_utils.h"
#include "svga.h"
#include "text_font.h"
#include "tile.h"
#include "window_manager.h"

namespace fallout {

// The width of connectors in the indicator box.
//
// There are male connectors on the left, and female connectors on the right.
// When displaying series of boxes they appear to be plugged into a chain.
#define INDICATOR_BOX_CONNECTOR_WIDTH 3

// The maximum number of indicator boxes the indicator bar can display.
//
// CE extends these slots for sfall custom tags, but the actual visible count
// is still clamped per-screen at runtime.
#define INDICATOR_SLOTS_COUNT (16)

#define INTERFACE_ITEM_ACTION_BUTTON_WIDTH 188
#define INTERFACE_ITEM_ACTION_BUTTON_HEIGHT 67

// The values of it's members are offsets to beginning of numbers in
// numbers.frm.
typedef enum InterfaceNumbersColor {
    INTERFACE_NUMBERS_COLOR_WHITE = 0,
    INTERFACE_NUMBERS_COLOR_YELLOW = 120,
    INTERFACE_NUMBERS_COLOR_RED = 240,
} InterfaceNumbersColor;

// Available indicators.
//
// Indicator boxes in the bar are displayed according to the order of this enum.
typedef enum Indicator {
    INDICATOR_ADDICT,
    INDICATOR_SNEAK,
    INDICATOR_LEVEL,
    INDICATOR_POISONED,
    INDICATOR_RADIATED,
    INDICATOR_COUNT,
} Indicator;

// Provides metadata about indicator boxes.
typedef struct IndicatorDescription {
    // An identifier of title in `intrface.msg`.
    int title;

    // A flag denoting this box represents something harmful to the player. It
    // affects color of the title.
    bool isBad;

    // Prerendered indicator data.
    //
    // This value is provided at runtime during indicator box initialization.
    // It includes indicator box background with it's title positioned in the
    // center and is green colored if indicator is good, or red otherwise, as
    // denoted by [isBad] property.
    unsigned char* data;
} IndicatorDescription;

typedef struct InterfaceItemState {
    Object* item;
    unsigned char isDisabled;
    unsigned char isWeapon;
    HitMode primaryHitMode;
    HitMode secondaryHitMode;
    InterfaceItemAction action;
    int itemFid;
} InterfaceItemState;

constexpr int kCustomIndicatorMinTag = DUDE_STATE_COUNT;
constexpr int kCustomIndicatorMaxTag = 126;
constexpr int kCustomIndicatorMaxCount = kCustomIndicatorMaxTag - kCustomIndicatorMinTag + 1;
constexpr int kCustomIndicatorDefaultCount = 5;
constexpr int kCustomIndicatorTextLength = 19;
constexpr int kCustomIndicatorTextBufferSize = kCustomIndicatorTextLength + 1;
constexpr int kAmmoBarLeft = 463;
constexpr int kAmmoBarTop = 26;
constexpr int kAmmoBarMaxRatio = 70;
constexpr int kAmmoAlternateMeterWidth = 4;
constexpr int kAmmoAlternateMeterTopBorder = kAmmoBarTop - 1;
constexpr int kAmmoAlternateMeterMaxSegmentCount = 6;
constexpr int kAmmoAlternateMeterMaxSingleShotSegmentCount = 6;
constexpr Color kAmmoAlternateMeterLeftBorderColor = Color(11);
constexpr Color kAmmoAlternateMeterTopBorderColor = Color(15);
constexpr Color kAmmoAlternateMeterBottomBorderColor = Color(10);
constexpr Color kAmmoAlternateMeterEmptyDarkColor = Color(13);
constexpr Color kAmmoAlternateMeterEmptyLightColor = Color(15);
constexpr Color kAmmoAlternateMeterFillColor = Color(196);
constexpr Color kAmmoAlternateMeterFillShadeColor = Color(75);

struct CustomIndicatorDescription {
    bool isActive;
    int configColor;
    int textColor;
    unsigned char* data;
    char defaultText[kCustomIndicatorTextBufferSize];
    char text[kCustomIndicatorTextBufferSize];
};

static int _intface_redraw_items_callback(Object* _, Object* __);
static int _intface_change_fid_callback(Object* _, Object* __);
static void interfaceBarSwapHandsAnimatePutAwayTakeOutSequence(WeaponAnimation previousWeaponAnimationCode, WeaponAnimation weaponAnimationCode);
static int intface_init_items();
static int interfaceBarRefreshMainAction();
static int endTurnButtonInit();
static int endTurnButtonFree();
static int endCombatButtonInit();
static int endCombatButtonFree();
static void interfaceUpdateAmmoBar(int x, int ratio, int ammoQuantity, int ammoCapacity, int ammoPerShot);
static int interfaceGetActiveWeaponAmmoPerShot(const InterfaceItemState* itemState, int ammoCapacity);
static int interfaceGetWeaponAmmoPerShot(Object* weapon, HitMode hitMode, int ammoCapacity);
static void interfaceUpdateAlternateAmmoMeter(int x, int ratio, int ammoQuantity, int ammoCapacity, int ammoPerShot);
static void interfaceRestoreAlternateAmmoMeterBackground(int x);
static void interfaceUpdateAlternateAmmoMeterRow(unsigned char* dest, bool filled, bool lowerHalf);
static int interfaceAlternateAmmoMeterGetDividerShade(int row, int firstActiveRow, int ammoQuantity, int ammoPerShot);
static int _intface_item_reload();
static void interfaceDrawActionButtonOverlay(unsigned char* data, int width, int height, int pitch, int upX, int upY, int darkenColor);
static void interfaceRenderCounterAnimationStep(unsigned char* src, unsigned char* dest, int delayMs, Rect* numbersRect, bool refreshMouse);
static void interfaceRenderCounter(int x, int y, int previousValue, int value, int offset, int delay);
static int intface_fatal_error(int rc);
static int indicatorBarInit();
static void interfaceBarFree();
static void indicatorBarReset();
static int indicatorBoxCompareByPosition(const void* a, const void* b);
static void indicatorBarRender(int count);
static bool indicatorBarAdd(int indicator);
static int indicatorBarGetVisibleSlotCount();
static Color indicatorBarTextColor(int color);
static void indicatorBarRenderBox(unsigned char* data, const char* text, Color color);
static int indicatorBarMaxCustomTag();
static CustomIndicatorDescription* indicatorBarGetCustomTag(int tag);
static bool indicatorBarInitCustomTag(int tag, const char* defaultText, int configColor);
static void indicatorBarRefreshCustomTag(int tag);
static void indicatorBarResetCustomTags();

static void customInterfaceBarInit();
static void customInterfaceBarExit();

static void extendedApBarInitToWindow();
static void apBarRender();

static void sidePanelsInit();
static void sidePanelsExit();
static void sidePanelsHide();
static void sidePanelsShow();
static void sidePanelsDraw(const char* path, int win, bool isLeading);

// 0x518F08 insideInit
static bool gInterfaceBarInitialized = false;

// 0x518F0C intface_fid_is_changing
static bool gInterfaceBarSwapHandsInProgress = false;

// 0x518F10 intfaceEnabled
static bool gInterfaceBarEnabled = false;

// 0x518F14 intfaceHidden
static bool gInterfaceBarHidden = false;

// AP bar contents from the last interfaceRenderActionPoints call.
static int apBarActionPoints = 0;
static int apBarBonusActionPoints = 0;

// AP cost preview: bulbs the hovered move or attack would spend are drawn
// red.
static int apBarPreviewActionPoints = 0;
static int apBarPreviewBonusActionPoints = 0;
static bool apBarPreviewIsMove = false;

// 0x518F18 inventoryButton
static int gInventoryButton = -1;

// 0x518F24 optionsButton
static int gOptionsButton = -1;

// 0x518F30 skilldexButton
static int gSkilldexButton = -1;

// 0x518F40 automapButton
static int gMapButton = -1;

// 0x518F50 pipboyButton
static int gPipboyButton = -1;

// 0x518F5C characterButton
static int gCharacterButton = -1;

// 0x518F68 itemButton
static int gSingleAttackButton = -1;

// 0x518F78 itemCurrentItem
static Hand gInterfaceCurrentHand = HAND_LEFT;

// 0x518F7C itemButtonRect
static Rect gInterfaceBarMainActionRect;

// 0x518F8C toggleButton
static int gChangeHandsButton = -1;

// 0x518F9C endWindowOpen
static bool gInterfaceBarEndButtonsIsVisible = false;

// Combat mode curtains rect.
//
// 0x518FA0 endWindowRect
static Rect gInterfaceBarEndButtonsRect;

// 0x518FB0 endTurnButton
static int gEndTurnButton = -1;

// 0x518FBC endCombatButton
static int gEndCombatButton = -1;

// 0x518FE8 bbox
static IndicatorDescription gIndicatorDescriptions[INDICATOR_COUNT] = {
    { 102, true, nullptr }, // ADDICT
    { 100, false, nullptr }, // SNEAK
    { 101, false, nullptr }, // LEVEL
    { 103, true, nullptr }, // POISONED
    { 104, true, nullptr }, // RADIATED
};

// 0x519024 interfaceWindow
int gInterfaceBarWindow = -1;

// 0x519028 bar_window
static int gIndicatorBarWindow = -1;

// Last hit points rendered in interface.
//
// Used to animate changes.
//
// 0x51902C last_points
static int gInterfaceLastRenderedHitPoints = 0;

// Last color used to render hit points in interface.
//
// Used to animate changes.
//
// 0x519030 last_points_color
static int gInterfaceLastRenderedHitPointsColor = INTERFACE_NUMBERS_COLOR_RED;

// Last armor class rendered in interface.
//
// Used to animate changes.
//
// 0x519034 last_ac
static int gInterfaceLastRenderedArmorClass = 0;

// Each slot contains one of indicators or -1 if slot is empty.
//
// 0x5970E0 bboxslot
static int gIndicatorSlots[INDICATOR_SLOTS_COUNT];
static unsigned char indicatorBoxBackgroundData[INDICATOR_BOX_WIDTH * INDICATOR_BOX_HEIGHT];
static CustomIndicatorDescription customIndicatorDescriptions[kCustomIndicatorMaxCount];
static int initialCustomIndicatorCount = kCustomIndicatorDefaultCount;
static int availableCustomIndicatorCount = kCustomIndicatorDefaultCount;

// 0x5970F8 Hand
static InterfaceItemState gInterfaceItemStates[HAND_COUNT];

// 0x597138 box_status_flag
static bool gIndicatorBarIsVisible;

// 0x597154 itemButtonDown
static unsigned char _itemButtonDown[INTERFACE_ITEM_ACTION_BUTTON_WIDTH * INTERFACE_ITEM_ACTION_BUTTON_HEIGHT];

// 0x59A2B4 itemButtonUp
static unsigned char _itemButtonUp[INTERFACE_ITEM_ACTION_BUTTON_WIDTH * INTERFACE_ITEM_ACTION_BUTTON_HEIGHT];

// 0x59D3F4 interfaceBuffer
static unsigned char* gInterfaceWindowBuffer;

// Rectangle within Interface Bar window covering the Action Points bar.
// 0x518FD4 movePointRect
static Rect apBarRect;

// Width and height of AP bulbs.
constexpr int kApBarBulbSize = 5;

// Horizontal margin between AP bulbs.
constexpr int kApBarBulbMargin = 4;

constexpr int kApBarMaxBulbs = 16;
constexpr int kApBarMaxWidth = (kApBarBulbSize + kApBarBulbMargin) * kApBarMaxBulbs;

// A slice of main interface background containing up to 16 shadowed action point
// dots. In combat mode individual colored dots are rendered on top of this
// background.
//
// This buffer is initialized once and does not change throughout the game.
//
// 0x59D40C movePointBackground
static unsigned char apBarBackgroundData[kApBarMaxWidth * kApBarBulbSize];

static int apBarMaxAP;
static int apBarWidth;

// AP bar offset relative to the content area of the Interface Bar window.
static int apBarXOffset;
constexpr int kApBarYOffset = 14;

static FrmImage _inventoryButtonNormalFrmImage;
static FrmImage _inventoryButtonPressedFrmImage;
static FrmImage _optionsButtonNormalFrmImage;
static FrmImage _optionsButtonPressedFrmImage;
static FrmImage _skilldexButtonNormalFrmImage;
static FrmImage _skilldexButtonPressedFrmImage;
static FrmImage _skilldexButtonMaskFrmImage;
static FrmImage _mapButtonNormalFrmImage;
static FrmImage _mapButtonPressedFrmImage;
static FrmImage _mapButtonMaskFrmImage;
static FrmImage _pipboyButtonNormalFrmImage;
static FrmImage _pipboyButtonPressedFrmImage;
static FrmImage _characterButtonNormalFrmImage;
static FrmImage _characterButtonPressedFrmImage;
static FrmImage _changeHandsButtonNormalFrmImage;
static FrmImage _changeHandsButtonPressedFrmImage;
static FrmImage _changeHandsButtonMaskFrmImage;
static FrmImage _itemButtonNormalFrmImage;
static FrmImage _itemButtonPressedFrmImage;
static FrmImage _itemButtonDisabledFrmImage;
static FrmImage _endTurnButtonNormalFrmImage;
static FrmImage _endTurnButtonPressedFrmImage;
static FrmImage _endCombatButtonNormalFrmImage;
static FrmImage _endCombatButtonPressedFrmImage;
static FrmImage _numbersFrmImage;
static FrmImage _greenLightFrmImage;
static FrmImage _yellowLightFrmImage;
static FrmImage _redLightFrmImage;

// X offset of interface bar content (used when widescreen version of iface bar is used).
// TODO: this seems like a bad solution, maybe better to separate message box and other content into two separate windows and avoid this offset?
int gInterfaceBarContentOffset = 0;
int gInterfaceBarWidth = 800; // will fall back to 640 if screen width is too narrow or asset is absent
bool gInterfaceBarIsCustom = false;
static FrmImage gCustomInterfaceBarBackground;

static int gInterfaceSidePanelsLeadingWindow = -1;
static int gInterfaceSidePanelsTrailingWindow = -1;

static Buffer2D interfaceWindowBuf2D()
{
    return { gInterfaceWindowBuffer, gInterfaceBarWidth, INTERFACE_BAR_HEIGHT };
}

static Buffer2D apBarBackgroundBuf2D()
{
    return { apBarBackgroundData, apBarWidth, kApBarBulbSize };
}

// intface_init
// 0x45D880 intface_init
int interfaceInit()
{
    if (gInterfaceBarWindow != -1) {
        return -1;
    }

    customInterfaceBarInit();

    gInterfaceBarEndButtonsRect = { 580 + gInterfaceBarContentOffset, 38, 637 + gInterfaceBarContentOffset, 96 };
    gInterfaceBarMainActionRect = { 267 + gInterfaceBarContentOffset, 26, 455 + gInterfaceBarContentOffset, 93 };

    gInterfaceBarInitialized = true;

    int interfaceBarWindowX = (screenGetWidth() - gInterfaceBarWidth) / 2;
    int interfaceBarWindowY = screenGetHeight() - INTERFACE_BAR_HEIGHT;

    gInterfaceBarWindow = windowCreate(interfaceBarWindowX, interfaceBarWindowY, gInterfaceBarWidth, INTERFACE_BAR_HEIGHT, COLOR_BLACK, WINDOW_HIDDEN);
    if (gInterfaceBarWindow == -1) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    gInterfaceWindowBuffer = windowGetBuffer(gInterfaceBarWindow);
    if (gInterfaceWindowBuffer == nullptr) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    // Blit interface bar FRM into static window buffer.
    if (gInterfaceBarIsCustom) {
        blitBufferToBuffer(customInterfaceBarGetBackgroundImageData(), gInterfaceBarWidth, INTERFACE_BAR_HEIGHT - 1, gInterfaceBarWidth, gInterfaceWindowBuffer, gInterfaceBarWidth);
    } else {
        FrmImage backgroundFrmImage;
        if (!backgroundFrmImage.lock(InterfaceFrameId::MainInterface)) {
            return intface_fatal_error(-1);
        }

        blitBufferToBuffer(backgroundFrmImage.getData(), gInterfaceBarWidth, INTERFACE_BAR_HEIGHT - 1, gInterfaceBarWidth, gInterfaceWindowBuffer, gInterfaceBarWidth);
        backgroundFrmImage.unlock();
    }

    extendedApBarInitToWindow();

    if (!_inventoryButtonNormalFrmImage.lock(InterfaceFrameId::InventoryButtonUp)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (!_inventoryButtonPressedFrmImage.lock(InterfaceFrameId::InventoryButtonDown)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    gInventoryButton = buttonCreate(gInterfaceBarWindow, 211 + gInterfaceBarContentOffset, 40, 32, 21, -1, -1, -1, KEY_LOWERCASE_I, _inventoryButtonNormalFrmImage.getData(), _inventoryButtonPressedFrmImage.getData(), nullptr, BUTTON_FLAG_NONE);
    if (gInventoryButton == -1) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    buttonSetCallbacks(gInventoryButton, _gsound_med_butt_press, _gsound_med_butt_release);

    if (!_optionsButtonNormalFrmImage.lock(InterfaceFrameId::OptionsButtonUp)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (!_optionsButtonPressedFrmImage.lock(InterfaceFrameId::OptionsButtonDown)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    gOptionsButton = buttonCreate(gInterfaceBarWindow, 210 + gInterfaceBarContentOffset, 61, 34, 34, -1, -1, -1, KEY_LOWERCASE_O, _optionsButtonNormalFrmImage.getData(), _optionsButtonPressedFrmImage.getData(), nullptr, BUTTON_FLAG_NONE);
    if (gOptionsButton == -1) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    buttonSetCallbacks(gOptionsButton, _gsound_med_butt_press, _gsound_med_butt_release);

    if (!_skilldexButtonNormalFrmImage.lock(InterfaceFrameId::BigRedButtonUp)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (!_skilldexButtonPressedFrmImage.lock(InterfaceFrameId::BigRedButtonDown)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (!_skilldexButtonMaskFrmImage.lock(InterfaceFrameId::BigRedButtonUp)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    gSkilldexButton = buttonCreate(gInterfaceBarWindow, 523 + gInterfaceBarContentOffset, 6, 22, 21, -1, -1, -1, KEY_LOWERCASE_S, _skilldexButtonNormalFrmImage.getData(), _skilldexButtonPressedFrmImage.getData(), nullptr, BUTTON_FLAG_TRANSPARENT);
    if (gSkilldexButton == -1) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    buttonSetMask(gSkilldexButton, _skilldexButtonMaskFrmImage.getData());
    buttonSetCallbacks(gSkilldexButton, _gsound_med_butt_press, _gsound_med_butt_release);

    if (!_mapButtonNormalFrmImage.lock(InterfaceFrameId::AutomapButtonUp)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (!_mapButtonPressedFrmImage.lock(InterfaceFrameId::AutomapButtonDown)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (!_mapButtonMaskFrmImage.lock(InterfaceFrameId::AutomapButtonUp)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    gMapButton = buttonCreate(gInterfaceBarWindow, 526 + gInterfaceBarContentOffset, 39, 41, 19, -1, -1, -1, KEY_TAB, _mapButtonNormalFrmImage.getData(), _mapButtonPressedFrmImage.getData(), nullptr, BUTTON_FLAG_TRANSPARENT);
    if (gMapButton == -1) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    buttonSetMask(gMapButton, _mapButtonMaskFrmImage.getData());
    buttonSetCallbacks(gMapButton, _gsound_med_butt_press, _gsound_med_butt_release);

    if (!_pipboyButtonNormalFrmImage.lock(InterfaceFrameId::PipBoyButtonUp)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (!_pipboyButtonPressedFrmImage.lock(InterfaceFrameId::PipBoyButtonDown)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    gPipboyButton = buttonCreate(gInterfaceBarWindow, 526 + gInterfaceBarContentOffset, 77, 41, 19, -1, -1, -1, KEY_LOWERCASE_P, _pipboyButtonNormalFrmImage.getData(), _pipboyButtonPressedFrmImage.getData(), nullptr, BUTTON_FLAG_NONE);
    if (gPipboyButton == -1) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    buttonSetMask(gPipboyButton, _mapButtonMaskFrmImage.getData());
    buttonSetCallbacks(gPipboyButton, _gsound_med_butt_press, _gsound_med_butt_release);

    if (!_characterButtonNormalFrmImage.lock(InterfaceFrameId::CharacterButtonUp)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (!_characterButtonPressedFrmImage.lock(InterfaceFrameId::CharacterButtonDown)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    gCharacterButton = buttonCreate(gInterfaceBarWindow, 526 + gInterfaceBarContentOffset, 58, 41, 19, -1, -1, -1, KEY_LOWERCASE_C, _characterButtonNormalFrmImage.getData(), _characterButtonPressedFrmImage.getData(), nullptr, BUTTON_FLAG_NONE);
    if (gCharacterButton == -1) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    buttonSetMask(gCharacterButton, _mapButtonMaskFrmImage.getData());
    buttonSetCallbacks(gCharacterButton, _gsound_med_butt_press, _gsound_med_butt_release);

    if (!_itemButtonNormalFrmImage.lock(InterfaceFrameId::SingleAttackBigUp)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (!_itemButtonPressedFrmImage.lock(InterfaceFrameId::SingleAttackBigDown)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (!_itemButtonDisabledFrmImage.lock(InterfaceFrameId::SingleAttackBigUpUnreadied)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    memcpy(_itemButtonUp, _itemButtonNormalFrmImage.getData(), sizeof(_itemButtonUp));
    memcpy(_itemButtonDown, _itemButtonPressedFrmImage.getData(), sizeof(_itemButtonDown));

    gSingleAttackButton = buttonCreate(gInterfaceBarWindow, 267 + gInterfaceBarContentOffset, 26, INTERFACE_ITEM_ACTION_BUTTON_WIDTH, INTERFACE_ITEM_ACTION_BUTTON_HEIGHT, -1, -1, -1, -20, _itemButtonUp, _itemButtonDown, nullptr, BUTTON_FLAG_TRANSPARENT);
    if (gSingleAttackButton == -1) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    buttonSetRightMouseCallbacks(gSingleAttackButton, -1, KEY_LOWERCASE_N, nullptr, nullptr);
    buttonSetCallbacks(gSingleAttackButton, _gsound_lrg_butt_press, _gsound_lrg_butt_release);

    if (!_changeHandsButtonNormalFrmImage.lock(InterfaceFrameId::BigRedButtonUp)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (!_changeHandsButtonPressedFrmImage.lock(InterfaceFrameId::BigRedButtonDown)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (!_changeHandsButtonMaskFrmImage.lock(InterfaceFrameId::BigRedButtonUp)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    // Swap hands button
    gChangeHandsButton = buttonCreate(gInterfaceBarWindow, 218 + gInterfaceBarContentOffset, 6, 22, 21, -1, -1, -1, KEY_LOWERCASE_B, _changeHandsButtonNormalFrmImage.getData(), _changeHandsButtonPressedFrmImage.getData(), nullptr, BUTTON_FLAG_TRANSPARENT);
    if (gChangeHandsButton == -1) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    buttonSetMask(gChangeHandsButton, _changeHandsButtonMaskFrmImage.getData());
    buttonSetCallbacks(gChangeHandsButton, _gsound_med_butt_press, _gsound_med_butt_release);

    if (!_numbersFrmImage.lock(InterfaceFrameId::HitPointsNumbers)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (!_greenLightFrmImage.lock(InterfaceFrameId::HealthGreenLight)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (!_yellowLightFrmImage.lock(InterfaceFrameId::HealthYellowLight)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (!_redLightFrmImage.lock(InterfaceFrameId::HealthRedLight)) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    if (indicatorBarInit() == -1) {
        // NOTE: Uninline.
        return intface_fatal_error(-1);
    }

    gInterfaceCurrentHand = HAND_LEFT;

    // NOTE: Uninline.
    intface_init_items();

    displayMonitorInit();

    // SFALL
    sidePanelsInit();

    gInterfaceBarEnabled = true;
    gInterfaceBarInitialized = false;
    gInterfaceBarHidden = true;

    quickToolbarSetEnabled(settings.ui.quick_toolbar_visible);
    quickToolbarInit();

    return 0;
}

// 0x45E3D0 intface_reset
void interfaceReset()
{
    interfaceBarEnable();

    // NOTE: Uninline.
    interfaceBarHide();

    indicatorBarRefresh();
    displayMonitorReset();

    // NOTE: Uninline a seemingly inlined routine.
    indicatorBarReset();

    gInterfaceCurrentHand = HAND_LEFT;

    interfaceClearActionPointsPreview();
}

// 0x45E440 intface_exit
void interfaceFree()
{
    quickToolbarFree();

    apBarPreviewActionPoints = 0;
    apBarPreviewBonusActionPoints = 0;

    if (gInterfaceBarWindow != -1) {
        // SFALL
        sidePanelsExit();

        displayMonitorExit();

        _redLightFrmImage.unlock();
        _yellowLightFrmImage.unlock();
        _greenLightFrmImage.unlock();

        _numbersFrmImage.unlock();

        if (gChangeHandsButton != -1) {
            buttonDestroy(gChangeHandsButton);
            gChangeHandsButton = -1;
        }

        _changeHandsButtonMaskFrmImage.unlock();
        _changeHandsButtonPressedFrmImage.unlock();
        _changeHandsButtonNormalFrmImage.unlock();

        if (gSingleAttackButton != -1) {
            buttonDestroy(gSingleAttackButton);
            gSingleAttackButton = -1;
        }

        _itemButtonDisabledFrmImage.unlock();
        _itemButtonPressedFrmImage.unlock();
        _itemButtonNormalFrmImage.unlock();

        if (gCharacterButton != -1) {
            buttonDestroy(gCharacterButton);
            gCharacterButton = -1;
        }

        _characterButtonPressedFrmImage.unlock();
        _characterButtonNormalFrmImage.unlock();

        if (gPipboyButton != -1) {
            buttonDestroy(gPipboyButton);
            gPipboyButton = -1;
        }

        _pipboyButtonPressedFrmImage.unlock();
        _pipboyButtonNormalFrmImage.unlock();

        if (gMapButton != -1) {
            buttonDestroy(gMapButton);
            gMapButton = -1;
        }

        _mapButtonMaskFrmImage.unlock();
        _mapButtonPressedFrmImage.unlock();
        _mapButtonNormalFrmImage.unlock();

        if (gSkilldexButton != -1) {
            buttonDestroy(gSkilldexButton);
            gSkilldexButton = -1;
        }

        _skilldexButtonMaskFrmImage.unlock();
        _skilldexButtonPressedFrmImage.unlock();
        _skilldexButtonNormalFrmImage.unlock();

        if (gOptionsButton != -1) {
            buttonDestroy(gOptionsButton);
            gOptionsButton = -1;
        }

        _optionsButtonPressedFrmImage.unlock();
        _optionsButtonNormalFrmImage.unlock();

        if (gInventoryButton != -1) {
            buttonDestroy(gInventoryButton);
            gInventoryButton = -1;
        }

        _inventoryButtonPressedFrmImage.unlock();
        _inventoryButtonNormalFrmImage.unlock();

        if (gInterfaceBarWindow != -1) {
            windowDestroy(gInterfaceBarWindow);
            gInterfaceBarWindow = -1;
        }
    }

    customInterfaceBarExit();

    interfaceBarFree();
}

// 0x45E860 intface_load
int interfaceLoad(File* stream)
{
    if (gInterfaceBarWindow == -1) {
        if (interfaceInit() == -1) {
            return -1;
        }
    }

    bool interfaceBarEnabled;
    if (fileReadBool(stream, &interfaceBarEnabled) == -1) return -1;

    bool interfaceBarHidden;
    if (fileReadBool(stream, &interfaceBarHidden) == -1) return -1;

    Hand interfaceCurrentHand;
    if (fileReadInt32Enum<Hand>(stream, &interfaceCurrentHand) == -1) return -1;

    bool interfaceBarEndButtonsIsVisible;
    if (fileReadBool(stream, &interfaceBarEndButtonsIsVisible) == -1) return -1;

    if (!gInterfaceBarEnabled) {
        interfaceBarEnable();
    }

    if (interfaceBarHidden) {
        // NOTE: Uninline.
        interfaceBarHide();
    } else {
        interfaceBarShow();
    }

    interfaceRenderHitPoints(false);
    interfaceRenderArmorClass(false);

    gInterfaceCurrentHand = interfaceCurrentHand;

    // Reset cached hand state so load consistently reselects default actions
    // from the actual equipped items instead of reusing stale pre-load state.
    intface_init_items();
    interfaceUpdateItems(false, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);

    // The loaded dude FID can retain a weapon animation from before equipment was restored.
    Object* activeItem;
    if (interfaceGetActiveItem(&activeItem) == 0) {
        WeaponAnimation weaponAnimation = WeaponAnimation::None;
        if (itemGetType(activeItem) == ITEM_TYPE_WEAPON) {
            weaponAnimation = weaponGetAnimationCode(activeItem);
        }

        const FrmId dudeFrmId = gDude;
        if (dudeFrmId.weaponAnimation() != weaponAnimation) {
            debugPrint("\nLOADSAVE: Detected dude weapon animation mismatch! Correcting weapon animation from %d to %d ...", static_cast<int>(dudeFrmId.weaponAnimation()), static_cast<int>(weaponAnimation));
            objectSetFrmId(gDude, CritterFrmId(dudeFrmId.frameId<CritterFrameId>(), dudeFrmId.animationType(), weaponAnimation, dudeFrmId.rotation()), nullptr);
        }
    }

    if (interfaceBarEndButtonsIsVisible != gInterfaceBarEndButtonsIsVisible) {
        if (interfaceBarEndButtonsIsVisible) {
            interfaceBarEndButtonsShow(false);
        } else {
            interfaceBarEndButtonsHide(false);
        }
    }

    if (!interfaceBarEnabled) {
        interfaceBarDisable();
    }

    indicatorBarRefresh();

    windowRefresh(gInterfaceBarWindow);

    return 0;
}

// 0x45E988 intface_save
int interfaceSave(File* stream)
{
    if (gInterfaceBarWindow == -1) {
        return -1;
    }

    if (fileWriteBool(stream, gInterfaceBarEnabled) == -1) return -1;
    if (fileWriteBool(stream, gInterfaceBarHidden) == -1) return -1;
    if (fileWriteInt32Enum<Hand>(stream, gInterfaceCurrentHand) == -1) return -1;
    if (fileWriteBool(stream, gInterfaceBarEndButtonsIsVisible) == -1) return -1;

    return 0;
}

// NOTE: Inlined.
//
// 0x45E9E0 intface_hide
void interfaceBarHide()
{
    if (gInterfaceBarWindow != -1) {
        if (!gInterfaceBarHidden) {
            windowHide(gInterfaceBarWindow);
            gInterfaceBarHidden = true;
        }
    }

    quickToolbarHide();

    // SFALL
    sidePanelsHide();

    indicatorBarRefresh();
}

// 0x45EA10 intface_show
void interfaceBarShow()
{
    if (gInterfaceBarWindow != -1) {
        if (gInterfaceBarHidden) {
            interfaceUpdateItems(false, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
            interfaceRenderHitPoints(false);
            interfaceRenderArmorClass(false);
            windowShow(gInterfaceBarWindow);
            sidePanelsShow();
            gInterfaceBarHidden = false;
        }
    }

    quickToolbarShow();

    // SFALL
    sidePanelsShow();

    indicatorBarRefresh();
}

// 0x45EA64 intface_enable
void interfaceBarEnable()
{
    if (!gInterfaceBarEnabled) {
        buttonEnable(gInventoryButton);
        buttonEnable(gOptionsButton);
        buttonEnable(gSkilldexButton);
        buttonEnable(gMapButton);
        buttonEnable(gPipboyButton);
        buttonEnable(gCharacterButton);

        if (gInterfaceItemStates[gInterfaceCurrentHand].isDisabled == 0) {
            buttonEnable(gSingleAttackButton);
        }

        buttonEnable(gEndTurnButton);
        buttonEnable(gEndCombatButton);
        displayMonitorEnable();

        gInterfaceBarEnabled = true;
    }
}

// 0x45EAFC intface_disable
void interfaceBarDisable()
{
    if (gInterfaceBarEnabled) {
        displayMonitorDisable();
        buttonDisable(gInventoryButton);
        buttonDisable(gOptionsButton);
        buttonDisable(gSkilldexButton);
        buttonDisable(gMapButton);
        buttonDisable(gPipboyButton);
        buttonDisable(gCharacterButton);
        if (gInterfaceItemStates[gInterfaceCurrentHand].isDisabled == 0) {
            buttonDisable(gSingleAttackButton);
        }
        buttonDisable(gEndTurnButton);
        buttonDisable(gEndCombatButton);
        gInterfaceBarEnabled = false;
    }
}

// 0x45EB90 intface_is_enabled
bool interfaceBarEnabled()
{
    return gInterfaceBarEnabled;
}

// 0x45EB98 intface_redraw
void interfaceBarRefresh()
{
    if (gInterfaceBarWindow != -1) {
        interfaceUpdateItems(false, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
        interfaceRenderHitPoints(false);
        interfaceRenderArmorClass(false);
        indicatorBarRefresh();
        windowRefresh(gInterfaceBarWindow);
    }
    indicatorBarRefresh();
}

static int counterAnimationBaseDelayMs()
{
    return std::max(static_cast<int>(250.0 / settings.ui.anim_speed), 25);
}

// Render hit points.
//
// 0x45EBD8 intface_update_hit_points
void interfaceRenderHitPoints(bool animate)
{
    if (gInterfaceBarWindow == -1) {
        return;
    }

    int hp = critterGetHitPoints(gDude);
    int maxHp = critterGetStat(gDude, STAT_MAXIMUM_HIT_POINTS);

    int red = (int)((double)maxHp * 0.25);
    int yellow = (int)((double)maxHp * 0.5);

    int color;
    if (hp < red) {
        color = INTERFACE_NUMBERS_COLOR_RED;
    } else if (hp < yellow) {
        color = INTERFACE_NUMBERS_COLOR_YELLOW;
    } else {
        color = INTERFACE_NUMBERS_COLOR_WHITE;
    }

    int transitionPoints[4];
    int transitionColors[3];
    int count = 1;

    transitionPoints[0] = gInterfaceLastRenderedHitPoints;
    transitionColors[0] = gInterfaceLastRenderedHitPointsColor;

    if (gInterfaceLastRenderedHitPointsColor != color) {
        if (hp >= gInterfaceLastRenderedHitPoints) {
            if (gInterfaceLastRenderedHitPoints < red && hp >= red) {
                transitionPoints[count] = red;
                transitionColors[count] = INTERFACE_NUMBERS_COLOR_YELLOW;
                count += 1;
            }

            if (gInterfaceLastRenderedHitPoints < yellow && hp >= yellow) {
                transitionPoints[count] = yellow;
                transitionColors[count] = INTERFACE_NUMBERS_COLOR_WHITE;
                count += 1;
            }
        } else {
            if (gInterfaceLastRenderedHitPoints >= yellow && hp < yellow) {
                transitionPoints[count] = yellow;
                transitionColors[count] = INTERFACE_NUMBERS_COLOR_YELLOW;
                count += 1;
            }

            if (gInterfaceLastRenderedHitPoints >= red && hp < red) {
                transitionPoints[count] = red;
                transitionColors[count] = INTERFACE_NUMBERS_COLOR_RED;
                count += 1;
            }
        }
    }

    transitionPoints[count] = hp;

    if (animate) {
        int delay = counterAnimationBaseDelayMs() / (abs(gInterfaceLastRenderedHitPoints - hp) + 1);
        for (int index = 0; index < count; index++) {
            interfaceRenderCounter(473 + gInterfaceBarContentOffset, 40, transitionPoints[index], transitionPoints[index + 1], transitionColors[index], delay);
        }
    } else {
        interfaceRenderCounter(473 + gInterfaceBarContentOffset, 40, gInterfaceLastRenderedHitPoints, hp, color, 0);
    }

    gInterfaceLastRenderedHitPoints = hp;
    gInterfaceLastRenderedHitPointsColor = color;
}

// Render armor class.
//
// 0x45EDA8 intface_update_ac
void interfaceRenderArmorClass(bool animate)
{
    int armorClass = critterGetStat(gDude, STAT_ARMOR_CLASS);

    int delay = 0;
    if (animate) {
        delay = counterAnimationBaseDelayMs() / (abs(gInterfaceLastRenderedArmorClass - armorClass) + 1);
    }

    interfaceRenderCounter(473 + gInterfaceBarContentOffset, 75, gInterfaceLastRenderedArmorClass, armorClass, 0, delay);

    gInterfaceLastRenderedArmorClass = armorClass;
}

// 0x45EE0C intface_update_move_points
void interfaceRenderActionPoints(int actionPointsLeft, int bonusActionPoints)
{
    // A move preview goes stale once the dude starts walking, and nothing is
    // spent once the turn is over. An attack preview stays while the cursor
    // rests on the target, since the next attack costs the same.
    if (actionPointsLeft == -1
        || (apBarPreviewIsMove && (actionPointsLeft != apBarActionPoints || bonusActionPoints != apBarBonusActionPoints))) {
        apBarPreviewActionPoints = 0;
        apBarPreviewBonusActionPoints = 0;
    }

    apBarActionPoints = actionPointsLeft;
    apBarBonusActionPoints = bonusActionPoints;
    apBarRender();
}

void interfaceSetActionPointsPreview(int actionPoints, int bonusActionPoints, bool move)
{
    actionPoints = std::max(actionPoints, 0);
    bonusActionPoints = std::max(bonusActionPoints, 0);

    if (actionPoints == apBarPreviewActionPoints
        && bonusActionPoints == apBarPreviewBonusActionPoints
        && move == apBarPreviewIsMove) {
        return;
    }

    apBarPreviewActionPoints = actionPoints;
    apBarPreviewBonusActionPoints = bonusActionPoints;
    apBarPreviewIsMove = move;
    apBarRender();
}

void interfaceClearActionPointsPreview()
{
    if (apBarPreviewActionPoints == 0 && apBarPreviewBonusActionPoints == 0) {
        return;
    }

    apBarPreviewActionPoints = 0;
    apBarPreviewBonusActionPoints = 0;
    apBarRender();
}

static void apBarRender()
{
    ConstBuffer2D bulbFrmBuf {};

    if (gInterfaceBarWindow == -1) {
        return;
    }

    int actionPointsLeft = apBarActionPoints;
    int bonusActionPoints = apBarBonusActionPoints;

    // Bulbs are spent from the end of each pool, bonus move first. Nothing turns
    // red for a cost the dude cannot pay.
    int previewActionPoints = 0;
    int previewBonusActionPoints = 0;
    if (actionPointsLeft >= 0
        && apBarPreviewActionPoints <= actionPointsLeft
        && apBarPreviewBonusActionPoints <= std::max(bonusActionPoints, 0)) {
        previewActionPoints = apBarPreviewActionPoints;
        previewBonusActionPoints = apBarPreviewBonusActionPoints;
    }

    blitBuffer2D(apBarBackgroundBuf2D(), interfaceWindowBuf2D(), gInterfaceBarContentOffset + apBarXOffset, kApBarYOffset);

    if (actionPointsLeft == -1) {
        bulbFrmBuf = _redLightFrmImage.getBuffer();
        actionPointsLeft = apBarMaxAP;
        bonusActionPoints = 0;
    } else {
        bulbFrmBuf = _greenLightFrmImage.getBuffer();

        if (actionPointsLeft < 0) {
            actionPointsLeft = 0;
        }

        if (actionPointsLeft > apBarMaxAP) {
            actionPointsLeft = apBarMaxAP;
        }

        if (bonusActionPoints >= 0) {
            if (actionPointsLeft + bonusActionPoints > apBarMaxAP) {
                bonusActionPoints = apBarMaxAP - actionPointsLeft;
            }
        } else {
            bonusActionPoints = 0;
        }
    }

    int numBulbs = actionPointsLeft + bonusActionPoints;
    for (int index = 0; index < numBulbs; index++) {
        // Compare against the full pools, so a bar clamped to its maximum
        // only marks bulbs the cost actually reaches.
        bool spent = index < actionPointsLeft
            ? previewActionPoints > 0 && index >= apBarActionPoints - previewActionPoints
            : previewBonusActionPoints > 0 && index - actionPointsLeft >= apBarBonusActionPoints - previewBonusActionPoints;

        constexpr int bulbXOffset = kApBarBulbSize + kApBarBulbMargin;
        auto frmBuf = spent
            ? _redLightFrmImage.getBuffer()
            : index < actionPointsLeft
            ? bulbFrmBuf
            : _yellowLightFrmImage.getBuffer();
        blitBuffer2D(frmBuf, 0, 0, kApBarBulbSize, kApBarBulbSize, interfaceWindowBuf2D(), gInterfaceBarContentOffset + apBarXOffset + index * bulbXOffset, kApBarYOffset);
    }

    if (!gInterfaceBarInitialized) {
        windowRefreshRect(gInterfaceBarWindow, &apBarRect);
    }
}

// 0x45EF6C intface_get_attack
int interfaceGetCurrentHitMode(HitMode* hitMode, bool* aiming)
{
    if (gInterfaceBarWindow == -1) {
        return -1;
    }

    *aiming = false;

    switch (gInterfaceItemStates[gInterfaceCurrentHand].action) {
    case INTERFACE_ITEM_ACTION_PRIMARY_AIMING:
        *aiming = true;
        // FALLTHROUGH
    case INTERFACE_ITEM_ACTION_PRIMARY:
        *hitMode = gInterfaceItemStates[gInterfaceCurrentHand].primaryHitMode;
        return 0;
    case INTERFACE_ITEM_ACTION_SECONDARY_AIMING:
        *aiming = true;
        // FALLTHROUGH
    case INTERFACE_ITEM_ACTION_SECONDARY:
        *hitMode = gInterfaceItemStates[gInterfaceCurrentHand].secondaryHitMode;
        return 0;
    default:
        return -1;
    }
}

// 0x45EFEC intface_update_items
int interfaceUpdateItems(bool animated, InterfaceItemAction leftItemAction, InterfaceItemAction rightItemAction)
{
    if (isoIsDisabled()) {
        animated = false;
    }

    if (gInterfaceBarWindow == -1) {
        return -1;
    }

    Object* oldCurrentItem = gInterfaceItemStates[gInterfaceCurrentHand].item;

    InterfaceItemState* leftItemState = &(gInterfaceItemStates[HAND_LEFT]);
    Object* item1 = critterGetItem1(gDude);
    if (item1 == leftItemState->item && leftItemState->item != nullptr) {
        if (leftItemState->item != nullptr) {
            leftItemState->isDisabled = dudeIsWeaponDisabled(item1);
            leftItemState->itemFid = itemGetInventoryFrmId(item1).fid();
        }
    } else {
        Object* oldItem = leftItemState->item;
        InterfaceItemAction oldAction = leftItemState->action;

        leftItemState->item = item1;

        if (item1 != nullptr) {
            leftItemState->isDisabled = dudeIsWeaponDisabled(item1);
            leftItemState->primaryHitMode = HIT_MODE_LEFT_WEAPON_PRIMARY;
            leftItemState->secondaryHitMode = HIT_MODE_LEFT_WEAPON_SECONDARY;
            leftItemState->isWeapon = itemGetType(item1) == ITEM_TYPE_WEAPON;

            if (leftItemAction == INTERFACE_ITEM_ACTION_DEFAULT) {
                if (leftItemState->isWeapon != 0) {
                    leftItemState->action = INTERFACE_ITEM_ACTION_PRIMARY;
                } else {
                    leftItemState->action = INTERFACE_ITEM_ACTION_USE;
                }
            } else {
                leftItemState->action = leftItemAction;
            }

            leftItemState->itemFid = itemGetInventoryFrmId(item1).fid();
        } else {
            leftItemState->isDisabled = 0;
            leftItemState->isWeapon = 1;
            leftItemState->action = INTERFACE_ITEM_ACTION_PRIMARY;
            leftItemState->itemFid = -1;

            // SFALL
            leftItemState->primaryHitMode = unarmedGetPunchHitMode(false);
            leftItemState->secondaryHitMode = unarmedGetPunchHitMode(true);

            // SFALL: Keep selected attack mode.
            // CE: Implementation is different.
            if (oldItem == nullptr) {
                leftItemState->action = oldAction;
            }
        }
    }

    InterfaceItemState* rightItemState = &(gInterfaceItemStates[HAND_RIGHT]);

    Object* item2 = critterGetItem2(gDude);
    if (item2 == rightItemState->item && rightItemState->item != nullptr) {
        if (rightItemState->item != nullptr) {
            rightItemState->isDisabled = dudeIsWeaponDisabled(rightItemState->item);
            rightItemState->itemFid = itemGetInventoryFrmId(rightItemState->item).fid();
        }
    } else {
        Object* oldItem = rightItemState->item;
        InterfaceItemAction oldAction = rightItemState->action;

        rightItemState->item = item2;

        if (item2 != nullptr) {
            rightItemState->isDisabled = dudeIsWeaponDisabled(item2);
            rightItemState->primaryHitMode = HIT_MODE_RIGHT_WEAPON_PRIMARY;
            rightItemState->secondaryHitMode = HIT_MODE_RIGHT_WEAPON_SECONDARY;
            rightItemState->isWeapon = itemGetType(item2) == ITEM_TYPE_WEAPON;

            if (rightItemAction == INTERFACE_ITEM_ACTION_DEFAULT) {
                if (rightItemState->isWeapon != 0) {
                    rightItemState->action = INTERFACE_ITEM_ACTION_PRIMARY;
                } else {
                    rightItemState->action = INTERFACE_ITEM_ACTION_USE;
                }
            } else {
                rightItemState->action = rightItemAction;
            }
            rightItemState->itemFid = itemGetInventoryFrmId(item2).fid();
        } else {
            rightItemState->isDisabled = 0;
            rightItemState->isWeapon = 1;
            rightItemState->action = INTERFACE_ITEM_ACTION_PRIMARY;
            rightItemState->itemFid = -1;

            // SFALL
            rightItemState->primaryHitMode = unarmedGetKickHitMode(false);
            rightItemState->secondaryHitMode = unarmedGetKickHitMode(true);

            // SFALL: Keep selected attack mode.
            // CE: Implementation is different.
            if (oldItem == nullptr) {
                rightItemState->action = oldAction;
            }
        }
    }

    if (animated) {
        Object* newCurrentItem = gInterfaceItemStates[gInterfaceCurrentHand].item;
        if (newCurrentItem != oldCurrentItem) {
            WeaponAnimation animationCode = WeaponAnimation::None;
            if (newCurrentItem != nullptr) {
                if (itemGetType(newCurrentItem) == ITEM_TYPE_WEAPON) {
                    animationCode = weaponGetAnimationCode(newCurrentItem);
                }
            }

            interfaceBarSwapHandsAnimatePutAwayTakeOutSequence(FrmId(gDude).weaponAnimation(), animationCode);

            return 0;
        }
    }

    interfaceBarRefreshMainAction();

    return 0;
}

// 0x45F404 intface_toggle_items
int interfaceBarSwapHands(bool animated)
{
    if (gInterfaceBarWindow == -1) {
        return -1;
    }

    gInterfaceCurrentHand = static_cast<Hand>(1 - gInterfaceCurrentHand);

    if (animated) {
        Object* item = gInterfaceItemStates[gInterfaceCurrentHand].item;
        WeaponAnimation animationCode = WeaponAnimation::None;
        if (item != nullptr) {
            if (itemGetType(item) == ITEM_TYPE_WEAPON) {
                animationCode = weaponGetAnimationCode(item);
            }
        }

        interfaceBarSwapHandsAnimatePutAwayTakeOutSequence(FrmId(gDude).weaponAnimation(), animationCode);
    } else {
        interfaceBarRefreshMainAction();
    }

    int mode = gameMouseGetMode();
    if (mode == GAME_MOUSE_MODE_CROSSHAIR || mode == GAME_MOUSE_MODE_USE_CROSSHAIR) {
        gameMouseSetMode(GAME_MOUSE_MODE_MOVE);
    }

    return 0;
}

// 0x45F4B4 intface_get_item_states
int interfaceGetItemActions(InterfaceItemAction* leftItemAction, InterfaceItemAction* rightItemAction)
{
    *leftItemAction = gInterfaceItemStates[HAND_LEFT].action;
    *rightItemAction = gInterfaceItemStates[HAND_RIGHT].action;
    return 0;
}

// 0x45F4E0 intface_toggle_item_state
int interfaceCycleItemAction()
{
    if (gInterfaceBarWindow == -1) {
        return -1;
    }

    InterfaceItemState* itemState = &(gInterfaceItemStates[gInterfaceCurrentHand]);

    InterfaceItemAction oldAction = itemState->action;
    if (itemState->isWeapon != 0) {
        bool done = false;
        while (!done) {
            itemState->action++;
            switch (itemState->action) {
            case INTERFACE_ITEM_ACTION_PRIMARY:
                done = true;
                break;
            case INTERFACE_ITEM_ACTION_PRIMARY_AIMING:
                if (critterCanAim(gDude, itemState->primaryHitMode)) {
                    done = true;
                }
                break;
            case INTERFACE_ITEM_ACTION_SECONDARY:
                if (itemState->secondaryHitMode != HIT_MODE_PUNCH
                    && itemState->secondaryHitMode != HIT_MODE_KICK
                    && weaponGetAttackTypeForHitMode(itemState->item, itemState->secondaryHitMode) != ATTACK_TYPE_NONE) {
                    done = true;
                }
                break;
            case INTERFACE_ITEM_ACTION_SECONDARY_AIMING:
                if (itemState->secondaryHitMode != HIT_MODE_PUNCH
                    && itemState->secondaryHitMode != HIT_MODE_KICK
                    && weaponGetAttackTypeForHitMode(itemState->item, itemState->secondaryHitMode) != ATTACK_TYPE_NONE
                    && critterCanAim(gDude, itemState->secondaryHitMode)) {
                    done = true;
                }
                break;
            case INTERFACE_ITEM_ACTION_RELOAD:
                if (ammoGetCapacity(itemState->item) != ammoGetQuantity(itemState->item)) {
                    done = true;
                }
                break;
            case INTERFACE_ITEM_ACTION_COUNT:
                itemState->action = INTERFACE_ITEM_ACTION_USE;
                break;
            default:
                break;
            }
        }
    }

    if (oldAction != itemState->action) {
        interfaceBarRefreshMainAction();

        // The new attack mode can cost different AP.
        if (settings.ui.ap_cost_preview != 0 && isInCombat() && gameMouseGetMode() == GAME_MOUSE_MODE_CROSSHAIR) {
            gameMouseRefreshHover();
        }
    }

    return 0;
}

// 0x45F5EC intface_use_item
void _intface_use_item()
{
    if (gInterfaceBarWindow == -1) {
        return;
    }

    InterfaceItemState* ptr = &(gInterfaceItemStates[gInterfaceCurrentHand]);

    if (ptr->isWeapon != 0) {
        if (ptr->action == INTERFACE_ITEM_ACTION_RELOAD) {
            if (isInCombat()) {
                HitMode hitMode = gInterfaceCurrentHand == HAND_LEFT
                    ? HIT_MODE_LEFT_WEAPON_RELOAD
                    : HIT_MODE_RIGHT_WEAPON_RELOAD;

                int actionPointsRequired = itemGetActionPointCost(gDude, hitMode, false);
                if (actionPointsRequired <= gDude->data.critter.combat.ap) {
                    if (_intface_item_reload() == 0) {
                        if (actionPointsRequired > gDude->data.critter.combat.ap) {
                            gDude->data.critter.combat.ap = 0;
                        } else {
                            gDude->data.critter.combat.ap -= actionPointsRequired;
                        }
                        interfaceRenderActionPoints(gDude->data.critter.combat.ap, _combat_free_move);
                    }
                }
            } else {
                _intface_item_reload();
            }
        } else {
            gameMouseSetCursor(MOUSE_CURSOR_CROSSHAIR);
            gameMouseSetMode(GAME_MOUSE_MODE_CROSSHAIR);
            if (!isInCombat()) {
                _combat(nullptr);
            }
        }
    } else if (_proto_action_can_use_on(ptr->item)) {
        gameMouseSetCursor(MOUSE_CURSOR_USE_CROSSHAIR);
        gameMouseSetMode(GAME_MOUSE_MODE_USE_CROSSHAIR);
    } else if (_obj_action_can_use(ptr->item)) {
        if (isInCombat()) {
            int actionPointsRequired = itemGetActionPointCost(gDude, ptr->primaryHitMode, false);
            if (actionPointsRequired <= gDude->data.critter.combat.ap) {
                objectUseItem(gDude, ptr->item);
                interfaceUpdateItems(false, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
                if (actionPointsRequired > gDude->data.critter.combat.ap) {
                    gDude->data.critter.combat.ap = 0;
                } else {
                    gDude->data.critter.combat.ap -= actionPointsRequired;
                }

                interfaceRenderActionPoints(gDude->data.critter.combat.ap, _combat_free_move);
            }
        } else {
            objectUseItem(gDude, ptr->item);
            interfaceUpdateItems(false, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);
        }
    }
}

// 0x45F7FC intface_is_item_right_hand
Hand interfaceGetCurrentHand()
{
    return gInterfaceCurrentHand;
}

// 0x45F804 intface_get_current_item
int interfaceGetActiveItem(Object** itemPtr)
{
    if (gInterfaceBarWindow == -1) {
        return -1;
    }

    *itemPtr = gInterfaceItemStates[gInterfaceCurrentHand].item;

    return 0;
}

// 0x45F838 intface_update_ammo_lights
int _intface_update_ammo_lights()
{
    if (gInterfaceBarWindow == -1) {
        return -1;
    }

    InterfaceItemState* p = &(gInterfaceItemStates[gInterfaceCurrentHand]);

    int ratio = 0;
    int current = 0;
    int maximum = 0;
    int ammoPerShot = 0;

    if (p->isWeapon != 0) {
        maximum = ammoGetCapacity(p->item);
        if (maximum > 0) {
            current = ammoGetQuantity(p->item);
            ratio = std::clamp(static_cast<int>(static_cast<long long>(current) * kAmmoBarMaxRatio / maximum), 0, kAmmoBarMaxRatio);
            ammoPerShot = settings.ui.alternate_ammo_meter != 0 ? interfaceGetActiveWeaponAmmoPerShot(p, maximum) : 0;
        }
    } else {
        if (itemGetType(p->item) == ITEM_TYPE_MISC) {
            maximum = miscItemGetMaxCharges(p->item);
            if (maximum > 0) {
                current = miscItemGetCharges(p->item);
                ratio = std::clamp(static_cast<int>(static_cast<long long>(current) * kAmmoBarMaxRatio / maximum), 0, kAmmoBarMaxRatio);
            }
        }
    }

    interfaceUpdateAmmoBar(kAmmoBarLeft + gInterfaceBarContentOffset, ratio, current, maximum, ammoPerShot);

    return 0;
}

static int interfaceBarBaseDelayMs()
{
    return std::max(static_cast<int>(1000.0 / settings.ui.anim_speed), 100);
}

// 0x45F96C intface_end_window_open
void interfaceBarEndButtonsShow(bool animated)
{
    if (gInterfaceBarWindow == -1) {
        return;
    }

    if (gInterfaceBarEndButtonsIsVisible) {
        return;
    }

    CacheEntry* handle;
    Art* art = artLock(InterfaceFrameId::EndTurnWindowAnimation, &handle);
    if (art == nullptr) {
        return;
    }

    int frameCount = artGetFrameCount(art);
    soundPlayFile("iciboxx1");

    if (animated) {
        unsigned int delay = interfaceBarBaseDelayMs() / artGetFramesPerSecond(art);
        int time = 0;
        int frame = 0;
        while (frame < frameCount) {
            tickersExecute();

            if (getTicksSince(time) >= delay) {
                unsigned char* src = artGetFrameData(art, frame);
                if (src != nullptr) {
                    blitBufferToBuffer(src, 57, 58, 57, gInterfaceWindowBuffer + gInterfaceBarWidth * 38 + 580 + gInterfaceBarContentOffset, gInterfaceBarWidth);
                    windowRefreshRect(gInterfaceBarWindow, &gInterfaceBarEndButtonsRect);
                }

                time = getTicks();
                frame++;
            }
            gameMouseRefresh();

            scheduler.finishUpdate();
        }
    } else {
        unsigned char* src = artGetFrameData(art, frameCount - 1);
        blitBufferToBuffer(src, 57, 58, 57, gInterfaceWindowBuffer + gInterfaceBarWidth * 38 + 580 + gInterfaceBarContentOffset, gInterfaceBarWidth);
        windowRefreshRect(gInterfaceBarWindow, &gInterfaceBarEndButtonsRect);
    }

    artUnlock(handle);

    gInterfaceBarEndButtonsIsVisible = true;
    endTurnButtonInit();
    endCombatButtonInit();
    interfaceBarEndButtonsRenderRedLights();
}

// 0x45FAC0 intface_end_window_close
void interfaceBarEndButtonsHide(bool animated)
{
    if (gInterfaceBarWindow == -1) {
        return;
    }

    if (!gInterfaceBarEndButtonsIsVisible) {
        return;
    }

    CacheEntry* handle;
    Art* art = artLock(InterfaceFrameId::EndTurnWindowAnimation, &handle);
    if (art == nullptr) {
        return;
    }

    endTurnButtonFree();
    endCombatButtonFree();
    soundPlayFile("icibcxx1");

    if (animated) {
        unsigned int delay = interfaceBarBaseDelayMs() / artGetFramesPerSecond(art);
        unsigned int time = 0;
        int frame = artGetFrameCount(art);

        while (frame != 0) {
            tickersExecute();

            if (getTicksSince(time) >= delay) {
                unsigned char* src = artGetFrameData(art, frame - 1);
                unsigned char* dest = gInterfaceWindowBuffer + gInterfaceBarWidth * 38 + 580 + gInterfaceBarContentOffset;
                if (src != nullptr) {
                    blitBufferToBuffer(src, 57, 58, 57, dest, gInterfaceBarWidth);
                    windowRefreshRect(gInterfaceBarWindow, &gInterfaceBarEndButtonsRect);
                }

                time = getTicks();
                frame--;
            }
            gameMouseRefresh();

            scheduler.finishUpdate();
        }
    } else {
        unsigned char* dest = gInterfaceWindowBuffer + gInterfaceBarWidth * 38 + 580 + gInterfaceBarContentOffset;
        unsigned char* src = artGetFrameData(art);
        blitBufferToBuffer(src, 57, 58, 57, dest, gInterfaceBarWidth);
        windowRefreshRect(gInterfaceBarWindow, &gInterfaceBarEndButtonsRect);
    }

    artUnlock(handle);
    gInterfaceBarEndButtonsIsVisible = false;
}

// 0x45FC04 intface_end_buttons_enable
void interfaceBarEndButtonsRenderGreenLights()
{
    if (gInterfaceBarEndButtonsIsVisible) {
        buttonEnable(gEndTurnButton);
        buttonEnable(gEndCombatButton);

        FrmImage lightsFrmImage;
        if (!lightsFrmImage.lock(InterfaceFrameId::EndTurnGreenLight)) {
            return;
        }

        soundPlayFile("icombat2");
        blitBufferToBufferTrans(lightsFrmImage.getData(), 57, 58, 57, gInterfaceWindowBuffer + 38 * gInterfaceBarWidth + 580 + gInterfaceBarContentOffset, gInterfaceBarWidth);
        windowRefreshRect(gInterfaceBarWindow, &gInterfaceBarEndButtonsRect);
    }
}

// 0x45FC98 intface_end_buttons_disable
void interfaceBarEndButtonsRenderRedLights()
{
    if (gInterfaceBarEndButtonsIsVisible) {
        buttonDisable(gEndTurnButton);
        buttonDisable(gEndCombatButton);

        FrmImage lightsFrmImage;
        if (!lightsFrmImage.lock(InterfaceFrameId::EndTurnRedLight)) {
            return;
        }

        soundPlayFile("icombat1");
        blitBufferToBufferTrans(lightsFrmImage.getData(), 57, 58, 57, gInterfaceWindowBuffer + 38 * gInterfaceBarWidth + 580 + gInterfaceBarContentOffset, gInterfaceBarWidth);
        windowRefreshRect(gInterfaceBarWindow, &gInterfaceBarEndButtonsRect);
    }
}

// NOTE: Inlined.
//
// 0x45FD2C intface_init_items
static int intface_init_items()
{
    // FIXME: For unknown reason these values initialized with -1. It's never
    // checked for -1, so I have no explanation for this.
    gInterfaceItemStates[HAND_LEFT].item = (Object*)-1;
    gInterfaceItemStates[HAND_RIGHT].item = (Object*)-1;

    return 0;
}

// 0x45FD88 intface_redraw_items
static int interfaceBarRefreshMainAction()
{
    if (gInterfaceBarWindow == -1) {
        return -1;
    }

    buttonEnable(gSingleAttackButton);

    InterfaceItemState* itemState = &(gInterfaceItemStates[gInterfaceCurrentHand]);
    int actionPoints = -1;
    const int overlayPaddingX = 7;
    const int overlayTopY = 7;
    const int overlayBottomY = INTERFACE_ITEM_ACTION_BUTTON_HEIGHT - overlayPaddingX;

    if (itemState->isDisabled == 0) {
        memcpy(_itemButtonUp, _itemButtonNormalFrmImage.getData(), sizeof(_itemButtonUp));
        memcpy(_itemButtonDown, _itemButtonPressedFrmImage.getData(), sizeof(_itemButtonDown));

        if (itemState->isWeapon == 0) {
            InterfaceFrmId frmId;
            if (_proto_action_can_use_on(itemState->item)) {
                frmId = InterfaceFrameId::UseOnText;
            } else if (_obj_action_can_use(itemState->item)) {
                frmId = InterfaceFrameId::UseText;
            } else {
                frmId = InterfaceFrameId::Invalid;
            }

            if (frmId.valid()) {
                FrmImage useTextFrmImage;
                if (useTextFrmImage.lock(frmId)) {
                    int width = useTextFrmImage.getWidth();
                    int height = useTextFrmImage.getHeight();
                    unsigned char* data = useTextFrmImage.getData();
                    interfaceDrawActionButtonOverlay(data, width, height, width, INTERFACE_ITEM_ACTION_BUTTON_WIDTH - overlayPaddingX - width, overlayTopY, 59641);
                }

                actionPoints = itemGetActionPointCost(gDude, itemState->primaryHitMode, false);
            }
        } else {
            InterfaceFrmId primaryFrmId = InterfaceFrameId::Invalid;
            InterfaceFrmId bullseyeFrmId = InterfaceFrameId::Invalid;
            HitMode hitMode = HIT_MODE_INVALID;

            // NOTE: This value is decremented at 0x45FEAC, probably to build
            // jump table.
            switch (itemState->action) {
            case INTERFACE_ITEM_ACTION_PRIMARY_AIMING:
                bullseyeFrmId = InterfaceFrameId::Bullseye;
                // FALLTHROUGH
            case INTERFACE_ITEM_ACTION_PRIMARY:
                hitMode = itemState->primaryHitMode;
                break;
            case INTERFACE_ITEM_ACTION_SECONDARY_AIMING:
                bullseyeFrmId = InterfaceFrameId::Bullseye;
                // FALLTHROUGH
            case INTERFACE_ITEM_ACTION_SECONDARY:
                hitMode = itemState->secondaryHitMode;
                break;
            case INTERFACE_ITEM_ACTION_RELOAD:
                actionPoints = itemGetActionPointCost(gDude, gInterfaceCurrentHand == HAND_LEFT ? HIT_MODE_LEFT_WEAPON_RELOAD : HIT_MODE_RIGHT_WEAPON_RELOAD, false);
                primaryFrmId = InterfaceFrameId::ReloadText;
                break;
            default:
                break;
            }

            if (bullseyeFrmId.valid()) {
                FrmImage bullseyeFrmImage;
                if (bullseyeFrmImage.lock(bullseyeFrmId)) {
                    int width = bullseyeFrmImage.getWidth();
                    int height = bullseyeFrmImage.getHeight();
                    unsigned char* data = bullseyeFrmImage.getData();
                    interfaceDrawActionButtonOverlay(data, width, height, width, INTERFACE_ITEM_ACTION_BUTTON_WIDTH - overlayPaddingX - width, overlayBottomY - height, 59641);
                }
            }

            if (hitMode != HIT_MODE_INVALID) {
                actionPoints = weaponGetActionPointCost(gDude, hitMode, bullseyeFrmId.valid());

                InterfaceFrmId frmId = InterfaceFrameId::Invalid;
                AnimationType anim = critterGetAnimationForHitMode(gDude, hitMode);
                switch (anim) {
                case ANIM_THROW_PUNCH:
                    switch (hitMode) {
                    case HIT_MODE_STRONG_PUNCH:
                        frmId = InterfaceFrameId::StrongPunch;
                        break;
                    case HIT_MODE_HAMMER_PUNCH:
                        frmId = InterfaceFrameId::HammerPunch;
                        break;
                    case HIT_MODE_HAYMAKER:
                        frmId = InterfaceFrameId::LightningPunch;
                        break;
                    case HIT_MODE_JAB:
                        frmId = InterfaceFrameId::ChopPunch;
                        break;
                    case HIT_MODE_PALM_STRIKE:
                        frmId = InterfaceFrameId::DragonPunch;
                        break;
                    case HIT_MODE_PIERCING_STRIKE:
                        frmId = InterfaceFrameId::ForcePunch;
                        break;
                    default:
                        frmId = InterfaceFrameId::PunchText;
                        break;
                    }
                    break;
                case ANIM_KICK_LEG:
                    switch (hitMode) {
                    case HIT_MODE_STRONG_KICK:
                        frmId = InterfaceFrameId::StrongKick;
                        break;
                    case HIT_MODE_SNAP_KICK:
                        frmId = InterfaceFrameId::SnapKick;
                        break;
                    case HIT_MODE_POWER_KICK:
                        frmId = InterfaceFrameId::RoundhouseKick;
                        break;
                    case HIT_MODE_HIP_KICK:
                        frmId = InterfaceFrameId::HipKick;
                        break;
                    case HIT_MODE_HOOK_KICK:
                        frmId = InterfaceFrameId::JumpKick;
                        break;
                    case HIT_MODE_PIERCING_KICK:
                        frmId = InterfaceFrameId::DeathBlossomKick;
                        break;
                    default:
                        frmId = InterfaceFrameId::KickText;
                        break;
                    }
                    break;
                case ANIM_THROW_ANIM:
                    frmId = InterfaceFrameId::ThrowText;
                    break;
                case ANIM_THRUST_ANIM:
                    frmId = InterfaceFrameId::ThrustText;
                    break;
                case ANIM_SWING_ANIM:
                    frmId = InterfaceFrameId::SwingText;
                    break;
                case ANIM_FIRE_SINGLE:
                    frmId = InterfaceFrameId::SingleText;
                    break;
                case ANIM_FIRE_BURST:
                case ANIM_FIRE_CONTINUOUS:
                    frmId = InterfaceFrameId::BurstText;
                    break;
                default:
                    break;
                }

                if (frmId.valid()) {
                    primaryFrmId = frmId;
                }
            }

            if (primaryFrmId.valid()) {
                FrmImage primaryFrmImage;
                if (primaryFrmImage.lock(primaryFrmId)) {
                    int width = primaryFrmImage.getWidth();
                    int height = primaryFrmImage.getHeight();
                    unsigned char* data = primaryFrmImage.getData();
                    interfaceDrawActionButtonOverlay(data, width, height, width, INTERFACE_ITEM_ACTION_BUTTON_WIDTH - overlayPaddingX - width, overlayTopY, 59641);
                }
            }
        }
    }

    if (actionPoints >= 0 && actionPoints < 10) {
        // movement point text
        FrmImage apFrmImage;
        if (apFrmImage.lock(InterfaceFrameId::MovementPointText)) {
            int width = apFrmImage.getWidth();
            int height = apFrmImage.getHeight();
            unsigned char* data = apFrmImage.getData();

            interfaceDrawActionButtonOverlay(data, width, height, width, overlayPaddingX, overlayBottomY - height, 59641);

            int offset = width + overlayPaddingX;

            FrmImage apNumbersFrmImage;
            // movement point numbers - ten numbers 0 to 9, each 10 pixels wide.
            if (apNumbersFrmImage.lock(InterfaceFrameId::MovementPointsNumbers)) {
                int width = apNumbersFrmImage.getWidth();
                int height = apNumbersFrmImage.getHeight();
                unsigned char* data = apNumbersFrmImage.getData();

                interfaceDrawActionButtonOverlay(data + actionPoints * 10, 10, height, width, overlayPaddingX + offset, overlayBottomY - height, 59641);
            }
        }
    } else {
        memcpy(_itemButtonUp, _itemButtonDisabledFrmImage.getData(), sizeof(_itemButtonUp));
        memcpy(_itemButtonDown, _itemButtonDisabledFrmImage.getData(), sizeof(_itemButtonDown));
    }

    const FrmId itemFrmId = FrmId(itemState->itemFid);
    if (itemFrmId.valid()) {
        FrmImage itemFrmImage;
        if (itemFrmImage.lock(itemFrmId)) {
            int width = itemFrmImage.getWidth();
            int height = itemFrmImage.getHeight();
            unsigned char* data = itemFrmImage.getData();

            int itemIconX = (INTERFACE_ITEM_ACTION_BUTTON_WIDTH - width) / 2;
            int itemIconY = (INTERFACE_ITEM_ACTION_BUTTON_HEIGHT - height) / 2;
            interfaceDrawActionButtonOverlay(data, width, height, width, itemIconX, itemIconY, 63571);
        }
    }

    if (!gInterfaceBarInitialized) {
        _intface_update_ammo_lights();

        windowRefreshRect(gInterfaceBarWindow, &gInterfaceBarMainActionRect);

        if (itemState->isDisabled != 0) {
            buttonDisable(gSingleAttackButton);
        } else {
            buttonEnable(gSingleAttackButton);
        }
    }

    return 0;
}

// helper for interfaceBarRefreshMainAction to draw action button overlays (action text, AP cost, item icon)
static void interfaceDrawActionButtonOverlay(unsigned char* data, int width, int height, int pitch, int upX, int upY, int darkenColor)
{
    auto drawClipped = [&](Buffer2D button, int x, int y, bool darken) {
        const Rect bounds = { 0, 0, button.width - 1, button.height - 1 };
        const Rect overlay = { x, y, x + width - 1, y + height - 1 };
        Rect visible;
        if (rectIntersection(&overlay, &bounds, &visible) != 0) {
            return;
        }

        unsigned char* src = data + (visible.top - y) * pitch + (visible.left - x);
        const int clippedWidth = rectGetWidth(&visible);
        const int clippedHeight = rectGetHeight(&visible);

        if (darken) {
            _dark_trans_buf_to_buf(src, clippedWidth, clippedHeight, pitch, button.data, visible.left, visible.top, button.width, darkenColor);
        } else {
            unsigned char* dest = button.data + visible.top * button.width + visible.left;
            blitBufferToBufferTrans(src, clippedWidth, clippedHeight, pitch, dest, button.width);
        }
    };

    drawClipped({ _itemButtonUp, INTERFACE_ITEM_ACTION_BUTTON_WIDTH, INTERFACE_ITEM_ACTION_BUTTON_HEIGHT }, upX, upY, false);
    drawClipped({ _itemButtonDown, INTERFACE_ITEM_ACTION_BUTTON_WIDTH, INTERFACE_ITEM_ACTION_BUTTON_HEIGHT }, upX + 1, upY - 2, true);
}

// 0x460658 intface_redraw_items_callback
static int _intface_redraw_items_callback(Object* _, Object* __)
{
    interfaceBarRefreshMainAction();
    return 0;
}

// 0x460660 intface_change_fid_callback
static int _intface_change_fid_callback(Object* _, Object* __)
{
    gInterfaceBarSwapHandsInProgress = false;
    return 0;
}

// 0x46066C intface_change_fid_animate
static void interfaceBarSwapHandsAnimatePutAwayTakeOutSequence(WeaponAnimation previousWeaponAnimationCode, WeaponAnimation weaponAnimationCode)
{
    gInterfaceBarSwapHandsInProgress = true;

    reg_anim_clear(gDude);
    reg_anim_begin(ANIMATION_REQUEST_RESERVED);
    animationRegisterSetLightDistance(gDude, 4, 0);

    if (previousWeaponAnimationCode != WeaponAnimation::None) {
        const char* sfx = sfxBuildCharName(gDude, ANIM_PUT_AWAY, CharacterSoundEffect::Unused);
        animationRegisterPlaySoundEffect(gDude, sfx, 0);
        animationRegisterAnimate(gDude, ANIM_PUT_AWAY, 0);
    }

    // TODO: Get rid of cast.
    animationRegisterCallbackForced(nullptr, nullptr, (AnimationCallback*)_intface_redraw_items_callback, -1);

    Object* item = gInterfaceItemStates[gInterfaceCurrentHand].item;
    if (item != nullptr && item->lightDistance > 4) {
        animationRegisterSetLightDistance(gDude, item->lightDistance, 0);
    }

    if (weaponAnimationCode != WeaponAnimation::None) {
        animationRegisterTakeOutWeapon(gDude, weaponAnimationCode, -1);
    } else {
        const FrmId frmId = FrmId(gDude, ANIM_STAND, WeaponAnimation::None, gDude->rotation + 1);
        animationRegisterSetFrmId(gDude, frmId, -1);
    }

    // TODO: Get rid of cast.
    animationRegisterCallbackForced(nullptr, nullptr, (AnimationCallback*)_intface_change_fid_callback, -1);

    if (reg_anim_end() == -1) {
        return;
    }

    bool interfaceBarWasEnabled = gInterfaceBarEnabled;

    interfaceBarDisable();
    _gmouse_disable(0);

    gameMouseSetCursor(MOUSE_CURSOR_WAIT_WATCH);

    while (gInterfaceBarSwapHandsInProgress) {
        if (_game_user_wants_to_quit) {
            break;
        }

        inputGetInput();

        scheduler.finishUpdate();
    }

    gameMouseSetCursor(MOUSE_CURSOR_NONE);

    _gmouse_enable();

    if (interfaceBarWasEnabled) {
        interfaceBarEnable();
    }
}

// 0x4607E0 intface_create_end_turn_button
static int endTurnButtonInit()
{
    if (gInterfaceBarWindow == -1) {
        return -1;
    }

    if (!gInterfaceBarEndButtonsIsVisible) {
        return -1;
    }

    if (!_endTurnButtonNormalFrmImage.lock(InterfaceFrameId::EndTurnButtonUp)) {
        return -1;
    }

    if (!_endTurnButtonPressedFrmImage.lock(InterfaceFrameId::EndTurnButtonDown)) {
        return -1;
    }

    gEndTurnButton = buttonCreate(gInterfaceBarWindow, 590 + gInterfaceBarContentOffset, 43, 38, 22, -1, -1, -1, 32, _endTurnButtonNormalFrmImage.getData(), _endTurnButtonPressedFrmImage.getData(), nullptr, BUTTON_FLAG_NONE);
    if (gEndTurnButton == -1) {
        return -1;
    }

    _win_register_button_disable(gEndTurnButton, _endTurnButtonNormalFrmImage.getData(), _endTurnButtonNormalFrmImage.getData(), _endTurnButtonNormalFrmImage.getData());
    buttonSetCallbacks(gEndTurnButton, _gsound_med_butt_press, _gsound_med_butt_release);

    return 0;
}

// 0x4608C4 intface_destroy_end_turn_button
static int endTurnButtonFree()
{
    if (gInterfaceBarWindow == -1) {
        return -1;
    }

    if (gEndTurnButton != -1) {
        buttonDestroy(gEndTurnButton);
        gEndTurnButton = -1;
    }

    _endTurnButtonNormalFrmImage.unlock();
    _endTurnButtonPressedFrmImage.unlock();

    return 0;
}

// 0x460940 intface_create_end_combat_button
static int endCombatButtonInit()
{
    if (gInterfaceBarWindow == -1) {
        return -1;
    }

    if (!gInterfaceBarEndButtonsIsVisible) {
        return -1;
    }

    if (!_endCombatButtonNormalFrmImage.lock(InterfaceFrameId::EndCombatButtonUp)) {
        return -1;
    }

    if (!_endCombatButtonPressedFrmImage.lock(InterfaceFrameId::EndCombatButtonDown)) {
        return -1;
    }

    gEndCombatButton = buttonCreate(gInterfaceBarWindow, 590 + gInterfaceBarContentOffset, 65, 38, 22, -1, -1, -1, 13, _endCombatButtonNormalFrmImage.getData(), _endCombatButtonPressedFrmImage.getData(), nullptr, BUTTON_FLAG_NONE);
    if (gEndCombatButton == -1) {
        return -1;
    }

    _win_register_button_disable(gEndCombatButton, _endCombatButtonNormalFrmImage.getData(), _endCombatButtonNormalFrmImage.getData(), _endCombatButtonNormalFrmImage.getData());
    buttonSetCallbacks(gEndCombatButton, _gsound_med_butt_press, _gsound_med_butt_release);

    return 0;
}

// 0x460A24 intface_destroy_end_combat_button
static int endCombatButtonFree()
{
    if (gInterfaceBarWindow == -1) {
        return -1;
    }

    if (gEndCombatButton != -1) {
        buttonDestroy(gEndCombatButton);
        gEndCombatButton = -1;
    }

    _endCombatButtonNormalFrmImage.unlock();
    _endCombatButtonPressedFrmImage.unlock();

    return 0;
}

// 0x460AA0 intface_draw_ammo_lights
static void interfaceUpdateAmmoBar(int x, int ratio, int ammoQuantity, int ammoCapacity, int ammoPerShot)
{
    if (settings.ui.alternate_ammo_meter != 0) {
        interfaceUpdateAlternateAmmoMeter(x, ratio, ammoQuantity, ammoCapacity, ammoPerShot);
        return;
    }

    if ((ratio & 1) != 0) {
        ratio -= 1;
    }

    unsigned char* dest = gInterfaceWindowBuffer + gInterfaceBarWidth * kAmmoBarTop + x;

    for (int index = kAmmoBarMaxRatio; index > ratio; index--) {
        *dest = 14;
        dest += gInterfaceBarWidth;
    }

    while (ratio > 0) {
        *dest = 196;
        dest += gInterfaceBarWidth;

        *dest = 14;
        dest += gInterfaceBarWidth;

        ratio -= 2;
    }

    if (!gInterfaceBarInitialized) {
        Rect rect;
        rect.left = x;
        rect.top = kAmmoBarTop;
        rect.right = x + 1;
        rect.bottom = kAmmoBarTop + kAmmoBarMaxRatio;
        windowRefreshRect(gInterfaceBarWindow, &rect);
    }
}

static int interfaceGetActiveWeaponAmmoPerShot(const InterfaceItemState* itemState, int ammoCapacity)
{
    HitMode hitMode = HIT_MODE_INVALID;
    switch (itemState->action) {
    case INTERFACE_ITEM_ACTION_PRIMARY_AIMING:
    case INTERFACE_ITEM_ACTION_PRIMARY:
        hitMode = itemState->primaryHitMode;
        break;
    case INTERFACE_ITEM_ACTION_SECONDARY_AIMING:
    case INTERFACE_ITEM_ACTION_SECONDARY:
        hitMode = itemState->secondaryHitMode;
        break;
    default:
        hitMode = itemState->primaryHitMode;
        break;
    }

    return interfaceGetWeaponAmmoPerShot(itemState->item, hitMode, ammoCapacity);
}

static int interfaceGetWeaponAmmoPerShot(Object* weapon, HitMode hitMode, int ammoCapacity)
{
    if (weapon == nullptr || hitMode == HIT_MODE_INVALID) {
        return 0;
    }

    int anim = weaponGetAnimationForHitMode(weapon, hitMode);
    if (anim == ANIM_FIRE_BURST || anim == ANIM_FIRE_CONTINUOUS) {
        return std::max(weaponGetBurstRounds(weapon), 1);
    }

    if (settings.ui.alternate_ammo_meter == 2 && anim == ANIM_FIRE_SINGLE) {
        int ammoPerShot = 1;
        if (weaponComputeAmmoCost(weapon, &ammoPerShot) == -1) {
            ammoPerShot = 1;
        }
        ammoPerShot = std::max(ammoPerShot, 1);
        return (ammoCapacity + ammoPerShot - 1) / ammoPerShot <= kAmmoAlternateMeterMaxSingleShotSegmentCount ? ammoPerShot : 0;
    }

    return 0;
}

static void interfaceUpdateAlternateAmmoMeter(int x, int ratio, int ammoQuantity, int ammoCapacity, int ammoPerShot)
{
    interfaceRestoreAlternateAmmoMeterBackground(x);

    if (ammoCapacity > 0) {
        if ((ratio & 1) != 0) {
            ratio -= 1;
        }

        unsigned char* dest = gInterfaceWindowBuffer + gInterfaceBarWidth * kAmmoAlternateMeterTopBorder + x;
        std::fill_n(dest, kAmmoAlternateMeterWidth, kAmmoAlternateMeterTopBorderColor);
        dest += gInterfaceBarWidth;

        int firstActiveRow = kAmmoBarMaxRatio - ratio;

        for (int row = 0; row < kAmmoBarMaxRatio; row++) {
            bool filled = row >= firstActiveRow;
            int dividerShade = interfaceAlternateAmmoMeterGetDividerShade(row, firstActiveRow, ammoQuantity, ammoPerShot);
            if (dividerShade == 0) {
                dest[0] = kAmmoAlternateMeterLeftBorderColor;
                dest[1] = kAmmoAlternateMeterLeftBorderColor;
                dest[2] = kAmmoAlternateMeterEmptyDarkColor;
                dest[3] = kAmmoAlternateMeterEmptyLightColor;
            } else if (dividerShade == 1) {
                dest[0] = kAmmoAlternateMeterLeftBorderColor;
                dest[1] = kAmmoAlternateMeterEmptyLightColor;
                dest[2] = kAmmoAlternateMeterEmptyLightColor;
                dest[3] = kAmmoAlternateMeterEmptyLightColor;
            } else {
                bool lowerHalf = filled
                    ? ((row - firstActiveRow) & 1) != 0
                    : (row & 1) != 0;
                interfaceUpdateAlternateAmmoMeterRow(dest, filled, lowerHalf);
            }
            dest += gInterfaceBarWidth;
        }

        std::fill_n(dest, kAmmoAlternateMeterWidth, kAmmoAlternateMeterBottomBorderColor);
    }

    if (!gInterfaceBarInitialized) {
        Rect rect;
        rect.left = x;
        rect.top = kAmmoAlternateMeterTopBorder;
        rect.right = x + kAmmoAlternateMeterWidth - 1;
        rect.bottom = kAmmoBarTop + kAmmoBarMaxRatio;
        windowRefreshRect(gInterfaceBarWindow, &rect);
    }
}

static void interfaceRestoreAlternateAmmoMeterBackground(int x)
{
    unsigned char* src = nullptr;
    FrmImage backgroundFrmImage;
    if (gInterfaceBarIsCustom) {
        src = customInterfaceBarGetBackgroundImageData();
    } else {
        if (!backgroundFrmImage.lock(InterfaceFrameId::MainInterface)) {
            return;
        }
        src = backgroundFrmImage.getData();
    }

    int height = kAmmoBarMaxRatio + 2;
    blitBufferToBuffer(src + gInterfaceBarWidth * kAmmoAlternateMeterTopBorder + x,
        kAmmoAlternateMeterWidth,
        height,
        gInterfaceBarWidth,
        gInterfaceWindowBuffer + gInterfaceBarWidth * kAmmoAlternateMeterTopBorder + x,
        gInterfaceBarWidth);
}

static void interfaceUpdateAlternateAmmoMeterRow(unsigned char* dest, bool filled, bool lowerHalf)
{
    dest[0] = kAmmoAlternateMeterLeftBorderColor;

    if (filled) {
        Color color = lowerHalf ? kAmmoAlternateMeterFillShadeColor : kAmmoAlternateMeterFillColor;
        dest[1] = color;
        dest[2] = color;
        dest[3] = kAmmoAlternateMeterFillShadeColor;
    } else {
        Color color = lowerHalf ? kAmmoAlternateMeterEmptyLightColor : kAmmoAlternateMeterEmptyDarkColor;
        dest[1] = color;
        dest[2] = color;
        dest[3] = kAmmoAlternateMeterEmptyLightColor;
    }
}

static int interfaceAlternateAmmoMeterGetDividerShade(int row, int firstActiveRow, int ammoQuantity, int ammoPerShot)
{
    if (ammoQuantity <= 0 || ammoPerShot <= 0 || ammoPerShot >= ammoQuantity) {
        return -1;
    }

    int segmentCount = (ammoQuantity + ammoPerShot - 1) / ammoPerShot;
    if (segmentCount <= 1 || segmentCount > kAmmoAlternateMeterMaxSegmentCount) {
        return -1;
    }

    constexpr int dividerHeight = 2;
    int filledRows = kAmmoBarMaxRatio - firstActiveRow;
    int segmentRows = filledRows - dividerHeight * (segmentCount - 1);
    if (segmentRows < segmentCount) {
        return -1;
    }

    int dividerRow = firstActiveRow;
    int remainder = ammoQuantity % ammoPerShot;
    int fullSegmentCount = ammoQuantity / ammoPerShot;

    for (int segmentIndex = 0; segmentIndex < segmentCount - 1; segmentIndex++) {
        int segmentAmmo = segmentIndex < fullSegmentCount ? ammoPerShot : remainder;
        dividerRow += segmentAmmo * segmentRows / ammoQuantity;

        if (row == dividerRow || row == dividerRow + 1) {
            return row - dividerRow;
        }

        dividerRow += dividerHeight;
    }

    return -1;
}

// 0x460B20 intface_item_reload
static int _intface_item_reload()
{
    if (gInterfaceBarWindow == -1) {
        return -1;
    }

    bool wasReloaded = false;
    while (weaponAttemptReload(gDude, gInterfaceItemStates[gInterfaceCurrentHand].item) != -1) {
        wasReloaded = true;
    }

    interfaceCycleItemAction();
    interfaceUpdateItems(false, INTERFACE_ITEM_ACTION_DEFAULT, INTERFACE_ITEM_ACTION_DEFAULT);

    if (!wasReloaded) {
        return -1;
    }

    const char* sfx = sfxBuildWeaponName(WeaponSoundEffect::Ready, gInterfaceItemStates[gInterfaceCurrentHand].item, HIT_MODE_RIGHT_WEAPON_PRIMARY, nullptr);
    soundPlayFile(sfx);

    return 0;
}

// internal helper for interfaceRenderCounter
static void interfaceRenderCounterAnimationStep(unsigned char* src, unsigned char* dest, int delayMs, Rect* numbersRect, bool refreshMouse)
{
    blitBufferToBuffer(src, 9, 17, 360, dest, gInterfaceBarWidth);

    if (refreshMouse) {
        _mouse_info();
        gameMouseRefresh();
    }

    windowRefreshRect(gInterfaceBarWindow, numbersRect);
    scheduler.presentNow();
    inputBlockForTocks(delayMs);
}

// Renders animated counters (AP and HP in the interface bar)
//
// [delay] is an animation delay.
// [previousValue] is only meaningful for animation.
// [offset] = 0 - grey, 120 - yellow, 240 - red.
//
// 0x460BA0 intface_rotate_numbers
static void interfaceRenderCounter(int x, int y, int previousValue, int value, int offset, int delay)
{
    if (value > 999) {
        value = 999;
    } else if (value < -999) {
        value = -999;
    }

    unsigned char* numbers = _numbersFrmImage.getData() + offset;
    unsigned char* dest = gInterfaceWindowBuffer + gInterfaceBarWidth * y;

    unsigned char* downSrc = numbers + 90;
    unsigned char* upSrc = numbers + 99;
    unsigned char* minusSrc = numbers + 108;
    unsigned char* plusSrc = numbers + 114;

    unsigned char* signDest = dest + x;
    unsigned char* hundredsDest = dest + x + 6;
    unsigned char* tensDest = dest + x + 6 + 9;
    unsigned char* onesDest = dest + x + 6 + 9 * 2;

    int normalizedSign;
    int normalizedValue;
    if (gInterfaceBarInitialized || delay == 0) {
        normalizedSign = value >= 0 ? 1 : -1;
        normalizedValue = abs(value);
    } else {
        normalizedSign = previousValue >= 0 ? 1 : -1;
        normalizedValue = previousValue;
    }

    int ones = normalizedValue % 10;
    int tens = (normalizedValue / 10) % 10;
    int hundreds = normalizedValue / 100;

    blitBufferToBuffer(numbers + 9 * hundreds, 9, 17, 360, hundredsDest, gInterfaceBarWidth);
    blitBufferToBuffer(numbers + 9 * tens, 9, 17, 360, tensDest, gInterfaceBarWidth);
    blitBufferToBuffer(numbers + 9 * ones, 9, 17, 360, onesDest, gInterfaceBarWidth);
    blitBufferToBuffer(normalizedSign >= 0 ? plusSrc : minusSrc, 6, 17, 360, signDest, gInterfaceBarWidth);

    if (!gInterfaceBarInitialized) {
        Rect numbersRect = { x, y, x + 33, y + 17 };
        windowRefreshRect(gInterfaceBarWindow, &numbersRect);
        if (delay != 0) {
            int change = value - previousValue >= 0 ? 1 : -1;
            int previousValueSign = previousValue >= 0 ? 1 : -1;
            int animationStep = change * previousValueSign;
            while (previousValue != value) {
                if ((hundreds | tens | ones) == 0) {
                    animationStep = 1;
                }

                interfaceRenderCounterAnimationStep(upSrc, onesDest, delay, &numbersRect, true);

                ones += animationStep;

                if (ones > 9 || ones < 0) {
                    interfaceRenderCounterAnimationStep(upSrc, tensDest, delay, &numbersRect, true);

                    tens += animationStep;
                    ones -= 10 * animationStep;
                    if (tens == 10 || tens == -1) {
                        interfaceRenderCounterAnimationStep(upSrc, hundredsDest, delay, &numbersRect, true);

                        hundreds += animationStep;
                        tens -= 10 * animationStep;
                        if (hundreds == 10 || hundreds == -1) {
                            hundreds -= 10 * animationStep;
                        }

                        interfaceRenderCounterAnimationStep(downSrc, hundredsDest, delay, &numbersRect, true);
                    }

                    interfaceRenderCounterAnimationStep(downSrc, tensDest, delay, &numbersRect, false);
                }

                interfaceRenderCounterAnimationStep(downSrc, onesDest, delay, &numbersRect, true);

                previousValue += change;

                blitBufferToBuffer(numbers + 9 * hundreds, 9, 17, 360, hundredsDest, gInterfaceBarWidth);
                blitBufferToBuffer(numbers + 9 * tens, 9, 17, 360, tensDest, gInterfaceBarWidth);
                blitBufferToBuffer(numbers + 9 * ones, 9, 17, 360, onesDest, gInterfaceBarWidth);

                blitBufferToBuffer(previousValue >= 0 ? plusSrc : minusSrc, 6, 17, 360, signDest, gInterfaceBarWidth);
                _mouse_info();
                gameMouseRefresh();
                windowRefreshRect(gInterfaceBarWindow, &numbersRect);
                scheduler.presentNow();
                inputBlockForTocks(delay);
            }
        }
    }
}

// NOTE: Inlined.
//
// 0x461128 intface_fatal_error
static int intface_fatal_error(int rc)
{
    interfaceFree();

    return rc;
}

// 0x461134 construct_box_bar_win
static int indicatorBarInit()
{
    if (gIndicatorBarWindow != -1) {
        return 0;
    }

    MessageList messageList;
    MessageListItem messageListItem;
    int rc = 0;
    if (!messageListInit(&messageList)) {
        rc = -1;
    }

    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "%s%s", gGameMsgPath, "intrface.msg");

    if (rc != -1) {
        if (!messageListLoad(&messageList, path)) {
            rc = -1;
        }
    }

    if (rc == -1) {
        debugPrint("\nINTRFACE: Error indicator box messages! **\n");
        return -1;
    }

    FrmImage indicatorBoxFrmImage;
    if (!indicatorBoxFrmImage.lock(InterfaceFrameId::WarningBox)) {
        debugPrint("\nINTRFACE: Error initializing indicator box graphics! **\n");
        messageListFree(&messageList);
        return -1;
    }

    memcpy(indicatorBoxBackgroundData, indicatorBoxFrmImage.getData(), sizeof(indicatorBoxBackgroundData));

    for (int index = 0; index < INDICATOR_COUNT; index++) {
        IndicatorDescription* indicatorDescription = &(gIndicatorDescriptions[index]);

        indicatorDescription->data = (unsigned char*)internal_malloc(INDICATOR_BOX_WIDTH * INDICATOR_BOX_HEIGHT);
        if (indicatorDescription->data == nullptr) {
            debugPrint("\nINTRFACE: Error initializing indicator box graphics! **");

            while (--index >= 0) {
                internal_free(gIndicatorDescriptions[index].data);
                gIndicatorDescriptions[index].data = nullptr;
            }

            messageListFree(&messageList);

            return -1;
        }
    }

    for (int index = 0; index < INDICATOR_COUNT; index++) {
        IndicatorDescription* indicator = &(gIndicatorDescriptions[index]);

        char text[1024];
        stringCopy(text, getmsg(&messageList, &messageListItem, indicator->title));

        Color color = indicator->isBad ? COLOR_RED : COLOR_GREEN;
        indicatorBarRenderBox(indicator->data, text, color);
    }

    initialCustomIndicatorCount = kCustomIndicatorDefaultCount;
    availableCustomIndicatorCount = initialCustomIndicatorCount;

    for (int tag = kCustomIndicatorMinTag; tag <= indicatorBarMaxCustomTag(); tag++) {
        char defaultText[kCustomIndicatorTextBufferSize] = {};
        int messageId = 100 + tag;
        messageListItem.num = messageId;
        if (messageListGetItem(&messageList, &messageListItem)) {
            strncpy(defaultText, messageListItem.text, kCustomIndicatorTextLength);
            defaultText[kCustomIndicatorTextLength] = '\0';
        }

        int configColor = 0;

        if (!indicatorBarInitCustomTag(tag, defaultText, configColor)) {
            debugPrint("\nINTRFACE: Error initializing custom indicator box graphics! **");
            messageListFree(&messageList);
            return -1;
        }
    }

    gIndicatorBarIsVisible = true;
    indicatorBarRefresh();

    messageListFree(&messageList);

    return 0;
}

// 0x461454 deconstruct_box_bar_win
static void interfaceBarFree()
{
    if (gIndicatorBarWindow != -1) {
        windowDestroy(gIndicatorBarWindow);
        gIndicatorBarWindow = -1;
    }

    for (int index = 0; index < INDICATOR_COUNT; index++) {
        IndicatorDescription* indicatorBoxDescription = &(gIndicatorDescriptions[index]);
        if (indicatorBoxDescription->data != nullptr) {
            internal_free(indicatorBoxDescription->data);
            indicatorBoxDescription->data = nullptr;
        }
    }

    for (int index = 0; index < kCustomIndicatorMaxCount; index++) {
        CustomIndicatorDescription* indicatorBoxDescription = &(customIndicatorDescriptions[index]);
        if (indicatorBoxDescription->data != nullptr) {
            internal_free(indicatorBoxDescription->data);
            indicatorBoxDescription->data = nullptr;
        }
    }
}

// NOTE: This function is not referenced in the original code.
//
// 0x4614A0 reset_box_bar_win
static void indicatorBarReset()
{
    if (gIndicatorBarWindow != -1) {
        windowDestroy(gIndicatorBarWindow);
        gIndicatorBarWindow = -1;
    }

    gIndicatorBarIsVisible = true;
    indicatorBarResetCustomTags();
}

// Updates indicator bar.
//
// 0x4614CC refresh_box_bar_win
int indicatorBarRefresh()
{
    if (gInterfaceBarWindow != -1 && gIndicatorBarIsVisible && !gInterfaceBarHidden) {
        for (int index = 0; index < INDICATOR_SLOTS_COUNT; index++) {
            gIndicatorSlots[index] = -1;
        }

        int count = 0;

        if (dudeHasState(DUDE_STATE_SNEAKING)) {
            if (indicatorBarAdd(INDICATOR_SNEAK)) {
                ++count;
            }
        }

        if (dudeHasState(DUDE_STATE_LEVEL_UP_AVAILABLE)) {
            if (indicatorBarAdd(INDICATOR_LEVEL)) {
                ++count;
            }
        }

        if (dudeHasState(DUDE_STATE_ADDICTED)) {
            if (indicatorBarAdd(INDICATOR_ADDICT)) {
                ++count;
            }
        }

        if (dudeHasState(DUDE_STATE_POISONED)) {
            if (indicatorBarAdd(INDICATOR_POISONED)) {
                ++count;
            }
        }

        if (dudeHasState(DUDE_STATE_RADIATED)) {
            if (indicatorBarAdd(INDICATOR_RADIATED)) {
                ++count;
            }
        }

        for (int tag = kCustomIndicatorMinTag; tag <= indicatorBarMaxCustomTag(); tag++) {
            CustomIndicatorDescription* indicator = indicatorBarGetCustomTag(tag);
            if (indicator != nullptr && indicator->isActive) {
                if (indicatorBarAdd(tag)) {
                    ++count;
                }
            }
        }

        if (count > 1) {
            qsort(gIndicatorSlots, count, sizeof(*gIndicatorSlots), indicatorBoxCompareByPosition);
        }

        if (gIndicatorBarWindow != -1) {
            windowDestroy(gIndicatorBarWindow);
            gIndicatorBarWindow = -1;
        }

        if (count != 0) {
            Rect interfaceBarWindowRect;
            windowGetRect(gInterfaceBarWindow, &interfaceBarWindowRect);

            gIndicatorBarWindow = windowCreate(interfaceBarWindowRect.left,
                screenGetHeight() - INTERFACE_BAR_HEIGHT - INDICATOR_BOX_HEIGHT,
                (INDICATOR_BOX_WIDTH - INDICATOR_BOX_CONNECTOR_WIDTH) * count,
                INDICATOR_BOX_HEIGHT,
                COLOR_BLACK,
                WINDOW_NONE);
            indicatorBarRender(count);
            windowRefresh(gIndicatorBarWindow);
        }

        return count;
    }

    if (gIndicatorBarWindow != -1) {
        windowDestroy(gIndicatorBarWindow);
        gIndicatorBarWindow = -1;
    }

    return 0;
}

// 0x461624 bbox_comp
static int indicatorBoxCompareByPosition(const void* a, const void* b)
{
    int indicatorBox1 = *(int*)a;
    int indicatorBox2 = *(int*)b;

    if (indicatorBox1 == indicatorBox2) {
        return 0;
    } else if (indicatorBox1 < indicatorBox2) {
        return -1;
    } else {
        return 1;
    }
}

// Renders indicator boxes into the indicator bar window.
//
// 0x461648 draw_bboxes
static void indicatorBarRender(int count)
{
    if (gIndicatorBarWindow == -1) {
        return;
    }

    if (count == 0) {
        return;
    }

    int windowWidth = windowGetWidth(gIndicatorBarWindow);
    unsigned char* windowBuffer = windowGetBuffer(gIndicatorBarWindow);

    // The initial number of connections is 2 - one is first box to the screen
    // boundary, the other is female socket (initially empty). Every displayed
    // box adds one more connection (it is "plugged" into previous box and
    // exposes it's own empty female socket).
    int connections = 2;

    // The width of displayed indicator boxes as if there were no connections.
    int unconnectedIndicatorsWidth = 0;

    // The X offset to display next box.
    int x = 0;

    // The first box is connected to the screen boundary, so we have to clamp
    // male connectors on the left.
    int connectorWidthCompensation = INDICATOR_BOX_CONNECTOR_WIDTH;

    for (int index = 0; index < count; index++) {
        int indicator = gIndicatorSlots[index];
        unsigned char* indicatorData = nullptr;
        if (indicator < INDICATOR_COUNT) {
            indicatorData = gIndicatorDescriptions[indicator].data;
        } else {
            CustomIndicatorDescription* customIndicator = indicatorBarGetCustomTag(indicator);
            if (customIndicator != nullptr) {
                indicatorData = customIndicator->data;
            }
        }

        if (indicatorData == nullptr) {
            continue;
        }

        blitBufferToBufferTrans(indicatorData + connectorWidthCompensation,
            INDICATOR_BOX_WIDTH - connectorWidthCompensation,
            INDICATOR_BOX_HEIGHT,
            INDICATOR_BOX_WIDTH,
            windowBuffer + x, windowWidth);

        connectorWidthCompensation = 0;

        unconnectedIndicatorsWidth += INDICATOR_BOX_WIDTH;
        x = unconnectedIndicatorsWidth - INDICATOR_BOX_CONNECTOR_WIDTH * connections;
        connections++;
    }
}

// Adds indicator to the indicator bar.
//
// Returns `true` if indicator was added, or `false` if there is no available
// space in the indicator bar.
//
// 0x4616F0 add_bar_box
static bool indicatorBarAdd(int indicator)
{
    int visibleSlotCount = indicatorBarGetVisibleSlotCount();
    for (int index = 0; index < visibleSlotCount; index++) {
        if (gIndicatorSlots[index] == -1) {
            gIndicatorSlots[index] = indicator;
            return true;
        }
    }

    debugPrint("\nINTRFACE: no free bar box slots!\n");

    return false;
}

static int indicatorBarGetVisibleSlotCount()
{
    int visibleSlotCount = screenGetWidth() / (INDICATOR_BOX_WIDTH - INDICATOR_BOX_CONNECTOR_WIDTH);
    return std::clamp(visibleSlotCount, 5, INDICATOR_SLOTS_COUNT);
}

static Color indicatorBarTextColor(int color)
{
    switch (color) {
    case 1:
        return COLOR_RED;
    case 2:
        return COLOR_WHITE;
    case 3:
        return COLOR_AMBER;
    case 4:
        return COLOR_DARK_RED;
    case 5:
        return COLOR_BLUE;
    case 6:
        return COLOR_MAGENTA;
    case 7:
        return COLOR_LIGHT_PINK_2;
    default:
        return COLOR_GREEN;
    }
}

static void indicatorBarRenderBox(unsigned char* data, const char* text, Color color)
{
    int oldFont = fontGetCurrent();
    fontSetCurrent(101);

    memcpy(data, indicatorBoxBackgroundData, sizeof(indicatorBoxBackgroundData));

    // NOTE: For unknown reason it uses 24 as a height of the box to center
    // the title. One explanation is that these boxes were redesigned, but
    // this value was not changed. On the other hand 24 is
    // [INDICATOR_BOX_HEIGHT] + [INDICATOR_BOX_CONNECTOR_WIDTH]. Maybe just
    // a coincidence. I guess we'll never find out.
    int y = (24 - fontGetLineHeight()) / 2;
    int x = std::max(0, (INDICATOR_BOX_WIDTH - fontGetStringWidth(text)) / 2);
    int maxDrawWidth = INDICATOR_BOX_WIDTH - x;
    if (maxDrawWidth > 0) {
        fontDrawText(data + INDICATOR_BOX_WIDTH * y + x, text, maxDrawWidth, INDICATOR_BOX_WIDTH, color);
    }

    fontSetCurrent(oldFont);
}

static int indicatorBarMaxCustomTag()
{
    return kCustomIndicatorMinTag + availableCustomIndicatorCount - 1;
}

static CustomIndicatorDescription* indicatorBarGetCustomTag(int tag)
{
    if (tag < kCustomIndicatorMinTag || tag > indicatorBarMaxCustomTag()) {
        return nullptr;
    }

    return &(customIndicatorDescriptions[tag - kCustomIndicatorMinTag]);
}

static bool indicatorBarInitCustomTag(int tag, const char* defaultText, int configColor)
{
    assert(tag >= kCustomIndicatorMinTag);
    assert(tag <= kCustomIndicatorMaxTag);

    CustomIndicatorDescription* indicator = &(customIndicatorDescriptions[tag - kCustomIndicatorMinTag]);
    if (indicator->data == nullptr) {
        indicator->data = (unsigned char*)internal_malloc(INDICATOR_BOX_WIDTH * INDICATOR_BOX_HEIGHT);
        if (indicator->data == nullptr) {
            return false;
        }
    }

    indicator->isActive = false;
    indicator->configColor = configColor;
    indicator->textColor = configColor;
    strncpy(indicator->defaultText, defaultText, kCustomIndicatorTextLength);
    indicator->defaultText[kCustomIndicatorTextLength] = '\0';
    strncpy(indicator->text, indicator->defaultText, kCustomIndicatorTextLength);
    indicator->text[kCustomIndicatorTextLength] = '\0';
    indicatorBarRenderBox(indicator->data, indicator->text, indicatorBarTextColor(indicator->textColor));

    return true;
}

static void indicatorBarRefreshCustomTag(int tag)
{
    CustomIndicatorDescription* indicator = indicatorBarGetCustomTag(tag);
    if (indicator == nullptr || indicator->data == nullptr) {
        return;
    }

    indicatorBarRenderBox(indicator->data, indicator->text, indicatorBarTextColor(indicator->textColor));
}

static void indicatorBarResetCustomTags()
{
    for (int tag = kCustomIndicatorMinTag; tag <= indicatorBarMaxCustomTag(); tag++) {
        CustomIndicatorDescription* indicator = &(customIndicatorDescriptions[tag - kCustomIndicatorMinTag]);
        indicator->isActive = false;
        indicator->textColor = indicator->configColor;
        strncpy(indicator->text, indicator->defaultText, kCustomIndicatorTextLength);
        indicator->text[kCustomIndicatorTextLength] = '\0';
        indicatorBarRefreshCustomTag(tag);
    }

    availableCustomIndicatorCount = initialCustomIndicatorCount;
}

int interfaceTagAdd()
{
    if (indicatorBarMaxCustomTag() >= kCustomIndicatorMaxTag) {
        return -1;
    }

    int tag = kCustomIndicatorMinTag + availableCustomIndicatorCount;
    if (!indicatorBarInitCustomTag(tag, "", 0)) {
        return -1;
    }

    availableCustomIndicatorCount++;
    return tag;
}

int interfaceTagGetMax()
{
    return indicatorBarMaxCustomTag();
}

bool interfaceTagShow(int tag)
{
    CustomIndicatorDescription* indicator = indicatorBarGetCustomTag(tag);
    if (indicator == nullptr || indicator->isActive) {
        return false;
    }

    indicator->isActive = true;
    indicatorBarRefresh();
    return true;
}

bool interfaceTagHide(int tag)
{
    CustomIndicatorDescription* indicator = indicatorBarGetCustomTag(tag);
    if (indicator == nullptr || !indicator->isActive) {
        return false;
    }

    indicator->isActive = false;
    indicatorBarRefresh();
    return true;
}

bool interfaceTagIsActive(int tag)
{
    CustomIndicatorDescription* indicator = indicatorBarGetCustomTag(tag);
    return indicator != nullptr && indicator->isActive;
}

void interfaceTagSetText(int tag, const char* text, int color)
{
    CustomIndicatorDescription* indicator = indicatorBarGetCustomTag(tag);
    if (indicator == nullptr) {
        return;
    }

    indicator->textColor = color;
    strncpy(indicator->text, text, kCustomIndicatorTextLength);
    indicator->text[kCustomIndicatorTextLength] = '\0';
    indicatorBarRefreshCustomTag(tag);

    if (indicator->isActive) {
        indicatorBarRefresh();
    }
}

// 0x461740 enable_box_bar_win
bool indicatorBarShow()
{
    bool oldIsVisible = gIndicatorBarIsVisible;
    gIndicatorBarIsVisible = true;

    indicatorBarRefresh();

    return oldIsVisible;
}

// 0x461760 disable_box_bar_win
bool indicatorBarHide()
{
    bool oldIsVisible = gIndicatorBarIsVisible;
    gIndicatorBarIsVisible = false;

    indicatorBarRefresh();

    return oldIsVisible;
}

static void customInterfaceBarInit()
{
    gInterfaceBarWidth = settings.ui.iface_bar_width;
    gInterfaceBarContentOffset = gInterfaceBarWidth - 640;
    if (gInterfaceBarContentOffset > 0) {
        if (screenGetWidth() > 640 && gInterfaceBarWidth <= screenGetWidth()) {
            char path[COMPAT_MAX_PATH];
            snprintf(path, sizeof(path), "art\\intrface\\HR_IFACE_%d.FRM", gInterfaceBarWidth);

            gCustomInterfaceBarBackground.lock(path);
        } else {
            debugPrint("\nINTRFACE: Custom interface bar width (%d) is greater than screen width (%d). Using default interface bar.\n", gInterfaceBarWidth, screenGetWidth());
        }
    }

    if (gCustomInterfaceBarBackground.isLocked()) {
        gInterfaceBarIsCustom = true;
    } else {
        gInterfaceBarContentOffset = 0;
        gInterfaceBarWidth = 640;
        gInterfaceBarIsCustom = false;
    }
}

static void customInterfaceBarExit()
{
    gCustomInterfaceBarBackground.unlock();
}

// Inits AP bar offsets based on custom AP bar setting and blits the correct AP graphic into the window buffer. Must be called after main panel FRM art is blitted.
static void extendedApBarInitToWindow()
{
    constexpr int apBarXOffsetOriginal = 316;
    constexpr int apBarWidthOriginal = 90;
    constexpr int apBarMaxAPOriginal = 10;

    static_assert(apBarWidthOriginal <= kApBarMaxWidth);
    static_assert(apBarMaxAPOriginal <= kApBarMaxBulbs);

    if (settings.ui.extend_ap_bar) {
        apBarMaxAP = kApBarMaxBulbs;
        apBarWidth = kApBarMaxWidth;
        // Shift X offset left according to the extra AP bar width.
        apBarXOffset = apBarXOffsetOriginal - (kApBarMaxWidth - apBarWidthOriginal) / 2;
    } else {
        apBarMaxAP = apBarMaxAPOriginal;
        apBarWidth = apBarWidthOriginal;
        apBarXOffset = apBarXOffsetOriginal;
    }
    apBarRect = { gInterfaceBarContentOffset + apBarXOffset, kApBarYOffset, gInterfaceBarContentOffset + apBarXOffset + apBarWidth - 1, kApBarYOffset + kApBarBulbSize - 1 };

    Buffer2D ifaceBarBuf = interfaceWindowBuf2D();

    // Blit extended AP bar art into static window buffer, overwriting pixels from the interface bar FRM.
    if (settings.ui.extend_ap_bar) {
        if (ArtPtr apBarArt { artLoad("art\\intrface\\iface_apbar_e.frm") }) {
            if (auto apBarFrmBuf = artGetFrameBuffer(apBarArt.get(), 0, ROTATION_NE)) {
                int apBarBgXOffset = apBarXOffset - 23;
                constexpr int apBarBgYOffset = kApBarYOffset - 4;

                blitBuffer2D(apBarFrmBuf, ifaceBarBuf, gInterfaceBarContentOffset + apBarBgXOffset, apBarBgYOffset);
            }
        }
    }

    // Blit the thin bar of pixels covering the bulbs (that change color) into static apBarBackgroundData buffer.
    Buffer2D abBarBgBuf = apBarBackgroundBuf2D();
    blitBuffer2D(ifaceBarBuf, gInterfaceBarContentOffset + apBarXOffset, kApBarYOffset, abBarBgBuf.width, abBarBgBuf.height, abBarBgBuf);
}

unsigned char* customInterfaceBarGetBackgroundImageData()
{
    if (!gInterfaceBarIsCustom) {
        return nullptr;
    }

    return gCustomInterfaceBarBackground.getData();
}

static void sidePanelsInit()
{
    if (settings.ui.iface_bar_mode) {
        return;
    }

    int sideArtId = settings.ui.iface_bar_side_art;
    if (sideArtId <= 0) {
        return;
    }

    if (gInterfaceBarWidth >= screenGetWidth()) {
        return;
    }

    Rect windowRect;
    windowGetRect(gInterfaceBarWindow, &windowRect);

    gInterfaceSidePanelsLeadingWindow = windowCreate(0, windowRect.top, windowRect.left, windowRect.bottom - windowRect.top + 1, COLOR_FIRST, WINDOW_HIDDEN | WINDOW_DONT_MOVE_TOP);
    gInterfaceSidePanelsTrailingWindow = windowCreate(windowRect.right + 1, windowRect.top, screenGetWidth() - windowRect.right - 1, windowRect.bottom - windowRect.top + 1, COLOR_FIRST, WINDOW_HIDDEN | WINDOW_DONT_MOVE_TOP);

    char path[COMPAT_MAX_PATH];
    snprintf(path, sizeof(path), "art\\intrface\\HR_IFACELFT%d.frm", sideArtId);
    sidePanelsDraw(path, gInterfaceSidePanelsLeadingWindow, true);

    snprintf(path, sizeof(path), "art\\intrface\\HR_IFACERHT%d.frm", sideArtId);
    sidePanelsDraw(path, gInterfaceSidePanelsTrailingWindow, false);
}

static void sidePanelsExit()
{
    if (gInterfaceSidePanelsTrailingWindow != -1) {
        windowDestroy(gInterfaceSidePanelsTrailingWindow);
        gInterfaceSidePanelsTrailingWindow = -1;
    }

    if (gInterfaceSidePanelsLeadingWindow != -1) {
        windowDestroy(gInterfaceSidePanelsLeadingWindow);
        gInterfaceSidePanelsLeadingWindow = -1;
    }
}

static void sidePanelsHide()
{
    if (gInterfaceSidePanelsLeadingWindow != -1) {
        windowHide(gInterfaceSidePanelsLeadingWindow);
    }

    if (gInterfaceSidePanelsTrailingWindow != -1) {
        windowHide(gInterfaceSidePanelsTrailingWindow);
    }
}

static void sidePanelsShow()
{
    if (gInterfaceSidePanelsLeadingWindow != -1) {
        windowShow(gInterfaceSidePanelsLeadingWindow);
    }

    if (gInterfaceSidePanelsTrailingWindow != -1) {
        windowShow(gInterfaceSidePanelsTrailingWindow);
    }
}

static void sidePanelsDraw(const char* path, int win, bool isLeading)
{
    Art* image = artLoad(path);
    if (image == nullptr) {
        return;
    }

    unsigned char* imageData = artGetFrameData(image);

    int imageWidth = artGetWidth(image);
    int imageHeight = artGetHeight(image);

    int windowWidth = windowGetWidth(win);
    int windowHeight = windowGetHeight(win);

    int width = std::min(imageWidth, windowWidth);

    if (!settings.ui.iface_bar_sides_ori && isLeading) {
        imageData += imageWidth - width;
    }

    if (settings.ui.iface_bar_sides_ori && !isLeading) {
        imageData += imageWidth - width;
    }

    blitBufferToBufferStretch(imageData,
        width,
        imageHeight,
        imageWidth,
        windowGetBuffer(win),
        windowWidth,
        windowHeight,
        windowWidth);

    internal_free(image);
}

// NOTE: Follows Sfall implementation of `GetCurrentAttackMode`. It slightly
// differs from `interfaceGetCurrentHitMode` (can return one of `reload` hit
// modes, the default is `punch`).
//
// 0x45EF6C intface_get_attack
bool interface_get_current_attack_mode(HitMode* hitMode)
{
    if (gInterfaceBarWindow == -1) {
        return false;
    }

    switch (gInterfaceItemStates[gInterfaceCurrentHand].action) {
    case INTERFACE_ITEM_ACTION_PRIMARY_AIMING:
    case INTERFACE_ITEM_ACTION_PRIMARY:
        *hitMode = gInterfaceItemStates[gInterfaceCurrentHand].primaryHitMode;
        break;
    case INTERFACE_ITEM_ACTION_SECONDARY_AIMING:
    case INTERFACE_ITEM_ACTION_SECONDARY:
        *hitMode = gInterfaceItemStates[gInterfaceCurrentHand].secondaryHitMode;
        break;
    case INTERFACE_ITEM_ACTION_RELOAD:
        *hitMode = gInterfaceCurrentHand == HAND_LEFT
            ? HIT_MODE_LEFT_WEAPON_RELOAD
            : HIT_MODE_RIGHT_WEAPON_RELOAD;
        break;
    default:
        *hitMode = HIT_MODE_PUNCH;
        break;
    }

    return true;
}

} // namespace fallout
