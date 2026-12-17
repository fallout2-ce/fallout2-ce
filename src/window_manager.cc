#include "window_manager.h"

#include <string.h>

#include <algorithm>

#include <SDL.h>

#include "color.h"
#include "db.h"
#include "debug.h"
#include "dinput.h"
#include "draw.h"
#include "input.h"
#include "memory.h"
#include "mouse.h"
#include "palette.h"
#include "scheduler.h"
#include "svga.h"
#include "test_agent.h"
#include "text_font.h"
#include "win32.h"
#include "window_manager_private.h"

namespace fallout {

#define MAX_WINDOW_COUNT (50)

// The maximum number of button groups.
#define BUTTON_GROUP_LIST_CAPACITY (64)

static void windowFree(int win);
static void _win_buffering(bool bufferWindows);
static void _win_move(int win_index, int x, int y);
static void _win_clip(Window* window, RectListNode** rect);
static void win_drag(int win);
static void _refresh_all(Rect* rect, unsigned char* dest);
static Button* buttonGetButton(int btn, Window** out_win);
static Button* buttonCreateInternal(int win, int x, int y, int width, int height, int mouseEnterEventCode, int mouseExitEventCode, int mouseDownEventCode, int mouseUpEventCode, ButtonFlags flags, unsigned char* up, unsigned char* dn, unsigned char* hover);
static int _GNW_check_buttons(Window* window, int* keyCodePtr);
static bool _button_under_mouse(Button* button, Rect* rect);
static void buttonFree(Button* ptr);
static int button_new_id();
static int _win_group_check_buttons(int buttonCount, int* btns, int maxChecked, RadioButtonCallback* func);
static int _button_check_group(Button* button);
static void _button_draw(Button* button, Window* window, unsigned char* data, bool draw, Rect* bound, bool sound);
static void _GNW_button_refresh(Window* window, Rect* rect);

// 0x50FA30 path_patches
static char _path_patches[] = "";

// 0x51E3D8 GNW95_already_running
static bool _GNW95_already_running = false;

#ifdef _WIN32
// 0x51E3DC GNW95_title_mutex
static HANDLE _GNW95_title_mutex = INVALID_HANDLE_VALUE;
#endif

// 0x51E3E0 GNW_win_init_flag
bool gWindowSystemInitialized = false;

// 0x51E3E4 GNW_wcolor
int _GNW_wcolor[6] = {
    0,
    0,
    0,
    0,
    0,
    0,
};

// 0x51E3FC screen_buffer
static unsigned char* _screen_buffer = nullptr;

// 0x51E400 insideWinExit
static bool _insideWinExit = false;

// 0x51E404 last_button_winID
static int _last_button_winID = -1;

// 0x6ADD90 window_index
static int gWindowIndexes[MAX_WINDOW_COUNT];

// 0x6ADE58 window
static Window* gWindows[MAX_WINDOW_COUNT];

// 0x6ADF20 video_reset
static VideoSystemExitProc* gVideoSystemExitProc;

// 0x6ADF24 num_windows
static int gWindowsLength;

// 0x6ADF28 window_flags
static WindowFlags _window_flags;

// 0x6ADF2C buffering
static bool _buffering = false;

// 0x6ADF30 bk_color
static Color _bk_color;

// 0x6ADF34 video_set
static VideoSystemInitProc* gVideoSystemInitProc;

// 0x6ADF38 doing_refresh_all
static int _doing_refresh_all;

// 0x6ADF3C GNW_texture
static void* _GNW_texture;

// 0x6ADF40 btn_grp
static ButtonGroup gButtonGroups[BUTTON_GROUP_LIST_CAPACITY];

// 0x4D5C30
WindowManagerErr windowManagerInit(VideoSystemInitProc* videoSystemInitProc, VideoSystemExitProc* videoSystemExitProc, WindowManagerInitFlags flags)
{
#ifdef _WIN32
    CloseHandle(GNW95_mutex);
    GNW95_mutex = INVALID_HANDLE_VALUE;
#endif

    if (_GNW95_already_running) {
        return WINDOW_MANAGER_ERR_ALREADY_RUNNING;
    }

#ifdef _WIN32
    if (!testAgentIsActive() && _GNW95_title_mutex == INVALID_HANDLE_VALUE) {
        return WINDOW_MANAGER_ERR_TITLE_NOT_SET;
    }
#endif

    if (gWindowSystemInitialized) {
        return WINDOW_MANAGER_ERR_WINDOW_SYSTEM_ALREADY_INITIALIZED;
    }

    for (int index = 0; index < MAX_WINDOW_COUNT; index++) {
        gWindowIndexes[index] = -1;
    }

    if (db_total() == 0) {
        if (dbOpen(nullptr, _path_patches) == -1) {
            return WINDOW_MANAGER_ERR_INITIALIZING_DEFAULT_DATABASE;
        }
    }

    if (textFontsInit() == -1) {
        return WINDOW_MANAGER_ERR_INITIALIZING_TEXT_FONTS;
    }

    _get_start_mode_();

    gVideoSystemInitProc = videoSystemInitProc;
    gVideoSystemExitProc = directInputFree;

    int rc = videoSystemInitProc();
    if (rc == -1) {
        if (gVideoSystemExitProc != nullptr) {
            gVideoSystemExitProc();
        }

        return WINDOW_MANAGER_ERR_INITIALIZING_VIDEO_MODE;
    }

    if (rc == 8) {
        return WINDOW_MANAGER_ERR_8;
    }

    if (flags & WINDOW_MANAGER_INIT_FLAG_BUFFERED) {
        _screen_buffer = (unsigned char*)internal_malloc(static_cast<size_t>(_scr_size.bottom - _scr_size.top + 1) * (_scr_size.right - _scr_size.left + 1));
        if (_screen_buffer == nullptr) {
            if (gVideoSystemExitProc != nullptr) {
                gVideoSystemExitProc();
            } else {
                directDrawFree();
            }

            return WINDOW_MANAGER_ERR_NO_MEMORY;
        }
        // Enable buffering since we successfully allocated a buffer
        _buffering = true;
    }

    _doing_refresh_all = 0;

    if (!_initColors()) {
        unsigned char* palette = (unsigned char*)internal_malloc(768);
        if (palette == nullptr) {
            if (gVideoSystemExitProc != nullptr) {
                gVideoSystemExitProc();
            } else {
                directDrawFree();
            }

            if (_screen_buffer != nullptr) {
                internal_free(_screen_buffer);
            }

            return WINDOW_MANAGER_ERR_NO_MEMORY;
        }

        bufferFill(palette, 768, 1, 768, COLOR_FIRST);

        // TODO: Incomplete.
        // _colorBuildColorTable(_getSystemPalette(), palette);

        internal_free(palette);
    }

    _GNW_debug_init();

    if (inputInit() == -1) {
        return WINDOW_MANAGER_ERR_INITIALIZING_INPUT;
    }

    _GNW_intr_init();

    Window* window = gWindows[0] = (Window*)internal_malloc(sizeof(*window));
    if (window == nullptr) {
        if (gVideoSystemExitProc != nullptr) {
            gVideoSystemExitProc();
        } else {
            directDrawFree();
        }

        if (_screen_buffer != nullptr) {
            internal_free(_screen_buffer);
        }

        return WINDOW_MANAGER_ERR_NO_MEMORY;
    }

    window->id = 0;
    window->flags = WINDOW_NONE;
    window->rect.left = _scr_size.left;
    window->rect.top = _scr_size.top;
    window->rect.right = _scr_size.right;
    window->rect.bottom = _scr_size.bottom;
    window->width = _scr_size.right - _scr_size.left + 1;
    window->height = _scr_size.bottom - _scr_size.top + 1;
    window->tx = 0;
    window->ty = 0;
    window->buffer = nullptr;
    window->overlayBuffer = nullptr;
    window->buttonListHead = nullptr;
    window->hoveredButton = nullptr;
    window->clickedButton = nullptr;
    window->menuBar = nullptr;

    gWindowsLength = 1;
    gWindowSystemInitialized = 1;
    _GNW_wcolor[3] = 21140;
    _GNW_wcolor[4] = 32747;
    _GNW_wcolor[5] = 31744;
    gWindowIndexes[0] = 0;
    _GNW_texture = nullptr;
    _bk_color = COLOR_FIRST;
    _GNW_wcolor[0] = 10570;

    _window_flags = WINDOW_NONE;
    if (flags & WINDOW_MANAGER_INIT_FLAG_BUFFERED) {
        _window_flags = WINDOW_USE_DEFAULTS;
    }

    _GNW_wcolor[2] = 8456;
    _GNW_wcolor[1] = 15855;

    atexit(windowManagerExit);

    return WINDOW_MANAGER_OK;
}

// 0x4D616C
void windowManagerExit(void)
{
    if (!_insideWinExit) {
        _insideWinExit = true;
        if (gWindowSystemInitialized) {
            _GNW_intr_exit();

            for (int index = gWindowsLength - 1; index >= 0; index--) {
                windowFree(gWindows[index]->id);
            }

            if (_GNW_texture != nullptr) {
                internal_free(_GNW_texture);
            }

            if (_screen_buffer != nullptr) {
                internal_free(_screen_buffer);
            }

            if (gVideoSystemExitProc != nullptr) {
                gVideoSystemExitProc();
            }

            inputExit();
            _GNW_rect_exit();
            textFontsExit();
            _colorsClose();

            SDL_DestroyWindow(gSdlWindow);

            gWindowSystemInitialized = false;

#ifdef _WIN32
            CloseHandle(_GNW95_title_mutex);
            _GNW95_title_mutex = INVALID_HANDLE_VALUE;
#endif
        }
        _insideWinExit = false;
    }
}

// win_add
// 0x4D6238
int windowCreate(int x, int y, int width, int height, ColorWithFlags color, WindowFlags flags)
{
    int topWindowIndex;
    int insertionIndex;
    int shiftIndex;
    Window* tmp;

    if (!gWindowSystemInitialized) {
        return -1;
    }

    if (gWindowsLength == MAX_WINDOW_COUNT) {
        return -1;
    }

    if (width > rectGetWidth(&_scr_size)) {
        return -1;
    }

    if (height > rectGetHeight(&_scr_size)) {
        return -1;
    }

    Window* window = gWindows[gWindowsLength] = (Window*)internal_malloc(sizeof(*window));
    if (window == nullptr) {
        return -1;
    }

    window->buffer = (unsigned char*)internal_malloc(static_cast<size_t>(width) * height);
    if (window->buffer == nullptr) {
        internal_free(window);
        return -1;
    }

    int id = 1;
    while (windowGetWindow(id) != nullptr) {
        id++;
    }

    window->id = id;

    if ((flags & WINDOW_USE_DEFAULTS) != 0) {
        flags |= _window_flags;
    }

    window->width = width;
    window->height = height;
    window->flags = flags;
    window->tx = rand() & 0xFFFE;
    window->ty = rand() & 0xFFFE;

    if (color == COLOR_COUNT) {
        if (_GNW_texture == nullptr) {
            color = _colorTable[_GNW_wcolor[0]] | DRAW_TEXT_FLAG_NONE;
        }
    } else if ((color & 0xFF00) != 0) {
        int colorIndex = (color & COLOR_LAST) - 1;
        color = _colorTable[_GNW_wcolor[colorIndex]] | static_cast<DrawTextFlags>(color & ~0xFFFF);
    }

    window->overlayBuffer = nullptr;
    window->buttonListHead = nullptr;
    window->hoveredButton = nullptr;
    window->clickedButton = nullptr;
    window->menuBar = nullptr;
    window->blitProc = blitBufferToBufferTrans;
    window->color = color;
    gWindowIndexes[id] = gWindowsLength;
    gWindowsLength++;

    windowFill(id, 0, 0, width, height, color);

    window->flags |= WINDOW_HIDDEN;
    _win_move(id, x, y);
    window->flags = flags;

    if ((flags & WINDOW_MOVE_ON_TOP) == 0) {
        topWindowIndex = gWindowsLength - 2;
        while (topWindowIndex > 0) {
            if (!(gWindows[topWindowIndex]->flags & WINDOW_MOVE_ON_TOP)) {
                break;
            }
            topWindowIndex--;
        }

        if (topWindowIndex != gWindowsLength - 2) {
            insertionIndex = topWindowIndex + 1;
            shiftIndex = gWindowsLength - 1;
            while (shiftIndex > insertionIndex) {
                tmp = gWindows[shiftIndex - 1];
                gWindows[shiftIndex] = tmp;
                gWindowIndexes[tmp->id] = shiftIndex;
                shiftIndex--;
            }

            gWindows[insertionIndex] = window;
            gWindowIndexes[id] = insertionIndex;
        }
    }

    return id;
}

// win_remove
void windowCreateOverlay(int win)
{
    Window* window = windowGetWindow(win);
    if (window == nullptr || window->overlayBuffer != nullptr) {
        return;
    }
    size_t size = static_cast<size_t>(window->width) * static_cast<size_t>(window->height);
    window->overlayBuffer = static_cast<unsigned char*>(internal_malloc(size));
    if (window->overlayBuffer != nullptr) {
        memset(window->overlayBuffer, 0, size);
    }
}

void windowDestroyOverlay(int win)
{
    Window* window = windowGetWindow(win);
    if (window == nullptr || window->overlayBuffer == nullptr) {
        return;
    }
    internal_free(window->overlayBuffer);
    window->overlayBuffer = nullptr;
    windowRefresh(win);
}

void windowClearOverlay(int win, const Rect* rect)
{
    Window* window = windowGetWindow(win);
    if (window == nullptr || window->overlayBuffer == nullptr) {
        return;
    }
    if (rect == nullptr) {
        memset(window->overlayBuffer, 0, static_cast<size_t>(window->width) * static_cast<size_t>(window->height));
        windowRefresh(win);
        return;
    }
    int left = std::max(0, rect->left);
    int top = std::max(0, rect->top);
    int right = std::min(window->width, rect->left + rect->right);
    int bottom = std::min(window->height, rect->top + rect->bottom);
    if (left < right && top < bottom) {
        for (int y = top; y < bottom; y++) {
            memset(window->overlayBuffer + y * window->width + left, 0, static_cast<size_t>(right - left));
        }
        windowRefresh(win);
    }
}

unsigned char* windowGetOverlayBuffer(int win)
{
    Window* window = windowGetWindow(win);
    return window != nullptr ? window->overlayBuffer : nullptr;
}

// 0x4D6468
void windowDestroy(int win)
{
    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return;
    }

