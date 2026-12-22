#include "entities/freeroam/FreeroamState.h"

namespace coop::freeroam {

namespace {
GlobalState g_world;
DensityScale g_peds, g_cars;
}  // namespace

GlobalState& World() { return g_world; }
bool ClockPaused() { return g_world.clockPaused; }
DensityScale& PedScale() { return g_peds; }
DensityScale& CarScale() { return g_cars; }
float PedBase(float current) { return g_peds.Base(current); }
float CarBase(float current) { return g_cars.Base(current); }

}  // namespace coop::freeroam
