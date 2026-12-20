#pragma once
// The bars BarLife brings to life: where each one's door is outside and where its room is (the game's own entrances,
// the IPLs' enex entries), what drives up and who drinks there. The rooms are the game's: three bars of the map lead to
// the same one (interior 11), and where its counter, its tables and its floor are comes from the furniture the game
// puts there (gta_int.img's gen_int5_stream IPLs). A room whose furniture says little (18, 1) is measured on the spot.
#include <cstdint>

#include "shared/game/Game.h"

namespace coop::living {

struct BarSpot {
    float x, y, z;
    float heading;  // degrees, as SET_CHAR_HEADING (0 faces north, 90 west)
};

// a room's spot: at the counter, at a table (standing), seated on a chair, at a pool table (a cue in hand, the one at its
// end; the one beside it looks on), on the dance floor
enum class SpotKind : uint8_t { COUNTER, TABLE, SEAT, POOL, WATCH, DANCE };
struct RoomSpot {
    BarSpot at;
    SpotKind kind;
};

struct BarRoom {
    int area;            // the interior's id (CEntity::m_nAreaCode)
    game::CVector door;  // its entrance marker inside: the way out in a danger
    game::CVector bar;   // the counter (the middle of the furniture the customers face)
    const RoomSpot* spots;  // the furniture's: the counter, the tables, the chairs, the pool tables, the dance floor
    int spotCount;
    bool measure;           // more measured around the counter on the spot (the furniture says little)
    const BarSpot* bartender;  // behind the counter; null: none (the counter's back is not known)
    float floorZ;
};

// what a bar's street is like: the country's and the desert's (no radio, no dancing: drunks on the ground against the
// wall, smokers leaning, two by the bikes and pick-ups, one behind), the neighbourhood's (a ghettoblaster, rapping and
// dancing, a group drinking), the city's by night (couples at the door, smokers, a drunk swaying or leaning; music only
// at a club's)
enum class Biome : uint8_t { RURAL, HOOD, NIGHT };

// a person's place outside, measured (a survey with the world's collision: 3 m or more off the lanes and the cars'
// way in and out): at the door, against the front's wall, at the back or in an alley, beside a parked car, open ground
// for a radio
enum class Anchor : uint8_t { DOOR, WALL, BACK, CAR, RADIO };
struct OutAnchor {
    BarSpot at;  // heading: the way it faces (the wall's for BACK, out for WALL, the car's side for CAR)
    Anchor kind;
};

// who answers for a parked car taken (BarLife): Grove Street's own take it back with no weapon (the player's own
// neighbourhood), Queens' club with fists and its toys, the country's with a bat, a shovel or a knife and a shotgun or
// a pistol, the city's by night with a pistol or a submachine gun and a knife or fists
enum class Reprisal : uint8_t { RETAKE, TOYS, COUNTRY, CITY };

struct Bar {
    const char* name;
    game::CVector door;  // the entrance marker outside (the street's side of the door)
    game::CVector out;   // where the game puts a player who comes out: the door faces from `door` to it
    const BarRoom* room; // null: a bar with no room in the game (only its street)
    const int16_t* cars;  // models that park there, 0-ended
    const int16_t* people;  // the customers' models, 0-ended (negative: a woman)
    int16_t bartender;      // its model, 0: none
    Biome biome;
    bool danceFloor;        // dancers inside
    bool music;             // a radio outside (the neighbourhood's, a club's)
    const BarSpot* parking; // the parking spots, measured: on a lot, a berm or a car park, never the pavement or a lane
    int parkingCount;
    const OutAnchor* anchors;
    int anchorCount;
    Reprisal reprisal;
};

const Bar* Bars();
int BarCount();

}  // namespace coop::living