    if (window == nullptr) {
        return;
    }

    Rect rect;
    rectCopy(&rect, &(window->rect));

    int windowIndex = gWindowIndexes[window->id];
    windowFree(win);

    gWindowIndexes[win] = -1;

    for (int index = windowIndex; index < gWindowsLength - 1; index++) {
        gWindows[index] = gWindows[index + 1];
        gWindowIndexes[gWindows[index]->id] = index;
    }

    gWindowsLength--;

    // NOTE: Uninline.
    windowRefreshAll(&rect);
}

// 0x4D650C
void windowFree(int win)
{
    Window* window = windowGetWindow(win);
    if (window == nullptr) {
        return;
    }

    if (window->buffer != nullptr) {
        internal_free(window->buffer);
    }

    if (window->overlayBuffer != nullptr) {
        internal_free(window->overlayBuffer);
        window->overlayBuffer = nullptr;
    }

    if (window->menuBar != nullptr) {
        internal_free(window->menuBar);
    }

    Button* curr = window->buttonListHead;
    while (curr != nullptr) {
        Button* next = curr->next;
        buttonFree(curr);
        curr = next;
    }

    internal_free(window);
}

// 0x4D6558
void _win_buffering(bool bufferWindows)
{
    if (_screen_buffer != nullptr) {
        _buffering = bufferWindows;
    }
}

// 0x4D6568
void windowDrawBorder(int win)
{
    if (!gWindowSystemInitialized) {
        return;
    }

    Window* window = windowGetWindow(win);
    if (window == nullptr) {
        return;
    }

    _lighten_buf(window->buffer + 5, window->width - 10, 5, window->width);
    _lighten_buf(window->buffer, 5, window->height, window->width);
    _lighten_buf(window->buffer + window->width - 5, 5, window->height, window->width);
    _lighten_buf(window->buffer + window->width * (window->height - 5) + 5, window->width - 10, 5, window->width);

    bufferDrawRect(window->buffer, window->width, 0, 0, window->width - 1, window->height - 1, COLOR_BLACK);

    bufferDrawRectShadowed(window->buffer, window->width, 1, 1, window->width - 2, window->height - 2, _colorTable[_GNW_wcolor[1]], _colorTable[_GNW_wcolor[2]]);
    bufferDrawRectShadowed(window->buffer, window->width, 5, 5, window->width - 6, window->height - 6, _colorTable[_GNW_wcolor[2]], _colorTable[_GNW_wcolor[1]]);
}

// 0x4D684C
void windowDrawText(int win, const char* str, int maxWidth, int x, int y, ColorWithFlags color)
{
    unsigned char* buf;
    ColorWithFlags textColor;

    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return;
    }

    if (window == nullptr) {
        return;
    }

    if (maxWidth == 0) {
        if (color & DRAW_TEXT_FLAG_MONOSPACED) {
            maxWidth = fontGetMonospacedStringWidth(str);
        } else {
            maxWidth = fontGetStringWidth(str);
        }
    }

    if (maxWidth + x > window->width) {
        if (!(color & DRAW_TEXT_FLAG_OVERFLOW)) {
            return;
        }

        maxWidth = window->width - x;
    }

    buf = window->buffer + x + y * window->width;

    if (fontGetLineHeight() + y > window->height) {
        return;
    }

    if (!(color & DRAW_TEXT_FLAG_NO_BG)) {
        if (window->color == COLOR_COUNT && _GNW_texture != nullptr) {
            _buf_texture(buf, maxWidth, fontGetLineHeight(), window->width, _GNW_texture, window->tx + x, window->ty + y);
        } else {
            bufferFill(buf, maxWidth, fontGetLineHeight(), window->width, static_cast<Color>(window->color & COLOR_LAST));
        }
    }

    if ((color & 0xFF00) != 0) {
        int colorIndex = (color & COLOR_LAST) - 1;
        textColor = _colorTable[_GNW_wcolor[colorIndex]] | static_cast<DrawTextFlags>(color & ~0xFFFF);
    } else {
        textColor = color;
    }

    fontDrawText(buf, str, maxWidth, window->width, textColor);

    if (color & DRAW_TEXT_FLAG_REFRESH) {
        // TODO: Check.
        Rect rect;
        rect.left = window->rect.left + x;
        rect.top = window->rect.top + y;
        rect.right = rect.left + maxWidth;
        rect.bottom = rect.top + fontGetLineHeight();
        _GNW_win_refresh(window, &rect, nullptr);
    }
}

// 0x4D6B24
void windowDrawLine(int win, int left, int top, int right, int bottom, ColorWithFlags color)
{
    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return;
    }

    if (window == nullptr) {
        return;
    }

    if ((color & 0xFF00) != 0) {
        int colorIndex = (color & COLOR_LAST) - 1;
        color = _colorTable[_GNW_wcolor[colorIndex]] | static_cast<DrawTextFlags>((color & ~0xFFFF));
    }

    bufferDrawLine(window->buffer, window->width, left, top, right, bottom, static_cast<Color>(color & COLOR_LAST));
}

// 0x4D6B88
void windowDrawRect(int win, int left, int top, int right, int bottom, ColorWithFlags color)
{
    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return;
    }

    if (window == nullptr) {
        return;
    }

    if ((color & 0xFF00) != 0) {
        int colorIndex = (color & COLOR_LAST) - 1;
        color = _colorTable[_GNW_wcolor[colorIndex]] | static_cast<DrawTextFlags>((color & ~0xFFFF));
    }

    if (right < left) {
        int tmp = left;
        left = right;
        right = tmp;
    }

    if (bottom < top) {
        int tmp = top;
        top = bottom;
        bottom = tmp;
    }

    bufferDrawRect(window->buffer, window->width, left, top, right, bottom, static_cast<Color>(color & COLOR_LAST));
}

// 0x4D6CC8
void windowFill(int win, int x, int y, int width, int height, ColorWithFlags color)
{
    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return;
    }

    if (window == nullptr) {
        return;
    }

    if (color == COLOR_COUNT) {
        if (_GNW_texture != nullptr) {
            _buf_texture(window->buffer + window->width * y + x, width, height, window->width, _GNW_texture, x + window->tx, y + window->ty);
        } else {
            color = _colorTable[_GNW_wcolor[0]] | DRAW_TEXT_FLAG_NONE;
        }
    } else if ((color & 0xFF00) != 0) {
        int colorIndex = (color & COLOR_LAST) - 1;
        color = _colorTable[_GNW_wcolor[colorIndex]] | static_cast<DrawTextFlags>(color & ~0xFFFF);
    }

    if (color < COLOR_COUNT) {
        bufferFill(window->buffer + window->width * y + x, width, height, window->width, static_cast<Color>(color & COLOR_LAST));
    }
}

