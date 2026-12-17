#ifndef DIALOG_H
#define DIALOG_H

#include "color.h"
#include "enums.h"
#include "interpreter.h"

namespace fallout {

typedef void DialogFunc1(int win);
typedef void DialogFunc2(int win);

struct DialogOption {
    char* text;
    union {
        int proc;
        char* string;
    };
    int kind;
    int field_C;
    int field_10;
    int flags;
    short font;
    short drawFlags;
};

struct DialogReply {
    void* text;
    char* label;
    void* audio;
    DialogOption* options;
    int optionsCount;
    int field_14;
    int field_18; // probably font number
};

struct Dialog {
    Program* program;
    DialogReply* replies;
    int repliesCount;
    int currentReply;
    int currentReplyIndex;
    int field_14;
    int field_18;
};

DialogReply* _getReply();
void _replyAddOption(const char* a1, const char* a2, int a3);
void _replyAddOptionProc(const char* a1, int a2, int a3);
void _optionFree(DialogOption* a1);
void _replyFree();
int _endDialog();
void _printLine(int win, char** strings, int strings_num, int a4, int a5, int a6, int a7, ColorWithFlags color, TextAlignment textAlignment);
void _printStr(int win, char* a2, int a3, int a4, int a5, int a6, ColorWithFlags color, TextAlignment textAlignment, int a9);
int _abortReply(int a1);
void _endReply();
void _drawStr(int win, char* a2, int font, int width, int height, int left, int top, ColorWithFlags color, TextAlignment textAlignment, int a10);
int _dialogStart(Program* a1);
int _dialogRestart();
int _dialogGotoReply(const char* a1);
int dialogSetReplyTitle(const char* a1);
int _dialogReply(const char* a1, const char* a2);
int _dialogOption(const char* a1, const char* a2);
int _dialogOptionProc(const char* a1, int a2);
int dialogMessage(const char* a1, const char* a2, int timeout);
int dialogGo(int a1);
int _dialogGetExitPoint();
int _dialogQuit();
int dialogSetOptionWindow(int a1, int a2, int a3, int a4, char* a5);
int dialogSetReplyWindow(int a1, int a2, int a3, int a4, char* a5);
int dialogSetBorder(int a1, int a2);
int _dialogSetScrollUp(int a1, int a2, char* a3, char* a4, char* a5, char* a6, int a7);
int _dialogSetScrollDown(int a1, int a2, char* a3, char* a4, char* a5, char* a6, int a7);
int dialogSetOptionSpacing(int value);
int dialogSetOptionColor(float a1, float a2, float a3);
int dialogSetReplyColor(float a1, float a2, float a3);
int _dialogSetOptionFlags(int flags);
void dialogInit();
void _dialogClose();
int _dialogGetDialogDepth();
void _dialogRegisterWinDrawCallbacks(DialogFunc1* a1, DialogFunc2* a2);
int _dialogToggleMediaFlag(int a1);
int _dialogGetMediaFlag();

} // namespace fallout

#endif /* DIALOG_H */
