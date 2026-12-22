#pragma once
// Ambient life (living_world in coop.ini's [game], F9 > Settings > Game): the random people near our player carry
// everyday things and now and then stop for a routine (PedAmbientBehavior), with the props and walks of
// coop\assets\living (AssetLoader); rats come out by the rubbish (RatSpawner) and flocks of birds land on open ground
// (BirdSpawner), drawn after the world (Fauna); the bars get cars at the door and customers inside (BarLife). Each game
// decorates its own population; what the game's people play goes with Peds' states (an animation of a block the other
// game lacks is left out there), and since 2.0.4 what they carry and their routines with G_PED_PROP (the copies draw it
// whatever their own setting is); one game runs each bar's scene and the others see it (BarLife, G_BAR_SCENE). Rats and
// birds stay each game's own. Paused at once,
// its props, its fauna and its bars' people taken away, during a mission, a cutscene, inside an interior and when the
// people's pool holds more than 85 (a crowd the game is busy with). A bar's room is the one interior it goes on in.
#include "shared/lib/core/Core.h"

namespace coop::living {

class LivingWorld : public Module {
public:
    const char* Name() const override { return "LivingWorld"; }
    void OnInstallHooks() override;
    void OnPostProcess() override { Update(); }
    void OnGameShutdown() override;  // the world goes: the people with it
    void OnGameExit() override;      // RenderWare still up: the props' clumps freed
    void OnSessionStart() override;  // the bars' scenes shared (BarLife)
    void OnSessionEnd() override;    // the copies' props and the others' scenes forgotten
    void OnPeerJoin(uint8_t id) override;    // told again what ours carry and run
    void OnPeerResync(uint8_t id) override;
    void OnPeerLeave(uint8_t id) override;   // the scenes it ran go here and are claimed again

    static LivingWorld& Instance();
    void Update();
    void Shutdown();  // the props taken away, the routines ended, the game's blocks given back

private:
    enum class Pause { NONE, OFF, MISSION, INTERIOR, CROWD, CUTSCENE };
    Pause m_pause = Pause::OFF;
    bool m_active = false;
    bool m_noAssets = false;
    bool m_loaded = false;  // LoadAssets was called (for ours or for the copies)
    bool m_inBar = false;  // in a bar's room (BarLife): only the bar goes on
    uint64_t m_scanMs = 0, m_faunaMs = 0;
};

}  // namespace coop::living
