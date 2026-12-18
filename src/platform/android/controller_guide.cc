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

static const char* styleName(ButtonStyle style)
{
    const char* names[] = { "Auto", "Xbox", "PlayStation", "Switch" };
    return names[static_cast<int>(style)];
}

// Labels follow the physical button positions. Android key bindings stay fixed.
static const char* buttonName(ButtonStyle style, PadIcon icon)
{
    static const char* xbox[] = { "A", "B", "X", "Y", "Menu", "View", "D-pad", "L", "R", "LS", "RS", "LB", "RB", "LT", "RT" };
    static const char* ps[] = { "Cross", "Circle", "Square", "Triangle", "Options", "Share", "D-pad", "L", "R", "L3", "R3", "L1", "R1", "L2", "R2" };
    static const char* sw[] = { "B", "A", "Y", "X", "Plus", "Minus", "D-pad", "L", "R", "LS", "RS", "L", "R", "ZL", "ZR" };
    auto names = style == ButtonStyle::Switch ? sw : style == ButtonStyle::PlayStation ? ps
                                                                                       : xbox;
    return names[static_cast<int>(icon)];
}

static void drawPadIcon(unsigned char* dst, int pitch, int cx, int cy, PadIcon icon, ButtonStyle style, bool compact = false)
{
    using I = PadIcon;
    if (icon == I::Swap) {
        drawPadIcon(dst, pitch, cx - 14, cy, I::R1, style);
        drawPadIcon(dst, pitch, cx + 15, cy, I::X, style);
        for (int i = -2; i <= 2; ++i) {
            dst[cy * pitch + cx + 2 + i] = COLOR_WHITE;
            dst[(cy + i) * pitch + cx + 2] = COLOR_WHITE;
        }
        return;
    }
    const char* label = buttonName(style, icon);
    const bool shoulder = icon >= I::L1;
    const bool stick = icon >= I::LS && icon <= I::R3;
    Color ink = COLOR_LIGHT_ORANGE;
    if (icon <= I::Y) {
        const Color blue = _colorTable[rgb555(0x73C8FF)];
        const Color xbox[] = { COLOR_GREEN, COLOR_LIGHT_RED, blue, COLOR_LIGHT_GOLD };
        const Color ps[] = { blue, COLOR_LIGHT_RED, _colorTable[rgb555(0xFF92CC)], COLOR_GREEN };
        if (style == ButtonStyle::Xbox) ink = xbox[static_cast<int>(icon)];
        if (style == ButtonStyle::PlayStation) ink = ps[static_cast<int>(icon)];
        if (style == ButtonStyle::Switch) ink = COLOR_WHITE;
    }
    const int r = compact ? 6 : stick ? 10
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
    if (style == ButtonStyle::PlayStation && icon <= I::Y) {
        const int size = compact ? 3 : 5;
        for (int y = -size; y <= size; ++y) {
            for (int x = -size; x <= size; ++x) {
                int distance = x * x + y * y;
                bool lit = false;
                if (icon == I::A) lit = std::abs(std::abs(x) - std::abs(y)) <= 1;
                if (icon == I::B) lit = distance <= size * size + 2 && distance > (size - 2) * (size - 2);
                if (icon == I::X) lit = std::max(std::abs(x), std::abs(y)) >= size - 1;
                if (icon == I::Y) lit = std::abs(2 * std::abs(x) - y - size) <= 1 || y == size;
                if (lit) pixel(x, y, ink);
            }
        }
    } else if (compact) {
        // Only 13 pixels fit between the map button and the end-turn shutter.
        const int a[] = { 14, 17, 17, 31, 17, 17, 17 };
        const int b[] = { 30, 17, 17, 30, 17, 17, 30 };
        auto rows = label[0] == 'A' ? a : b;
        for (int y = 0; y < 7; ++y)
            for (int x = 0; x < 5; ++x)
                if (rows[y] & (16 >> x)) pixel(x - 2, y - 3, ink);
    } else if (icon == I::Start && style != ButtonStyle::Switch) {
        for (int y : { -3, 0, 3 })
            for (int x = -4; x <= 4; ++x)
                pixel(x, y, ink);
    } else if (icon == I::Select && style == ButtonStyle::Xbox) {
        for (int n : { -2, 1 })
            for (int y = -2; y <= 3; ++y)
                for (int x = -3; x <= 3; ++x)
                    pixel(x + n, y + n, (std::abs(x) == 3 || y == -2 || y == 3) ? ink : COLOR_BLACK);
    } else if (icon == I::Select && style == ButtonStyle::PlayStation) {
        for (int i = 0; i < 5; ++i) {
            pixel(0, -5 + i, ink);
            pixel(-5 + i, -3 + i, ink);
            pixel(5 - i, -3 + i, ink);
        }
    } else if (icon == I::Start || icon == I::Select) {
        for (int i = -4; i <= 4; ++i) {
            for (int j = -1; j <= 1; ++j) {
                pixel(i, j, ink);
                if (icon == I::Start) pixel(j, i, ink);
            }
        }
    } else if (icon == I::Dpad) {
        for (int i = 0; i < 3; ++i) {
            for (int j = -i; j <= i; ++j) {
                pixel(j, i - 6, ink);
                pixel(j, 6 - i, ink);
                pixel(i - 6, j, ink);
                pixel(6 - i, j, ink);
            }
        }
    } else {
        int previous = fontGetCurrent();
        fontSetCurrent(101);
        int width = fontGetStringWidth(label);
        fontDrawText(dst + (cy + 2 - fontGetLineHeight() / 2) * pitch + cx - width / 2, label, width + 1, pitch, ink);
        fontSetCurrent(previous);
    }
}

