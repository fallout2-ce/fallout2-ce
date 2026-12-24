#include "controller_actions.h"
#include "action_wheel.h"
#include "controller.h"

#include "../../color.h"
#include "../../combat.h"
#include "../../dinput.h"
#include "../../draw.h"
#include "../../game.h"
#include "../../input.h"
#include "../../kb.h"
#include "../../map.h"
#include "../../object.h"
#include "../../party_member.h"
#include "../../scheduler.h"
#include "../../svga.h"
#include "../../text_font.h"
#include "../../tile.h"
#include "../../window_manager.h"
#include <algorithm>
#include <cmath>

namespace fallout {

static bool primaryDown;
static unsigned generation;
static ActionWheel* activeWheel;
static bool cancelled;

// Only the game thread accesses the open wheel. A focus or device change
// resets the controller generation and must never commit a selection.
bool controllerWheelInput(const ControllerState::Sample& pad, bool swapped)
{
    primaryDown = (pad.buttons & (swapped ? kSecondary : kPrimary)) != 0;
    if (!activeWheel) {
        generation = pad.generation;
        return false;
    }
    if (generation != pad.generation || (pad.buttons & kBack)) cancelled = true;
    if (primaryDown) {
        activeWheel->point(pad.stickX, pad.stickY);
        if (pad.wheel) activeWheel->step(pad.wheel > 0 ? -1 : 1);
    }
    return true;
}

bool controllerWheelRequested()
{
    return primaryDown && controllerSettings().actionWheel && !activeWheel;
}

static constexpr int kSize = 192;
static constexpr int kCenter = kSize / 2;

static void disk(unsigned char* buffer, int x, int y, int radius, Color color)
{
    for (int dy = -radius; dy <= radius; dy++) {
        int half = static_cast<int>(std::sqrt(radius * radius - dy * dy));
        std::fill_n(buffer + (y + dy) * kSize + x - half, 2 * half + 1, color);
    }
}

static void drawWheel(int win, int left, int top, const GameMouseActionMenuItem* items,
    int count, int selected, const InterfaceFrmId frames[][2])
{
    auto* buffer = windowGetBuffer(win);
    auto* background = windowGetBuffer(gIsoWindow);
    int pitch = windowGetWidth(gIsoWindow);
    blitBufferToBuffer(background + top * pitch + left, kSize, kSize, pitch, buffer, kSize);
    disk(buffer, kCenter, kCenter, 95, COLOR_DARK_GREY_2);
    disk(buffer, kCenter, kCenter, 93, COLOR_BLACK);
    disk(buffer, kCenter, kCenter, 90, COLOR_DARK_GREY_3);
    disk(buffer, kCenter, kCenter, 42, COLOR_BLACK);

    const char* labels[] = { "Cancel", "Drop", "Use item", "Look", "Rotate", "Talk", "Use", "Unload", "Skill", "Push" };
    int font = fontGetCurrent();
    fontSetCurrent(101);
    const char* label = selected < 0 ? "Cancel" : labels[items[selected]];
    int width = fontGetStringWidth(label);
    fontDrawText(buffer + (kCenter - 5) * kSize + kCenter - width / 2, label, width + 1,
        kSize, selected < 0 ? COLOR_LIGHT_ORANGE : COLOR_GREEN);
    fontSetCurrent(font);

    for (int i = 0; i < count; ++i) {
        float angle = ActionWheel::tau * i / count;
        int x = kCenter + std::lround(66 * std::sin(angle));
        int y = kCenter - std::lround(66 * std::cos(angle));
        disk(buffer, x, y, 25, i == selected ? COLOR_GREEN : COLOR_LIGHT_GREY);
        disk(buffer, x, y, 23, COLOR_BLACK);
        FrmImage image;
        if (image.lock(frames[items[i]][i == selected ? 0 : 1])) {
            int w = image.getWidth();
            int h = image.getHeight();
            if (w <= 48 && h <= 48) {
                blitBufferToBufferTrans(image.getData(), w, h, w, buffer + (y - h / 2) * kSize + x - w / 2, kSize);
            }
        }
    }
    windowRefresh(win);
}

int controllerChooseAction(int x, int y, const GameMouseActionMenuItem* items, int count,
    const InterfaceFrmId frames[][2])
{
    // Fallout appends Cancel to every list. The centre already serves that role.
    if (count > 0 && items[count - 1] == GAME_MOUSE_ACTION_MENU_ITEM_CANCEL) --count;
    int width = windowGetWidth(gIsoWindow);
    int height = std::min(windowGetHeight(gIsoWindow), screenGetVisibleHeight());
    if (count <= 0 || width < kSize || height < kSize) return -1;
    int left = std::clamp(x - kCenter, 0, width - kSize);
    int top = std::clamp(y - kCenter, 0, height - kSize);
    int win = windowCreate(left, top, kSize, kSize, COLOR_BLACK, WINDOW_MOVE_ON_TOP);
    if (win == -1) return -1;

    ActionWheel wheel(count);
    activeWheel = &wheel;
    cancelled = false;
    int drawn = -2;
    while (primaryDown && _game_user_wants_to_quit == GAME_QUIT_REQUEST_NONE) {
        if (drawn != wheel.selected) {
            drawn = wheel.selected;
            drawWheel(win, left, top, items, count, drawn, frames);
        }
        scheduler.finishUpdate();
        int key = inputGetInput();
        if (key == KEY_ESCAPE) cancelled = true;
        if (key == KEY_ARROW_LEFT || key == KEY_ARROW_UP) wheel.step(-1);
        if (key == KEY_ARROW_RIGHT || key == KEY_ARROW_DOWN) wheel.step(1);
        if (cancelled) wheel.selected = -1;
    }
    activeWheel = nullptr;
    windowDestroy(win);
    return cancelled || _game_user_wants_to_quit != GAME_QUIT_REQUEST_NONE ? -1 : wheel.selected;
}

void controllerCycleTarget(Object** actors, int count, int direction)
{
    if (!actors || !gDude || gameMouseGetMode() != GAME_MOUSE_MODE_CROSSHAIR) return;
    Object* current = gameMouseGetObjectUnderCursor(OBJ_TYPE_CRITTER, false, gElevation);
    int start = direction > 0 ? -1 : 0;
    for (int i = 0; i < count; ++i) {
        if (actors[i] == current) start = i;
    }
    for (int step = 1; step <= count; ++step) {
        auto* actor = actors[(start + direction * step + count) % count];
        if (!actor || actor == current || actor == gDude || actor->elevation != gElevation
            || (actor->flags & OBJECT_HIDDEN) || objectIsPartyMember(actor)
            || actor->data.critter.combat.team == gDude->data.critter.combat.team
            || (actor->data.critter.combat.results & (DAM_DEAD | DAM_KNOCKED_OUT))) continue;

        Rect rect;
        objectGetRect(actor, &rect);
        int x = (rect.left + rect.right) / 2;
        int y = (rect.top + rect.bottom) / 2;
        if (x < 0 || x >= screenGetWidth() || y < 0 || y >= screenGetVisibleHeight()) continue;
        if (_combat_is_shot_blocked(gDude, gDude->tile, actor->tile, actor, nullptr)) continue;
        if (_square_roof_intersect(x, y, gElevation) && _obj_intersects_with(gEgg, x, y) == 0) continue;

        // The middle of a sprite can be transparent or covered by another actor.
        int oldX, oldY;
        mouseGetPosition(&oldX, &oldY);
        _mouse_set_position(x, y);
        if (gameMouseGetObjectUnderCursor(OBJ_TYPE_CRITTER, false, gElevation) != actor) {
            _mouse_set_position(oldX, oldY);
            continue;
        }
        mouseDeviceSetLogicalPosition(x, y);
        return;
    }
}
} // namespace fallout
