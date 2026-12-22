#pragma once
// Life at the bars of BarLocations (living_world 1-3), local to each game like the rest of the ambient life.
// Outside, with our player within 65 m of a bar's door: 2 to 5 cars of its part of the map on the bar's measured
// parking spots (BarLocations: a car park, a berm or a lot, never the pavement nor a lane), each checked right before:
// the world's ground under it and no car nor player within 3.5 m; open to anyone. Up to 6 people of its part of the map (more
// from 18 to 4 h) on the bar's measured anchors (the door, the front's wall, the back, beside a parked car, open ground),
// doing what its kind of street does: the country's and the desert's drunks on the ground against the wall with a
// bottle, smokers leaning, two talking by a bike or a pick-up, one relieving himself behind the bar (no music, no
// dancing); the neighbourhood's a ghettoblaster by the lowriders with one rapping and one dancing, a group drinking and
// smoking, one in the side alley; the city's by night a couple at the door, smokers on the pavement, a drunk leaning on
// the front, two dancing by a radio only at a club.
// Inside its room (the one interior LivingWorld does not pause in): 4 to 8 customers on the furniture's spots, by
// kind: at the counter (ordering, or drinking), standing at the tall tables, seated on the chairs, a cue at a pool table
// and one looking on, at a coin-op, two or three dancing only where there is a dance floor (the country's more at the
// counter and the tables, drinking), and a bartender, playing the game's own animations (BAR, INT_OFFICE, POOL,
// DANCING). A gun aimed by our player or fired near sends them away: outside they flee, inside they duck or run for the
// door. Everything goes past 80 m, out of the room, or at once on LivingWorld's pauses (a mission, a cutscene, the
// setting off, a crowd).
// A parked car our player gets into, drives off or hits: the bar answers once. At Grove Street's one of its people runs
// to it, pulls our player out of the driver's seat and drives it away (no weapon); elsewhere 1 or 2 of the street's go
// for our player (TASK_KILL_CHAR_ON_FOOT) with the bar's weapons (Reprisal, BarLocations), each given once its model
// is in. They go past 100 m, with our player's death or with the pauses.
//
// Shared with the other players (2.0.4) when every game in the session can (G_BAR_SCENE, LivingSync.h): one game runs
// each scene, the first whose player came near (two at once: the host, then the lower number). Its people and cars are
// announced as any (Peds, Vehicles: the others see copies, their props with G_PED_PROP, their flight and crouch with
// Peds' states); the others make nothing but the radio where it stands, tell the owner of their player's aim or shot
// near (it reacts) and of a parked car their player takes (the reprisal goes for that player). The owner going past
// 80 m or out of the room hands the scene to the nearest other player still near, who makes the same again (the same
// hour and level, nothing again if its people fled or went for a player); nobody near: it ends for everyone. An owner
// that leaves the session: its copies here are deleted and the scene is claimed again.
// Kept out of the network otherwise (a game of 2.0.3 in the session, or alone): the people are script people marked as
// this game's (Peds::MarkLocal: never announced), the cars script cars kept local (Vehicles::KeepLocal: not announced
// while nobody drives them; one our player takes, Vehicles::ReleaseLocal: an ordinary car of the network, out of the
// bar's scene). The radio is always a script object of no mission of each game's (the mission objects' sync announces
// only a mission's); the pool cue a weapon of its person.
#include "shared/game/Game.h"

namespace coop::living {

bool InBarRoom(game::CPlayerPed* me);  // in the room of one of the bars (area and place)
// each frame, after ScanThreats; inside: our player is in a bar's room
void UpdateBars(game::CPlayerPed* me, int level, bool inside);
// all of it gone (alive: the entities still exist and are deleted; false on a world reset: forgotten)
void DropAllBars(bool alive);
void ReleaseBarModels();  // the models and the game's IFPs asked for, deletable again
int BarCarsNow();
int BarPeopleNow();

// G_BAR_SCENE (the handler) and the session's events
void InstallBarMessages();
void BarsSessionStart();  // we share the scenes (HELLO)
void BarsPeerJoin(uint8_t id);
void BarsPeerResync(uint8_t id);
void BarsPeerLeave(uint8_t id);  // the scenes it ran: its copies here go, claimed again
void BarsSessionEnd();

}  // namespace coop::living
