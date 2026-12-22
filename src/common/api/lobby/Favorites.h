#pragma once
// The favourite hosts of the launcher's «Подключиться» and of the F9 window's open games: one file for both,
// %LOCALAPPDATA%\SA-Together\favorites.ini, and one way to look them up in the list of open games (Lobby.h).
//
//     [favorito_1]
//     apodo_host = Rafa_CJ
//     server_id = SAT-XXXX-XXXX-XXXX-XXXX
//     confianza = 1                 a trusted friend (2.0.3): first in the lists, let in at once if the player allows it
//     pase = dpapi:<hex>            the friend's pass's secret: its private games (sealed for this Windows user)
//
// The blocked ones, by server_id, in bloqueados.ini beside it: their games are not shown, their requests are dropped.
//
// A favourite with a server_id (HostIdentity.h) is known by it, whatever its nickname is now. Without one, or when the
// game comes with none (a host with 2.0.2 or older), it is known by its exact nickname alone, which anybody can take:
// such a match is only a possible one. A server_id in the file is never emptied nor replaced; the nickname beside it
// follows the host's.
#include <string>
#include <vector>

#include "common/api/lobby/Lobby.h"

namespace coop::favorites {

struct Favorite {
    std::string host, serverId;  // the nickname may be empty beside a server_id, until the host is seen
    bool trusted = false;
    std::string pass;            // the trust secret of its pass, 32 hex digits; empty: none
    const std::string& Name() const { return host.empty() ? serverId : host; }
};

std::vector<Favorite> List();                // the file as it is now: read again when the other program has changed it
bool CanKeep(const std::string& host);       // a nickname as the mod writes them (SanitizeNickname)
// Each reads the file anew, changes only its own entry and writes it, the other program waiting meanwhile. False: the
// file could not be read or written, and stays as it was.
// By its nickname alone a host kept already stays as it is. With a server_id: the entry that has it takes the nickname,
// or else the entry of this nickname that has none takes the id.
bool Add(const std::string& host, const std::string& serverId = "");
bool Remove(const Favorite& who);
// A friend's pass pasted: kept by its server_id, trusted, with its secret
bool AddPass(const identity::Pass& pass);
// Trust by server_id, one click: an entry is made for one not kept yet. Without trust the entry stays a favourite
bool SetTrusted(const std::string& serverId, const std::string& host, bool trusted);
bool Trusted(const std::string& serverId);
// The friends whose private games can be opened
std::vector<lobby::Friend> Friends();

// The blocked server_ids: blocking takes the favourite away too
struct BlockedOne {
    std::string serverId, host;
};
std::vector<BlockedOne> BlockedList();
bool Block(const std::string& serverId, const std::string& host);
bool Unblock(const std::string& serverId);
bool Blocked(const std::string& serverId);
// The nicknames now of the favourites known by their server_id in the list just loaded. Waits for the file: on a thread
void Learn(const std::vector<lobby::Listed>& games);

enum class Presence {
    Listed,   // found in the list of open games
    NotSeen,  // not there: its game is private, or it does not play
    Unknown,  // the list did not load
};

// A line of either list
struct Row {
    std::string key;    // the same line after the list came anew
    Favorite who;       // the favourite, or just the host: its nickname and server_id
    bool favorite = false;
    bool trusted = false;       // a trusted friend's: first in the lists
    Presence presence = Presence::Listed;
    bool possible = false;  // the favourite and the game share only a nickname
    lobby::Listed game;     // with Presence::Listed
    bool Listed() const { return presence == Presence::Listed; }
    // the server_id its host has to prove when asked to join: the favourite's, or the only one the game is listed with
    std::string ProofId() const { return favorite && !possible ? who.serverId : game.ServerId(); }
    bool CanTakeId() const { return favorite && possible && who.serverId.empty() && !game.ServerId().empty(); }
    bool Full() const { return Listed() && game.players >= game.max; }
    bool CanAsk() const { return Listed() && game.Compatible() && !Full(); }
};

struct Filter {
    std::wstring text;            // words of the host's nickname or its mission
    std::string language;         // "es", "en", "ru"; empty: all
    bool onlyAvailable = true;    // no game of another version, no full one
    void NextLanguage();
};

std::vector<Row> PublicRows(const std::vector<lobby::Listed>& games, const Filter& filter);
// known: the list of open games has loaded. The hosts found in it come first; only the filter's text counts
std::vector<Row> FavoriteRows(const std::vector<lobby::Listed>& games, bool known, const Filter& filter);
const Row* Find(const std::vector<Row>& rows, const std::string& key);

}  // namespace coop::favorites