// 0x4D6DAC
void windowShow(int win)
{
    Window* window = windowGetWindow(win);
    int index = gWindowIndexes[window->id];

    if (!gWindowSystemInitialized) {
        return;
    }

    if ((window->flags & WINDOW_HIDDEN) != WINDOW_NONE) {
        window->flags &= ~WINDOW_HIDDEN;
        if (index == gWindowsLength - 1) {
            _GNW_win_refresh(window, &(window->rect), nullptr);
        }
    }

    if (index < gWindowsLength - 1 && (window->flags & WINDOW_DONT_MOVE_TOP) == 0) {
        while (index < gWindowsLength - 1) {
            Window* nextWindow = gWindows[index + 1];
            if ((window->flags & WINDOW_MOVE_ON_TOP) == 0 && (nextWindow->flags & WINDOW_MOVE_ON_TOP) != 0) {
                break;
            }

            gWindows[index] = nextWindow;
            gWindowIndexes[nextWindow->id] = index;
            index++;
        }

        gWindows[index] = window;
        gWindowIndexes[window->id] = index;
        _GNW_win_refresh(window, &(window->rect), nullptr);
    } else {
        // SFALL: Fix for the window with the "DontMoveTop" flag not being
        // redrawn after the show function call if it is not the topmost
        // one.
        _GNW_win_refresh(window, &(window->rect), nullptr);
    }
}

// 0x4D6E64
void windowHide(int win)
{
    if (!gWindowSystemInitialized) {
        return;
    }

    Window* window = windowGetWindow(win);
    if (window == nullptr) {
        return;
    }

    if ((window->flags & WINDOW_HIDDEN) == 0) {
        window->flags |= WINDOW_HIDDEN;
        _refresh_all(&(window->rect), nullptr);
    }
}

// 0x4D6EA0
void _win_move(int win, int x, int y)
{
    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return;
    }

    if (window == nullptr) {
        return;
    }

    Rect rect;
    rectCopy(&rect, &(window->rect));

    if (x < 0) {
        x = 0;
    }

    if (y < 0) {
        y = 0;
    }

    if ((window->flags & WINDOW_MANAGED) != 0) {
        x += 2;
    }

    if (x + window->width - 1 > _scr_size.right) {
        x = _scr_size.right - window->width + 1;
    }

    if (y + window->height - 1 > _scr_size.bottom) {
        y = _scr_size.bottom - window->height + 1;
    }

    if ((window->flags & WINDOW_MANAGED) != 0) {
        // TODO: Not sure what this means.
        x &= ~0x03; // truncates x to a multiple of 4 pixels
    }

    window->rect.left = x;
    window->rect.top = y;
    window->rect.right = window->width + x - 1;
    window->rect.bottom = window->height + y - 1;

    if ((window->flags & WINDOW_HIDDEN) == 0) {
        _GNW_win_refresh(window, &(window->rect), nullptr);

        if (gWindowSystemInitialized) {
            _refresh_all(&rect, nullptr);
        }
    }
}

// 0x4D6F5C
void windowRefresh(int win)
{
    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return;
    }

    if (window == nullptr) {
        return;
    }

    _GNW_win_refresh(window, &(window->rect), nullptr);
}

// 0x4D6F80
void windowRefreshRect(int win, const Rect* rect)
{
    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return;
    }

    if (window == nullptr) {
        return;
    }

    Rect newRect;
    rectCopy(&newRect, rect);
    rectOffset(&newRect, window->rect.left, window->rect.top);

    _GNW_win_refresh(window, &newRect, nullptr);
}

// 0x4D6FD8
void _GNW_win_refresh(Window* window, Rect* rect, unsigned char* dest)
{
    RectListNode *refreshRectList, *clipRect, *screenRect, *nextRect;
    int dest_pitch;

    // TODO: Get rid of this.
    dest_pitch = 0;

    if ((window->flags & WINDOW_HIDDEN) != 0) {
        return;
    }

    // CE: original code seems to have had special code for handling non-refresh-all for transparent updates, but it was incomplete and removed

    // Initial rectangle list node representing the intersection of window and refresh areas
    if ((window->flags & WINDOW_TRANSPARENT) && _buffering && !_doing_refresh_all) {
        Rect dirtyRect = window->rect;
        windowRefreshAll(&dirtyRect);
        return;
    } else {
        refreshRectList = _rect_malloc();
        if (refreshRectList == nullptr) {
            return;
        }

        refreshRectList->next = nullptr;

        refreshRectList->rect.left = std::max(window->rect.left, rect->left);
        refreshRectList->rect.top = std::max(window->rect.top, rect->top);
        refreshRectList->rect.right = std::min(window->rect.right, rect->right);
        refreshRectList->rect.bottom = std::min(window->rect.bottom, rect->bottom);

        if (refreshRectList->rect.right >= refreshRectList->rect.left && refreshRectList->rect.bottom >= refreshRectList->rect.top) {
            if (dest) {
                dest_pitch = rect->right - rect->left + 1;
            }

            // computes clip boundaries for this window, considering all windows higher in z-index
            _win_clip(window, &refreshRectList);

            if (window->id) {
                // loop through all clip rectangles blitting to dest or screen
                clipRect = refreshRectList;
                while (clipRect) {
                    _GNW_button_refresh(window, &(clipRect->rect));

                    if (dest) {
                        if (_buffering && (window->flags & WINDOW_TRANSPARENT)) {
                            // window->blitProc is always blitBufferToBufferTrans
                            window->blitProc(window->buffer + clipRect->rect.left - window->rect.left + (clipRect->rect.top - window->rect.top) * window->width,
                                clipRect->rect.right - clipRect->rect.left + 1,
                                clipRect->rect.bottom - clipRect->rect.top + 1,
                                window->width,
                                dest + dest_pitch * (clipRect->rect.top - rect->top) + clipRect->rect.left - rect->left,
                                dest_pitch);
                        } else {
                            blitBufferToBuffer(
                                window->buffer + clipRect->rect.left - window->rect.left + (clipRect->rect.top - window->rect.top) * window->width,
                                clipRect->rect.right - clipRect->rect.left + 1,
                                clipRect->rect.bottom - clipRect->rect.top + 1,
                                window->width,
                                dest + dest_pitch * (clipRect->rect.top - rect->top) + clipRect->rect.left - rect->left,
                                dest_pitch);
                        }
                        if (window->overlayBuffer != nullptr) {
                            blitBufferToBufferTrans(
                                window->overlayBuffer + clipRect->rect.left - window->rect.left + (clipRect->rect.top - window->rect.top) * window->width,
                                clipRect->rect.right - clipRect->rect.left + 1,
                                clipRect->rect.bottom - clipRect->rect.top + 1,
                                window->width,
                                dest + dest_pitch * (clipRect->rect.top - rect->top) + clipRect->rect.left - rect->left,
                                dest_pitch);
                        }
                    } else {
                        if (_buffering) {
                            if (window->flags & WINDOW_TRANSPARENT) {
                                window->blitProc(
                                    window->buffer + clipRect->rect.left - window->rect.left + (clipRect->rect.top - window->rect.top) * window->width,
                                    clipRect->rect.right - clipRect->rect.left + 1,
                                    clipRect->rect.bottom - clipRect->rect.top + 1,
                                    window->width,
                                    _screen_buffer + clipRect->rect.top * (_scr_size.right - _scr_size.left + 1) + clipRect->rect.left,
                                    _scr_size.right - _scr_size.left + 1);
                            } else {
                                blitBufferToBuffer(
                                    window->buffer + clipRect->rect.left - window->rect.left + (clipRect->rect.top - window->rect.top) * window->width,
                                    clipRect->rect.right - clipRect->rect.left + 1,
                                    clipRect->rect.bottom - clipRect->rect.top + 1,
                                    window->width,
                                    _screen_buffer + clipRect->rect.top * (_scr_size.right - _scr_size.left + 1) + clipRect->rect.left,
                                    _scr_size.right - _scr_size.left + 1);
                            }
                            if (window->overlayBuffer != nullptr) {
                                blitBufferToBufferTrans(
                                    window->overlayBuffer + clipRect->rect.left - window->rect.left + (clipRect->rect.top - window->rect.top) * window->width,
                                    clipRect->rect.right - clipRect->rect.left + 1,
                                    clipRect->rect.bottom - clipRect->rect.top + 1,
                                    window->width,
                                    _screen_buffer + clipRect->rect.top * (_scr_size.right - _scr_size.left + 1) + clipRect->rect.left,
                                    _scr_size.right - _scr_size.left + 1);
                            }
                        } else {
                            _scr_blit(
                                window->buffer + clipRect->rect.left - window->rect.left + (clipRect->rect.top - window->rect.top) * window->width,
                                window->width,
                                clipRect->rect.bottom - clipRect->rect.top + 1,
                                0,
                                0,
                                clipRect->rect.right - clipRect->rect.left + 1,
                                clipRect->rect.bottom - clipRect->rect.top + 1,
                                clipRect->rect.left,
                                clipRect->rect.top);
                        }
                    }

                    clipRect = clipRect->next;
                }
            } else {
                // this is special window 0 with no window->buffer, so we fill the rectangles with the background color
                RectListNode* clipRect = refreshRectList;
                while (clipRect != nullptr) {
                    int width = clipRect->rect.right - clipRect->rect.left + 1;
                    int height = clipRect->rect.bottom - clipRect->rect.top + 1;
                    unsigned char* buf = (unsigned char*)internal_malloc(static_cast<size_t>(width) * height);
                    if (buf != nullptr) {
                        bufferFill(buf, width, height, width, _bk_color);
                        if (dest_pitch != 0) {
                            blitBufferToBuffer(
                                buf,
                                width,
                                height,
                                width,
                                dest + dest_pitch * (clipRect->rect.top - rect->top) + clipRect->rect.left - rect->left,
                                dest_pitch);
                        } else {
                            if (_buffering) {
                                blitBufferToBuffer(buf,
                                    width,
                                    height,
                                    width,
                                    _screen_buffer + static_cast<size_t>(clipRect->rect.top) * (_scr_size.right - _scr_size.left + 1) + clipRect->rect.left,
                                    _scr_size.right - _scr_size.left + 1);
                            } else {
                                _scr_blit(buf, width, height, 0, 0, width, height, clipRect->rect.left, clipRect->rect.top);
                            }
                        }

                        internal_free(buf);
                    }
                    clipRect = clipRect->next;
                }
            }

            screenRect = refreshRectList;
            while (screenRect) {
                nextRect = screenRect->next;

                // if double-buffering, copy double buffer to screen
                if (_buffering && !dest) {
                    _scr_blit(
                        _screen_buffer + screenRect->rect.left + (_scr_size.right - _scr_size.left + 1) * screenRect->rect.top,
                        _scr_size.right - _scr_size.left + 1,
                        screenRect->rect.bottom - screenRect->rect.top + 1,
                        0,
                        0,
                        screenRect->rect.right - screenRect->rect.left + 1,
                        screenRect->rect.bottom - screenRect->rect.top + 1,
                        screenRect->rect.left,
                        screenRect->rect.top);
                }

                _rect_free(screenRect); // this is where we clean up the main linkedList

                screenRect = nextRect;
            }
        } else {
            _rect_free(refreshRectList);
        }
    }
}

