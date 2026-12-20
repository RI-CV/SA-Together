#pragma once
// The players' own skins (coop\skins) given to each other (SkinShare.cpp): the one a player wears is downloaded by those
// who lack it, for the session (skin::Temporary); all the host has, for good, when the player asks (the F4 window).
#include <cstdint>
#include <string>

namespace coop::skinshare {

// "Downloading the host's pack: 12 of 54 (31%)" for the windows, empty when nothing comes
std::string Status();

struct Pack {
    int skins = 0;  // the host's that our folder has not
    uint64_t bytes = 0;
    bool coming = false;
};
Pack HostPack();
std::string GetHostPack();  // why not all of it, empty: it comes
void StopHostPack();        // those that came stay

}  // namespace coop::skinshare
