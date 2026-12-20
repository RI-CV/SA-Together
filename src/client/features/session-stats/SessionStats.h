#pragma once
#include <cstdint>

namespace coop::session_stats {

// what a player did in this session, as its game counts it (features/session-stats): the F2 window shows them
struct Figures {
    uint32_t seconds = 0;  // connected
    uint16_t deaths = 0;
    uint16_t kills = 0;    // people killed (CStats 121)
    uint16_t wrecked = 0;  // vehicles destroyed (CStats 122, 123, 124)
    float footKm = 0.0f, roadKm = 0.0f, waterKm = 0.0f, airKm = 0.0f;
    int32_t earned = 0;    // money come in
};

// ours, or that player's as its game said last (false: not known yet)
bool Of(uint8_t id, Figures& f);

}  // namespace coop::session_stats
