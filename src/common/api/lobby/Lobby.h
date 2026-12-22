#pragma once
// The list of open games (the launcher's «Подключиться»): a host that lets strangers in announces its game on a topic of
// the signalling servers, a player asks on the game's own topic to be let in, the host answers in its game, and the
// invite code goes to that player alone, sealed for its key. Nobody's address is in the list: only the code holds the
// host's, and a stranger gets it after the host said yes.
//
// Every field is hex or a number: the servers' JSON escapes quotes, tabs and <>&, and the signalling code reads the
// message text as it stands (MessageText in NatTraversal.cpp).
#include <cstdint>
#include <string>
#include <vector>

#include "common/api/lobby/HostIdentity.h"
#include "common/lib/crypto/Crypto.h"

namespace coop::lobby {

// 2 since 09.12.2026: the id comes from the host's key and the end of a game carries the host's proof (the security
// check of 09.12: anybody could take a listed game's id with a key of its own, or end it). Format 1 is not read.
// SA:Together's own list: its games have the fork's functions and its third language.
constexpr const char* kTopic = "satogether-lobby-1";
// The servers count a visitor's messages a day (ntfy.sh takes 250 and answers 429 after), and the invite code's signalling
// goes through the same servers from the same address: a repeat every 150 s is ten hours of hosting there.
constexpr int kAnnounceEverySec = 150;  // the host repeats its game this often
constexpr int kChangeGapSec = 5;        // and says a change (players, its save) no sooner than this after the last time
constexpr int kKeptSec = 330;           // a game not repeated for this long has ended: one lost repeat is not an end
// The host's server_id goes on a topic of its own: 2.0.2 and older do not read it, and the list's messages stay as they
// were. The servers keep a message half a day and this topic is asked for further back than the games, so once an hour is
// enough (one lost repeat is no end here either): ten messages of the day's 250 in ten hours of hosting.
constexpr const char* kIdTopic = "satogether-hostid-1";
constexpr int kIdEverySec = 3600, kIdRetrySec = 300, kIdKeptSec = 7800;
constexpr size_t kMaxName = 20, kMaxMission = 48;
// A private game (not in the list) is announced to the holders of its host's pass alone (2.0.3): its GAME and HOSTID
// sealed with a key of the pass's trust secret, on a topic of their own, and seldom: nobody browses for it, the friend
// looks once in a while. "PRIV <nonce, 32 hex digits> <sealed hex>"; its end goes the same way.
constexpr const char* kPrivateTopic = "satogether-private-1";
constexpr int kPrivateEverySec = 300, kPrivateChangeGapSec = 60, kPrivateKeptSec = 660;

constexpr size_t kSecretLen = 16, kCommitLen = 8;

struct Game {
    std::string id;                     // 16 hex digits of the key and the commitment (IdOf): the requests' topic
    uint8_t pub[crypto::kPubLen] = {};  // the host's key for the session: only its answers open
    uint8_t commit[kCommitLen] = {};    // of the host's end secret: only the host can end its game in the list
    int players = 1, max = 2;
    std::string language;               // "ru", "en" or "es": the host's
    std::string version;                // the host's mod ("0.3.6")
    std::string host, mission;          // the host's nickname, its mission's title or a new game's (UTF-8)
};
// The host's session: a new key, a new end secret, the commitment to it and the id of both. Another key cannot come with
// a listed id (Parse checks it), and the end needs the secret only the host has.
struct Session {
    crypto::KexPair pair;
    uint8_t secret[kSecretLen] = {};
    Game game;  // id, pub and commit filled
};
Session NewSession();
std::string IdOf(const uint8_t pub[crypto::kPubLen], const uint8_t commit[kCommitLen]);

struct End {
    std::string id;
    uint8_t secret[kSecretLen] = {};
};
std::string Announce(const Game& g);
std::string Gone(const Session& s);  // the host stopped: its game leaves the list at once
// The end of a game whose process did not live to send it (it fell, or was closed at once): the words of the end lie in a
// file from the game's start in the list, and go when the game stops or at the next start of the mod or the launcher.
// Of nine games of an evening two were ended (12.12.2026), and a host that fell five times in ten minutes stood in the
// list five times.
constexpr const wchar_t* kEndFile = L"open_game.txt";  // in the mod's folder; the phone's launcher has the name too
void KeepEnd(const std::wstring& file, const Session& s);
// Sends the end the file holds, if any, and removes the file once a server took it: on a thread, or waiting for it no
// longer than waitMs. False when there is nothing to send.
bool SendEnd(const std::wstring& file, int waitMs = 0);
// A message of kTopic: a game (true), or the end of one (end.id filled). False for anything else.
bool Parse(const std::string& text, Game& game, End& end);
bool Ends(const End& end, const Game& game);  // the end's secret is the one the game committed to

// "HOSTID <game's id> <Ed25519 key> <nickname> <signature>": the holder of a server_id says that this game is its own,
// signing the game's id and its nickname. The id holds the game's key, so a signature seen here serves no other game.
struct HostId {
    std::string id, host;  // the server_id and the nickname signed with it
};
std::string AnnounceHostId(const identity::Key& key, const std::string& game, const std::string& host);

// inner: the GAME or GONE line, and for a game its HOSTID line after a line break
std::string SealPrivate(const uint8_t trust[identity::kTrustLen], const std::string& inner);
bool OpenPrivate(const uint8_t trust[identity::kTrustLen], const std::string& text, std::string& inner);
// A friend whose pass we keep: its private games open with its secret and must carry its server_id's signature
struct Friend {
    std::string serverId;
    uint8_t trust[identity::kTrustLen] = {};
};
bool ParseHostId(const std::string& text, std::string& game, HostId& out);  // with a right signature only

// A game of the list as a player sees it: its mod's version and network protocol taken apart
struct Listed : Game {
    // Who signed for it. Anybody can sign for a stranger's game with a key of its own, so there may be several; the host
    // proves its own in the answer to a request (Ask::serverId).
    std::vector<HostId> hostIds;
    std::string ServerId() const { return hostIds.size() == 1 ? hostIds[0].id : ""; }  // empty for 2.0.2 and older
    bool privateGame = false;  // from a friend's sealed announcement: its HOSTID is the friend's own (verified)
    std::string modVersion;  // "0.3.6"
    int protocol = 0;        // the host's network protocol: another one cannot connect
    bool Compatible() const;
};
// The open games in the messages of kTopic from every server at once (the launcher's list and the one of the mod's F9
// window): the latest message of each game, none that ended (an end seen on one server holds against its announcements
// on another), the ones that can be joined first, then the fuller ones (somebody plays there).
// ids: the messages of kIdTopic
// privates: the messages of kPrivateTopic, opened with the friends' secrets
std::vector<Listed> Collect(const std::vector<std::string>& messages, const std::vector<std::string>& ids = {},
                            const std::vector<std::string>& privates = {}, const std::vector<Friend>& friends = {});
// Asks the signalling servers for the topics and waits for them, eight seconds at most: on a thread. False: no list
bool LoadList(std::vector<Listed>& out, const std::vector<Friend>& friends = {});

// The invite link (15.12.2026): a request to join a game that need not be in the list. It holds the game's id and its
// host's key for this run of the server, no code, address, password or nickname: whoever has it asks, the host lets each
// one in or not, and a new server is a new key. Its form: satogether://join?g=<id>&k=<key>.
std::string Link(const Game& g);
// A link, alone or in the message it came with: 1 (id and pub filled), 0 no link there, -1 a cut or an old one
int ParseLink(const std::string& text, Game& game);
constexpr uint32_t kLinkMessage = 0x4B4E494C;  // WM_COPYDATA's dwData: the launcher gives a link to a running game or launcher

// A player's request: its nickname, the topic of the answer (random, the player's alone) and its key for this request
struct Ask {
    std::string nickname, reply;
    uint8_t pub[crypto::kPubLen] = {};
    // The player's side: the server_id the host has to prove. Only a host that announced one is asked for it ("ID" at the
    // end of the request): 2.0.2 and older take no such request.
    std::string serverId;
    bool wantsProof = false;  // the host's side: "ID" was there
    // Who asks (2.0.3): the player's own identity signs the request ("W<key><signature>" at its end), so a host can let a
    // trusted friend in at once or drop a blocked one. Sent only with "ID": older hosts take no longer request.
    uint8_t askerPub[crypto::kSignPubLen] = {}, askerSig[crypto::kSignLen] = {};
    bool signedByAsker = false;
    std::string askerId;  // the host's side: the server_id the signature proves (ParseAsk with the game's id)
};
void SignAsk(Ask& a, const identity::Key& me, const std::string& gameId);
std::string AskTopic(const std::string& id);
std::string ReplyTopic(const std::string& reply);
std::string FormatAsk(const Ask& a);
bool ParseAsk(const std::string& text, Ask& a, const std::string& gameId = "");

// The host's answer, sealed both ways (an answer of someone else's opens neither yes nor no): yes carries the code and
// the game's password, which the player let in needs as well. key: the host's identity; a player who asked for the proof
// gets, sealed before the rest, the public key and a signature over this request and the answer (the request's topic and
// key are new each time: they are the challenge)
std::string Answer(const crypto::KexPair& host, const Ask& ask, const std::string& id, bool yes, const std::string& code,
                   const std::string& password, const identity::Key& key = {});
// The asking player's side: 1 yes (code and password filled), 0 no, -1 not this host's answer to this request, or one
// whose code is no invite code or whose password holds a control character; kNotProven: a yes without the proof of
// ask.serverId, nothing filled
constexpr int kNotProven = 2;
int OpenAnswer(const crypto::KexPair& mine, const Ask& ask, const uint8_t hostPub[crypto::kPubLen], const std::string& id,
               const std::string& text, std::string& code, std::string& password);

}  // namespace coop::lobby
