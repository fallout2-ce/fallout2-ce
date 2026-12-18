#include "controller.h"
#include "../../dinput.h"
#include "../../game.h"
#include "../../game_mouse.h"
#include "../../input.h"
#include "../../interface.h"
#include "../../kb.h"
#include "../../map.h"
#include "../../svga.h"
#include "controller_actions.h"
#include "controller_state.h"
#include <atomic>
#include <jni.h>

namespace fallout {

static ControllerState controller;
static std::atomic<bool> connected { false };
static std::atomic<ButtonStyle> detectedStyle { ButtonStyle::Xbox };
static std::atomic<int> deadzone { 16 };
// Configured before SDL starts, then accessed on the game thread.
static ControllerSettings options { false, true, 16, true };

ButtonStyle resolveButtonStyle(ButtonStyle style)
{
    return style == ButtonStyle::Auto ? detectedStyle.load() : style;
}

ControllerSettings controllerSettings()
{
    return options;
}

extern "C" JNIEXPORT void JNICALL
Java_com_alexbatalov_fallout2ce_Gamepad_configure(JNIEnv*, jclass, jboolean swap, jboolean symbols, jint dead, jboolean combatShortcuts, jint style, jboolean actionWheel, jboolean cycleTargets)
{
    options = { swap != 0, symbols != 0, std::clamp(dead, 5, 40), combatShortcuts != 0,
        static_cast<ButtonStyle>(std::clamp(style, 0, 3)), actionWheel != 0, cycleTargets != 0 };
    deadzone.store(options.deadzone);
}

extern "C" JNIEXPORT void JNICALL
Java_com_alexbatalov_fallout2ce_Gamepad_setConnected(JNIEnv*, jclass, jboolean present, jint style)
{
    detectedStyle.store(static_cast<ButtonStyle>(std::clamp(style, 1, 3)));
    connected.store(present);
}

extern "C" JNIEXPORT void JNICALL
Java_com_alexbatalov_fallout2ce_Gamepad_clearInput(JNIEnv*, jclass)
{
    controller.reset();
}

extern "C" JNIEXPORT void JNICALL
Java_com_alexbatalov_fallout2ce_Gamepad_publish(JNIEnv*, jclass, jfloat x, jfloat y,
    jfloat lx, jfloat ly, jint buttons, jint wheel, jboolean precise)
{
    controller.update(x, y, lx, ly, buttons, wheel, precise, deadzone.load());
}

bool saveControllerSettings(ControllerSettings next)
{
    auto* env = static_cast<JNIEnv*>(SDL_AndroidGetJNIEnv());
    auto activity = static_cast<jobject>(SDL_AndroidGetActivity());
    if (!env || !activity) return false;
    auto cls = env->GetObjectClass(activity);
    auto method = env->GetMethodID(cls, "saveControllerSettings", "(ZZIZIZZ)V");
    if (method) env->CallVoidMethod(activity, method, next.swapped, next.symbols, next.deadzone, next.combatShortcuts, static_cast<jint>(next.style), next.actionWheel, next.cycleTargets);
    env->DeleteLocalRef(cls);
    env->DeleteLocalRef(activity);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        return false;
    }
    options = next;
    deadzone.store(next.deadzone);
    return true;
}

bool controllerHintsEnabled()
{
    return connected.load() && options.symbols;
}

// Movement mode enables direct touch even during a player turn. The input
// context and game mode determine which controller shortcuts are available.
static bool gameplayControlsEnabled()
{
    return gInterfaceBarWindow != -1 && interfaceBarEnabled();
}

static bool attackSelected()
{
    HitMode mode;
    bool aiming;
    return interfaceGetCurrentHitMode(&mode, &aiming) == 0;
}

