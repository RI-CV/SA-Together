#pragma once

namespace coop::ui {

// The F5 window: the player's personal vehicles (entities/personal-car) with a button for each: out onto the nearest street,
// back, or bought back after a wreck. A second tab has every vehicle of the game where the host's server allows it. The same
// window asks at a garage whether the car just put away becomes a personal one, with its plate and, all four places taken,
// the one it replaces. It takes the mouse and the keys while open.
void ToggleVehiclesMenu();
void CloseVehiclesMenu();  // the question is answered with a no
bool IsVehiclesMenuVisible();
bool VehiclesMenuAsks();   // it is the question at a garage
void RenderVehiclesMenu();

}  // namespace coop::ui