// 0x4D759C
void windowRefreshAll(Rect* rect)
{
    if (gWindowSystemInitialized) {
        _refresh_all(rect, nullptr);
    }
}

// 0x4D75B0
void _win_clip(Window* currentWindow, RectListNode** rectListNodePtr)
{
    for (int index = gWindowIndexes[currentWindow->id] + 1; index < gWindowsLength; index++) {
        if (*rectListNodePtr == nullptr) {
            break;
        }

        Window* window = gWindows[index];
        if (!(window->flags & WINDOW_HIDDEN)) {
            if (!_buffering || !(window->flags & WINDOW_TRANSPARENT)) {
                _rect_clip_list(rectListNodePtr, &(window->rect));
            } else {
                if (!_doing_refresh_all) {
                    _GNW_win_refresh(window, &(window->rect), nullptr);
                    _rect_clip_list(rectListNodePtr, &(window->rect));
                }
            }
        }
    }
}

// 0x4D765C
void win_drag(int win)
{
    Window* window = windowGetWindow(win);
    int dx = 0;
    int dy = 0;
    int mx;
    int my;

    if (!gWindowSystemInitialized) {
        return;
    }

    if (window == nullptr) {
        return;
    }

    windowShow(win);

    Rect rect = window->rect;

    tickersExecute();

    _mouse_info();

    while ((mouseGetEvent() & MouseButtonEvent::AnyButtonUp) == MouseButtonEvent::None) {
        if (dx != 0 || dy != 0) {
            window->rect.left += dx;
            window->rect.top += dy;
            window->rect.right += dx;
            window->rect.bottom += dy;
            _GNW_win_refresh(window, &(window->rect), nullptr);

            RectListNode* rectListNode = rect_clip(&rect, &(window->rect));
            while (rectListNode != nullptr) {
                RectListNode* next = rectListNode->next;

                // NOTE: Uninline.
                windowRefreshAll(&(rectListNode->rect));

                _rect_free(rectListNode);
                rectListNode = next;
            }

            rect = window->rect;
        }

        mouseGetPosition(&mx, &my);
        tickersExecute();

        _mouse_info();

        dx = mx;
        dy = my;
        mouseGetPosition(&mx, &my);

        dx = mx - dx;
        dy = my - dy;

        if (dx + window->rect.left < _scr_size.left) {
            dx = _scr_size.left - window->rect.left;
        }

        if (dx + window->rect.right > _scr_size.right) {
            dx = _scr_size.right - window->rect.right;
        }

        if (dy + window->rect.top < _scr_size.top) {
            dy = _scr_size.top - window->rect.top;
        }

        if (dy + window->rect.bottom > _scr_size.bottom) {
            dy = _scr_size.bottom - window->rect.bottom;
        }

        scheduler.finishUpdate();
    }

    if ((window->flags & WINDOW_MANAGED) != 0 && (window->rect.left & 3) != 0) {
        // move to a x-pixel multiple of 4
        _win_move(window->id, window->rect.left, window->rect.top);
    }
}

// 0x4D7814
void _refresh_all(Rect* rect, unsigned char* dest)
{
    _doing_refresh_all = 1;

    for (int index = 0; index < gWindowsLength; index++) {
        _GNW_win_refresh(gWindows[index], rect, dest);
    }

    _doing_refresh_all = 0;
}

// 0x4D7888
bool windowIsValidWindowId(int win)
{
    return win >= 0 && win < MAX_WINDOW_COUNT;
}

Window* windowGetWindow(int win)
{
    if (!windowIsValidWindowId(win)) {
        return nullptr;
    }

    int index = gWindowIndexes[win];
    if (index == -1) {
        return nullptr;
    }

    return gWindows[index];
}

// win_get_buf
// 0x4D78B0
unsigned char* windowGetBuffer(int win)
{
    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return nullptr;
    }

    if (window == nullptr) {
        return nullptr;
    }

    return window->buffer;
}

Buffer2D windowGetBuffer2D(int win)
{
    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return {};
    }

    if (window == nullptr) {
        return {};
    }
    return { window->buffer, window->width, window->height };
}

// 0x4D78CC
int windowGetAtPoint(int x, int y)
{
    for (int index = gWindowsLength - 1; index >= 0; index--) {
        Window* window = gWindows[index];
        if (x >= window->rect.left && x <= window->rect.right
            && y >= window->rect.top && y <= window->rect.bottom) {
            return window->id;
        }
    }

    return -1;
}

// 0x4D7918
int windowGetWidth(int win)
{
    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return -1;
    }

    if (window == nullptr) {
        return -1;
    }

    return window->width;
}

// 0x4D7934
int windowGetHeight(int win)
{
    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return -1;
    }

    if (window == nullptr) {
        return -1;
    }

    return window->height;
}

// win_get_rect
// 0x4D7950
int windowGetRect(int win, Rect* rect)
{
    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return -1;
    }

    if (window == nullptr) {
        return -1;
    }

    rectCopy(rect, &(window->rect));

    return 0;
}

// 0x4D797C
int _win_check_all_buttons()
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    int keyCode = -1;
    for (int index = gWindowsLength - 1; index >= 1; index--) {
        if (_GNW_check_buttons(gWindows[index], &keyCode) == 0) {
            break;
        }

        if ((gWindows[index]->flags & WINDOW_MODAL) != 0) {
            break;
        }
    }

    return keyCode;
}

// 0x4D79DC
Button* buttonGetButton(int btn, Window** windowPtr)
{
    for (int index = 0; index < gWindowsLength; index++) {
        Window* window = gWindows[index];
        Button* button = window->buttonListHead;
        while (button != nullptr) {
            if (button->id == btn) {
                if (windowPtr != nullptr) {
                    *windowPtr = window;
                }

                return button;
            }
            button = button->next;
        }
    }

    return nullptr;
}

// 0x4D7A34
int _GNW_check_menu_bars(int input)
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    for (int index = gWindowsLength - 1; index >= 1; index--) {
        Window* window = gWindows[index];
        if (window->menuBar != nullptr) {
            for (int pulldownIndex = 0; pulldownIndex < window->menuBar->pulldownsLength; pulldownIndex++) {
                if (input == window->menuBar->pulldowns[pulldownIndex].keyCode) {
                    input = _GNW_process_menu(window->menuBar, pulldownIndex);
                    break;
                }
            }
        }

        if ((window->flags & WINDOW_MODAL) != 0) {
            break;
        }
    }

    return input;
}

// 0x4D69DC
void _win_text(int win, const char* const* fileNameList, int fileNameListLength, int maxWidth, int x, int y, ColorWithFlags color)
{
    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return;
    }

    if (window == nullptr) {
        return;
    }

    int width = window->width;
    unsigned char* ptr = window->buffer + y * width + x;
    int lineHeight = fontGetLineHeight();

    int step = width * lineHeight;
    int separatorTop = lineHeight / 2;
    int separatorBottom = separatorTop + 1;
    int separatorRight = maxWidth - 1;

    for (int index = 0; index < fileNameListLength; index++) {
        const char* fileName = fileNameList[index];
        if (*fileName != '\0') {
            windowDrawText(win, fileName, maxWidth, x, y, color);
        } else {
            if (maxWidth != 0) {
                bufferDrawLine(ptr, width, 0, separatorTop, separatorRight, separatorTop, _colorTable[_GNW_wcolor[2]]);
                bufferDrawLine(ptr, width, 0, separatorBottom, separatorRight, separatorBottom, _colorTable[_GNW_wcolor[1]]);
            }
        }

        ptr += step;
        y += lineHeight;
    }
}

// 0x4D80D8
void programWindowSetTitle(const char* title)
{
    if (title == nullptr) {
        return;
    }

#ifdef _WIN32
    // Test runs may run next to each other and next to a game being played.
    if (!testAgentIsActive() && _GNW95_title_mutex == INVALID_HANDLE_VALUE) {
        _GNW95_title_mutex = CreateMutexA(nullptr, TRUE, title);
        if (GetLastError() != ERROR_SUCCESS) {
            _GNW95_already_running = true;
            return;
        }
    }
#endif

    strncpy(gProgramWindowTitle, title, 256);
    gProgramWindowTitle[256 - 1] = '\0';

    if (gSdlWindow != nullptr) {
        SDL_SetWindowTitle(gSdlWindow, gProgramWindowTitle);
    }
}

// 0x4D8200
bool showMessageBox(const char* text)
{
    debugPrint("showMessageBox: %s\n", text);
    // A system box would block an unattended run. The log line reaches the driver.
    if (testAgentIsActive()) {
        debugPrint("\nshowMessageBox skipped: %s\n", text);
        return true;
    }
    SDL_Cursor* prev = SDL_GetCursor();
    SDL_Cursor* cursor = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_ARROW);
    SDL_SetCursor(cursor);
    SDL_ShowCursor(SDL_ENABLE);
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, nullptr, text, nullptr);
    SDL_ShowCursor(SDL_DISABLE);
    SDL_SetCursor(prev);
    SDL_FreeCursor(cursor);
    return true;
}

