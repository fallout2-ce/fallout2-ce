#ifndef FALLOUT_TEST_AGENT_H_
#define FALLOUT_TEST_AGENT_H_

#include "combat_defs.h"
#include "obj_types.h"

struct SDL_Window;

namespace fallout {

typedef struct Object Object;
typedef struct Program Program;

// Test agent for unattended runs. Does nothing unless the game is started with
// `--test-agent=<port>`. It connects to a driver on localhost and talks JSON
// lines.
// Call before the window is created.
void testAgentParseArguments(int argc, char** argv);

// True for a test run. The window then ignores focus and the real mouse and
// keyboard.
bool testAgentIsActive();

// True while the agent owns mouse and keyboard. False without an agent, and
// after the driver hands the game to a person ("control" command).
bool testAgentControlsInput();

// Connects to the driver. Call once the game is initialized.
void testAgentInit();
void testAgentExit();

// Takes `@eval <id> <value>` script messages. Returns false for other messages.
bool testAgentHandleDebugMessage(const char* message);

// Screens that have no GameMode flag.
// Forwards a line of the message window, the game's feedback to player actions.
void testAgentHandleMonitorMessage(const char* message);
// Mouse state the driver set. It replaces the real device in a test run.
void testAgentGetMouse(int* x, int* y, bool* leftButton, bool* rightButton);
// Text the game shows or logs, forwarded to the driver.
void testAgentHandleDebugLog(const char* message);
void testAgentHandleFloatingText(const Object* speaker, const char* text);
void testAgentHandlePopup(const char* title, const char** body, int bodyLength);
// What the engine does, as opposed to what it prints.
void testAgentHandleScriptProc(const Object* owner, int proc, int scriptIndex);
// An unattended window stays off the desktop unless asked for.
bool testAgentHidesWindow();
// Shows the new window behind the others, unable to take focus until the
// driver says the game has loaded.
void testAgentShowWindow(SDL_Window* window);
// Who did what to whom in a fight, and who was left.
void testAgentHandleAttack(const Attack* attack);
void testAgentHandleFlee(const Object* critter);
void testAgentHandleCombat(bool starting, Object* const* combatants, int count);
void testAgentHandleDoor(const Object* door, bool open);
void testAgentHandleGlobalVar(int variable, int from, int to);
// One event per sfall hook call. [argsJson] and [returnsJson] are JSON arrays.
void testAgentHandleHook(int hookType, int scriptCount, const char* argsJson, const char* returnsJson);
// One event per script error, with the script, procedure, bytecode offset and
// opcode. Identical errors are counted: the event is sent for the first one
// and for every power of two after it, with the running count and the first
// and last time. A summary of repeated errors is sent when the game exits.
void testAgentHandleScriptError(const char* message);
// One event per unique (script, bytecode offset, taken) branch edge when trace_branch is enabled.
void testAgentHandleBranch(const Program* program, int offset, bool taken);
void testAgentSetMainMenu(bool active);
void testAgentSetInGame(bool active);

} // namespace fallout

#endif /* FALLOUT_TEST_AGENT_H_ */
