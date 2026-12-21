#pragma once
#include "shared/ui/sa-menu/SaMenu.h"

namespace coop::ui {

// The F9 window's vehicles (F5 opens it there): the player's personal ones (entities/personal-car) with a button for each:
// out onto the nearest street, back, or bought back after a wreck. A second tab has every vehicle of the game where the
// host's server allows it.
void ShowVehiclesView(bool visible, bool ours = false);  // the tab is opened (ours: on the personal ones) or left
void RenderVehiclesView(sa::Page& p);

// A window of its own, by itself, at a garage: whether the car just put away becomes a personal one, with its plate and,
// all four places taken, the one it replaces. It takes the mouse and the keys while open.
void RenderVehicleQuestion();
bool VehicleQuestionOpen();
void RefuseVehicle();  // the question is answered with a no

}  // namespace coop::ui
