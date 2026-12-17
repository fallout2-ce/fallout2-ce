#ifndef WINDOW_MANAGER_H
#define WINDOW_MANAGER_H

#include <stddef.h>
#include <vector>

#include "art.h"
#include "color.h"
#include "draw.h"
#include "geometry.h"

namespace fallout {

// The maximum number of buttons in one radio group.
#define BUTTON_GROUP_BUTTON_LIST_CAPACITY (64)

enum WindowManagerErr : int {
    WINDOW_MANAGER_OK = 0,
    WINDOW_MANAGER_ERR_INITIALIZING_VIDEO_MODE = 1,
    WINDOW_MANAGER_ERR_NO_MEMORY = 2,
    WINDOW_MANAGER_ERR_INITIALIZING_TEXT_FONTS = 3,
    WINDOW_MANAGER_ERR_WINDOW_SYSTEM_ALREADY_INITIALIZED = 4,
    WINDOW_MANAGER_ERR_WINDOW_SYSTEM_NOT_INITIALIZED = 5,
    WINDOW_MANAGER_ERR_CURRENT_WINDOWS_TOO_BIG = 6,
    WINDOW_MANAGER_ERR_INITIALIZING_DEFAULT_DATABASE = 7,

    // Unknown fatal error.
    //
    // NOTE: When this error code returned from window system initialization, the
    // game simply exits without any debug message. There is no way to figure out
    // it's meaning.
    WINDOW_MANAGER_ERR_8 = 8,
    WINDOW_MANAGER_ERR_ALREADY_RUNNING = 9,
    WINDOW_MANAGER_ERR_TITLE_NOT_SET = 10,
    WINDOW_MANAGER_ERR_INITIALIZING_INPUT = 11,
};

enum WindowManagerInitFlags : int {
    WINDOW_MANAGER_INIT_FLAG_NONE = 0x0,
    WINDOW_MANAGER_INIT_FLAG_BUFFERED = 0x1,
};

enum WindowFlags : unsigned int {
    WINDOW_NONE = 0x0,
    // Use system window flags which are set during game startup and does not
    // change afterwards.
    WINDOW_USE_DEFAULTS = 0x1,
    WINDOW_DONT_MOVE_TOP = 0x2,
    WINDOW_MOVE_ON_TOP = 0x4,
    WINDOW_HIDDEN = 0x8,
    // Sfall calls this Exclusive.
    WINDOW_MODAL = 0x10,
    WINDOW_TRANSPARENT = 0x20,
    WINDOW_FLAG_0x40 = 0x40,

    // Specifies that the window is draggable by clicking and moving anywhere in its background.
    WINDOW_DRAGGABLE_BY_BACKGROUND = 0x80,
    WINDOW_MANAGED = 0x100,
};

constexpr inline WindowFlags operator&(WindowFlags lhs, WindowFlags rhs)
{
    return static_cast<WindowFlags>(static_cast<unsigned int>(lhs) & static_cast<unsigned int>(rhs));
}

constexpr inline WindowFlags operator|(WindowFlags lhs, WindowFlags rhs)
{
    return static_cast<WindowFlags>(static_cast<unsigned int>(lhs) | static_cast<unsigned int>(rhs));
}

constexpr inline WindowFlags operator~(WindowFlags rhs)
{
    return static_cast<WindowFlags>(~static_cast<unsigned int>(rhs));
}

inline WindowFlags& operator&=(WindowFlags& lhs, WindowFlags rhs)
{
    lhs = lhs & rhs;
    return lhs;
}

inline WindowFlags& operator|=(WindowFlags& lhs, WindowFlags rhs)
{
    lhs = lhs | rhs;
    return lhs;
}

enum ButtonFlags : unsigned int {
    // Button keeps a persistent checked state and uses the pressed image while checked.
    //
    // Seen in-game on toggles like the automap hi/low switch. Combining this
    // with `BUTTON_FLAG_CHECK_ON_DOWN` makes the visual/logical toggle happen
    // on mouse-down, as used by the preferences checkbox. Combining it with
    // `BUTTON_FLAG_NO_TOGGLE_OFF` and `BUTTON_FLAG_RADIO` yields radio-button
    // behavior like the character editor sex selector and party disposition
    // controls.
    BUTTON_FLAG_NONE = 0x00,
    BUTTON_FLAG_CHECKABLE = 0x01,

