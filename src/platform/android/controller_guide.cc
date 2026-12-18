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
    R2,
    Swap };

static void drawPadIcon(unsigned char* dst, int pitch, int cx, int cy, PadIcon icon, bool narrow = false)
{
    using I = PadIcon;
    if (icon == I::Swap) {
        drawPadIcon(dst, pitch, cx - 14, cy, I::R1);
        drawPadIcon(dst, pitch, cx + 15, cy, I::X);
        for (int i = -2; i <= 2; ++i) {
            dst[cy * pitch + cx + 2 + i] = COLOR_WHITE;
            dst[(cy + i) * pitch + cx + 2] = COLOR_WHITE;
        }
        return;
    }
    // The gap beside the Options button is only 23 pixels wide.
    if (icon == I::Start || icon == I::Select) {
        constexpr const char* start[] = {
            "111 111 010 110 111",
            "100 010 101 101 010",
            "111 010 111 110 010",
            "001 010 101 101 010",
            "111 010 101 101 010",
        };
        constexpr const char* select[] = {
            "111 111 100 111 111 111",
            "100 100 100 100 100 010",
            "111 110 100 110 100 010",
            "001 100 100 100 100 010",
            "111 111 111 111 111 010",
        };
        auto rows = icon == I::Start ? start : select;
        int width = std::strlen(rows[0]);
        auto* plate = dst + (cy - 6) * pitch + cx - width / 2 - 2;
        bufferFill(plate, width + 4, 13, pitch, COLOR_LIGHT_ORANGE);
        bufferFill(plate + pitch + 1, width + 2, 11, pitch, COLOR_BLACK);
        for (int y = 0; y < 5; ++y)
            for (int x = 0; x < width; ++x)
                if (rows[y][x] == '1') plate[(y + 4) * pitch + x + 2] = COLOR_LIGHT_ORANGE;
        return;
    }
    const char* labels[] = { "A", "B", "X", "Y", "", "", "", "L", "R", "L3", "R3", "L1", "R1", "L2", "R2" };
    const char* label = labels[static_cast<int>(icon)];
    const bool shoulder = icon >= I::L1;
    const bool stick = icon >= I::LS && icon <= I::R3;
    const Color ink = icon == I::A ? COLOR_GREEN : icon == I::B ? COLOR_LIGHT_RED
        : icon == I::X                                          ? _colorTable[rgb555(0x73C8FF)]
        : icon == I::Y                                          ? COLOR_LIGHT_GOLD
                                                                : COLOR_LIGHT_ORANGE;
    const int r = stick ? 10 : 9;
    auto pixel = [&](int x, int y, Color c) { dst[(cy + y) * pitch + cx + x] = c; };
    for (int y = -r; y <= r; ++y) {
        int w = shoulder ? 12 : narrow ? 6
                                       : r;
        for (int x = -w; x <= w; ++x) {
            int d = (narrow ? x * x * 9 / 4 : x * x) + y * y;
            bool outside = shoulder ? (std::abs(x) + std::abs(y) > 18) : d > r * r;
            if (outside) continue;
            bool edge = shoulder ? (std::abs(x) == w || std::abs(y) == r || std::abs(x) + std::abs(y) == 18)
                                 : d > (r - 1) * (r - 1);
            pixel(x, y, edge ? ink : y < -r + 4 ? COLOR_DARK_GREY_2
                                                : COLOR_BLACK);
        }
    }
    if (icon == I::Dpad) {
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

struct HudHint {
    int x, y, width, height;
    PadIcon icon;
    unsigned char original[53 * 21] {};
    bool visible = false;
};

static HudHint hints[] = {
    { 255, 50, 19, 19, PadIcon::X },
    { 255, 78, 23, 13, PadIcon::Start },
    { 558, 17, 19, 19, PadIcon::Y },
    { 512, 67, 27, 13, PadIcon::Select },
    { 186, 14, 53, 19, PadIcon::Swap },
    { 439, 14, 25, 19, PadIcon::R1 },
    { 283, 14, 19, 19, PadIcon::A },
    { 573, 54, 13, 19, PadIcon::B },
};

void resetControllerHud()
{
    for (auto& hint : hints)
        hint.visible = false;
}

void syncControllerHud(bool visible, bool turn, bool attack)
{
    if (gInterfaceBarWindow == -1 || gInterfaceBarContentOffset < 0
        || gInterfaceBarContentOffset + INTERFACE_BAR_WIDTH > gInterfaceBarWidth) return;

    bool changed = false;
    for (auto& hint : hints) {
        bool show = visible;
        if (hint.icon == PadIcon::A) show &= attack;
        if (hint.icon == PadIcon::B) show &= turn;
        if (hint.visible == show) continue;

        // Restore only the metal under each hint, leaving the live HUD intact.
        auto* buffer = windowGetBuffer(gInterfaceBarWindow);
        if (!buffer) return;
        int x = gInterfaceBarContentOffset + hint.x;
        auto* start = buffer + (hint.y - hint.height / 2) * gInterfaceBarWidth + x - hint.width / 2;
        if (show) {
            blitBufferToBuffer(start, hint.width, hint.height, gInterfaceBarWidth, hint.original, hint.width);
            drawPadIcon(buffer, gInterfaceBarWidth, x, hint.y, hint.icon, hint.icon == PadIcon::B);
        } else {
            blitBufferToBuffer(hint.original, hint.width, hint.height, hint.width, start, gInterfaceBarWidth);
        }
        hint.visible = show;
        changed = true;
    }
    if (changed) windowRefresh(gInterfaceBarWindow);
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
    constexpr int firstRow = 70;
    constexpr int rowHeight = 62;
    constexpr int rowCount = 4;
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
            const char* labels[] = { "Primary trigger", "HUD symbols", "Stick dead zone", "Combat shortcuts" };
            const char* notes[] = { "Click and drag", "Show button hints", "Ignore small movements", "Controller only" };
            for (int i = 0; i < rowCount; i++) {
                int y = firstRow + i * rowHeight;
                if (i == selected) box(36, y, 568, 60, COLOR_DARK_GREEN);
                group(56, y + 10, labels[i]);
                text(56, y + 36, notes[i], COLOR_WHITE);
                if (i == 3) {
                    for (int j = 0; j < 2; ++j) {
                        bool lit = settings.combatShortcuts == (j == 0);
                        int x = 299 + j * 154;
                        box(x, y + 12, 144, 42, lit ? COLOR_GREEN : COLOR_DARK_GREY);
                        box(x + 2, y + 14, 140, 38, COLOR_BLACK);
                        text(x + (j ? 43 : 18), y + 27, j ? "Original" : "Quality of life", lit ? COLOR_GREEN : COLOR_LIGHT_GREY);
                    }
                } else if (i < 2) {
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
            const char* note = "D-pad to select and adjust";
            if (selected == 3) {
                note = settings.combatShortcuts ? "On your turn, A targets and B ends the turn."
                                                : "Keep the usual A and B controls in combat.";
            }
            text(44, 323, failed ? "Unable to save settings" : note, COLOR_LIGHT_GREEN_3);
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
            row(334, 200, I::X, "R1 + X", "Swap hands");
            group(36, 226, "CHARACTER");
            row(36, 254, I::X, "X", "Inventory");
            row(36, 278, I::Y, "Y", "Skilldex");
            row(36, 302, I::Select, "Select", "Character sheet");
            row(36, 326, I::Start, "Start", "Options");
            group(334, 226, "SYSTEM");
            row(334, 254, I::A, "A", settings.combatShortcuts ? "Confirm / Target" : "Confirm");
            row(334, 278, I::B, "B", settings.combatShortcuts ? "Back / End turn" : "Back");
            row(334, 302, I::L3, "L3", "Open / close guide");
            row(334, 326, I::Select, "Hold Select", "Pad setup");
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
            if (settingsPage && y >= firstRow && y < firstRow + rowCount * rowHeight && x >= 36 && x < 604) {
                selected = (y - firstRow) / rowHeight;
                if (selected == 3 && x >= 299)
                    key = x < 453 ? KEY_ARROW_LEFT : KEY_ARROW_RIGHT;
                else if (x >= 330)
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
            selected = (selected + (key == KEY_ARROW_UP ? rowCount - 1 : 1)) % rowCount;
        } else if (key == KEY_ARROW_LEFT || key == KEY_ARROW_RIGHT) {
            bool left = key == KEY_ARROW_LEFT;
            if (selected == 0)
                settings.swapped = left;
            else if (selected == 1)
                settings.symbols = left;
            else if (selected == 3)
                settings.combatShortcuts = left;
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
