#pragma once
#include "../../mouse.h"

namespace fallout {
constexpr int kControllerGuide = 0x7d01;

constexpr int kControllerSettings = 0x7d02;
struct ControllerSettings {
    bool swapped;
    bool symbols;
    int deadzone;
};

ControllerSettings controllerSettings();
bool saveControllerSettings(ControllerSettings options);

void readController(int& x, int& y, MouseButtonEvent& buttons, int& wheel);
void showControllerGuide(bool settingsPage);
void resetControllerHud();
void syncControllerHud(bool visible);
} // namespace fallout
