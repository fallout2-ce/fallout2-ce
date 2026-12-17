#ifndef GAME_DIALOG_H
#define GAME_DIALOG_H

#include "art.h"
#include "interpreter.h"
#include "obj_types.h"

namespace fallout {

extern Object* gGameDialogSpeaker;
extern bool gGameDialogSpeakerIsPartyMember;
extern HeadFrmId gGameDialogHeadFrmId;
extern int gGameDialogSid;

int gameDialogInit();
int gameDialogReset();
int gameDialogExit();
bool _gdialogActive();
bool gameDialogWindowActive();

// True while the reply and options are on screen and the game waits for a choice.
bool gameDialogIsAwaitingChoice();
const char* gameDialogGetReplyText();
int gameDialogGetOptionCount();
const char* gameDialogGetOptionText(int index);
void gameDialogEnter(Object* speaker, int mode);
void _gdialogSystemEnter();
void gameDialogStartLips(const char* audioFileName);
int gameDialogEnable();
int gameDialogDisable();
int _gdialogInitFromScript(const HeadFrmId& headFrmId, HeadFidget reaction);
int _gdialogExitFromScript();
void gameDialogSetBackground(const BackgroundFrmId& background);
void gameDialogRenderSupplementaryMessage(const char* msg);
int _gdialogStart();
int _gdialogSayMessage();
int gameDialogAddMessageOptionWithProcIdentifier(int messageListId, int messageId, const char* procName, int reaction);
int gameDialogAddTextOptionWithProcIdentifier(int messageListId, const char* text, const char* procName, int reaction);
int gameDialogAddMessageOptionWithProc(int messageListId, int messageId, int proc, int reaction);
int gameDialogAddTextOptionWithProc(int messageListId, const char* text, int proc, int reaction);
int gameDialogSetMessageReply(Program* program, int messageListId, int messageId);
int gameDialogSetTextReply(Program* program, int messageListId, const char* text);
int _gdialogGo();
void _gdialogUpdatePartyStatus();
void _talk_to_critter_reacts(int reaction);
int gameDialogGetBarterModifier();
void gameDialogSetBarterModifier(int modifier);
int gameDialogBarter(int modifier);
void gameDialogEndBarter();
bool gameDialogIsBarterWindowExpanded();
int gameDialogGetWindow();
int gameDialogGetBackgroundWindow();
void gameDialogSetPartyMemberCcMsgIds(const ProtoId& protoId, int startMsgId, int endMsgId);
void gameDialogResetPartyMemberCcMsgIds();

} // namespace fallout

#endif /* GAME_DIALOG_H */