// 0x4D8260
int buttonCreate(int win, int x, int y, int width, int height, int mouseEnterEventCode, int mouseExitEventCode, int mouseDownEventCode, int mouseUpEventCode, unsigned char* normal, unsigned char* pressed, unsigned char* hover, ButtonFlags flags)
{
    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return -1;
    }

    if (window == nullptr) {
        return -1;
    }

    if (normal == nullptr && (pressed != nullptr || hover != nullptr)) {
        return -1;
    }

    Button* button = buttonCreateInternal(win, x, y, width, height, mouseEnterEventCode, mouseExitEventCode, mouseDownEventCode, mouseUpEventCode, flags | BUTTON_FLAG_GRAPHIC, normal, pressed, hover);
    if (button == nullptr) {
        return -1;
    }

    _button_draw(button, window, button->normalImage, false, nullptr, false);

    return button->id;
}

int buttonCreateWithFrm(int win, int x, int y,
    int mouseEnterEventCode, int mouseExitEventCode, int mouseDownEventCode, int mouseUpEventCode,
    const InterfaceFrmId& normalId, const InterfaceFrmId& pressedId, const InterfaceFrmId& hoverId, ButtonFlags flags)
{
    FrmImage normalFrm;
    if (!normalFrm.lock(normalId)) return -1;

    int width = normalFrm.getWidth(), height = normalFrm.getHeight();

    FrmImage pressedFrm, hoverFrm;
    pressedFrm.lock(pressedId);
    hoverFrm.lock(hoverId);

    int btnId = buttonCreate(win, x, y, width, height,
        mouseEnterEventCode, mouseExitEventCode,
        mouseDownEventCode, mouseUpEventCode,
        normalFrm.getData(),
        pressedFrm.getData(),
        hoverFrm.getData(),
        flags);
    if (btnId == -1) return -1;

    Button* button = buttonGetButton(btnId, nullptr);
    button->frmImages.push_back(std::move(normalFrm));
    if (pressedFrm.isLocked()) button->frmImages.push_back(std::move(pressedFrm));
    if (hoverFrm.isLocked()) button->frmImages.push_back(std::move(hoverFrm));
    return btnId;
}

int buttonSetDisabledFrm(int btn,
    const InterfaceFrmId& normalId, const InterfaceFrmId& pressedId,
    const InterfaceFrmId& hoverId)
{
    FrmImage normalFrm;
    if (!normalFrm.lock(normalId)) return -1;

    FrmImage pressedFrm, hoverFrm;
    pressedFrm.lock(pressedId);
    hoverFrm.lock(hoverId);

    if (_win_register_button_disable(btn, normalFrm.getData(), pressedFrm.getData(), hoverFrm.getData()) == -1) return -1;

    Button* button = buttonGetButton(btn, nullptr);
    if (normalFrm.isLocked()) button->frmImages.push_back(std::move(normalFrm));
    if (pressedFrm.isLocked()) button->frmImages.push_back(std::move(pressedFrm));
    if (hoverFrm.isLocked()) button->frmImages.push_back(std::move(hoverFrm));
    return 0;
}

// 0x4D8308
int _win_register_text_button(int win, int x, int y, int mouseEnterEventCode, int mouseExitEventCode, int mouseDownEventCode, int mouseUpEventCode, const char* title, ButtonFlags flags)
{
    Window* window = windowGetWindow(win);

    if (!gWindowSystemInitialized) {
        return -1;
    }

    if (window == nullptr) {
        return -1;
    }

    int buttonWidth = fontGetStringWidth(title) + 16;
    int buttonHeight = fontGetLineHeight() + 7;
    unsigned char* normal = (unsigned char*)internal_malloc(static_cast<size_t>(buttonWidth) * buttonHeight);
    if (normal == nullptr) {
        return -1;
    }

    unsigned char* pressed = (unsigned char*)internal_malloc(static_cast<size_t>(buttonWidth) * buttonHeight);
    if (pressed == nullptr) {
        internal_free(normal);
        return -1;
    }

    if (window->color == 256 && _GNW_texture != nullptr) {
        // TODO: Incomplete.
    } else {
        bufferFill(normal, buttonWidth, buttonHeight, buttonWidth, static_cast<Color>(window->color & COLOR_LAST));
        bufferFill(pressed, buttonWidth, buttonHeight, buttonWidth, static_cast<Color>(window->color & COLOR_LAST));
    }

    _lighten_buf(normal, buttonWidth, buttonHeight, buttonWidth);

    fontDrawText(normal + buttonWidth * 3 + 8, title, buttonWidth, buttonWidth, _colorTable[_GNW_wcolor[3]] | DRAW_TEXT_FLAG_SHADOWED);
    bufferDrawRectShadowed(normal,
        buttonWidth,
        2,
        2,
        buttonWidth - 3,
        buttonHeight - 3,
        _colorTable[_GNW_wcolor[1]],
        _colorTable[_GNW_wcolor[2]]);
    bufferDrawRectShadowed(normal,
        buttonWidth,
        1,
        1,
        buttonWidth - 2,
        buttonHeight - 2,
        _colorTable[_GNW_wcolor[1]],
        _colorTable[_GNW_wcolor[2]]);
    bufferDrawRect(normal, buttonWidth, 0, 0, buttonWidth - 1, buttonHeight - 1, COLOR_BLACK);

    fontDrawText(pressed + buttonWidth * 4 + 9, title, buttonWidth, buttonWidth, _colorTable[_GNW_wcolor[3]] | DRAW_TEXT_FLAG_SHADOWED);
    bufferDrawRectShadowed(pressed,
        buttonWidth,
        2,
        2,
        buttonWidth - 3,
        buttonHeight - 3,
        _colorTable[_GNW_wcolor[2]],
        _colorTable[_GNW_wcolor[1]]);
    bufferDrawRectShadowed(pressed,
        buttonWidth,
        1,
        1,
        buttonWidth - 2,
        buttonHeight - 2,
        _colorTable[_GNW_wcolor[2]],
        _colorTable[_GNW_wcolor[1]]);
    bufferDrawRect(pressed, buttonWidth, 0, 0, buttonWidth - 1, buttonHeight - 1, COLOR_BLACK);

    Button* button = buttonCreateInternal(win,
        x,
        y,
        buttonWidth,
        buttonHeight,
        mouseEnterEventCode,
        mouseExitEventCode,
        mouseDownEventCode,
        mouseUpEventCode,
        flags,
        normal,
        pressed,
        nullptr);
    if (button == nullptr) {
        internal_free(normal);
        internal_free(pressed);
        return -1;
    }

    _button_draw(button, window, button->normalImage, false, nullptr, false);

    return button->id;
}

// 0x4D8674
int _win_register_button_disable(int btn, unsigned char* normal, unsigned char* pressed, unsigned char* hover)
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    Button* button = buttonGetButton(btn, nullptr);
    if (button == nullptr) {
        return -1;
    }

    button->disabledNormalImage = normal;
    button->disabledPressedImage = pressed;
    button->disabledHoverImage = hover;

    return 0;
}

// 0x4D86A8
int _win_register_button_image(int btn, unsigned char* normal, unsigned char* pressed, unsigned char* hover, bool draw)
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    if (normal == nullptr && (pressed != nullptr || hover != nullptr)) {
        return -1;
    }

    Window* window;
    Button* button = buttonGetButton(btn, &window);
    if (button == nullptr) {
        return -1;
    }

    if (!(button->flags & BUTTON_FLAG_GRAPHIC)) {
        return -1;
    }

    unsigned char* data = button->currentImage;
    if (data == button->normalImage) {
        button->currentImage = normal;
    } else if (data == button->pressedImage) {
        button->currentImage = pressed;
    } else if (data == button->hoverImage) {
        button->currentImage = hover;
    }

    button->normalImage = normal;
    button->pressedImage = pressed;
    button->hoverImage = hover;

    _button_draw(button, window, button->currentImage, draw, nullptr, false);

    return 0;
}

// Sets primitive callbacks on the button.
//
// 0x4D8758
int buttonSetMouseCallbacks(int btn, ButtonCallback* mouseEnterProc, ButtonCallback* mouseExitProc, ButtonCallback* mouseDownProc, ButtonCallback* mouseUpProc)
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    Button* button = buttonGetButton(btn, nullptr);
    if (button == nullptr) {
        return -1;
    }

    button->mouseEnterProc = mouseEnterProc;
    button->mouseExitProc = mouseExitProc;
    button->leftMouseDownProc = mouseDownProc;
    button->leftMouseUpProc = mouseUpProc;

    return 0;
}

// 0x4D8798
int buttonSetRightMouseCallbacks(int btn, int rightMouseDownEventCode, int rightMouseUpEventCode, ButtonCallback* rightMouseDownProc, ButtonCallback* rightMouseUpProc)
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    Button* button = buttonGetButton(btn, nullptr);
    if (button == nullptr) {
        return -1;
    }

    button->rightMouseDownEventCode = rightMouseDownEventCode;
    button->rightMouseUpEventCode = rightMouseUpEventCode;
    button->rightMouseDownProc = rightMouseDownProc;
    button->rightMouseUpProc = rightMouseUpProc;

    if (rightMouseDownEventCode != -1 || rightMouseUpEventCode != -1 || rightMouseDownProc != nullptr || rightMouseUpProc != nullptr) {
        button->flags |= BUTTON_FLAG_RIGHT_MOUSE_BUTTON_CONFIGURED;
    } else {
        button->flags &= ~BUTTON_FLAG_RIGHT_MOUSE_BUTTON_CONFIGURED;
    }

    return 0;
}

// Sets button state callbacks.
// [pressSoundFunc] - when button is transitioning to pressed state
// [releaseSoundFunc] - when button is returned to unpressed state
//
// The changes in the state are tied to graphical state, therefore these callbacks are not generated for
// buttons with no graphics.
//
// These callbacks can be triggered several times during tracking if mouse leaves button's rectangle without releasing mouse buttons.
//
// 0x4D87F8
int buttonSetCallbacks(int btn, ButtonCallback* pressSoundFunc, ButtonCallback* releaseSoundFunc)
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    Button* button = buttonGetButton(btn, nullptr);
    if (button == nullptr) {
        return -1;
    }

    button->pressSoundFunc = pressSoundFunc;
    button->releaseSoundFunc = releaseSoundFunc;

    return 0;
}

// 0x4D8828
int buttonSetMask(int btn, unsigned char* mask)
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    Button* button = buttonGetButton(btn, nullptr);
    if (button == nullptr) {
        return -1;
    }

    button->mask = mask;

    return 0;
}

