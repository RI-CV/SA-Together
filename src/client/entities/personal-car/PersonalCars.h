#pragma once
// The player's personal vehicles: up to four and two aircraft, kept on this PC (coop\vehicles.ini) whatever game is played. One is offered
// when the player puts a car away in a safe house's garage (features/garages), comes out from the F5 window onto the
// nearest street, one at a time, with the plate chosen for it, and whatever happens to it (tuning, colours, damage) is kept
// by itself. A wreck is not lost: it is bought back. Aircraft are kept in the hangars of Las Venturas airport and Verdant
// Meadows, and left before the hangars of Los Santos and San Fierro (whose doors are painted on); a helicopter on any
// helipad too. A plane comes out on the runway of the nearest airport the story has opened, a helicopter on the nearest
// helipad reached on foot. Where aircraft are kept, a workshop paints and repairs ours (on a helipad, a helicopter).
#include <cstdint>
#include <string>
#include <vector>

#include "shared/game/Game.h"

namespace coop::cars {

constexpr int kCarSlots = 4, kAirSlots = 2, kSlots = kCarSlots + kAirSlots;  // the aircraft's places come last
constexpr int kRecoverPrice = 1000;
constexpr int kPaintPrice = 150, kRepairPrice = 500, kColours = 128;

enum Kind : uint8_t { KIND_CAR, KIND_BIKE, KIND_BOAT, KIND_PLANE, KIND_HELI, KIND_COUNT };
enum class State { Empty, Garage, Coming, Waiting, Out, Destroyed };  // Waiting: called to an airport we are not at yet

struct Info {
    State state = State::Empty;
    std::string name, plate;
    Kind kind = KIND_CAR;
    int condition = 100;  // percent of its health
    std::string where;    // Waiting: the airport
};
inline bool IsAircraft(Kind k) { return k == KIND_PLANE || k == KIND_HELI; }
Info Get(int slot);

// The window's buttons. False with the reason why not; `quiet`: it was said in the chat already, at the top left
bool TakeOut(int slot, std::string& error, bool& quiet);
bool PutAway(std::string& error);  // whoever sits in it gets out where they sit (other players' games too)
bool OpenWindow();                  // once: ours landed where aircraft are kept, the window to put it away
void StopWaiting();  // an aircraft called to an airport stays in its hangar
bool Recover(int slot, std::string& error);

// ---- the workshop: our aircraft that is out stands where aircraft are kept (a hangar, or before one), our player by it
bool CanTune(int slot);
int Colour(int slot, int which);  // 0 primary, 1 secondary; -1 when it cannot be tuned
uint32_t Palette(int colour);     // the game's colour as ARGB
bool Paint(int slot, int which, int colour, std::string& error);
bool NeedsRepair(int slot);
bool Repair(int slot, std::string& error);

// ---- the question at a garage
bool Offered();  // a car of our player's waits behind a shut garage door for the answer
std::string OfferedName();
bool OfferedAircraft();
void Accept(int slot, const std::string& plate);
void Decline();  // it goes into the garage as any car
int FreeSlot();  // for what is offered; -1: all places of its kind are taken
std::string CleanPlate(const std::string& text);  // what a plate can show: A-Z, 0-9 and spaces, eight at most

// ---- for features/garages
// a safe house's door shut: our personal car inside goes back to its place, the car our player drove there is offered.
// Returns that car (kept out of the garage's own store meanwhile), or null
game::CVehicle* DoorShut(bool (*inside)(void* garage, const game::CVector& pos), void* garage);
void SetDeclined(void (*store)(int handle));  // puts a car the player declined into the garage it stands in
bool IsOurs(game::CVehicle* v);               // our personal vehicle that is out

// ---- the free spawner, when the host's server allows it
struct Model {
    int id = 0;
    std::string name;
    Kind kind = KIND_CAR;
};
bool SpawnerAllowed();
const std::vector<Model>& Models();
bool Spawn(int model, std::string& error, bool& quiet);

// ---- the marks on the radar and the map (features/waypoint has the one hook of CRadar::DrawBlips)
void DrawMarks();
const uint16_t* IconRows(Kind kind);  // 16 rows of 16 pixels, the left one is the highest bit

}  // namespace coop::cars
