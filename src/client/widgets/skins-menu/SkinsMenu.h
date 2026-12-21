#pragma once
#include "shared/ui/sa-menu/SaMenu.h"

namespace coop::ui {

// The F9 window's skins (F4 opens it there): the game's people by tabs (men, women, gangs, service) with their model
// numbers, the packs, the player's own and the favourites, the chosen one standing in its preview, worn with Enter or the
// button (features/skins). What is typed searches them all.
void ShowSkinsView(bool visible);  // the tab is opened or left
void RenderSkinsView(sa::Page& p);
bool SkinsViewSearching();  // something is typed

}  // namespace coop::ui