// 0x4D8854
Button* buttonCreateInternal(int win, int x, int y, int width, int height, int mouseEnterEventCode, int mouseExitEventCode, int mouseDownEventCode, int mouseUpEventCode, ButtonFlags flags, unsigned char* up, unsigned char* dn, unsigned char* hover)
{
    Window* window = windowGetWindow(win);
    if (window == nullptr) {
        return nullptr;
    }

    Button* button = (Button*)internal_malloc(sizeof(*button));
    if (button == nullptr) {
        return nullptr;
    }

    new (&button->frmImages) std::vector<FrmImage>();

    if ((flags & BUTTON_FLAG_CHECKABLE) == BUTTON_FLAG_NONE) {
        if ((flags & BUTTON_FLAG_CHECK_ON_DOWN) != BUTTON_FLAG_NONE) {
            flags &= ~BUTTON_FLAG_CHECK_ON_DOWN;
        }

        if ((flags & BUTTON_FLAG_NO_TOGGLE_OFF) != BUTTON_FLAG_NONE) {
            flags &= ~BUTTON_FLAG_NO_TOGGLE_OFF;
        }
    }

    // NOTE: Uninline.
    int buttonId = button_new_id();

    button->id = buttonId;
    button->flags = flags;
    button->rect.left = x;
    button->rect.top = y;
    button->rect.right = x + width - 1;
    button->rect.bottom = y + height - 1;
    button->mouseEnterEventCode = mouseEnterEventCode;
    button->mouseExitEventCode = mouseExitEventCode;
    button->leftMouseDownEventCode = mouseDownEventCode;
    button->leftMouseUpEventCode = mouseUpEventCode;
    button->rightMouseDownEventCode = -1;
    button->rightMouseUpEventCode = -1;
    button->normalImage = up;
    button->pressedImage = dn;
    button->hoverImage = hover;
    button->disabledNormalImage = nullptr;
    button->disabledPressedImage = nullptr;
    button->disabledHoverImage = nullptr;
    button->currentImage = nullptr;
    button->mask = nullptr;
    button->mouseEnterProc = nullptr;
    button->mouseExitProc = nullptr;
    button->leftMouseDownProc = nullptr;
    button->leftMouseUpProc = nullptr;
    button->rightMouseDownProc = nullptr;
    button->rightMouseUpProc = nullptr;
    button->pressSoundFunc = nullptr;
    button->releaseSoundFunc = nullptr;
    button->buttonGroup = nullptr;
    button->prev = nullptr;

    button->next = window->buttonListHead;
    if (button->next != nullptr) {
        button->next->prev = button;
    }
    window->buttonListHead = button;

    return button;
}

// 0x4D89E4
bool _win_button_down(int btn)
{
    if (!gWindowSystemInitialized) {
        return false;
    }

    Button* button = buttonGetButton(btn, nullptr);
    if (button == nullptr) {
        return false;
    }

    if ((button->flags & BUTTON_FLAG_CHECKABLE) != BUTTON_FLAG_NONE && (button->flags & BUTTON_FLAG_CHECKED) != BUTTON_FLAG_NONE) {
        return true;
    }

    return false;
}

// 0x4D8A10
int _GNW_check_buttons(Window* window, int* keyCodePtr)
{
    Rect buttonScreenRect;
    Button* prevHoveredButton;
    Button* prevClickedButton;
    Button* button;

    if ((window->flags & WINDOW_HIDDEN) != 0) {
        return -1;
    }

    button = window->buttonListHead;
    prevHoveredButton = window->hoveredButton;
    prevClickedButton = window->clickedButton;

    if (prevHoveredButton != nullptr) {
        rectCopy(&buttonScreenRect, &(prevHoveredButton->rect));
        rectOffset(&buttonScreenRect, window->rect.left, window->rect.top);
    } else if (prevClickedButton != nullptr) {
        rectCopy(&buttonScreenRect, &(prevClickedButton->rect));
        rectOffset(&buttonScreenRect, window->rect.left, window->rect.top);
    }

    *keyCodePtr = -1;

    if (_mouse_click_in(window->rect.left, window->rect.top, window->rect.right, window->rect.bottom)) {
        MouseButtonEvent mouseEvent = mouseGetEvent();
        if ((window->flags & WINDOW_FLAG_0x40) || (mouseEvent & MouseButtonEvent::LeftButtonDown) == MouseButtonEvent::None) {
            if (mouseEvent == MouseButtonEvent::None) {
                window->clickedButton = nullptr;
            }
        } else {
            windowShow(window->id);
        }

        if (prevHoveredButton != nullptr) {
            if (!_button_under_mouse(prevHoveredButton, &buttonScreenRect)) {
                if (!(prevHoveredButton->flags & BUTTON_FLAG_DISABLED)) {
                    *keyCodePtr = prevHoveredButton->mouseExitEventCode;
                }

                if ((prevHoveredButton->flags & BUTTON_FLAG_CHECKABLE) && (prevHoveredButton->flags & BUTTON_FLAG_CHECKED)) {
                    _button_draw(prevHoveredButton, window, prevHoveredButton->pressedImage, true, nullptr, true);
                } else {
                    _button_draw(prevHoveredButton, window, prevHoveredButton->normalImage, true, nullptr, true);
                }

                window->hoveredButton = nullptr;

                _last_button_winID = window->id;

                if (!(prevHoveredButton->flags & BUTTON_FLAG_DISABLED)) {
                    if (prevHoveredButton->mouseExitProc != nullptr) {
                        prevHoveredButton->mouseExitProc(prevHoveredButton->id, *keyCodePtr);
                        if (!(prevHoveredButton->flags & BUTTON_FLAG_CALLBACK_PRESERVES_EVENT)) {
                            *keyCodePtr = -1;
                        }
                    }
                }
                return 0;
            }
            button = prevHoveredButton;
        } else if (prevClickedButton != nullptr) {
            if (_button_under_mouse(prevClickedButton, &buttonScreenRect)) {
                if (!(prevClickedButton->flags & BUTTON_FLAG_DISABLED)) {
                    *keyCodePtr = prevClickedButton->mouseEnterEventCode;
                }

                if ((prevClickedButton->flags & BUTTON_FLAG_CHECKABLE) && (prevClickedButton->flags & BUTTON_FLAG_CHECKED)) {
                    _button_draw(prevClickedButton, window, prevClickedButton->pressedImage, true, nullptr, true);
                } else {
                    _button_draw(prevClickedButton, window, prevClickedButton->normalImage, true, nullptr, true);
                }

                window->hoveredButton = prevClickedButton;

                _last_button_winID = window->id;

                if (!(prevClickedButton->flags & BUTTON_FLAG_DISABLED)) {
                    if (prevClickedButton->mouseEnterProc != nullptr) {
                        prevClickedButton->mouseEnterProc(prevClickedButton->id, *keyCodePtr);
                        if (!(prevClickedButton->flags & BUTTON_FLAG_CALLBACK_PRESERVES_EVENT)) {
                            *keyCodePtr = -1;
                        }
                    }
                }
                return 0;
            }
        }

        int dragWindowId = _last_button_winID;
        if (_last_button_winID != -1 && _last_button_winID != window->id) {
            Window* previousWindow = windowGetWindow(_last_button_winID);
            if (previousWindow != nullptr) {
                _last_button_winID = -1;

                Button* previousHoveredButton = previousWindow->hoveredButton;
                if (previousHoveredButton != nullptr) {
                    if (!(previousHoveredButton->flags & BUTTON_FLAG_DISABLED)) {
                        *keyCodePtr = previousHoveredButton->mouseExitEventCode;
                    }

                    if ((previousHoveredButton->flags & BUTTON_FLAG_CHECKABLE) && (previousHoveredButton->flags & BUTTON_FLAG_CHECKED)) {
                        _button_draw(previousHoveredButton, previousWindow, previousHoveredButton->pressedImage, true, nullptr, true);
                    } else {
                        _button_draw(previousHoveredButton, previousWindow, previousHoveredButton->normalImage, true, nullptr, true);
                    }

                    previousWindow->clickedButton = nullptr;
                    previousWindow->hoveredButton = nullptr;

                    if (!(previousHoveredButton->flags & BUTTON_FLAG_DISABLED)) {
                        if (previousHoveredButton->mouseExitProc != nullptr) {
                            previousHoveredButton->mouseExitProc(previousHoveredButton->id, *keyCodePtr);
                            if (!(previousHoveredButton->flags & BUTTON_FLAG_CALLBACK_PRESERVES_EVENT)) {
                                *keyCodePtr = -1;
                            }
                        }
                    }
                    return 0;
                }
            }
        }

        ButtonCallback* cb = nullptr;

        while (button != nullptr) {
            if (!(button->flags & BUTTON_FLAG_DISABLED)) {
                rectCopy(&buttonScreenRect, &(button->rect));
                rectOffset(&buttonScreenRect, window->rect.left, window->rect.top);
                if (_button_under_mouse(button, &buttonScreenRect)) {
                    if (!(button->flags & BUTTON_FLAG_DISABLED)) {
                        if ((mouseEvent & MouseButtonEvent::AnyButtonDown) != MouseButtonEvent::None) {
                            if ((mouseEvent & MouseButtonEvent::RightButtonDown) != MouseButtonEvent::None && (button->flags & BUTTON_FLAG_RIGHT_MOUSE_BUTTON_CONFIGURED) == BUTTON_FLAG_NONE) {
                                button = nullptr;
                                break;
                            }

                            if (button != window->hoveredButton && button != window->clickedButton) {
                                break;
                            }

                            window->clickedButton = button;
                            window->hoveredButton = button;

                            if ((button->flags & BUTTON_FLAG_CHECKABLE) != BUTTON_FLAG_NONE) {
                                if ((button->flags & BUTTON_FLAG_CHECK_ON_DOWN) != BUTTON_FLAG_NONE) {
                                    if ((button->flags & BUTTON_FLAG_CHECKED) != BUTTON_FLAG_NONE) {
                                        if (!(button->flags & BUTTON_FLAG_NO_TOGGLE_OFF)) {
                                            if (button->buttonGroup != nullptr) {
                                                button->buttonGroup->currChecked--;
                                            }

                                            if ((mouseEvent & MouseButtonEvent::LeftButtonDown) != MouseButtonEvent::None) {
                                                *keyCodePtr = button->leftMouseUpEventCode;
                                                cb = button->leftMouseUpProc;
                                            } else {
                                                *keyCodePtr = button->rightMouseUpEventCode;
                                                cb = button->rightMouseUpProc;
                                            }

                                            button->flags &= ~BUTTON_FLAG_CHECKED;
                                        }
                                    } else {
                                        if (_button_check_group(button) == -1) {
                                            button = nullptr;
                                            break;
                                        }

                                        if ((mouseEvent & MouseButtonEvent::LeftButtonDown) != MouseButtonEvent::None) {
                                            *keyCodePtr = button->leftMouseDownEventCode;
                                            cb = button->leftMouseDownProc;
                                        } else {
                                            *keyCodePtr = button->rightMouseDownEventCode;
                                            cb = button->rightMouseDownProc;
                                        }

                                        button->flags |= BUTTON_FLAG_CHECKED;
                                    }
                                }
                            } else {
                                if (_button_check_group(button) == -1) {
                                    button = nullptr;
                                    break;
                                }

                                if ((mouseEvent & MouseButtonEvent::LeftButtonDown) != MouseButtonEvent::None) {
                                    *keyCodePtr = button->leftMouseDownEventCode;
                                    cb = button->leftMouseDownProc;
                                } else {
                                    *keyCodePtr = button->rightMouseDownEventCode;
                                    cb = button->rightMouseDownProc;
                                }
                            }

                            _button_draw(button, window, button->pressedImage, true, nullptr, true);
                            break;
                        }

                        Button* clickedButton = window->clickedButton;
                        if (button == clickedButton && (mouseEvent & MouseButtonEvent::AnyButtonUp) != MouseButtonEvent::None) {
                            window->clickedButton = nullptr;
                            window->hoveredButton = clickedButton;

                            if (clickedButton->flags & BUTTON_FLAG_CHECKABLE) {
                                if (!(clickedButton->flags & BUTTON_FLAG_CHECK_ON_DOWN)) {
                                    if (clickedButton->flags & BUTTON_FLAG_CHECKED) {
                                        if (!(clickedButton->flags & BUTTON_FLAG_NO_TOGGLE_OFF)) {
                                            if (clickedButton->buttonGroup != nullptr) {
                                                clickedButton->buttonGroup->currChecked--;
                                            }

                                            if ((mouseEvent & MouseButtonEvent::LeftButtonUp) != MouseButtonEvent::None) {
                                                *keyCodePtr = button->leftMouseUpEventCode;
                                                cb = button->leftMouseUpProc;
                                            } else {
                                                *keyCodePtr = button->rightMouseUpEventCode;
                                                cb = button->rightMouseUpProc;
                                            }

                                            button->flags &= ~BUTTON_FLAG_CHECKED;
                                        }
                                    } else {
                                        if (_button_check_group(clickedButton) == -1) {
                                            button = nullptr;
                                            _button_draw(clickedButton, window, clickedButton->normalImage, true, nullptr, true);
                                            break;
                                        }

                                        if ((mouseEvent & MouseButtonEvent::LeftButtonUp) != MouseButtonEvent::None) {
                                            *keyCodePtr = clickedButton->leftMouseDownEventCode;
                                            cb = clickedButton->leftMouseDownProc;
                                        } else {
                                            *keyCodePtr = clickedButton->rightMouseDownEventCode;
                                            cb = clickedButton->rightMouseDownProc;
                                        }

                                        clickedButton->flags |= BUTTON_FLAG_CHECKED;
                                    }
                                }
                            } else {
                                if (clickedButton->flags & BUTTON_FLAG_CHECKED) {
                                    if (clickedButton->buttonGroup != nullptr) {
                                        clickedButton->buttonGroup->currChecked--;
                                    }
                                }

                                if ((mouseEvent & MouseButtonEvent::LeftButtonUp) != MouseButtonEvent::None) {
                                    *keyCodePtr = clickedButton->leftMouseUpEventCode;
                                    cb = clickedButton->leftMouseUpProc;
                                } else {
                                    *keyCodePtr = clickedButton->rightMouseUpEventCode;
                                    cb = clickedButton->rightMouseUpProc;
                                }
                            }

                            if (button->hoverImage != nullptr) {
                                _button_draw(button, window, button->hoverImage, true, nullptr, true);
                            } else {
                                _button_draw(button, window, button->normalImage, true, nullptr, true);
                            }
                            break;
                        }
                    }

                    if (window->hoveredButton == nullptr && mouseEvent == MouseButtonEvent::None) {
                        window->hoveredButton = button;
                        if (!(button->flags & BUTTON_FLAG_DISABLED)) {
                            *keyCodePtr = button->mouseEnterEventCode;
                            cb = button->mouseEnterProc;
                        }

                        _button_draw(button, window, button->hoverImage, true, nullptr, true);
                    }
                    break;
                }
            }
            button = button->next;
        }

        if (button != nullptr) {
            if ((button->flags & BUTTON_DRAG_HANDLE) != BUTTON_FLAG_NONE
                && (mouseEvent & MouseButtonEvent::AnyButtonDown) != MouseButtonEvent::None
                && (mouseEvent & MouseButtonEvent::AnyButtonRepeat) == MouseButtonEvent::None) {
                win_drag(window->id);
                _button_draw(button, window, button->normalImage, true, nullptr, true);
            }
        } else if ((window->flags & WINDOW_DRAGGABLE_BY_BACKGROUND) != 0) {
            // Note: unused
            dragWindowId |= static_cast<int>(mouseEvent) << 8;
            if ((mouseEvent & MouseButtonEvent::AnyButtonDown) != MouseButtonEvent::None
                && (mouseEvent & MouseButtonEvent::AnyButtonRepeat) == MouseButtonEvent::None) {
                win_drag(window->id);
            }
        }

        _last_button_winID = window->id;

        if (button != nullptr) {
            if (cb != nullptr) {
                cb(button->id, *keyCodePtr);
                if (!(button->flags & BUTTON_FLAG_CALLBACK_PRESERVES_EVENT)) {
                    *keyCodePtr = -1;
                }
            }
        }

        return 0;
    }

    if (prevHoveredButton != nullptr) {
        *keyCodePtr = prevHoveredButton->mouseExitEventCode;

        unsigned char* data;
        if ((prevHoveredButton->flags & BUTTON_FLAG_CHECKABLE) && (prevHoveredButton->flags & BUTTON_FLAG_CHECKED)) {
            data = prevHoveredButton->pressedImage;
        } else {
            data = prevHoveredButton->normalImage;
        }

        _button_draw(prevHoveredButton, window, data, true, nullptr, true);

        window->hoveredButton = nullptr;
    }

    if (*keyCodePtr != -1) {
        _last_button_winID = window->id;

        if ((prevHoveredButton->flags & BUTTON_FLAG_DISABLED) == BUTTON_FLAG_NONE) {
            if (prevHoveredButton->mouseExitProc != nullptr) {
                prevHoveredButton->mouseExitProc(prevHoveredButton->id, *keyCodePtr);
                if (!(prevHoveredButton->flags & BUTTON_FLAG_CALLBACK_PRESERVES_EVENT)) {
                    *keyCodePtr = -1;
                }
            }
        }
        return 0;
    }

    if (prevHoveredButton != nullptr) {
        if ((prevHoveredButton->flags & BUTTON_FLAG_DISABLED) == BUTTON_FLAG_NONE) {
            if (prevHoveredButton->mouseExitProc != nullptr) {
                prevHoveredButton->mouseExitProc(prevHoveredButton->id, *keyCodePtr);
            }
        }
    }

    return -1;
}

