#include "controller.h"
#include "../../dinput.h"
#include "../../game.h"
#include "../../input.h"
#include "../../interface.h"
#include "../../kb.h"
#include "../../svga.h"
#include "../../touch.h"
#include "controller_state.h"
#include <atomic>
#include <jni.h>

namespace fallout {
// Keep these flags in sync with Gamepad.java.
// Triggers stay down until released. Shortcuts fire once per press.
enum ControllerButton : unsigned {
    kPrimary = 1,
    kSecondary = 2,
    kCharacter = 4,
    kInventory = 8,
    kSkilldex = 16,
    kCycleAttack = 32,
    kGuide = 64,
    kSettings = 128
};
static ControllerState controller;
static std::atomic<bool> connected { false };
static std::atomic<int> deadzone { 16 };
// Configured before SDL starts, then accessed on the game thread.
static ControllerSettings options { false, true, 16 };

ControllerSettings controllerSettings()
{
    return options;
}

extern "C" JNIEXPORT void JNICALL
Java_com_alexbatalov_fallout2ce_Gamepad_configure(JNIEnv*, jclass, jboolean swap, jboolean symbols, jint dead)
{
    options = { swap != 0, symbols != 0, std::clamp(dead, 5, 40) };
    deadzone.store(options.deadzone);
}

extern "C" JNIEXPORT void JNICALL
Java_com_alexbatalov_fallout2ce_Gamepad_setConnected(JNIEnv*, jclass, jboolean present)
{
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
    auto method = env->GetMethodID(cls, "saveControllerSettings", "(ZZI)V");
    if (method) env->CallVoidMethod(activity, method, next.swapped, next.symbols, next.deadzone);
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

void readController(int& x, int& y, MouseButtonEvent& buttons, int& wheel)
{
    syncControllerHud(connected.load() && options.symbols);
    auto pad = controller.read(SDL_GetTicks(), screenGetWidth());
    if (pad.buttons & (options.swapped ? kSecondary : kPrimary)) buttons |= MouseButtonEvent::LeftButtonDown;
    if (pad.buttons & (options.swapped ? kPrimary : kSecondary)) buttons |= MouseButtonEvent::RightButtonDown;
    if (pad.dx || pad.dy) {
        if (!mouseDeviceUsesRelativeMode()) {
            mouseGetPosition(&x, &y);
            mouseDeviceSetLogicalPosition(x + pad.dx, y + pad.dy);
        }
        x += pad.dx;
        y += pad.dy;
    }
    if (pad.buttons & kGuide) enqueueInputEvent(kControllerGuide);
    if (pad.buttons & kSettings) enqueueInputEvent(kControllerSettings);
    if (pad.wheel && GameMode::isInGameMode(GameMode::kHelp)) {
        enqueueInputEvent(pad.wheel > 0 ? KEY_ARROW_UP : KEY_ARROW_DOWN);
    } else {
        wheel += pad.wheel;
    }
    const auto modal = GameMode::getCurrentGameMode() & ~(GameMode::kCombat | GameMode::kPlayerTurn);
    if (modal != GameMode::kNone || gInterfaceBarWindow == -1 || !interfaceBarEnabled() || touch_get_touchscreen_mode()) return;

    if (pad.buttons & kCharacter) enqueueInputEvent(KEY_LOWERCASE_C);
    if (pad.buttons & kInventory) enqueueInputEvent(KEY_LOWERCASE_I);
    if (pad.buttons & kSkilldex) enqueueInputEvent(KEY_LOWERCASE_S);
    if (pad.buttons & kCycleAttack) enqueueInputEvent(KEY_LOWERCASE_N);

    if (pad.panX) enqueueInputEvent(pad.panX < 0 ? KEY_ARROW_LEFT : KEY_ARROW_RIGHT);
    if (pad.panY) enqueueInputEvent(pad.panY < 0 ? KEY_ARROW_UP : KEY_ARROW_DOWN);
}
} // namespace fallout
