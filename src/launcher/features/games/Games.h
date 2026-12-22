#pragma once
#include <string>
#include <vector>

#include "common/api/lobby/Lobby.h"

namespace coop::launcher::games {

// The open games of common/api/lobby: the hosts that let strangers in. A game is joined by a request the host answers in
// its game; the code comes sealed for this launcher alone.
using Game = lobby::Listed;

// The list in the launcher and the row that puts a hosted game in it
inline constexpr bool kOpenGames = true;

enum class State { Idle, Loading, Ready, Failed };
void Refresh();  // asks the signalling servers for the list (on a thread); the page calls it at open and every 20 s
State Status();
std::vector<Game> List();
bool Known();  // the last answer of the servers brought the list: a host not in it is not listed

enum class Answer { None, Waiting, Yes, No, Silent, NotProven };  // the last: a yes without the proof of the server_id, not taken
// serverId: the one its host has to prove (favorites::Row::ProofId); empty: none
void Ask(const Game& game, const std::string& nickname, const std::string& serverId = "");
Answer Asked();
std::string Code();      // the invite code of a host that said yes
std::string Password();  // and its game's password
std::string AskedHost(); // its nickname (UTF-8)
bool AskedPublic();      // a game of the public list: the mod asks before it takes strangers' skins there
void Forget();           // the request is over: the game started, or the page closed

}  // namespace coop::launcher::games