void drawTakeAllHint(int window, int buttonX)
{
    auto* buffer = windowGetBuffer(window);
    if (!buffer) return;
    drawPadIcon(buffer, windowGetWidth(window), buttonX - 17, 222, PadIcon::X, resolveButtonStyle(controllerSettings().style));
    windowRefresh(window);
}

struct HudHint {
    int x, y, width, height;
    PadIcon icon;
    unsigned char original[53 * 21] {};
    bool visible = false;
    unsigned char topPixel = 0;
};

static HudHint hints[] = {
    { 255, 50, 19, 19, PadIcon::X },
    { 255, 78, 19, 19, PadIcon::Start },
    { 558, 17, 19, 19, PadIcon::Y },
    { 515, 67, 19, 19, PadIcon::Select },
    { 186, 14, 53, 19, PadIcon::Swap },
    { 448, 14, 25, 19, PadIcon::R1 },
    { 283, 14, 19, 19, PadIcon::A },
    { 573, 54, 13, 13, PadIcon::B },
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

    static ButtonStyle previous = ButtonStyle::Auto;
    const auto style = resolveButtonStyle(controllerSettings().style);
    auto* buffer = windowGetBuffer(gInterfaceBarWindow);
    if (!buffer) return;
    bool changed = false;
    for (auto& hint : hints) {
        bool show = visible;
        if (hint.icon == PadIcon::A) show &= attack;
        if (hint.icon == PadIcon::B) show &= turn;
        if (!show && !hint.visible) continue;

        // Restore only the metal under each hint, leaving the live HUD intact.
        int x = gInterfaceBarContentOffset + hint.x;
        auto* start = buffer + (hint.y - hint.height / 2) * gInterfaceBarWidth + x - hint.width / 2;
        if (show) {
            // A HUD repaint can erase a hint without changing its visibility.
            if (hint.visible && style == previous && start[hint.width / 2] == hint.topPixel) continue;
            if (!hint.visible) {
                blitBufferToBuffer(start, hint.width, hint.height, gInterfaceBarWidth, hint.original, hint.width);
            } else if (style != previous) {
                blitBufferToBuffer(hint.original, hint.width, hint.height, hint.width, start, gInterfaceBarWidth);
            }
            drawPadIcon(buffer, gInterfaceBarWidth, x, hint.y, hint.icon, style, hint.icon == PadIcon::B);
            hint.topPixel = start[hint.width / 2];
        } else {
            blitBufferToBuffer(hint.original, hint.width, hint.height, hint.width, start, gInterfaceBarWidth);
        }
        hint.visible = show;
        changed = true;
    }
    previous = style;
    if (changed) windowRefresh(gInterfaceBarWindow);
}

