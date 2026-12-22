#pragma once
// The Freeroam mode's Mod Menu (2.1.0): a column at the left of the screen in the F9 window's colours, between the chat
// and the radar, worked by the keys alone (the arrows, Enter, Backspace), in free play and in story missions alike. It
// opens only while the host has the Freeroam mode on (entities/freeroam/FreeroamRules.h's MenuAccess); what it does is
// features/freeroam's, the host's world and cheats features/time-weather's and features/cheats'.
namespace coop::ui {

// Core's key routing, before the game's: the menu's key, the ramp's, the arrows while it is open, the free camera's keys.
// busy: a cheat code is being typed or the pause menu is up (the menu's letters then go to the game). True: taken
bool ModMenuKey(int vk, bool repeat, bool busy);
void RenderModMenu();
bool ModMenuOpen();  // the party's list at the left makes room for it
void CloseModMenu();

}  // namespace coop::ui
