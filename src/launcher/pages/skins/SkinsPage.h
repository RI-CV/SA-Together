#pragma once
#include <memory>

#include "shared/ui/Page.h"

namespace coop::launcher::pages {

std::unique_ptr<ui::Page> MakeSkins();

}  // namespace coop::launcher::pages