// 0x4D9214
bool _button_under_mouse(Button* button, Rect* rect)
{
    if (!_mouse_click_in(rect->left, rect->top, rect->right, rect->bottom)) {
        return false;
    }

    if (button->mask == nullptr) {
        return true;
    }

    int x;
    int y;
    mouseGetPosition(&x, &y);
    x -= rect->left;
    y -= rect->top;

    int width = button->rect.right - button->rect.left + 1;
    return button->mask[width * y + x] != 0;
}

// 0x4D927C
int buttonGetWindowId(int btn)
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    Window* window;
    if (buttonGetButton(btn, &window) == nullptr) {
        return -1;
    }

    return window->id;
}

// 0x4D92B4
int _win_last_button_winID()
{
    return _last_button_winID;
}

// 0x4D92BC
int buttonDestroy(int btn)
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    Window* window;
    Button* button = buttonGetButton(btn, &window);
    if (button == nullptr) {
        return -1;
    }

    if (button->prev != nullptr) {
        button->prev->next = button->next;
    } else {
        window->buttonListHead = button->next;
    }

    if (button->next != nullptr) {
        button->next->prev = button->prev;
    }

    windowFill(window->id, button->rect.left, button->rect.top, button->rect.right - button->rect.left + 1, button->rect.bottom - button->rect.top + 1, window->color);

    if (button == window->hoveredButton) {
        window->hoveredButton = nullptr;
    }

    if (button == window->clickedButton) {
        window->clickedButton = nullptr;
    }

    buttonFree(button);

    return 0;
}

// 0x4D9374
void buttonFree(Button* button)
{
    if ((button->flags & BUTTON_FLAG_GRAPHIC) == BUTTON_FLAG_NONE) {
        if (button->normalImage != nullptr) {
            internal_free(button->normalImage);
        }

        if (button->pressedImage != nullptr) {
            internal_free(button->pressedImage);
        }

        if (button->hoverImage != nullptr) {
            internal_free(button->hoverImage);
        }

        if (button->disabledNormalImage != nullptr) {
            internal_free(button->disabledNormalImage);
        }

        if (button->disabledPressedImage != nullptr) {
            internal_free(button->disabledPressedImage);
        }

        if (button->disabledHoverImage != nullptr) {
            internal_free(button->disabledHoverImage);
        }
    }

    ButtonGroup* buttonGroup = button->buttonGroup;
    if (buttonGroup != nullptr) {
        for (int index = 0; index < buttonGroup->buttonsLength; index++) {
            if (button == buttonGroup->buttons[index]) {
                for (; index < buttonGroup->buttonsLength - 1; index++) {
                    buttonGroup->buttons[index] = buttonGroup->buttons[index + 1];
                }

                buttonGroup->buttonsLength--;

                break;
            }
        }
    }

    button->frmImages.~vector();

    internal_free(button);
}

// NOTE: Inlined.
//
// 0x4D9458
static int button_new_id()
{
    int btn;

    btn = 1;
    while (buttonGetButton(btn, nullptr) != nullptr) {
        btn++;
    }

    return btn;
}

