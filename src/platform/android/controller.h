#pragma once
#include "../../mouse.h"

namespace fallout {
constexpr int kControllerGuide = 0x7d01;

constexpr int kControllerSettings = 0x7d02;
constexpr int kControllerConfirm = 0x7d03;
constexpr int kControllerBack = 0x7d04;
constexpr int kControllerTakeAll = 0x7d05;
constexpr int kControllerPreviousTarget = 0x7d06;
constexpr int kControllerNextTarget = 0x7d07;
enum class ButtonStyle { Auto,
    Xbox,
    PlayStation,
    Switch };

struct ControllerSettings {
    bool swapped;
    bool symbols;
    int deadzone;
    bool combatShortcuts;
    ButtonStyle style = ButtonStyle::Auto;
    bool actionWheel = true;
    bool cycleTargets = false;
};

ControllerSettings controllerSettings();
ButtonStyle resolveButtonStyle(ButtonStyle style);
bool saveControllerSettings(ControllerSettings options);

void readController(int& x, int& y, MouseButtonEvent& buttons, int& wheel);
void showControllerGuide(bool settingsPage);
void resetControllerHud();
bool controllerHintsEnabled();
void drawTakeAllHint(int window, int buttonX);
void updateControllerGameplay(bool playerTurn);
#ifdef FALLOUT_R1_RADIAL
void updateControllerRadial(bool held, unsigned int now);
#endif
void syncControllerHud(bool visible, bool turn, bool attack);
int controllerButtonKey(int button, bool playerTurn);
} // namespace fallout
