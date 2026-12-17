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

// 0x5184B4 tods
int _tods = -1;

// 0x5184B8 topDialogLine
int _topDialogLine = 0;

// 0x5184BC topDialogReply
int _topDialogReply = 0;

// 0x5184E4 replyWinDrawCallback
DialogFunc1* _replyWinDrawCallback = nullptr;

// 0x5184E8 optionsWinDrawCallback
DialogFunc2* _optionsWinDrawCallback = nullptr;

// 0x5184EC defaultBorderX
int gDialogBorderX = 7;

// 0x5184F0 defaultBorderY
int gDialogBorderY = 7;

// 0x5184F4 defaultSpacing
int gDialogOptionSpacing = 5;

// 0x5184F8 replyRGBset
int _replyRGBset = 0;

// 0x5184FC optionRGBset
int _optionRGBset = 0;

// 0x518500 exitDialog
int _exitDialog = 0;

// 0x518504 inDialog
int _inDialog = 0;

// 0x518508 mediaFlag
int _mediaFlag = 2;

// 0x56DAE0 dialog
Dialog _dialog[4];

// Reply flags.
//
// 0x56DB60 defaultOption
short gDialogOptionFlags;

// 0x56DB64 w_option_win
int gDialogOptionWindowWidth;

// 0x56DB68 h_option_win
int gDialogOptionWindowHeight;

// 0x56DB6C x_option_win
int gDialogOptionWindowX;

// 0x56DB70 y_option_win
int gDialogOptionWindowY;

// 0x56DB74 pcx_option_win
char* gDialogOptionWindowBackground;

// 0x56DB7C
int gDialogReplyWindowWidth;

// 0x56DB80 heightFrom
int gDialogReplyWindowHeight;

// 0x56DB84
int gDialogReplyWindowX;

// 0x56DB88
int gDialogReplyWindowY;

// 0x56DB8C
char* gDialogReplyWindowBackground;

// 0x56DB90 replyPlaying
int _replyPlaying;

// 0x56DB94 replyWin
int _replyWin = -1;

// 0x56DB98 replyG
int gDialogReplyColorG;

// 0x56DB9C replyB
int gDialogReplyColorB;

// 0x56DBA4 optionG
int gDialogOptionColorG;

// 0x56DBA8 replyR
int gDialogReplyColorR;

// 0x56DBAC optionB
int gDialogOptionColorB;

// 0x56DBB0 optionR
int gDialogOptionColorR;

// 0x56DBB4 downButton
int gDialogScrollDownButton;

// 0x56DBB8
int gDialogScrollDownButtonX;

// 0x56DBBC
int gDialogScrollDownButtonY;

// 0x56DBC0
char* gDialogScrollDownNormalImage;

// 0x56DBC4
char* gDialogScrollDownPressedImage;

// 0x56DBC8
char* gDialogScrollDownHoverImage;

// 0x56DBCC
char* gDialogScrollDownDisabledImage;

// 0x56DBD0 replyTitleDefault
char* gDialogReplyTitle;

// 0x56DBD4 upButton
int gDialogScrollUpButton;

// 0x56DBD8
int gDialogScrollUpButtonX;

// 0x56DBDC
int gDialogScrollUpButtonY;

// 0x56DBE0 mem
char* gDialogScrollUpNormalImage;

// 0x56DBE4
char* gDialogScrollUpPressedImage;

// 0x56DBE8
char* gDialogScrollUpHoverImage;

// 0x56DBEC
char* gDialogScrollUpDisabledImage;