    // Checkable button toggles on mouse-down instead of mouse-up.
    BUTTON_FLAG_CHECK_ON_DOWN = 0x02,

    // Checked button cannot be unchecked by clicking itself again.
    BUTTON_FLAG_NO_TOGGLE_OFF = 0x04,
    BUTTON_FLAG_DISABLED = 0x08,

    // Specifies that the button is a drag handle for parent window.
    BUTTON_DRAG_HANDLE = 0x10,
    BUTTON_FLAG_TRANSPARENT = 0x20,
    BUTTON_FLAG_CALLBACK_PRESERVES_EVENT = 0x40,
    BUTTON_FLAG_GRAPHIC = 0x010000,
    BUTTON_FLAG_CHECKED = 0x020000,
    BUTTON_FLAG_RADIO = 0x040000,
    BUTTON_FLAG_RIGHT_MOUSE_BUTTON_CONFIGURED = 0x080000,
};

constexpr inline ButtonFlags operator&(ButtonFlags lhs, ButtonFlags rhs)
{
    return static_cast<ButtonFlags>(static_cast<unsigned int>(lhs) & static_cast<unsigned int>(rhs));
}

constexpr inline ButtonFlags operator|(ButtonFlags lhs, ButtonFlags rhs)
{
    return static_cast<ButtonFlags>(static_cast<unsigned int>(lhs) | static_cast<unsigned int>(rhs));
}

constexpr inline ButtonFlags operator~(ButtonFlags rhs)
{
    return static_cast<ButtonFlags>(~static_cast<unsigned int>(rhs));
}

inline ButtonFlags& operator&=(ButtonFlags& lhs, ButtonFlags rhs)
{
    lhs = lhs & rhs;
    return lhs;
}

inline ButtonFlags& operator|=(ButtonFlags& lhs, ButtonFlags rhs)
{
    lhs = lhs | rhs;
    return lhs;
}

typedef struct MenuPulldown {
    Rect rect;
    int keyCode;
    int itemsLength;
    char** items;
    ColorWithFlags foregroundColor;
    ColorWithFlags backgroundColor;
} MenuPulldown;

typedef struct MenuBar {
    int win;
    Rect rect;
    int pulldownsLength;
    MenuPulldown pulldowns[15];
    ColorWithFlags foregroundColor;
    ColorWithFlags backgroundColor;
} MenuBar;

typedef void WindowBlitProc(const unsigned char* src, int width, int height, int srcPitch, unsigned char* dest, int destPitch);

typedef struct Button Button;
typedef struct ButtonGroup ButtonGroup;

typedef struct Window {
    int id;
    WindowFlags flags;
    Rect rect;
    int width;
    int height;
    ColorWithFlags color;
    int tx;
    int ty;
    unsigned char* buffer;
    unsigned char* overlayBuffer;
    Button* buttonListHead;
    Button* hoveredButton;
    Button* clickedButton;
    MenuBar* menuBar;
    WindowBlitProc* blitProc;
} Window;

typedef void ButtonCallback(int btn, int keyCode);
typedef void RadioButtonCallback(int btn);

typedef struct Button {
    int id;
    ButtonFlags flags;
    Rect rect;
    int mouseEnterEventCode;
    int mouseExitEventCode;
    int leftMouseDownEventCode;
    int leftMouseUpEventCode;
    int rightMouseDownEventCode;
    int rightMouseUpEventCode;
    unsigned char* normalImage;
    unsigned char* pressedImage;
    unsigned char* hoverImage;
    unsigned char* disabledNormalImage;
    unsigned char* disabledPressedImage;
    unsigned char* disabledHoverImage;
    unsigned char* currentImage;
    unsigned char* mask;
    ButtonCallback* mouseEnterProc;
    ButtonCallback* mouseExitProc;
    ButtonCallback* leftMouseDownProc;
    ButtonCallback* leftMouseUpProc;
    ButtonCallback* rightMouseDownProc;
    ButtonCallback* rightMouseUpProc;
    ButtonCallback* pressSoundFunc;
    ButtonCallback* releaseSoundFunc;
    ButtonGroup* buttonGroup;
    Button* prev;
    Button* next;

    // Holds FrmImage objects purely for cleanup — their destructors
    // unlock both CacheEntry* (fid-based) and shared_ptr<NamedCacheEntry>
    // (path-based). Data pointers are stored separately in normalImage /
    // pressedImage / etc.
    std::vector<FrmImage> frmImages;
} Button;

typedef struct ButtonGroup {
    int maxChecked;
    int currChecked;
    RadioButtonCallback* func;
    int buttonsLength;
    Button* buttons[BUTTON_GROUP_BUTTON_LIST_CAPACITY];
} ButtonGroup;

typedef int(VideoSystemInitProc)();
typedef void(VideoSystemExitProc)();

extern bool gWindowSystemInitialized;
extern int _GNW_wcolor[6];

WindowManagerErr windowManagerInit(VideoSystemInitProc* videoSystemInitProc, VideoSystemExitProc* videoSystemExitProc, WindowManagerInitFlags flags);
void windowManagerExit(void);
int windowCreate(int x, int y, int width, int height, ColorWithFlags color, WindowFlags flags);

inline int windowCreate(int x, int y, int width, int height, Color color, WindowFlags flags)
{
    return windowCreate(x, y, width, height, color | DRAW_TEXT_FLAG_NONE, flags);
}

void windowDestroy(int win);
void windowDrawBorder(int win);
// flags is also used to pass color
void windowDrawText(int win, const char* str, int maxWidth, int x, int y, ColorWithFlags color);
void _win_text(int win, const char* const* fileNameList, int fileNameListLength, int maxWidth, int x, int y, ColorWithFlags color);
void windowDrawLine(int win, int left, int top, int right, int bottom, ColorWithFlags color);

inline void windowDrawLine(int win, int left, int top, int right, int bottom, Color color)
{
    windowDrawLine(win, left, top, right, bottom, color | DRAW_TEXT_FLAG_NONE);
}

void windowDrawRect(int win, int left, int top, int right, int bottom, ColorWithFlags color);

inline void windowDrawRect(int win, int left, int top, int right, int bottom, Color color)
{
    windowDrawRect(win, left, top, right, bottom, color | DRAW_TEXT_FLAG_NONE);
}

void windowFill(int win, int x, int y, int width, int height, ColorWithFlags color);
inline void windowFill(int win, int x, int y, int width, int height, Color color)
{
    windowFill(win, x, y, width, height, color | DRAW_TEXT_FLAG_NONE);
}

void windowShow(int win);
void windowHide(int win);
void windowRefresh(int win);
void windowRefreshRect(int win, const Rect* rect);
void _GNW_win_refresh(Window* window, Rect* rect, unsigned char* dest);
void windowRefreshAll(Rect* rect);
bool windowIsValidWindowId(int win);
Window* windowGetWindow(int win);
unsigned char* windowGetBuffer(int win);
Buffer2D windowGetBuffer2D(int win);
int windowGetAtPoint(int x, int y);
int windowGetWidth(int win);
int windowGetHeight(int win);
int windowGetRect(int win, Rect* rect);
int _win_check_all_buttons();
int _GNW_check_menu_bars(int input);
void programWindowSetTitle(const char* title);
bool showMessageBox(const char* str);
int buttonCreate(int win, int x, int y, int width, int height, int mouseEnterEventCode = -1, int mouseExitEventCode = -1, int mouseDownEventCode = -1, int mouseUpEventCode = -1, unsigned char* normal = nullptr, unsigned char* pressed = nullptr, unsigned char* hover = nullptr, ButtonFlags flags = BUTTON_FLAG_NONE);
// Same as buttonCreate, but accepts InterfaceFrmId instead of direct data pointers. Frames will be locked from cache and unlocked automatically when the button is destroyed.
// Only normalId is required to be non-empty.
int buttonCreateWithFrm(int win, int x, int y, int mouseEnterEventCode, int mouseExitEventCode, int mouseDownEventCode, int mouseUpEventCode, const InterfaceFrmId& normalId, const InterfaceFrmId& pressedId = {}, const InterfaceFrmId& hoverId = {}, ButtonFlags flags = BUTTON_FLAG_NONE);
// Same as _win_register_button_disable, but accepts FrmId instead of direct data pointers. Frames will be locked from cache and unlocked automatically when the button is destroyed.
// Only normalId is required to be non-empty.
int buttonSetDisabledFrm(int btn, const InterfaceFrmId& normalId, const InterfaceFrmId& pressedId = {}, const InterfaceFrmId& hoverId = {});
int _win_register_text_button(int win, int x, int y, int mouseEnterEventCode, int mouseExitEventCode, int mouseDownEventCode, int mouseUpEventCode, const char* title, ButtonFlags flags);
int _win_register_button_disable(int btn, unsigned char* normal, unsigned char* pressed, unsigned char* hover);
int _win_register_button_image(int btn, unsigned char* normal, unsigned char* pressed, unsigned char* hover, bool draw);
int buttonSetMouseCallbacks(int btn, ButtonCallback* mouseEnterProc, ButtonCallback* mouseExitProc, ButtonCallback* mouseDownProc, ButtonCallback* mouseUpProc);
int buttonSetRightMouseCallbacks(int btn, int rightMouseDownEventCode, int rightMouseUpEventCode, ButtonCallback* rightMouseDownProc, ButtonCallback* rightMouseUpProc);
int buttonSetCallbacks(int btn, ButtonCallback* pressSoundFunc, ButtonCallback* releaseSoundFunc);
int buttonSetMask(int btn, unsigned char* mask);
bool _win_button_down(int btn);
int buttonGetWindowId(int btn);
int _win_last_button_winID();
int buttonDestroy(int btn);
int buttonEnable(int btn);
int buttonDisable(int btn);
int _win_set_button_rest_state(int btn, bool checked, int flags);
int _win_group_radio_buttons(int buttonCount, int* btns);
int _win_button_press_and_release(int btn);

// Allows to use RAII to dispose UI objects.
template <auto DestroyFn>
class UniqueHandle {
    int handle = -1;

public:
    UniqueHandle() = default;
    explicit UniqueHandle(int handle)
        : handle(handle)
    {
    }
    ~UniqueHandle()
    {
        if (handle != -1) DestroyFn(handle);
    }
    UniqueHandle(const UniqueHandle&) = delete;
    UniqueHandle& operator=(const UniqueHandle&) = delete;
    UniqueHandle(UniqueHandle&& other) noexcept
        : handle(other.handle)
    {
        other.handle = -1;
    }
    UniqueHandle& operator=(UniqueHandle&& other) noexcept
    {
        if (this != &other) {
            if (handle != -1) DestroyFn(handle);
            handle = other.handle;
            other.handle = -1;
        }
        return *this;
    }
    int get() const { return handle; }
    int release()
    {
        int h = handle;
        handle = -1;
        return h;
    }
    void reset(int h = -1)
    {
        if (handle != -1) DestroyFn(handle);
        handle = h;
    }
};

using UniqueWindow = UniqueHandle<windowDestroy>;
using UniqueButton = UniqueHandle<buttonDestroy>;

void windowCreateOverlay(int win);
void windowDestroyOverlay(int win);
void windowClearOverlay(int win, const Rect* rect = nullptr);
unsigned char* windowGetOverlayBuffer(int win);

} // namespace fallout

#endif /* WINDOW_MANAGER_H */
