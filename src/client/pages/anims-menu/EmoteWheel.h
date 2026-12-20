#pragma once
#include <cstdint>

namespace coop::ui {

// The emote wheel (F10): eight emotes round the middle of the screen, the one the mouse points at played with a click, any
// with its number 1-8. Which eight: coop.ini [wheel], set from the U window (a number typed there puts the chosen one into
// that place).
void ToggleEmoteWheel();
void SetEmoteWheelVisible(bool visible);
bool IsEmoteWheelVisible();
void RenderEmoteWheel();
// puts that emote into place 0-7 and keeps it
void SetWheelSlot(int slot, uint16_t emote);

}  // namespace coop::ui
