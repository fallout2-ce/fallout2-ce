#pragma once
#include "../../mouse.h"

namespace fallout {
constexpr int kControllerGuide = 0x7d01;

constexpr int kControllerSettings = 0x7d02;
constexpr int kControllerConfirm = 0x7d03;
constexpr int kControllerBack = 0x7d04;
struct ControllerSettings {
    bool swapped;
    bool symbols;
    int deadzone;
    bool combatShortcuts;
};

ControllerSettings controllerSettings();
bool saveControllerSettings(ControllerSettings options);

void readController(int& x, int& y, MouseButtonEvent& buttons, int& wheel);
void showControllerGuide(bool settingsPage);
void resetControllerHud();
void syncControllerHud(bool visible, bool turn, bool attack);
int controllerButtonKey(int button, bool playerTurn);
} // namespace fallout