// 0x42F434 getReply
DialogReply* _getReply()
{
    DialogReply* reply;
    DialogOption* options;

    reply = &(_dialog[_tods].replies[_dialog[_tods].currentReply]);
    if (reply->options == nullptr) {
        reply->field_14 = 1;
        options = (DialogOption*)internal_malloc_safe(sizeof(DialogOption), __FILE__, __LINE__); // "..\\int\\DIALOG.C", 789
    } else {
        reply->field_14++;
        options = (DialogOption*)internal_realloc_safe(reply->options, sizeof(DialogOption) * reply->field_14, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 793
    }
    reply->options = options;

    return reply;
}

// 0x42F4C0 replyAddOption
void _replyAddOption(const char* a1, const char* a2, int a3)
{
    DialogReply* reply;
    int index;
    char* optionTextCopy;
    char* replyTextCopy;

    reply = _getReply();
    index = reply->field_14 - 1;
    reply->options[index].kind = 2;

    if (a1 != nullptr) {
        optionTextCopy = (char*)internal_malloc_safe(strlen(a1) + 1, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 805
        strcpy(optionTextCopy, a1);
        reply->options[index].text = optionTextCopy;
    } else {
        reply->options[index].text = nullptr;
    }

    if (a2 != nullptr) {
        replyTextCopy = (char*)internal_malloc_safe(strlen(a2) + 1, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 810
        strcpy(replyTextCopy, a2);
        reply->options[index].string = replyTextCopy;
    } else {
        reply->options[index].string = nullptr;
    }

    reply->options[index].font = windowGetFont();
    reply->options[index].drawFlags = gDialogOptionFlags;
    reply->options[index].flags = a3;
}

// 0x42F624 replyAddOptionProc
void _replyAddOptionProc(const char* a1, int a2, int a3)
{
    DialogReply* reply;
    int index;
    char* optionTextCopy;

    reply = _getReply();
    index = reply->field_14 - 1;

    reply->options[index].kind = 1;

    if (a1 != nullptr) {
        optionTextCopy = (char*)internal_malloc_safe(strlen(a1) + 1, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 830
        strcpy(optionTextCopy, a1);
        reply->options[index].text = optionTextCopy;
    } else {
        reply->options[index].text = nullptr;
    }

    reply->options[index].proc = a2;

    reply->options[index].font = windowGetFont();
    reply->options[index].drawFlags = gDialogOptionFlags;
    reply->options[index].flags = a3;
}

// 0x42F714 optionFree
void _optionFree(DialogOption* a1)
{
    if (a1->text != nullptr) {
        internal_free_safe(a1->text, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 844
    }

    if (a1->kind == 2) {
        if (a1->string != nullptr) {
            internal_free_safe(a1->string, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 846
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

    dialog = &(_dialog[_tods]);
    for (i = 0; i < dialog->repliesCount; i++) {
        reply = &(_dialog[_tods].replies[i]);

        if (reply->options != nullptr) {
            for (j = 0; j < reply->field_14; j++) {
                _optionFree(&(reply->options[j]));
            }

            internal_free_safe(reply->options, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 857
        }

        if (reply->audio != nullptr) {
            internal_free_safe(reply->audio, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 860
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
    if (_tods == -1) {
        return -1;
    }

    _topDialogReply = _dialog[_tods].currentReplyIndex;
    _replyFree();

    if (gDialogReplyTitle != nullptr) {
        internal_free_safe(gDialogReplyTitle, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 986
        gDialogReplyTitle = nullptr;
    }

    --_tods;

    return 0;
}

// 0x42FC70 printLine
void _printLine(int win, char** strings, int strings_num, int a4, int a5, int a6, int a7, ColorWithFlags color, TextAlignment textAlignment)
{
    int i;
    int lineY;

    for (i = 0; i < strings_num; i++) {
        lineY = a7 + i * fontGetLineHeight();
        windowPrintBuf(win, strings[i], strlen(strings[i]), a4, a5 + a7, a6, lineY, color, textAlignment);
    }
}

// 0x42FCF0 printStr
void _printStr(int win, char* a2, int a3, int a4, int a5, int a6, ColorWithFlags color, TextAlignment textAlignment, int a9)
{
    char** strings;
    int strings_num;

    strings = windowWordWrap(a2, a3, 0, &strings_num);
    _printLine(win, strings, strings_num, a3, a4, a5, a6, color, textAlignment);
    windowFreeWordList(strings, strings_num);
}

// 0x430104 abortReply
int _abortReply(int a1)
{
    int result;
    int y;
    int x;

    if (_replyPlaying == 2) {
        return _moviePlaying() == 0;
    } else if (_replyPlaying == 3) {
        return 1;
    }

    result = 1;
    if (a1) {
        if (_replyWin != -1) {
            if ((mouseGetEvent() & MouseButtonEvent::LeftButtonUp) == MouseButtonEvent::None) {
                result = 0;
            } else {
                mouseGetPosition(&x, &y);

                if (windowGetAtPoint(x, y) != _replyWin) {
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
    if (_replyPlaying != 2) {
        if (_replyPlaying == 1) {
            if (!(_mediaFlag & 2) && _replyWin != -1) {
                windowDestroy(_replyWin);
                _replyWin = -1;
            }
        } else if (_replyPlaying != 3 && _replyWin != -1) {
            windowDestroy(_replyWin);
            _replyWin = -1;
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
int _dialogStart(Program* a1)
{
    Dialog* ptr;

    if (_tods == 3) {
        return 1;
    }

    _tods++;

    ptr = &(_dialog[_tods]);
    ptr->program = a1;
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
    if (_tods == -1) {
        return 1;
    }

    _dialog[_tods].currentReplyIndex = 0;

    return 0;
}

// 0x430DE4 dialogGotoReply
int _dialogGotoReply(const char* a1)
{
    Dialog* dialog;
    DialogReply* reply;
    int i;

    if (_tods == -1) {
        return 1;
    }

    if (a1 != nullptr) {
        dialog = &(_dialog[_tods]);
        for (i = 0; i < dialog->repliesCount; i++) {
            reply = &(dialog->replies[i]);
            if (reply->label != nullptr && compat_stricmp(reply->label, a1) == 0) {
                dialog->currentReplyIndex = i;
                return 0;
            }
        }

        return 1;
    }

    _dialog[_tods].currentReplyIndex = 0;

    return 0;
}

// 0x430E84 dialogTitle
int dialogSetReplyTitle(const char* a1)
{
    if (gDialogReplyTitle != nullptr) {
        internal_free_safe(gDialogReplyTitle, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2561
    }

    if (a1 != nullptr) {
        gDialogReplyTitle = (char*)internal_malloc_safe(strlen(a1) + 1, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2564
        strcpy(gDialogReplyTitle, a1);
    } else {
        gDialogReplyTitle = nullptr;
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
int _dialogOption(const char* a1, const char* a2)
{
    if (_dialog[_tods].currentReply == -1) {
        return 0;
    }

    _replyAddOption(a1, a2, 0);

    return 0;
}

// 0x430F38 dialogOptionProc
int _dialogOptionProc(const char* a1, int a2)
{
    if (_dialog[_tods].currentReply == -1) {
        return 1;
    }

    _replyAddOptionProc(a1, a2, 0);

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
    return _topDialogLine + (_topDialogReply << 16);
}

// 0x431198 dialogQuit
int _dialogQuit()
{
    if (_inDialog) {
        _exitDialog = 1;
    } else {
        _endDialog();
    }

    return 0;
}

// 0x4311B8 dialogSetOptionWindow
int dialogSetOptionWindow(int a1, int a2, int a3, int a4, char* a5)
{
    gDialogOptionWindowX = a1;
    gDialogOptionWindowY = a2;
    gDialogOptionWindowWidth = a3;
    gDialogOptionWindowHeight = a4;
    gDialogOptionWindowBackground = a5;
    return 0;
}

// 0x4311E0 dialogSetReplyWindow
int dialogSetReplyWindow(int a1, int a2, int a3, int a4, char* a5)
{
    gDialogReplyWindowX = a1;
    gDialogReplyWindowY = a2;
    gDialogReplyWindowWidth = a3;
    gDialogReplyWindowHeight = a4;
    gDialogReplyWindowBackground = a5;

    return 0;
}

// 0x431208 dialogSetBorder
int dialogSetBorder(int a1, int a2)
{
    gDialogBorderX = a1;
    gDialogBorderY = a2;

    return 0;
}

// 0x431218 dialogSetScrollUp
int _dialogSetScrollUp(int a1, int a2, char* a3, char* a4, char* a5, char* a6, int a7)
{
    gDialogScrollUpButton = a1;
    gDialogScrollUpButtonX = a2;

    if (gDialogScrollUpNormalImage != nullptr) {
        internal_free_safe(gDialogScrollUpNormalImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2750
    }
    gDialogScrollUpNormalImage = a3;

    if (gDialogScrollUpPressedImage != nullptr) {
        internal_free_safe(gDialogScrollUpPressedImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2752
    }
    gDialogScrollUpPressedImage = a4;

    if (gDialogScrollUpHoverImage != nullptr) {
        internal_free_safe(gDialogScrollUpHoverImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2754
    }
    gDialogScrollUpHoverImage = a5;

    if (gDialogScrollUpDisabledImage != nullptr) {
        internal_free_safe(gDialogScrollUpDisabledImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2756
    }
    gDialogScrollUpDisabledImage = a6;

    gDialogScrollUpButtonY = a7;

    return 0;
}

// 0x4312C0 dialogSetScrollDown
int _dialogSetScrollDown(int a1, int a2, char* a3, char* a4, char* a5, char* a6, int a7)
{
    gDialogScrollDownButton = a1;
    gDialogScrollDownButtonX = a2;

    if (gDialogScrollDownNormalImage != nullptr) {
        internal_free_safe(gDialogScrollDownNormalImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2765
    }
    gDialogScrollDownNormalImage = a3;

    if (gDialogScrollDownPressedImage != nullptr) {
        internal_free_safe(gDialogScrollDownPressedImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2767
    }
    gDialogScrollDownPressedImage = a4;

    if (gDialogScrollDownHoverImage != nullptr) {
        internal_free_safe(gDialogScrollDownHoverImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2769
    }
    gDialogScrollDownHoverImage = a5;

    if (gDialogScrollDownDisabledImage != nullptr) {
        internal_free_safe(gDialogScrollDownDisabledImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2771
    }
    gDialogScrollDownDisabledImage = a6;

    gDialogScrollDownButtonY = a7;

    return 0;
}

// 0x431368 dialogSetSpacing
int dialogSetOptionSpacing(int value)
{
    gDialogOptionSpacing = value;

    return 0;
}

// 0x431370 dialogSetOptionColor
int dialogSetOptionColor(float a1, float a2, float a3)
{
    gDialogOptionColorR = (int)(a1 * kDialogOptionColorScale);
    gDialogOptionColorG = (int)(a2 * kDialogOptionColorScale);
    gDialogOptionColorB = (int)(a3 * kDialogOptionColorScale);

    _optionRGBset = 1;

    return 0;
}

// 0x4313C8 dialogSetReplyColor
int dialogSetReplyColor(float a1, float a2, float a3)
{
    gDialogReplyColorR = (int)(a1 * kDialogReplyColorScale);
    gDialogReplyColorG = (int)(a2 * kDialogReplyColorScale);
    gDialogReplyColorB = (int)(a3 * kDialogReplyColorScale);

    _replyRGBset = 1;

    return 0;
}

// 0x431420 dialogSetOptionFlags
int _dialogSetOptionFlags(int flags)
{
    gDialogOptionFlags = flags & 0xFFFF;

    return 1;
}

// 0x431430
void dialogInit()
{
}

// 0x431434 dialogClose
void _dialogClose()
{
    if (gDialogScrollUpNormalImage) {
        internal_free_safe(gDialogScrollUpNormalImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2818
    }

    if (gDialogScrollUpPressedImage) {
        internal_free_safe(gDialogScrollUpPressedImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2819
    }

    if (gDialogScrollUpHoverImage) {
        internal_free_safe(gDialogScrollUpHoverImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2820
    }

    if (gDialogScrollUpDisabledImage) {
        internal_free_safe(gDialogScrollUpDisabledImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2821
    }

    if (gDialogScrollDownNormalImage) {
        internal_free_safe(gDialogScrollDownNormalImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2823
    }

    if (gDialogScrollDownPressedImage) {
        internal_free_safe(gDialogScrollDownPressedImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2824
    }

    if (gDialogScrollDownHoverImage) {
        internal_free_safe(gDialogScrollDownHoverImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2825
    }

    if (gDialogScrollDownDisabledImage) {
        internal_free_safe(gDialogScrollDownDisabledImage, __FILE__, __LINE__); // "..\\int\\DIALOG.C", 2826
    }
}

// 0x431518 dialogGetDialogDepth
int _dialogGetDialogDepth()
{
    return _tods;
}

// 0x431520 dialogRegisterWinDrawCallbacks
void _dialogRegisterWinDrawCallbacks(DialogFunc1* a1, DialogFunc2* a2)
{
    _replyWinDrawCallback = a1;
    _optionsWinDrawCallback = a2;
}

// 0x431530 dialogToggleMediaFlag
int _dialogToggleMediaFlag(int a1)
{
    if ((a1 & _mediaFlag) == a1) {
        _mediaFlag &= ~a1;
    } else {
        _mediaFlag |= a1;
    }

    return _mediaFlag;
}

// 0x431554 dialogGetMediaFlag
int _dialogGetMediaFlag()
{
    return _mediaFlag;
}

} // namespace fallout
