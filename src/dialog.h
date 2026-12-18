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
    void* field_8;
    DialogOption* options;
    int field_10;
    int optionsCount;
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

int _dialogStart(Program* program);
int _dialogRestart();
int _dialogGotoReply(const char* label);
int dialogSetReplyTitle(const char* title);
int _dialogReply(const char* a1, const char* a2);
int _dialogOption(const char* optionText, const char* replyText);
int _dialogOptionProc(const char* optionText, int proc);
int dialogMessage(const char* a1, const char* a2, int timeout);
int dialogGo(int a1);
int _dialogGetExitPoint();
int _dialogQuit();
int dialogSetOptionWindow(int x, int y, int width, int height, char* background);
int dialogSetReplyWindow(int x, int y, int width, int height, char* background);
int dialogSetBorder(int x, int y);
int _dialogSetScrollUp(int button, int x, char* normalImage, char* pressedImage, char* hoverImage, char* disabledImage, int y);
int _dialogSetScrollDown(int button, int x, char* normalImage, char* pressedImage, char* hoverImage, char* disabledImage, int y);
int dialogSetOptionSpacing(int value);
int dialogSetOptionColor(float r, float g, float b);
int dialogSetReplyColor(float r, float g, float b);
int _dialogSetOptionFlags(int flags);
void dialogInit();
void _dialogClose();
int _dialogGetDialogDepth();
void _dialogRegisterWinDrawCallbacks(DialogFunc1* replyWinDrawCallback, DialogFunc2* optionsWinDrawCallback);
int _dialogToggleMediaFlag(int a1);
int _dialogGetMediaFlag();

} // namespace fallout

#endif /* DIALOG_H */
