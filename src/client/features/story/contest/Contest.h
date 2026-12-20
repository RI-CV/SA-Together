#pragma once
// A side activity played as a contest of 2 to 4 players (proto::kMaxPlayers). Who starts one may challenge the others (U)
// in its first 20 seconds; each who says yes (Y) within that time plays the same in its own game, and when all are done
// each game ranks them (pool stays a game for two: the game's own pool for two at the caller's table). The
// activities: basketball's points challenge, pool, the casino's blackjack, roulette and wheel of fortune (not the
// machines), dancing in a club, the lowrider meet, the stadiums' Kickstart, Blood Ring, 8-Track and Dirt Track, the
// races and the triathlons. Each player plays its own game as ever: the contest only reads the result.
#include <cstdint>
#include <string>
#include <vector>

namespace coop::contest {

// the box's line: a challenge to make or to answer ("Соревнование: бильярд. Вызвать игрока %s?"), the keys in hint;
// empty when there is nothing to say
std::string Text(std::string& hint);
// U (the challenge), Y or N (the answer). False when there was nothing to do (the key goes on to the game).
bool Key(int vk);
// the contest's board on top of the screen while one is on, and its result a while after
struct BoardRow {
    std::string name, value;
    bool leads = false;  // ahead now (or a winner)
    bool me = false;     // our player's row
    int place = 0;       // the result: its place (players with the same result share it); 0 while it goes on
};
struct BoardView {
    std::string title;           // the activity
    std::vector<BoardRow> rows;  // ours first while it goes on, by place at its end (2 to 4)
    std::string wait, how;       // our game not started yet: the time left to start it, and how
    int verdict = 0;  // the result: 1 we won alone, -1 we did not win, 2 first place shared (a draw of two); 0 it goes on
    int place = 0;    // the result: our place, of `of` players
    int of = 0;
};
bool Board(BoardView& out);  // false: none to show
// tests (the debug bot): the board as a contest of that kind (Contest.cpp; 0 basketball) shows it (1 our game not
// started, 2 both playing, 3 we won, 4 we lost)
void Preview(int step, int kind = 0);
// tests (the debug bot): our player plays that activity (Contest.cpp's numbers) with that result so far, as if its game's
// own were running; kind 0: that run ends. The contest around it (the call, the answers, the states, the ranking) is the
// real one. Never called by the mod itself
void TestRun(int kind, int32_t value);
// this player's activity may be a contest now (a side activity's call box offers it too: Y together, U a contest)
bool CanCall();
// the activity was called to be played together (a side activity's call): no contest of it
void JointCalled();
// a command of a script just ran (the triathlon's finish, Blood Ring's start)
void AfterCommand(void* script, uint16_t op, const uint8_t* ip);
// the answer a basketball court's script gets for that condition instead of its own (-1: its own)
int Answer(void* script, uint16_t op);
// the contest is played together instead (pool for two at the caller's table, Pool.cpp): over with no result line
void Drop();

}  // namespace coop::contest
