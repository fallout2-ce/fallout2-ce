#include "dialog.h"

#include <string.h>

#include "memory_manager.h"
#include "mouse.h"
#include "movie.h"
#include "platform_compat.h"
#include "svga.h"
#include "text_font.h"
#include "window.h"
#include "window_manager.h"

namespace fallout {

// 0x501623
const float kDialogOptionColorScale = 31.0;

// 0x501627
const float kDialogReplyColorScale = 31.0;

struct DialogImpl
{
    // 0x5184B4 tods
    int dialogDepth = -1;

    // 0x5184B8 topDialogLine
    int topDialogLine = 0;

    // 0x5184BC topDialogReply
    int topDialogReply = 0;

    // 0x5184F8 replyRGBset
    int replyRGBSet = 0;

    // 0x5184FC optionRGBset
    int optionRGBSet = 0;

    // 0x518500 exitDialog
    int exitDialog = 0;

    // 0x518504 inDialog
    int inDialog = 0;

    // 0x518508 mediaFlag
    int mediaFlag = 2;

    // 0x56DAE0 dialog
    Dialog dialogStack[4];

    // 0x56DB90 replyPlaying
    int replyPlaying = 0;

    // 0x56DB94 replyWin
    int replyWin = -1;

    // 0x5184E4 replyWinDrawCallback
    DialogFunc1* replyWinDrawCallback = nullptr;

    // 0x5184E8 optionsWinDrawCallback
    DialogFunc2* optionsWinDrawCallback = nullptr;

    // 0x5184EC defaultBorderX
    int dialogBorderX = 7;

    // 0x5184F0 defaultBorderY
    int dialogBorderY = 7;

    // 0x5184F4 defaultSpacing
    int dialogOptionSpacing = 5;

    // Reply flags.
    //
    // 0x56DB60 defaultOption
    short dialogOptionFlags;

    // 0x56DB64 w_option_win
    int dialogOptionWindowWidth;

    // 0x56DB68 h_option_win
    int dialogOptionWindowHeight;

    // 0x56DB6C x_option_win
    int dialogOptionWindowX;

    // 0x56DB70 y_option_win
    int dialogOptionWindowY;

    // 0x56DB74 pcx_option_win
    char* dialogOptionWindowBackground;

    // 0x56DB7C
    int dialogReplyWindowWidth;

    // 0x56DB80 heightFrom
    int dialogReplyWindowHeight;

    // 0x56DB84
    int dialogReplyWindowX;

    // 0x56DB88
    int dialogReplyWindowY;

    // 0x56DB8C
    char* dialogReplyWindowBackground;

    // 0x56DB98 replyG
    int dialogReplyColorG;

    // 0x56DB9C replyB
    int dialogReplyColorB;

    // 0x56DBA4 optionG
    int dialogOptionColorG;

    // 0x56DBA8 replyR
    int dialogReplyColorR;

    // 0x56DBAC optionB
    int dialogOptionColorB;

    // 0x56DBB0 optionR
    int dialogOptionColorR;

    // 0x56DBB4 downButton
    int dialogScrollDownButton;

    // 0x56DBB8
    int dialogScrollDownButtonX;

    // 0x56DBBC
    int dialogScrollDownButtonY;

    // 0x56DBC0
    char* dialogScrollDownNormalImage;

    // 0x56DBC4
    char* dialogScrollDownPressedImage;

    // 0x56DBC8
    char* dialogScrollDownHoverImage;

    // 0x56DBCC
    char* dialogScrollDownDisabledImage;

    // 0x56DBD0 replyTitleDefault
    char* dialogReplyTitle;

    // 0x56DBD4 upButton
    int dialogScrollUpButton;

    // 0x56DBD8
    int dialogScrollUpButtonX;

    // 0x56DBDC
    int dialogScrollUpButtonY;

    // 0x56DBE0 mem
    char* dialogScrollUpNormalImage;

    // 0x56DBE4
    char* dialogScrollUpPressedImage;

    // 0x56DBE8
    char* dialogScrollUpHoverImage;

    // 0x56DBEC
    char* dialogScrollUpDisabledImage;
};

static DialogImpl dialogImpl = { };