#ifdef FALLOUT_R1_RADIAL
void updateControllerRadial(bool held, unsigned int now)
{
    static int win = -1;
    static unsigned int since = 0;
    if (!held) {
        if (win != -1) windowDestroy(win);
        win = -1;
        since = 0;
        return;
    }
    if (since == 0) since = now;
    if (win != -1 || now - since < 300) return;

    constexpr int w = 248, h = 132;
    win = windowCreate((screenGetWidth() - w) / 2, (screenGetHeight() - h) / 2,
        w, h, COLOR_BLACK, WINDOW_MOVE_ON_TOP);
    if (win == -1) return;
    auto* buffer = windowGetBuffer(win);
    int previous = fontGetCurrent();
    fontSetCurrent(101);
    auto style = resolveButtonStyle(controllerSettings().style);
    auto hint = [&](int x, int y, PadIcon icon, const char* text) {
        drawPadIcon(buffer, w, x, y, icon, style);
        int width = fontGetStringWidth(text);
        fontDrawText(buffer + (y + 13) * w + x - width / 2, text, width + 1, w, COLOR_GREEN);
    };
    drawPadIcon(buffer, w, 124, 66, PadIcon::R1, style);
    hint(124, 16, PadIcon::Y, "Map");
    hint(56, 66, PadIcon::X, "Swap hands");
    hint(124, 102, PadIcon::A, "Pip-Boy");
    fontSetCurrent(previous);
    windowRefresh(win);
}
#endif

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
    constexpr int rowHeight = 50;
    constexpr int rowCount = 5;
    int selected = 0;
    bool failed = false;
    ButtonStyle style;
    auto draw = [&]() {
        style = resolveButtonStyle(settings.style);
        auto name = [&](I icon) { return buttonName(style, icon); };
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
            const char* labels[] = { "Primary trigger", "HUD symbols", "Stick dead zone", "Combat shortcuts", "Button style" };
            const char* notes[] = { "Click and drag", "Show button hints", "Ignore small movements", "Controller only", settings.style == ButtonStyle::Auto ? styleName(style) : "Manual override" };
            for (int i = 0; i < rowCount; i++) {
                int y = firstRow + i * rowHeight;
                if (i == selected) box(36, y, 568, 48, COLOR_DARK_GREEN);
                group(56, y + 5, labels[i]);
                text(56, y + 28, notes[i], COLOR_WHITE);
                if (i == 4) {
                    const char* choice = styleName(settings.style);
                    box(299, y + 4, 298, 40, COLOR_GREEN);
                    box(301, y + 6, 294, 36, COLOR_BLACK);
                    text(315, y + 18, "<", COLOR_GREEN);
                    text(448 - fontGetStringWidth(choice) / 2, y + 18, choice, COLOR_GREEN);
                    text(572, y + 18, ">", COLOR_GREEN);
                } else if (i == 3) {
                    for (int j = 0; j < 2; ++j) {
                        bool lit = settings.combatShortcuts == (j == 0);
                        int x = 299 + j * 154;
                        box(x, y + 4, 144, 42, lit ? COLOR_GREEN : COLOR_DARK_GREY);
                        box(x + 2, y + 6, 140, 38, COLOR_BLACK);
                        text(x + (j ? 43 : 18), y + 19, j ? "Original" : "Quality of life", lit ? COLOR_GREEN : COLOR_LIGHT_GREY);
                    }
                } else if (i < 2) {
                    bool left = i == 0 ? swap : settings.symbols;
                    for (int j = 0; j < 2; j++) {
                        int x = 342 + 126 * j;
                        bool lit = left == (j == 0);
                        box(x, y + 4, 110, 42, lit ? COLOR_GREEN : COLOR_DARK_GREY);
                        box(x + 2, y + 6, 106, 38, COLOR_BLACK);
                        if (i == 0) drawPadIcon(pixels, w, x + 28, y + 24, j ? I::R2 : I::L2, style);
                        text(x + 46, y + 19, i ? (j ? "OFF" : "ON") : name(j ? I::R2 : I::L2), lit ? COLOR_GREEN : COLOR_LIGHT_GREY);
                    }
                } else {
                    char value[8];
                    std::snprintf(value, sizeof(value), "%d%%", settings.deadzone);
                    text(342, y + 18, "[-]", COLOR_WHITE);
                    for (int j = 0; j < 20; j++)
                        box(378 + j * 7, y + 16, 5, 16, j * 2 < settings.deadzone ? COLOR_GREEN : COLOR_DARK_GREY);
                    text(526, y + 18, value, COLOR_GREEN);
                    text(570, y + 18, "[+]", COLOR_WHITE);
                }
            }
            const char* note = "D-pad to select and adjust";
            char detail[96];
            if (selected == 3) {
                std::snprintf(detail, sizeof(detail), "On your turn, %s targets and %s ends the turn.", name(I::A), name(I::B));
                note = settings.combatShortcuts ? detail : "Keep the usual controls in combat.";
            } else if (selected == 4) {
                note = "Changes button symbols only. Controls stay in place.";
            }
            text(44, 323, failed ? "Unable to save settings" : note, COLOR_LIGHT_GREEN_3);
        } else {
            auto row = [&](int x, int y, I icon, const char* key, const char* action) {
                drawPadIcon(pixels, w, x + 12, y + 5, icon, style);
                text(x + 32, y, key, COLOR_GREEN);
                text(x + 118, y, action, COLOR_WHITE);
            };
            auto chord = [&](int x, int y, I icon, const char* action) {
                char keys[32];
                std::snprintf(keys, sizeof(keys), "%s + %s", name(I::R1), name(icon));
                row(x, y, icon, keys, action);
            };
            auto hold = [&](int x, int y, I icon, const char* action) {
                char keys[32];
                std::snprintf(keys, sizeof(keys), "Hold %s", name(icon));
                row(x, y, icon, keys, action);
            };
            group(36, 76, "MOVEMENT");
            row(36, 104, I::RS, "Right stick", "Move cursor");
            row(36, 128, I::R3, name(I::R3), "Precision cursor");
            row(36, 152, I::LS, "Left stick", "Pan map");
            row(36, 176, I::Dpad, "D-pad", "Scroll lists");
            chord(36, 200, I::Y, "Map");
            group(334, 76, "ACTIONS");
            row(334, 104, swap ? I::L2 : I::R2, name(swap ? I::L2 : I::R2), "Click / drag");
            row(334, 128, swap ? I::R2 : I::L2, name(swap ? I::R2 : I::L2), "Right click");
            row(334, 152, I::R1, name(I::R1), "Cycle attack");
            hold(334, 176, I::L1, "Highlight items");
            chord(334, 200, I::X, "Swap hands");
            group(36, 218, "CHARACTER");
            row(36, 242, I::X, name(I::X), "Inventory");
            row(36, 264, I::Y, name(I::Y), "Skilldex");
            row(36, 286, I::Select, name(I::Select), "Character sheet");
            row(36, 308, I::Start, name(I::Start), "Game menu");
            chord(36, 330, I::A, "Pip-Boy");
            group(334, 218, "SYSTEM");
            row(334, 242, I::A, name(I::A), settings.combatShortcuts ? "Confirm / Target" : "Confirm");
            row(334, 264, I::B, name(I::B), settings.combatShortcuts ? "Back / End turn" : "Back");
            row(334, 286, I::L3, name(I::L3), "Open / close guide");
            hold(334, 308, I::Select, "Pad setup");
            row(334, 330, I::X, name(I::X), "Take all in loot");
        }
        box(36, 355, 568, 1, COLOR_DARK_GREEN);
        fontSetCurrent(103);
        drawPadIcon(pixels, w, 54, 383, I::B, style);
        text(78, 375, settingsPage ? "CANCEL" : "CLOSE", COLOR_LIGHT_ORANGE);
        box(398, 363, 206, 40, COLOR_DARK_GREEN);
        drawPadIcon(pixels, w, 422, 383, I::A, style);
        text(448, 375, settingsPage ? "SAVE" : "PAD SETUP", COLOR_GREEN);
        fontSetCurrent(oldFont);
        windowRefresh(win);
    };
    draw();
    while (_game_user_wants_to_quit == GAME_QUIT_REQUEST_NONE) {
        scheduler.finishUpdate();
        int key = inputGetInput();
        if (style != resolveButtonStyle(settings.style)) draw();
        if (key == KEY_ESCAPE) break;
        if (key == -2 && mouseGetEvent() == MouseButtonEvent::LeftButtonDown) {
            int x, y;
            mouseGetPositionInWindow(win, &x, &y);
            if (y >= 363 && y < 403 && x >= 36 && x < 200) break;
            if (y >= 363 && y < 403 && x >= 398 && x < 604) key = KEY_RETURN;
            if (settingsPage && y >= firstRow && y < firstRow + rowCount * rowHeight && x >= 36 && x < 604) {
                selected = (y - firstRow) / rowHeight;
                if ((selected == 3 || selected == 4) && x >= 299)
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
            else if (selected == 4)
                settings.style = static_cast<ButtonStyle>((static_cast<int>(settings.style) + (left ? 3 : 1)) % 4);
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
