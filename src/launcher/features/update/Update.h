#pragma once
#include <cstdint>
#include <string>

namespace coop::launcher::update {

enum class Phase { Idle, Ready, Available, Working, Done, Failed };

struct Status {
    Phase phase = Phase::Idle;
    std::string have;              // the mod in the game folder, empty when there is none
    std::string latest;            // the newest release
    uint64_t done = 0, total = 0;  // bytes of this run
    int files = 0;                 // files written by the last run
    std::wstring error;
    bool install = false;          // the run puts the mod into a game without it
    bool needsAdmin = false;       // the folder is closed to an ordinary program (Program Files)
};

// Called by the pages on every pass: once the releases are there it compares the mod with the newest one and, when the
// settings let it, updates by itself (never while the game runs).
void Tick();
// Installs, updates or repairs the mod in the current game folder from the newest release's archive: only the files
// that differ are downloaded (verify: every file is checked by its checksum, not by its size and time).
// Another version is the player's choice, also an older one: the launcher then does not update that folder by itself. The
// player's coop.ini and server.ini stay, given the keys they lack; a mod turned off stays off.
void Run(bool verify, const std::string& version = "");
void Retry();  // the last run once more
void Cancel();
// Pictures of the pages (--shot): no update by itself, whatever the settings say (they stay as the player set them)
void HoldAuto();
// At start: what an earlier run left in the game folder and beside the launcher (a busy file's .satogether-old, a broken
// run's .satogether-new) goes
void Tidy();
Status Get();
bool Working();

}  // namespace coop::launcher::update