    // 0x42F434 getReply
DialogReply* _getReply()
{
    DialogReply* reply;
    DialogOption* options;

    reply = &(dialogImpl.dialogStack[dialogImpl.dialogDepth].replies[dialogImpl.dialogStack[dialogImpl.dialogDepth].currentReply]);
    if (reply->options == nullptr) {
        reply->optionsCount = 1;
        options = (DialogOption*)internal_malloc_safe(sizeof(DialogOption), __FILE__, __LINE__); // "..\\int\\DIALOG.C", 789
    } else {
        reply->optionsCount++;
        options = (DialogOption*)internal_realloc_safe(reply->options, sizeof(DialogOption) * reply->optionsCount, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 793
    }
    reply->options = options;

    return reply;
}

// 0x42F4C0 replyAddOption
void _replyAddOption(const char* optionText, const char* proc, int flags)
{
    DialogReply* reply;
    int index;
    char* optionTextCopy;
    char* replyTextCopy;

    reply = _getReply();
    index = reply->optionsCount - 1;
    reply->options[index].kind = 2;

    if (optionText != nullptr) {
        optionTextCopy = (char*)internal_malloc_safe(strlen(optionText) + 1, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 805
        strcpy(optionTextCopy, optionText);
        reply->options[index].text = optionTextCopy;
    } else {
        reply->options[index].text = nullptr;
    }

    if (proc != nullptr) {
        replyTextCopy = (char*)internal_malloc_safe(strlen(proc) + 1, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 810
        strcpy(replyTextCopy, proc);
        reply->options[index].string = replyTextCopy;
    } else {
        reply->options[index].string = nullptr;
    }

    reply->options[index].font = windowGetFont();
    reply->options[index].drawFlags = dialogImpl.dialogOptionFlags;
    reply->options[index].flags = flags;
}

// 0x42F624 replyAddOptionProc
void _replyAddOptionProc(const char* optionText, int proc, int flags)
{
    DialogReply* reply;
    int index;
    char* optionTextCopy;

    reply = _getReply();
    index = reply->optionsCount - 1;

    reply->options[index].kind = 1;

    if (optionText != nullptr) {
        optionTextCopy = (char*)internal_malloc_safe(strlen(optionText) + 1, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 830
        strcpy(optionTextCopy, optionText);
        reply->options[index].text = optionTextCopy;
    } else {
        reply->options[index].text = nullptr;
    }

    reply->options[index].proc = proc;

    reply->options[index].font = windowGetFont();
    reply->options[index].drawFlags = dialogImpl.dialogOptionFlags;
    reply->options[index].flags = flags;
}

// 0x42F714 optionFree
void _optionFree(DialogOption* option)
{
    if (option->text != nullptr) {
        internal_free_safe(option->text, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 844
    }

    if (option->kind == 2) {
        if (option->string != nullptr) {
            internal_free_safe(option->string, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 846
        }
    }
}

// 0x42F754 replyFree
void _replyFree()
{
    int i;
    int j;
    Dialog* dialog;
    DialogReply* reply;

    dialog = &(dialogImpl.dialogStack[dialogImpl.dialogDepth]);
    for (i = 0; i < dialog->repliesCount; i++) {
        reply = &(dialogImpl.dialogStack[dialogImpl.dialogDepth].replies[i]);

        if (reply->options != nullptr) {
            for (j = 0; j < reply->optionsCount; j++) {
                _optionFree(&(reply->options[j]));
            }

            internal_free_safe(reply->options, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 857
        }

        if (reply->field_8 != nullptr) {
            internal_free_safe(reply->field_8, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 860
        }

        if (reply->label != nullptr) {
            internal_free_safe(reply->label, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 862
        }

        if (reply->text != nullptr) {
            internal_free_safe(reply->text, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 864
        }
    }

    if (dialog->replies != nullptr) {
        internal_free_safe(dialog->replies, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 867
    }
}

// 0x42FB94 endDialog
int _endDialog()
{
    if (dialogImpl.dialogDepth == -1) {
        return -1;
    }

    dialogImpl.topDialogReply = dialogImpl.dialogStack[dialogImpl.dialogDepth].currentReplyIndex;
    _replyFree();

    if (dialogImpl.dialogReplyTitle != nullptr) {
        internal_free_safe(dialogImpl.dialogReplyTitle, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 986
        dialogImpl.dialogReplyTitle = nullptr;
    }

    --dialogImpl.dialogDepth;

    return 0;
}

// 0x42FC70 printLine
void _printLine(int win, char** strings, int strings_num, int width, int height, int left, int top, ColorWithFlags color, TextAlignment textAlignment)
{
    for (int i = 0; i < strings_num; i++) {
        int lineY = top + i * fontGetLineHeight();
        windowPrintBuf(win, strings[i], strlen(strings[i]), width, height + top, left, lineY, color, textAlignment);
    }
}

// 0x42FCF0 printStr
void _printStr(int win, char* str, int width, int height, int left, int top, ColorWithFlags color, TextAlignment textAlignment, int tabWidth)
{
    char** strings;
    int strings_num;

    strings = windowWordWrap(str, width, 0, &strings_num);
    _printLine(win, strings, strings_num, width, height, left, top, color, textAlignment);
    windowFreeWordList(strings, strings_num);
}

// 0x430104 abortReply
int _abortReply(int checkMouse)
{
    int result;
    int y;
    int x;

    if (dialogImpl.replyPlaying == 2) {
        return _moviePlaying() == 0;
    } else if (dialogImpl.replyPlaying == 3) {
        return 1;
    }

    result = 1;
    if (checkMouse) {
        if (dialogImpl.replyWin != -1) {
            if ((mouseGetEvent() & MouseButtonEvent::LeftButtonUp) == MouseButtonEvent::None) {
                result = 0;
            } else {
                mouseGetPosition(&x, &y);

                if (windowGetAtPoint(x, y) != dialogImpl.replyWin) {
                    result = 0;
                }
            }
        }
    }
    return result;
}

// 0x430180 endReply
void _endReply()
{
    if (dialogImpl.replyPlaying != 2) {
        if (dialogImpl.replyPlaying == 1) {
            if (!(dialogImpl.mediaFlag & 2) && dialogImpl.replyWin != -1) {
                windowDestroy(dialogImpl.replyWin);
                dialogImpl.replyWin = -1;
            }
        } else if (dialogImpl.replyPlaying != 3 && dialogImpl.replyWin != -1) {
            windowDestroy(dialogImpl.replyWin);
            dialogImpl.replyWin = -1;
        }
    }
}

// 0x4301E8 drawStr
void _drawStr(int win, char* str, int font, int width, int height, int left, int top, ColorWithFlags color, TextAlignment textAlignment, int a10)
{
    int old_font;
    Rect rect;

    old_font = windowGetFont();
    windowSetFont(font);

    _printStr(win, str, width, height, left, top, color, textAlignment, a10);

    rect.left = left;
    rect.top = top;
    rect.right = width + left;
    rect.bottom = height + top;
    windowRefreshRect(win, &rect);
    windowSetFont(old_font);
}

// 0x430D40 dialogStart
int _dialogStart(Program* program)
{
    Dialog* ptr;

    if (dialogImpl.dialogDepth == 3) {
        return 1;
    }

    dialogImpl.dialogDepth++;

    ptr = &(dialogImpl.dialogStack[dialogImpl.dialogDepth]);
    ptr->program = program;
    ptr->replies = nullptr;
    ptr->repliesCount = 0;
    ptr->currentReply = -1;
    ptr->currentReplyIndex = -1;
    ptr->field_14 = 1;
    ptr->field_18 = 1;

    return 0;
}

// 0x430DB8 dialogRestart
int _dialogRestart()
{
    if (dialogImpl.dialogDepth == -1) {
        return 1;
    }

    dialogImpl.dialogStack[dialogImpl.dialogDepth].currentReplyIndex = 0;

    return 0;
}

// 0x430DE4 dialogGotoReply
int _dialogGotoReply(const char* label)
{
    Dialog* dialog;
    DialogReply* reply;
    int i;

    if (dialogImpl.dialogDepth == -1) {
        return 1;
    }

    if (label != nullptr) {
        dialog = &(dialogImpl.dialogStack[dialogImpl.dialogDepth]);
        for (i = 0; i < dialog->repliesCount; i++) {
            reply = &(dialog->replies[i]);
            if (reply->label != nullptr && compat_stricmp(reply->label, label) == 0) {
                dialog->currentReplyIndex = i;
                return 0;
            }
        }

        return 1;
    }

    dialogImpl.dialogStack[dialogImpl.dialogDepth].currentReplyIndex = 0;

    return 0;
}

// 0x430E84 dialogTitle
int dialogSetReplyTitle(const char* title)
{
    if (dialogImpl.dialogReplyTitle != nullptr) {
        internal_free_safe(dialogImpl.dialogReplyTitle, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2561
    }

    if (title != nullptr) {
        dialogImpl.dialogReplyTitle = (char*)internal_malloc_safe(strlen(title) + 1, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2564
        strcpy(dialogImpl.dialogReplyTitle, title);
    } else {
        dialogImpl.dialogReplyTitle = nullptr;
    }

    return 0;
}

// 0x430EFC dialogReply
int _dialogReply(const char* a1, const char* a2)
{
    // TODO: Incomplete.
    // _replyAddNew(a1, a2);
    return 0;
}

// 0x430F04 dialogOption
int _dialogOption(const char* optionText, const char* replyText)
{
    if (dialogImpl.dialogStack[dialogImpl.dialogDepth].currentReply == -1) {
        return 0;
    }

    _replyAddOption(optionText, replyText, 0);

    return 0;
}

// 0x430F38 dialogOptionProc
int _dialogOptionProc(const char* optionText, int proc)
{
    if (dialogImpl.dialogStack[dialogImpl.dialogDepth].currentReply == -1) {
        return 1;
    }

    _replyAddOptionProc(optionText, proc, 0);

    return 0;
}

// 0x430FD4 dialogMessage
int dialogMessage(const char* a1, const char* a2, int timeout)
{
    // TODO: Incomplete.
    return -1;
}

// 0x431088 dialogGo
int dialogGo(int a1)
{
    // TODO: Incomplete.
    return -1;
}

// 0x431184 dialogGetExitPoint
int _dialogGetExitPoint()
{
    return dialogImpl.topDialogLine + (dialogImpl.topDialogReply << 16);
}

// 0x431198 dialogQuit
int _dialogQuit()
{
    if (dialogImpl.inDialog) {
        dialogImpl.exitDialog = 1;
    } else {
        _endDialog();
    }

    return 0;
}

// 0x4311B8 dialogSetOptionWindow
int dialogSetOptionWindow(int x, int y, int width, int height, char* background)
{
    dialogImpl.dialogOptionWindowX = x;
    dialogImpl.dialogOptionWindowY = y;
    dialogImpl.dialogOptionWindowWidth = width;
    dialogImpl.dialogOptionWindowHeight = height;
    dialogImpl.dialogOptionWindowBackground = background;
    return 0;
}

// 0x4311E0 dialogSetReplyWindow
int dialogSetReplyWindow(int x, int y, int width, int height, char* background)
{
    dialogImpl.dialogReplyWindowX = x;
    dialogImpl.dialogReplyWindowY = y;
    dialogImpl.dialogReplyWindowWidth = width;
    dialogImpl.dialogReplyWindowHeight = height;
    dialogImpl.dialogReplyWindowBackground = background;
    return 0;
}

// 0x431208 dialogSetBorder
int dialogSetBorder(int x, int y)
{
    dialogImpl.dialogBorderX = x;
    dialogImpl.dialogBorderY = y;
    return 0;
}

// 0x431218 dialogSetScrollUp
int _dialogSetScrollUp(int button, int x, char* normalImage, char* pressedImage, char* hoverImage, char* disabledImage, int y)
{
    dialogImpl.dialogScrollUpButton = button;
    dialogImpl.dialogScrollUpButtonX = x;

    if (dialogImpl.dialogScrollUpNormalImage != nullptr) {
        internal_free_safe(dialogImpl.dialogScrollUpNormalImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2750
    }
    dialogImpl.dialogScrollUpNormalImage = normalImage;

    if (dialogImpl.dialogScrollUpPressedImage != nullptr) {
        internal_free_safe(dialogImpl.dialogScrollUpPressedImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2752
    }
    dialogImpl.dialogScrollUpPressedImage = pressedImage;

    if (dialogImpl.dialogScrollUpHoverImage != nullptr) {
        internal_free_safe(dialogImpl.dialogScrollUpHoverImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2754
    }
    dialogImpl.dialogScrollUpHoverImage = hoverImage;

    if (dialogImpl.dialogScrollUpDisabledImage != nullptr) {
        internal_free_safe(dialogImpl.dialogScrollUpDisabledImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2756
    }
    dialogImpl.dialogScrollUpDisabledImage = disabledImage;

    dialogImpl.dialogScrollUpButtonY = y;

    return 0;
}

// 0x4312C0 dialogSetScrollDown
int _dialogSetScrollDown(int button, int x, char* normalImage, char* pressedImage, char* hoverImage, char* disabledImage, int y)
{
    dialogImpl.dialogScrollDownButton = button;
    dialogImpl.dialogScrollDownButtonX = x;

    if (dialogImpl.dialogScrollDownNormalImage != nullptr) {
        internal_free_safe(dialogImpl.dialogScrollDownNormalImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2765
    }
    dialogImpl.dialogScrollDownNormalImage = normalImage;

    if (dialogImpl.dialogScrollDownPressedImage != nullptr) {
        internal_free_safe(dialogImpl.dialogScrollDownPressedImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2767
    }
    dialogImpl.dialogScrollDownPressedImage = pressedImage;

    if (dialogImpl.dialogScrollDownHoverImage != nullptr) {
        internal_free_safe(dialogImpl.dialogScrollDownHoverImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2769
    }
    dialogImpl.dialogScrollDownHoverImage = hoverImage;

    if (dialogImpl.dialogScrollDownDisabledImage != nullptr) {
        internal_free_safe(dialogImpl.dialogScrollDownDisabledImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2771
    }
    dialogImpl.dialogScrollDownDisabledImage = disabledImage;

    dialogImpl.dialogScrollDownButtonY = y;

    return 0;
}

// 0x431368 dialogSetSpacing
int dialogSetOptionSpacing(int value)
{
    dialogImpl.dialogOptionSpacing = value;

    return 0;
}

// 0x431370 dialogSetOptionColor
int dialogSetOptionColor(float r, float g, float b)
{
    dialogImpl.dialogOptionColorR = (int)(r * kDialogOptionColorScale);
    dialogImpl.dialogOptionColorG = (int)(g * kDialogOptionColorScale);
    dialogImpl.dialogOptionColorB = (int)(b * kDialogOptionColorScale);

    dialogImpl.optionRGBSet = 1;

    return 0;
}

// 0x4313C8 dialogSetReplyColor
int dialogSetReplyColor(float r, float g, float b)
{
    dialogImpl.dialogReplyColorR = (int)(r * kDialogReplyColorScale);
    dialogImpl.dialogReplyColorG = (int)(g * kDialogReplyColorScale);
    dialogImpl.dialogReplyColorB = (int)(b * kDialogReplyColorScale);

    dialogImpl.replyRGBSet = 1;

    return 0;
}

// 0x431420 dialogSetOptionFlags
int _dialogSetOptionFlags(int flags)
{
    dialogImpl.dialogOptionFlags = flags & 0xFFFF;

    return 1;
}

// 0x431430
void dialogInit()
{
}

// 0x431434 dialogClose
void _dialogClose()
{
    if (dialogImpl.dialogScrollUpNormalImage) {
        internal_free_safe(dialogImpl.dialogScrollUpNormalImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2818
    }

    if (dialogImpl.dialogScrollUpPressedImage) {
        internal_free_safe(dialogImpl.dialogScrollUpPressedImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2819
    }

    if (dialogImpl.dialogScrollUpHoverImage) {
        internal_free_safe(dialogImpl.dialogScrollUpHoverImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2820
    }

    if (dialogImpl.dialogScrollUpDisabledImage) {
        internal_free_safe(dialogImpl.dialogScrollUpDisabledImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2821
    }

    if (dialogImpl.dialogScrollDownNormalImage) {
        internal_free_safe(dialogImpl.dialogScrollDownNormalImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2823
    }

    if (dialogImpl.dialogScrollDownPressedImage) {
        internal_free_safe(dialogImpl.dialogScrollDownPressedImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2824
    }

    if (dialogImpl.dialogScrollDownHoverImage) {
        internal_free_safe(dialogImpl.dialogScrollDownHoverImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2825
    }

    if (dialogImpl.dialogScrollDownDisabledImage) {
        internal_free_safe(dialogImpl.dialogScrollDownDisabledImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2826
    }
}

// 0x431518 dialogGetDialogDepth
int _dialogGetDialogDepth()
{
    return dialogImpl.dialogDepth;
}

// 0x431520 dialogRegisterWinDrawCallbacks
void _dialogRegisterWinDrawCallbacks(DialogFunc1* replyWinDrawCallback, DialogFunc2* optionsWinDrawCallback)
{
    dialogImpl.replyWinDrawCallback = replyWinDrawCallback;
    dialogImpl.optionsWinDrawCallback = optionsWinDrawCallback;
}

// 0x431530 dialogToggleMediaFlag
int _dialogToggleMediaFlag(int flag)
{
    if ((flag & dialogImpl.mediaFlag) == flag) {
        dialogImpl.mediaFlag &= ~flag;
    } else {
        dialogImpl.mediaFlag |= flag;
    }

    return dialogImpl.mediaFlag;
}

// 0x431554 dialogGetMediaFlag
int _dialogGetMediaFlag()
{
    return dialogImpl.mediaFlag;
}

} // namespace fallout
