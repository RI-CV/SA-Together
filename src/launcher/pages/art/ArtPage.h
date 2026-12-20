#pragma once
#include <memory>

#include "shared/ui/Page.h"

namespace coop::launcher::pages {

std::unique_ptr<ui::Page> MakeArt();       // the player's own pictures of the menu
std::unique_ptr<ui::Page> MakeArtImage();  // one of them: where it goes, its size and place

}  // namespace coop::launcher::pages
