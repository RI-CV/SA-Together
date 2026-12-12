#pragma once
#include <functional>
#include <string>

#include "entities/release/Release.h"

namespace launcher::updater {

struct Result {
    bool ok = false;
    bool restart = false;  // the package brought its own sa_together.exe: waiting as sa_together.exe.new
    std::string version;
    std::wstring error;
};

// Downloads the release's package and puts it over the game folder: coop.asi (kept disabled when it was), coop\ and
// the rest. The player's coop.ini and server.ini stay, given only the keys they lack. A blocking call for a worker
// thread: progress(stage, perMille), stage 0 the download, 1 the files.
Result Install(const release::Release& r, const std::function<void(int, int)>& progress);

// A running exe cannot be overwritten: a .cmd waits for this process to end, moves sa_together.exe.new over
// sa_together.exe and starts it again. The caller quits right after.
bool StartRestart();

}  // namespace launcher::updater
