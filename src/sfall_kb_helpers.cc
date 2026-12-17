#include "sfall_kb_helpers.h"

#include <SDL.h>

#include "game.h"
#include "sfall_script_hooks.h"
#include "svga.h"

#include <deque>
#include <unordered_map>

namespace fallout {

constexpr size_t DIK_MAP_COUNT = 256;

// Maps DirectInput DIK constants to SDL scancodes.
static constexpr SDL_Scancode kDiks[DIK_MAP_COUNT] = {
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_ESCAPE, // DIK_ESCAPE
    SDL_SCANCODE_1, // DIK_1
    SDL_SCANCODE_2, // DIK_2
    SDL_SCANCODE_3, // DIK_3
    SDL_SCANCODE_4, // DIK_4
    SDL_SCANCODE_5, // DIK_5
    SDL_SCANCODE_6, // DIK_6
    SDL_SCANCODE_7, // DIK_7
    SDL_SCANCODE_8, // DIK_8
    SDL_SCANCODE_9, // DIK_9
    SDL_SCANCODE_0, // DIK_0
    SDL_SCANCODE_MINUS, // DIK_MINUS
    SDL_SCANCODE_EQUALS, // DIK_EQUALS
    SDL_SCANCODE_BACKSPACE, // DIK_BACK
    SDL_SCANCODE_TAB, // DIK_TAB
    SDL_SCANCODE_Q, // DIK_Q
    SDL_SCANCODE_W, // DIK_W
    SDL_SCANCODE_E, // DIK_E
    SDL_SCANCODE_R, // DIK_R
    SDL_SCANCODE_T, // DIK_T
    SDL_SCANCODE_Y, // DIK_Y
    SDL_SCANCODE_U, // DIK_U
    SDL_SCANCODE_I, // DIK_I
    SDL_SCANCODE_O, // DIK_O
    SDL_SCANCODE_P, // DIK_P
    SDL_SCANCODE_LEFTBRACKET, // DIK_LBRACKET
    SDL_SCANCODE_RIGHTBRACKET, // DIK_RBRACKET
    SDL_SCANCODE_RETURN, // DIK_RETURN
    SDL_SCANCODE_LCTRL, // DIK_LCONTROL
    SDL_SCANCODE_A, // DIK_A
    SDL_SCANCODE_S, // DIK_S
    SDL_SCANCODE_D, // DIK_D
    SDL_SCANCODE_F, // DIK_F
    SDL_SCANCODE_G, // DIK_G
    SDL_SCANCODE_H, // DIK_H
    SDL_SCANCODE_J, // DIK_J
    SDL_SCANCODE_K, // DIK_K
    SDL_SCANCODE_L, // DIK_L
    SDL_SCANCODE_SEMICOLON, // DIK_SEMICOLON
    SDL_SCANCODE_APOSTROPHE, // DIK_APOSTROPHE
    SDL_SCANCODE_GRAVE, // DIK_GRAVE
    SDL_SCANCODE_LSHIFT, // DIK_LSHIFT
    SDL_SCANCODE_BACKSLASH, // DIK_BACKSLASH
    SDL_SCANCODE_Z, // DIK_Z
    SDL_SCANCODE_X, // DIK_X
    SDL_SCANCODE_C, // DIK_C
    SDL_SCANCODE_V, // DIK_V
    SDL_SCANCODE_B, // DIK_B
    SDL_SCANCODE_N, // DIK_N
    SDL_SCANCODE_M, // DIK_M
    SDL_SCANCODE_COMMA, // DIK_COMMA
    SDL_SCANCODE_PERIOD, // DIK_PERIOD
    SDL_SCANCODE_SLASH, // DIK_SLASH
    SDL_SCANCODE_RSHIFT, // DIK_RSHIFT
    SDL_SCANCODE_KP_MULTIPLY, // DIK_MULTIPLY
    SDL_SCANCODE_LALT, // DIK_LMENU
    SDL_SCANCODE_SPACE, // DIK_SPACE
    SDL_SCANCODE_CAPSLOCK, // DIK_CAPITAL
    SDL_SCANCODE_F1, // DIK_F1
    SDL_SCANCODE_F2, // DIK_F2
    SDL_SCANCODE_F3, // DIK_F3
    SDL_SCANCODE_F4, // DIK_F4
    SDL_SCANCODE_F5, // DIK_F5
    SDL_SCANCODE_F6, // DIK_F6
    SDL_SCANCODE_F7, // DIK_F7
    SDL_SCANCODE_F8, // DIK_F8
    SDL_SCANCODE_F9, // DIK_F9
    SDL_SCANCODE_F10, // DIK_F10
    SDL_SCANCODE_NUMLOCKCLEAR, // DIK_NUMLOCK
    SDL_SCANCODE_SCROLLLOCK, // DIK_SCROLL
    SDL_SCANCODE_KP_7, // DIK_NUMPAD7
    SDL_SCANCODE_KP_8, // DIK_NUMPAD8
    SDL_SCANCODE_KP_9, // DIK_NUMPAD9
    SDL_SCANCODE_KP_MINUS, // DIK_SUBTRACT
    SDL_SCANCODE_KP_4, // DIK_NUMPAD4
    SDL_SCANCODE_KP_5, // DIK_NUMPAD5
    SDL_SCANCODE_KP_6, // DIK_NUMPAD6
    SDL_SCANCODE_KP_PLUS, // DIK_ADD
    SDL_SCANCODE_KP_1, // DIK_NUMPAD1
    SDL_SCANCODE_KP_2, // DIK_NUMPAD2
    SDL_SCANCODE_KP_3, // DIK_NUMPAD3
    SDL_SCANCODE_KP_0, // DIK_NUMPAD0
    SDL_SCANCODE_KP_PERIOD, // DIK_DECIMAL
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_F11, // DIK_F11
    SDL_SCANCODE_F12, // DIK_F12
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_KP_EQUALS, // DIK_NUMPADEQUALS
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN, // DIK_AT
    SDL_SCANCODE_UNKNOWN, // DIK_COLON
    SDL_SCANCODE_UNKNOWN, // DIK_UNDERLINE
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN, // DIK_STOP
    SDL_SCANCODE_UNKNOWN, // DIK_AX
    SDL_SCANCODE_UNKNOWN, // DIK_UNLABELED
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_KP_ENTER, // DIK_NUMPADENTER
    SDL_SCANCODE_RCTRL, // DIK_RCONTROL
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_KP_COMMA, // DIK_NUMPADCOMMA
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_SLASH, // DIK_DIVIDE
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_SYSREQ, // DIK_SYSRQ
    SDL_SCANCODE_RALT, // DIK_RMENU
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_HOME, // DIK_HOME
    SDL_SCANCODE_UP, // DIK_UP
    SDL_SCANCODE_PAGEUP, // DIK_PRIOR
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_LEFT, // DIK_LEFT
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_RIGHT, // DIK_RIGHT
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_END, // DIK_END
    SDL_SCANCODE_DOWN, // DIK_DOWN
    SDL_SCANCODE_PAGEDOWN, // DIK_NEXT
    SDL_SCANCODE_INSERT, // DIK_INSERT
    SDL_SCANCODE_DELETE, // DIK_DELETE
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_LGUI, // DIK_LWIN
    SDL_SCANCODE_RGUI, // DIK_RWIN
    SDL_SCANCODE_APPLICATION, // DIK_APPS
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
    SDL_SCANCODE_UNKNOWN,
};

static std::unordered_map<SDL_Scancode, int> kScanCodeToDik;
static std::deque<std::pair<SDL_Scancode, bool>> syntheticKeyEvents;

// Translates Sfall key code (DIK or VK constant) to SDL scancode.
static SDL_Scancode get_scancode_from_key(int key)
{
    return kDiks[key & 0xFF];
}

// Translates SDL scancode into DIK key constant, used by sfall.
static int get_key_from_scancode(SDL_Scancode scanCode)
{
    if (kScanCodeToDik.empty()) {
        for (int dik = DIK_MAP_COUNT - 1; dik >= 1; --dik) {
            if (kDiks[dik] == SDL_SCANCODE_UNKNOWN) continue;

            kScanCodeToDik[kDiks[dik]] = dik;
        }
    }
    auto dikIt = kScanCodeToDik.find(scanCode);
    if (dikIt == kScanCodeToDik.end()) {
        return SDL_SCANCODE_UNKNOWN;
    }
    return dikIt->second;
}

bool sfall_kb_is_key_pressed(int key)
{
    // todo: sfall uses this condition to check for VK key instead of DIK:
    /* if ((key & 0x80000000) > 0) { // special flag to check by VK code directly
        return GetAsyncKeyState(key & 0xFFFF) & 0x8000;
    }*/
    SDL_Scancode scancode = get_scancode_from_key(key);
    if (scancode == SDL_SCANCODE_UNKNOWN) {
        return false;
    }

    const Uint8* state = SDL_GetKeyboardState(nullptr);
    return state[scancode] != 0;
}

void sfall_kb_press_key(int key)
{
    SDL_Scancode scancode = get_scancode_from_key(key);
    if (scancode == SDL_SCANCODE_UNKNOWN) {
        return;
    }

    SDL_Event event;
    SDL_zero(event);

    event.type = SDL_KEYDOWN;
    event.key.timestamp = SDL_GetTicks();
    event.key.windowID = gSdlWindow != nullptr ? SDL_GetWindowID(gSdlWindow) : 0;
    event.key.state = SDL_PRESSED;
    event.key.repeat = 0;
    event.key.keysym.scancode = scancode;
    event.key.keysym.sym = SDL_GetKeyFromScancode(scancode);
    event.key.keysym.mod = SDL_GetModState();
    if (SDL_PushEvent(&event) == 1) {
        syntheticKeyEvents.emplace_back(scancode, true);
    }

    event.type = SDL_KEYUP;
    event.key.timestamp = SDL_GetTicks();
    event.key.state = SDL_RELEASED;
    if (SDL_PushEvent(&event) == 1) {
        syntheticKeyEvents.emplace_back(scancode, false);
    }
}

bool sfall_kb_consume_synthetic_key_event(int sdlScanCode, bool pressed)
{
    if (syntheticKeyEvents.empty()) {
        return false;
    }

    const auto& [expectedScanCode, expectedPressed] = syntheticKeyEvents.front();
    if (expectedScanCode != static_cast<SDL_Scancode>(sdlScanCode) || expectedPressed != pressed) {
        return false;
    }

    syntheticKeyEvents.pop_front();
    return true;
}

void sfall_kb_clear_synthetic_key_events()
{
    syntheticKeyEvents.clear();
}

static int sdl_scancode_to_vk(SDL_Scancode scancode)
{
    if (scancode >= SDL_SCANCODE_A && scancode <= SDL_SCANCODE_Z) {
        return 0x41 + (scancode - SDL_SCANCODE_A); // 'A'..'Z'
    }
    if (scancode >= SDL_SCANCODE_1 && scancode <= SDL_SCANCODE_9) {
        return 0x31 + (scancode - SDL_SCANCODE_1); // '1'..'9'
    }
    if (scancode == SDL_SCANCODE_0) {
        return 0x30; // '0'
    }
    if (scancode >= SDL_SCANCODE_F1 && scancode <= SDL_SCANCODE_F12) {
        return 0x70 + (scancode - SDL_SCANCODE_F1); // VK_F1..VK_F12
    }
    if (scancode >= SDL_SCANCODE_KP_1 && scancode <= SDL_SCANCODE_KP_9) {
        return 0x61 + (scancode - SDL_SCANCODE_KP_1); // VK_NUMPAD1..VK_NUMPAD9
    }
    if (scancode == SDL_SCANCODE_KP_0) {
        return 0x60; // VK_NUMPAD0
    }
    switch (scancode) {
    case SDL_SCANCODE_KP_MULTIPLY:
        return 0x6A; // VK_MULTIPLY
    case SDL_SCANCODE_KP_PLUS:
        return 0x6B; // VK_ADD
    case SDL_SCANCODE_KP_MINUS:
        return 0x6D; // VK_SUBTRACT
    case SDL_SCANCODE_KP_PERIOD:
        return 0x6E; // VK_DECIMAL
    case SDL_SCANCODE_KP_DIVIDE:
        return 0x6F; // VK_DIVIDE
    case SDL_SCANCODE_MINUS:
        return 0xBD; // VK_OEM_MINUS
    case SDL_SCANCODE_EQUALS:
        return 0xBB; // VK_OEM_PLUS
    case SDL_SCANCODE_LEFTBRACKET:
        return 0xDB; // VK_OEM_4
    case SDL_SCANCODE_RIGHTBRACKET:
        return 0xDD; // VK_OEM_6
    case SDL_SCANCODE_BACKSLASH:
        return 0xDC; // VK_OEM_5
    case SDL_SCANCODE_SEMICOLON:
        return 0xBA; // VK_OEM_1
    case SDL_SCANCODE_APOSTROPHE:
        return 0xDE; // VK_OEM_7
    case SDL_SCANCODE_GRAVE:
        return 0xC0; // VK_OEM_3
    case SDL_SCANCODE_COMMA:
        return 0xBC; // VK_OEM_COMMA
    case SDL_SCANCODE_PERIOD:
        return 0xBE; // VK_OEM_PERIOD
    case SDL_SCANCODE_SLASH:
        return 0xBF; // VK_OEM_2
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_KP_ENTER:
        return 0x0D; // VK_RETURN
    case SDL_SCANCODE_ESCAPE:
        return 0x1B; // VK_ESCAPE
    case SDL_SCANCODE_BACKSPACE:
        return 0x08; // VK_BACK
    case SDL_SCANCODE_TAB:
        return 0x09; // VK_TAB
    case SDL_SCANCODE_SPACE:
        return 0x20; // VK_SPACE
    case SDL_SCANCODE_LEFT:
        return 0x25; // VK_LEFT
    case SDL_SCANCODE_UP:
        return 0x26; // VK_UP
    case SDL_SCANCODE_RIGHT:
        return 0x27; // VK_RIGHT
    case SDL_SCANCODE_DOWN:
        return 0x28; // VK_DOWN
    case SDL_SCANCODE_LSHIFT:
    case SDL_SCANCODE_RSHIFT:
        return 0x10; // VK_SHIFT
    case SDL_SCANCODE_LCTRL:
    case SDL_SCANCODE_RCTRL:
        return 0x11; // VK_CONTROL
    case SDL_SCANCODE_LALT:
    case SDL_SCANCODE_RALT:
        return 0x12; // VK_MENU
    case SDL_SCANCODE_DELETE:
        return 0x2E; // VK_DELETE
    case SDL_SCANCODE_HOME:
        return 0x24; // VK_HOME
    case SDL_SCANCODE_END:
        return 0x23; // VK_END
    case SDL_SCANCODE_PAGEUP:
        return 0x21; // VK_PRIOR
    case SDL_SCANCODE_PAGEDOWN:
        return 0x22; // VK_NEXT
    default:
        return 0;
    }
}

int sfall_kb_handle_key_pressed(int sdlScanCode, bool pressed)
{
    if (!gGameLoaded) return -1;

    SDL_Scancode sc = static_cast<SDL_Scancode>(sdlScanCode);
    ScriptHookCall hook(HOOK_KEYPRESS, 1, {
                                              pressed ? 1 : 0,
                                              get_key_from_scancode(sc),
                                              sdl_scancode_to_vk(sc)
                                          });
    hook.call();

    if (hook.numReturnValues() <= 0) {
        return -1;
    }

    int overrideDxCode = hook.getReturnValueAt(0).asInt();
    if (overrideDxCode < 1 || overrideDxCode > 263) {
        return -1;
    }
    return get_scancode_from_key(overrideDxCode);
}

} // namespace fallout