int controllerButtonKey(int button, bool playerTurn)
{
    if (!playerTurn || !options.combatShortcuts || !gameplayControlsEnabled()) {
        return button == kControllerBack ? KEY_ESCAPE : KEY_RETURN;
    }
    if (button == kControllerBack) return KEY_SPACE;
    // Do not spend AP reloading or using an item when selecting the crosshair.
    return attackSelected() ? -20 : -1;
}

// Update from the actual gameplay loop, even when mouse polling is suspended.
void updateControllerGameplay(bool playerTurn)
{
    const bool enabled = gameplayControlsEnabled();
    const bool turn = playerTurn && options.combatShortcuts && enabled;
    syncControllerHud(controllerHintsEnabled(), turn, turn && attackSelected());
    if (!enabled) return;
    auto pan = controller.readPan(SDL_GetTicks());
    // mapScroll rate-limits each call, so submit both axes together.
    if (pan.x || pan.y) mapScroll(pan.x, pan.y);
}

void readController(int& x, int& y, MouseButtonEvent& buttons, int& wheel)
{
    const auto now = SDL_GetTicks();
    auto pad = controller.read(now, screenGetWidth());
    const auto modal = GameMode::getCurrentGameMode() & ~(GameMode::kCombat | GameMode::kPlayerTurn);
    const bool inGame = modal == GameMode::kNone && gameplayControlsEnabled();
#ifdef FALLOUT_R1_RADIAL
    updateControllerRadial(inGame && pad.waitingForChord, now);
#endif
    if (pad.buttons & (options.swapped ? kSecondary : kPrimary)) buttons |= MouseButtonEvent::LeftButtonDown;
    if (pad.buttons & (options.swapped ? kPrimary : kSecondary)) buttons |= MouseButtonEvent::RightButtonDown;
    if (controllerWheelInput(pad, options.swapped)) return;
    if (pad.dx || pad.dy) {
        if (!mouseDeviceUsesRelativeMode()) {
            mouseGetPosition(&x, &y);
            mouseDeviceSetLogicalPosition(x + pad.dx, y + pad.dy);
        }
        x += pad.dx;
        y += pad.dy;
    }
    if (pad.buttons & kBack)
        enqueueInputEvent(kControllerBack);
    else if ((pad.buttons & kConfirm) || (!inGame && (pad.buttons & kPipBoy)))
        enqueueInputEvent(kControllerConfirm);
    if (pad.buttons & kGuide) enqueueInputEvent(kControllerGuide);
    if (pad.buttons & kSettings) enqueueInputEvent(kControllerSettings);
    if (pad.wheel && GameMode::isInGameMode(GameMode::kHelp)) {
        enqueueInputEvent(pad.wheel > 0 ? KEY_ARROW_UP : KEY_ARROW_DOWN);
    } else if (pad.wheel && options.cycleTargets && inGame && GameMode::isInGameMode(GameMode::kPlayerTurn)
        && gameMouseGetMode() == GAME_MOUSE_MODE_CROSSHAIR) {
        enqueueInputEvent(pad.wheel > 0 ? kControllerPreviousTarget : kControllerNextTarget);
    } else {
        wheel += pad.wheel;
    }
    if (!inGame) {
        if ((pad.buttons & kInventory) && GameMode::isInGameMode(GameMode::kLoot))
            enqueueInputEvent(kControllerTakeAll);
        return;
    }

    if (pad.buttons & kMap) enqueueInputEvent(KEY_TAB);
    if (pad.buttons & kPipBoy) enqueueInputEvent(KEY_LOWERCASE_P);
    if (pad.buttons & kCharacter) enqueueInputEvent(KEY_LOWERCASE_C);
    if (pad.buttons & kInventory) enqueueInputEvent(KEY_LOWERCASE_I);
    if (pad.buttons & kSkilldex) enqueueInputEvent(KEY_LOWERCASE_S);
    if (pad.buttons & kSwapHands) enqueueInputEvent(KEY_LOWERCASE_B);
    if (pad.buttons & kCycleAttack) enqueueInputEvent(KEY_LOWERCASE_N);
}
} // namespace fallout