// 0x4D9474
int buttonEnable(int btn)
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    Window* window;
    Button* button = buttonGetButton(btn, &window);
    if (button == nullptr) {
        return -1;
    }

    if ((button->flags & BUTTON_FLAG_DISABLED) != BUTTON_FLAG_NONE) {
        button->flags &= ~BUTTON_FLAG_DISABLED;
        _button_draw(button, window, button->currentImage, true, nullptr, false);
    }

    return 0;
}

// 0x4D94D0
int buttonDisable(int btn)
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    Window* window;
    Button* button = buttonGetButton(btn, &window);
    if (button == nullptr) {
        return -1;
    }

    if ((button->flags & BUTTON_FLAG_DISABLED) == BUTTON_FLAG_NONE) {
        button->flags |= BUTTON_FLAG_DISABLED;

        _button_draw(button, window, button->currentImage, true, nullptr, false);

        if (button == window->hoveredButton) {
            if (window->hoveredButton->mouseExitEventCode != -1) {
                enqueueInputEvent(window->hoveredButton->mouseExitEventCode);
            }

            window->hoveredButton = nullptr;
        }
    }

    return 0;
}

// 0x4D9554
int _win_set_button_rest_state(int btn, bool checked, int flags)
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    Window* window;
    Button* button = buttonGetButton(btn, &window);
    if (button == nullptr) {
        return -1;
    }

    if ((button->flags & BUTTON_FLAG_CHECKABLE) != BUTTON_FLAG_NONE) {
        int keyCode = -1;

        if ((button->flags & BUTTON_FLAG_CHECKED) != BUTTON_FLAG_NONE) {
            if (!checked) {
                button->flags &= ~BUTTON_FLAG_CHECKED;

                if ((flags & 0x02) == 0) {
                    _button_draw(button, window, button->normalImage, true, nullptr, false);
                }

                if (button->buttonGroup != nullptr) {
                    button->buttonGroup->currChecked--;
                }

                keyCode = button->leftMouseUpEventCode;
            }
        } else {
            if (checked) {
                button->flags |= BUTTON_FLAG_CHECKED;

                if ((flags & 0x02) == 0) {
                    _button_draw(button, window, button->pressedImage, true, nullptr, false);
                }

                if (button->buttonGroup != nullptr) {
                    button->buttonGroup->currChecked++;
                }

                keyCode = button->leftMouseDownEventCode;
            }
        }

        if (keyCode != -1) {
            if ((flags & 0x01) != 0) {
                enqueueInputEvent(keyCode);
            }
        }
    }

    return 0;
}

// 0x4D962C
int _win_group_check_buttons(int buttonCount, int* btns, int maxChecked, RadioButtonCallback* func)
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    if (buttonCount > BUTTON_GROUP_BUTTON_LIST_CAPACITY) {
        return -1;
    }

    for (int groupIndex = 0; groupIndex < BUTTON_GROUP_LIST_CAPACITY; groupIndex++) {
        ButtonGroup* buttonGroup = &(gButtonGroups[groupIndex]);
        if (buttonGroup->buttonsLength == 0) {
            buttonGroup->currChecked = 0;

            for (int buttonIndex = 0; buttonIndex < buttonCount; buttonIndex++) {
                Button* button = buttonGetButton(btns[buttonIndex], nullptr);
                if (button == nullptr) {
                    return -1;
                }

                buttonGroup->buttons[buttonIndex] = button;

                button->buttonGroup = buttonGroup;

                if ((button->flags & BUTTON_FLAG_CHECKED) != BUTTON_FLAG_NONE) {
                    buttonGroup->currChecked++;
                }
            }

            buttonGroup->buttonsLength = buttonCount;
            buttonGroup->maxChecked = maxChecked;
            buttonGroup->func = func;
            return 0;
        }
    }

    return -1;
}

// 0x4D96EC
int _win_group_radio_buttons(int count, int* btns)
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    if (_win_group_check_buttons(count, btns, 1, nullptr) == -1) {
        return -1;
    }

    Button* button = buttonGetButton(btns[0], nullptr);
    ButtonGroup* buttonGroup = button->buttonGroup;

    for (int index = 0; index < buttonGroup->buttonsLength; index++) {
        Button* groupButton = buttonGroup->buttons[index];
        groupButton->flags |= BUTTON_FLAG_RADIO;
    }

    return 0;
}

// 0x4D9744
int _button_check_group(Button* button)
{
    if (button->buttonGroup == nullptr) {
        return 0;
    }

    if ((button->flags & BUTTON_FLAG_RADIO) != 0) {
        if (button->buttonGroup->currChecked > 0) {
            for (int index = 0; index < button->buttonGroup->buttonsLength; index++) {
                Button* groupButton = button->buttonGroup->buttons[index];
                if ((groupButton->flags & BUTTON_FLAG_CHECKED) != BUTTON_FLAG_NONE) {
                    groupButton->flags &= ~BUTTON_FLAG_CHECKED;

                    Window* window;
                    buttonGetButton(groupButton->id, &window);
                    _button_draw(groupButton, window, groupButton->normalImage, true, nullptr, true);

                    if (groupButton->leftMouseUpProc != nullptr) {
                        groupButton->leftMouseUpProc(groupButton->id, groupButton->leftMouseUpEventCode);
                    }
                }
            }
        }

        if ((button->flags & BUTTON_FLAG_CHECKED) == BUTTON_FLAG_NONE) {
            button->buttonGroup->currChecked++;
        }

        return 0;
    }

    if (button->buttonGroup->currChecked < button->buttonGroup->maxChecked) {
        if ((button->flags & BUTTON_FLAG_CHECKED) == BUTTON_FLAG_NONE) {
            button->buttonGroup->currChecked++;
        }

        return 0;
    }

    if (button->buttonGroup->func != nullptr) {
        button->buttonGroup->func(button->id);
    }

    return -1;
}

// 0x4D9808
void _button_draw(Button* button, Window* window, unsigned char* data, bool draw, Rect* bound, bool sound)
{
    unsigned char* previousImage = nullptr;
    if (data != nullptr) {
        Rect screenRect;
        rectCopy(&screenRect, &(button->rect));
        rectOffset(&screenRect, window->rect.left, window->rect.top);

        Rect clippedRect;
        if (bound != nullptr) {
            if (rectIntersection(&screenRect, bound, &screenRect) == -1) {
                return;
            }

            rectCopy(&clippedRect, &screenRect);
            rectOffset(&clippedRect, -window->rect.left, -window->rect.top);
        } else {
            rectCopy(&clippedRect, &(button->rect));
        }

        if (data == button->normalImage && (button->flags & BUTTON_FLAG_CHECKED)) {
            data = button->pressedImage;
        }

        if (button->flags & BUTTON_FLAG_DISABLED) {
            if (data == button->normalImage) {
                data = button->disabledNormalImage;
            } else if (data == button->pressedImage) {
                data = button->disabledPressedImage;
            } else if (data == button->hoverImage) {
                data = button->disabledHoverImage;
            }
        } else {
            if (data == button->disabledNormalImage) {
                data = button->normalImage;
            } else if (data == button->disabledPressedImage) {
                data = button->pressedImage;
            } else if (data == button->disabledHoverImage) {
                data = button->hoverImage;
            }
        }

        if (data) {
            if (!draw) {
                int width = button->rect.right - button->rect.left + 1;
                if ((button->flags & BUTTON_FLAG_TRANSPARENT) != 0) {
                    blitBufferToBufferTrans(
                        data + (clippedRect.top - button->rect.top) * width + clippedRect.left - button->rect.left,
                        clippedRect.right - clippedRect.left + 1,
                        clippedRect.bottom - clippedRect.top + 1,
                        width,
                        window->buffer + window->width * clippedRect.top + clippedRect.left,
                        window->width);
                } else {
                    blitBufferToBuffer(
                        data + (clippedRect.top - button->rect.top) * width + clippedRect.left - button->rect.left,
                        clippedRect.right - clippedRect.left + 1,
                        clippedRect.bottom - clippedRect.top + 1,
                        width,
                        window->buffer + window->width * clippedRect.top + clippedRect.left,
                        window->width);
                }
            }

            previousImage = button->currentImage;
            button->currentImage = data;

            if (draw) {
                _GNW_win_refresh(window, &screenRect, nullptr);
            }
        }
    }

    if (sound) {
        if (previousImage != data) {
            if (data == button->pressedImage && button->pressSoundFunc != nullptr) {
                button->pressSoundFunc(button->id, button->leftMouseDownEventCode);
            } else if (data == button->normalImage && button->releaseSoundFunc != nullptr) {
                button->releaseSoundFunc(button->id, button->leftMouseUpEventCode);
            }
        }
    }
}

// 0x4D9A58
void _GNW_button_refresh(Window* window, Rect* rect)
{
    Button* button = window->buttonListHead;
    if (button != nullptr) {
        while (button->next != nullptr) {
            button = button->next;
        }
    }

    while (button != nullptr) {
        _button_draw(button, window, button->currentImage, false, rect, false);
        button = button->prev;
    }
}

// 0x4D9AA0
int _win_button_press_and_release(int btn)
{
    if (!gWindowSystemInitialized) {
        return -1;
    }

    Window* window;
    Button* button = buttonGetButton(btn, &window);
    if (button == nullptr) {
        return -1;
    }

    _button_draw(button, window, button->pressedImage, true, nullptr, true);

    if (button->leftMouseDownProc != nullptr) {
        button->leftMouseDownProc(btn, button->leftMouseDownEventCode);

        if ((button->flags & BUTTON_FLAG_CALLBACK_PRESERVES_EVENT) != BUTTON_FLAG_NONE) {
            enqueueInputEvent(button->leftMouseDownEventCode);
        }
    } else {
        if (button->leftMouseDownEventCode != -1) {
            enqueueInputEvent(button->leftMouseDownEventCode);
        }
    }

    _button_draw(button, window, button->normalImage, true, nullptr, true);

    if (button->leftMouseUpProc != nullptr) {
        button->leftMouseUpProc(btn, button->leftMouseUpEventCode);

        if ((button->flags & BUTTON_FLAG_CALLBACK_PRESERVES_EVENT) != BUTTON_FLAG_NONE) {
            enqueueInputEvent(button->leftMouseUpEventCode);
        }
    } else {
        if (button->leftMouseUpEventCode != -1) {
            enqueueInputEvent(button->leftMouseUpEventCode);
        }
    }

    return 0;
}

} // namespace fallout
