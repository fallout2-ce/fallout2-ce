#pragma once
#include "../../art.h"
#include "../../game_mouse.h"
#include "controller_state.h"

namespace fallout {

bool controllerWheelInput(const ControllerState::Sample& pad, bool swapped);
bool controllerWheelRequested();
int controllerChooseAction(int x, int y, const GameMouseActionMenuItem* items, int count,
    const InterfaceFrmId frames[][2]);
void controllerCycleTarget(Object** actors, int count, int direction);

} // namespace fallout
