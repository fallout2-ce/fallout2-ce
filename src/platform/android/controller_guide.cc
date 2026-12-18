#include "../../art.h"
#include "../../color.h"
#include "../../draw.h"
#include "../../game.h"
#include "../../input.h"
#include "../../interface.h"
#include "../../kb.h"
#include "../../map.h"
#include "../../scheduler.h"
#include "../../svga.h"
#include "../../text_font.h"
#include "../../window_manager.h"
#include "controller.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace fallout {
// Render directly in the engine palette at native resolution.
enum class PadIcon { A,
    B,
    X,
    Y,
    Start,
    Select,
    Dpad,
    LS,
    RS,
    L3,
    R3,
    L1,
    R1,
    L2,
    R2 };

static void drawPadIcon(unsigned char* dst, int pitch, int cx, int cy, PadIcon icon)
{
    using I = PadIcon;
    const char* labels[] = { "A", "B", "X", "Y", "", "", "", "L", "R", "L3", "R3", "L1", "R1", "L2", "R2" };
    const char* label = labels[static_cast<int>(icon)];
    const bool shoulder = icon >= I::L1;
    const bool stick = icon >= I::LS && icon <= I::R3;
    const bool small = icon == I::Select || icon == I::Start;
    const Color ink = icon == I::A ? COLOR_GREEN : icon == I::B ? COLOR_LIGHT_RED
        : icon == I::X                                          ? _colorTable[rgb555(0x73C8FF)]
        : icon == I::Y                                          ? COLOR_LIGHT_GOLD
                                                                : COLOR_LIGHT_ORANGE;
    const int r = small ? 8 : stick ? 10
                                    : 9;
    auto pixel = [&](int x, int y, Color c) { dst[(cy + y) * pitch + cx + x] = c; };
    for (int y = -r; y <= r; ++y) {
        int w = shoulder ? 12 : r;
        for (int x = -w; x <= w; ++x) {
            int d = x * x + y * y;
            bool outside = shoulder ? (std::abs(x) + std::abs(y) > 18) : d > r * r;
            if (outside) continue;
            bool edge = shoulder ? (std::abs(x) == w || std::abs(y) == r || std::abs(x) + std::abs(y) == 18)
                                 : d > (r - 1) * (r - 1);
            pixel(x, y, edge ? ink : y < -r + 4 ? COLOR_DARK_GREY_2
                                                : COLOR_BLACK);
        }
    }
    if (icon == I::Start) {
        for (int y : { -3, 0, 3 })
            for (int x = -4; x <= 4; ++x)
                pixel(x, y, ink);
    } else if (icon == I::Select) {
        for (int n : { -2, 1 })
            for (int y = -2; y <= 3; y++)
                for (int x = -3; x <= 3; x++)
                    pixel(x + n, y + n, (x == -3 || x == 3 || y == -2 || y == 3) ? ink : COLOR_BLACK);
    } else if (icon == I::Dpad) {
        for (int y = -5; y <= 5; y++)
            for (int x = -5; x <= 5; x++)
                if (std::abs(x) <= 1 || std::abs(y) <= 1) pixel(x, y, ink);
    } else {
        int previous = fontGetCurrent();
        fontSetCurrent(101);
        int width = fontGetStringWidth(label);
        fontDrawText(dst + (cy + 2 - fontGetLineHeight() / 2) * pitch + cx - width / 2, label, width + 1, pitch, ink);
        fontSetCurrent(previous);
    }
}
static bool padHudVisible;

// Keep only the metal directly under each hint. Restoring the entire bar
// would also revert the current weapon, HP, action points and messages.
void resetControllerHud()
{
    padHudVisible = false;
}

