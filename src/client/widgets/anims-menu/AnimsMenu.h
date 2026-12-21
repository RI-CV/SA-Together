#pragma once
#include "shared/ui/sa-menu/SaMenu.h"

namespace coop::ui {

// The F9 window's animations (U opens it there): the emotes by tabs (emotions, poses, actions, dances, together, own) with
// their numbers for /anims, the chosen one playing on a copy of CJ in its preview. Playing one closes the window.
void ShowAnimsView(bool visible);  // the tab is opened or left
void RenderAnimsView(sa::Page& p);

}  // namespace coop::ui