void syncControllerHud(bool visible)
{
    if (gInterfaceBarWindow == -1 || visible == padHudVisible
        || gInterfaceBarContentOffset < 0 || gInterfaceBarContentOffset + 640 > gInterfaceBarWidth) return;
    auto* buffer = windowGetBuffer(gInterfaceBarWindow);
    if (!buffer) return;
    struct Hint {
        int x, y, width, height;
        PadIcon icon;
        unsigned char original[25 * 21];
    };
    static Hint hints[] = {
        { 255, 50, 19, 19, PadIcon::X, {} },
        { 255, 78, 17, 17, PadIcon::Start, {} },
        { 558, 17, 19, 19, PadIcon::Y, {} },
        { 516, 67, 17, 17, PadIcon::Select, {} },
        { 285, 14, 25, 19, PadIcon::R1, {} },
    };
    auto patch = [&](int x, int y, int width, int height, unsigned char* backing) {
        auto* start = buffer + y * gInterfaceBarWidth + gInterfaceBarContentOffset + x;
        if (visible)
            blitBufferToBuffer(start, width, height, gInterfaceBarWidth, backing, width);
        else
            blitBufferToBuffer(backing, width, height, width, start, gInterfaceBarWidth);
    };
    for (auto& h : hints) {
        patch(h.x - h.width / 2, h.y - h.height / 2, h.width, h.height, h.original);
        if (visible) drawPadIcon(buffer, gInterfaceBarWidth, h.x + gInterfaceBarContentOffset, h.y, h.icon);
    }
    padHudVisible = visible;
    windowRefresh(gInterfaceBarWindow);
}
void showControllerGuide(bool settingsPage)
{
    auto settings = controllerSettings();
    constexpr int w = 640, h = 438;
    if (screenGetWidth() < w || screenGetHeight() < h) return;
    int win = windowCreate((screenGetWidth() - w) / 2, (screenGetHeight() - h) / 2,
        w, h, COLOR_DARK_GREY, WINDOW_MODAL | WINDOW_MOVE_ON_TOP);
    if (win == -1) return;
    ScopedGameMode gm(GameMode::kHelp);
    bool active = isoDisable();
    int oldFont = fontGetCurrent();
    auto* pixels = windowGetBuffer(win);
    FrmImage plate;
    if (plate.lock(InterfaceFrameId::LoadSaveGame)
        && plate.getWidth() >= w && plate.getHeight() >= h) {
        for (int i = 0; i < h; ++i) {
            int row = i < h / 2 ? i : i + plate.getHeight() - h;
            memcpy(pixels + i * w, plate.getData() + row * plate.getWidth(), w);
        }
    }
    auto box = [&](int x, int y, int width, int height, Color color) {
        bufferFill(pixels + y * w + x, width, height, w, color);
    };
    auto text = [&](int x, int y, const char* str, Color color) {
        fontDrawText(pixels + y * w + x, str, w - x - 20, w, color);
    };
    using I = PadIcon;
    int selected = 0;
    bool failed = false;
    auto draw = [&]() {
        const bool swap = settings.swapped;
        box(14, 14, 612, 410, COLOR_LIGHT_GREY);
        box(14, 14, 611, 409, COLOR_DARK_GREY_3);
        box(18, 18, 604, 402, COLOR_BLACK);
        fontSetCurrent(104);
        text(36, 31, settingsPage ? "PAD SETUP" : "CONTROLLER FIELD GUIDE", COLOR_GREEN);
        fontSetCurrent(101);
        text(491, 36, "PIP-BOY 2000", COLOR_LIGHT_GREEN_3);
        box(36, 62, 568, 1, COLOR_DARK_GREEN);
        auto group = [&](int x, int y, const char* name) {
            fontSetCurrent(103);
            text(x, y, name, COLOR_LIGHT_ORANGE);
            fontSetCurrent(101);
        };
        if (settingsPage) {
            const char* labels[] = { "Primary trigger", "HUD symbols", "Stick dead zone" };
            const char* notes[] = { "Click and drag", "Show button hints", "Ignore small movements" };
            for (int i = 0; i < 3; i++) {
                int y = 78 + i * 78;
                if (i == selected) box(36, y, 568, 66, COLOR_DARK_GREEN);
                group(56, y + 10, labels[i]);
                text(56, y + 36, notes[i], COLOR_WHITE);
                if (i < 2) {
                    bool left = i == 0 ? swap : settings.symbols;
                    for (int j = 0; j < 2; j++) {
                        int x = 342 + 126 * j;
                        bool lit = left == (j == 0);
                        box(x, y + 12, 110, 42, lit ? COLOR_GREEN : COLOR_DARK_GREY);
                        box(x + 2, y + 14, 106, 38, COLOR_BLACK);
                        if (i == 0) drawPadIcon(pixels, w, x + 28, y + 32, j ? I::R2 : I::L2);
                        text(x + 46, y + 27, i ? (j ? "OFF" : "ON") : (j ? "R2" : "L2"), lit ? COLOR_GREEN : COLOR_LIGHT_GREY);
                    }
                } else {
                    char value[8];
                    std::snprintf(value, sizeof(value), "%d%%", settings.deadzone);
                    text(342, y + 26, "[-]", COLOR_WHITE);
                    for (int j = 0; j < 20; j++)
                        box(378 + j * 7, y + 24, 5, 16, j * 2 < settings.deadzone ? COLOR_GREEN : COLOR_DARK_GREY);
                    text(526, y + 26, value, COLOR_GREEN);
                    text(570, y + 26, "[+]", COLOR_WHITE);
                }
            }
            text(44, 323, failed ? "Unable to save settings" : "D-pad to select and adjust", COLOR_LIGHT_GREEN_3);
        } else {
            auto row = [&](int x, int y, I icon, const char* key, const char* action) {
                drawPadIcon(pixels, w, x + 12, y + 5, icon);
                text(x + 32, y, key, COLOR_GREEN);
                text(x + 118, y, action, COLOR_WHITE);
            };
            group(36, 76, "MOVEMENT");
            row(36, 104, I::RS, "Right stick", "Move cursor");
            row(36, 128, I::R3, "R3", "Precision cursor");
            row(36, 152, I::LS, "Left stick", "Pan map");
            row(36, 176, I::Dpad, "D-pad", "Scroll lists");
            group(334, 76, "ACTIONS");
            row(334, 104, swap ? I::L2 : I::R2, swap ? "L2" : "R2", "Click / drag");
            row(334, 128, swap ? I::R2 : I::L2, swap ? "R2" : "L2", "Right click");
            row(334, 152, I::R1, "R1", "Cycle attack");
            row(334, 176, I::L1, "Hold L1", "Highlight items");
            group(36, 216, "CHARACTER");
            row(36, 244, I::X, "X", "Inventory");
            row(36, 268, I::Y, "Y", "Skilldex");
            row(36, 292, I::Select, "Select", "Character sheet");
            row(36, 316, I::Start, "Start", "Options");
            group(334, 216, "SYSTEM");
            row(334, 244, I::A, "A", "Confirm");
            row(334, 268, I::B, "B", "Back");
            row(334, 292, I::L3, "L3", "Open / close guide");
            row(334, 316, I::Select, "Hold Select", "Pad setup");
        }
        box(36, 355, 568, 1, COLOR_DARK_GREEN);
        fontSetCurrent(103);
        drawPadIcon(pixels, w, 54, 383, I::B);
        text(78, 375, settingsPage ? "CANCEL" : "CLOSE", COLOR_LIGHT_ORANGE);
        box(398, 363, 206, 40, COLOR_DARK_GREEN);
        drawPadIcon(pixels, w, 422, 383, I::A);
        text(448, 375, settingsPage ? "SAVE" : "PAD SETUP", COLOR_GREEN);
        fontSetCurrent(oldFont);
        windowRefresh(win);
    };
    draw();
    while (_game_user_wants_to_quit == GAME_QUIT_REQUEST_NONE) {
        scheduler.finishUpdate();
        int key = inputGetInput();
        if (key == KEY_ESCAPE) break;
        if (key == -2 && mouseGetEvent() == MouseButtonEvent::LeftButtonDown) {
            int x, y;
            mouseGetPositionInWindow(win, &x, &y);
            if (y >= 363 && y < 403 && x >= 36 && x < 200) break;
            if (y >= 363 && y < 403 && x >= 398 && x < 604) key = KEY_RETURN;
            if (settingsPage && y >= 78 && y < 312 && x >= 36 && x < 604) {
                selected = (y - 78) / 78;
                if (x >= 330)
                    key = x < 460 ? KEY_ARROW_LEFT : KEY_ARROW_RIGHT;
                else
                    draw();
            }
        }
        if (!settingsPage) {
            if (key != KEY_TAB && key != KEY_RETURN) continue;
            settingsPage = true;
        } else if (key == KEY_RETURN) {
            if (saveControllerSettings(settings)) break;
            failed = true;
        } else if (key == KEY_ARROW_UP || key == KEY_ARROW_DOWN) {
            selected = (selected + (key == KEY_ARROW_UP ? 2 : 1)) % 3;
        } else if (key == KEY_ARROW_LEFT || key == KEY_ARROW_RIGHT) {
            bool left = key == KEY_ARROW_LEFT;
            if (selected == 0)
                settings.swapped = left;
            else if (selected == 1)
                settings.symbols = left;
            else
                settings.deadzone = std::clamp(settings.deadzone + (left ? -1 : 1), 5, 40);
        } else
            continue;
        draw();
    }
    windowDestroy(win);
    if (active) isoEnable();
}

} // namespace fallout
