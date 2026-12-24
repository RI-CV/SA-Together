#include "common/api/lobby/Lobby.h"

#ifdef _WIN32
#include <windows.h>  // DeleteFileW: the phone's is in Util.h
#endif

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <map>
#include <thread>
#include <vector>

#include "common/api/nat-traversal/NatTraversal.h"
#include "common/api/protocol/Protocol.h"
#include "common/config/version/Version.h"
#include "common/lib/util/Util.h"

namespace coop::lobby {

namespace {

std::string Hex(const void* data, size_t len) {
    static const char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(len * 2);
    for (size_t i = 0; i < len; ++i) {
        uint8_t b = ((const uint8_t*)data)[i];
        out += digits[b >> 4];
        out += digits[b & 15];
    }
    return out;
}
std::string Hex(const std::string& text) { return text.empty() ? "-" : Hex(text.data(), text.size()); }  // the servers trim a trailing space

int Digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
bool Unhex(const std::string& hex, std::vector<uint8_t>& out, size_t max) {
    if (hex.size() % 2 || hex.size() / 2 > max) return false;
    out.clear();
    for (size_t i = 0; i < hex.size(); i += 2) {
        int hi = Digit(hex[i]), lo = Digit(hex[i + 1]);
        if (hi < 0 || lo < 0) return false;
        out.push_back((uint8_t)(hi << 4 | lo));
    }
    return true;
}
// A name or a title never holds a control character, nor the Unicode marks that turn text around or hide it: with them a
// stranger's name can read as another one (the security check of 09.12)
bool PlainText(const std::string& s) {
    for (size_t i = 0; i < s.size(); ++i) {
        uint8_t c = (uint8_t)s[i];
        if (c < 32 || c == 127) return false;
        uint8_t c1 = i + 1 < s.size() ? (uint8_t)s[i + 1] : 0, c2 = i + 2 < s.size() ? (uint8_t)s[i + 2] : 0;
        if (c == 0xE2 && c1 == 0x80 && ((c2 >= 0x8B && c2 <= 0x8F) || (c2 >= 0xAA && c2 <= 0xAE))) return false;  // U+200B-200F, U+202A-202E
        if (c == 0xE2 && c1 == 0x81 && c2 >= 0xA6 && c2 <= 0xA9) return false;                                    // U+2066-2069
        if ((c == 0xD8 && c1 == 0x9C) || (c == 0xEF && c1 == 0xBB && c2 == 0xBF)) return false;                     // U+061C, U+FEFF
    }
    return true;
}
bool UnhexText(const std::string& hex, std::string& out, size_t max) {
    if (hex == "-") return out.clear(), true;
    std::vector<uint8_t> bytes;
    if (!Unhex(hex, bytes, max)) return false;
    out.assign(bytes.begin(), bytes.end());
    return PlainText(out);
}
bool UnhexKey(const std::string& hex, uint8_t key[crypto::kPubLen]) {
    std::vector<uint8_t> bytes;
    if (!Unhex(hex, bytes, crypto::kPubLen) || bytes.size() != crypto::kPubLen) return false;
    memcpy(key, bytes.data(), crypto::kPubLen);
    return true;
}
bool IsId(const std::string& s, size_t len) {
    if (s.size() != len) return false;
    for (char c : s)
        if (Digit(c) < 0) return false;
    return true;
}

// both sides' keys and the request bind the answer: another request's or another host's opens nothing
void Keys(const crypto::KexPair& mine, const uint8_t theirs[crypto::kPubLen], const Ask& ask, const uint8_t hostPub[crypto::kPubLen],
          const std::string& id, uint8_t out[64]) {
    std::string t = "satogether-lobby-answer|" + id + "|" + ask.reply + "|";
    t.append((const char*)ask.pub, crypto::kPubLen);
    t.append((const char*)hostPub, crypto::kPubLen);
    crypto::SessionKeys(mine, theirs, (const uint8_t*)t.data(), t.size(), nullptr, out);
}

// what the host's identity signs in an answer: the request with the player's key, the game with its own, and the answer
std::string ProofText(const Ask& ask, const uint8_t hostPub[crypto::kPubLen], const std::string& id, const std::string& answer) {
    std::string t = "satogether-lobby-proof|" + id + "|" + ask.reply + "|";
    t.append((const char*)ask.pub, crypto::kPubLen);
    t.append((const char*)hostPub, crypto::kPubLen);
    return t + answer;
}
std::string HostIdText(const std::string& game, const std::string& host) { return "satogether-hostid|" + game + "|" + host; }

void Commit(const uint8_t secret[kSecretLen], uint8_t out[kCommitLen]) {
    static const char kKey[] = "satogether-lobby-end";
    uint8_t mac[64];
    crypto::Hmac(kKey, sizeof kKey - 1, secret, kSecretLen, mac);
    memcpy(out, mac, kCommitLen);
}

}  // namespace

std::string IdOf(const uint8_t pub[crypto::kPubLen], const uint8_t commit[kCommitLen]) {
    static const char kKey[] = "satogether-lobby-id";
    uint8_t both[crypto::kPubLen + kCommitLen], mac[64];
    memcpy(both, pub, crypto::kPubLen);
    memcpy(both + crypto::kPubLen, commit, kCommitLen);
    crypto::Hmac(kKey, sizeof kKey - 1, both, sizeof both, mac);
    return Hex(mac, 8);
}

Session NewSession() {
    Session s;
    s.pair = crypto::NewKexPair();
    crypto::Random(s.secret, kSecretLen);
    memcpy(s.game.pub, s.pair.pub, crypto::kPubLen);
    Commit(s.secret, s.game.commit);
    s.game.id = IdOf(s.game.pub, s.game.commit);
    return s;
}

std::string Announce(const Game& g) {
    return Format("GAME %s %s %s %d %d %s %s %s %s", g.id.c_str(), Hex(g.pub, crypto::kPubLen).c_str(), Hex(g.commit, kCommitLen).c_str(),
                  g.players, g.max, g.language == "en" ? "en" : g.language == "es" ? "es" : "ru", Hex(g.version.substr(0, 16)).c_str(),
                  Hex(g.host.substr(0, 64)).c_str(), Hex(g.mission.substr(0, 96)).c_str());
}

std::string Gone(const Session& s) { return "GONE " + s.game.id + " " + Hex(s.secret, kSecretLen); }

namespace {
std::string KeptEnd(const std::wstring& file) {
    std::vector<uint8_t> bytes;
    if (!ReadFileBytes(file, bytes) || bytes.size() > 256) return "";
    std::string text(bytes.begin(), bytes.end());
    Game game;
    End end;
    Parse(text, game, end);
    return end.id.empty() ? "" : text;
}
}  // namespace

void KeepEnd(const std::wstring& file, const Session& s) {
    std::string text = Gone(s);
    WriteFileBytes(file, text.data(), text.size());
}

bool SendEnd(const std::wstring& file, int waitMs) {
    std::string text = KeptEnd(file);
    if (text.empty()) return false;
    auto replies = nat::SignalPublishAsync(kTopic, text);
    auto finish = [replies, file, text](int ms) {
        for (int at = 0; at < ms && !replies->Finished(); at += 50) std::this_thread::sleep_for(std::chrono::milliseconds(50));
        if (replies->ok > 0 && KeptEnd(file) == text) DeleteFileW(file.c_str());  // not the next game's, begun meanwhile
    };
    if (waitMs > 0) finish(waitMs);
    else std::thread(finish, 8000).detach();
    return true;
}

bool Parse(const std::string& text, Game& game, End& end) {
    std::vector<std::string> f = Split(text, ' ');
    std::vector<uint8_t> bytes;
    if (f.size() == 3 && f[0] == "GONE" && IsId(f[1], 16) && Unhex(f[2], bytes, kSecretLen) && bytes.size() == kSecretLen) {
        end.id = f[1];
        memcpy(end.secret, bytes.data(), kSecretLen);
        return false;
    }
    if (f.size() != 10 || f[0] != "GAME" || !IsId(f[1], 16)) return false;
    Game g;
    g.id = f[1];
    if (!UnhexKey(f[2], g.pub) || !Unhex(f[3], bytes, kCommitLen) || bytes.size() != kCommitLen) return false;
    memcpy(g.commit, bytes.data(), kCommitLen);
    if (IdOf(g.pub, g.commit) != g.id) return false;  // another key with somebody's id
    g.players = atoi(f[4].c_str()), g.max = atoi(f[5].c_str());
    g.language = f[6] == "en" || f[6] == "es" ? f[6] : "ru";
    // up to 8 since 2.1.0; an older launcher drops a game for more than 4, which it could not join anyway
    if (g.max < 2 || g.max > proto::kMaxPlayers || g.players < 1 || g.players > g.max) return false;
    if (!UnhexText(f[7], g.version, 16) || !UnhexText(f[8], g.host, 64) || !UnhexText(f[9], g.mission, 96) || g.host.empty()) return false;
    game = g;
    return true;
}

bool Ends(const End& end, const Game& game) {
    uint8_t commit[kCommitLen];
    Commit(end.secret, commit);
    return end.id == game.id && crypto::Equal(commit, game.commit, kCommitLen);
}

std::string AnnounceHostId(const identity::Key& key, const std::string& game, const std::string& host) {
    std::string name = SanitizeNickname(host), text = HostIdText(game, name);
    uint8_t sig[crypto::kSignLen];
    crypto::Sign(key.key, text.data(), text.size(), sig);
    return "HOSTID " + game + " " + Hex(key.key.pub, crypto::kSignPubLen) + " " + Hex(name) + " " + Hex(sig, sizeof sig);
}

bool ParseHostId(const std::string& text, std::string& game, HostId& out) {
    std::vector<std::string> f = Split(text, ' ');
    std::vector<uint8_t> pub, sig;
    std::string host;
    if (f.size() != 5 || f[0] != "HOSTID" || !IsId(f[1], 16)) return false;
    if (!Unhex(f[2], pub, crypto::kSignPubLen) || pub.size() != crypto::kSignPubLen) return false;
    if (!UnhexText(f[3], host, 64) || host.empty() || SanitizeNickname(host) != host) return false;
    if (!Unhex(f[4], sig, crypto::kSignLen) || sig.size() != crypto::kSignLen) return false;
    std::string signedText = HostIdText(f[1], host);
    if (!crypto::SignatureValid(pub.data(), signedText.data(), signedText.size(), sig.data())) return false;
    game = f[1];
    out = {identity::ServerIdOf(pub.data()), host};
    return true;
}

bool Listed::Compatible() const { return protocol == (int)kProtocolVersion; }

namespace {
std::string AskerText(const std::string& gameId, const Ask& a) {
    std::string t = "satogether-asker|" + gameId + "|" + a.reply + "|";
    t.append((const char*)a.pub, crypto::kPubLen);
    return t;
}
void PrivateKey(const uint8_t trust[identity::kTrustLen], const uint8_t nonce[16], uint8_t out[crypto::kKeyLen]) {
    static const char kLabel[] = "satogether-private";
    uint8_t msg[sizeof kLabel - 1 + 16], mac[64];
    memcpy(msg, kLabel, sizeof kLabel - 1);
    memcpy(msg + sizeof kLabel - 1, nonce, 16);
    crypto::Hmac(trust, identity::kTrustLen, msg, sizeof msg, mac);
    memcpy(out, mac, crypto::kKeyLen);
}
}  // namespace

std::string SealPrivate(const uint8_t trust[identity::kTrustLen], const std::string& inner) {
    uint8_t nonce[16], key[crypto::kKeyLen];
    crypto::Random(nonce, sizeof nonce);
    PrivateKey(trust, nonce, key);
    crypto::Channel ch;
    ch.Begin(key, key);
    std::vector<uint8_t> sealed;
    ch.Seal((const uint8_t*)inner.data(), inner.size(), sealed);
    return "PRIV " + Hex(nonce, sizeof nonce) + " " + Hex(sealed.data(), sealed.size());
}

bool OpenPrivate(const uint8_t trust[identity::kTrustLen], const std::string& text, std::string& inner) {
    std::vector<std::string> f = Split(text, ' ');
    std::vector<uint8_t> nonce, sealed, plain;
    if (f.size() != 3 || f[0] != "PRIV" || !Unhex(f[1], nonce, 16) || nonce.size() != 16 || !Unhex(f[2], sealed, 1500)) return false;
    uint8_t key[crypto::kKeyLen];
    PrivateKey(trust, nonce.data(), key);
    crypto::Channel ch;
    ch.Begin(key, key);
    if (!ch.Open(sealed.data(), sealed.size(), plain) || plain.empty()) return false;
    inner.assign(plain.begin(), plain.end());
    return true;
}

std::vector<Listed> Collect(const std::vector<std::string>& messagesIn, const std::vector<std::string>& idsIn,
                            const std::vector<std::string>& privates, const std::vector<Friend>& friends) {
    std::vector<End> ends;
    std::map<std::string, Listed> games;
    std::vector<std::string> messages = messagesIn, ids = idsIn;
    std::map<std::string, std::string> privateOf;  // a private game's id: the friend whose secret opened it
    for (const std::string& text : privates)
        for (const Friend& fr : friends) {
            std::string inner;
            if (!OpenPrivate(fr.trust, text, inner)) continue;
            size_t br = inner.find('\n');
            std::string first = inner.substr(0, br), second = br == std::string::npos ? "" : inner.substr(br + 1);
            Game g;
            End end;
            std::string game;
            HostId who;
            if (!Parse(first, g, end)) {  // its end, or nothing
                if (!end.id.empty()) messages.push_back(first);
                break;
            }
            // the friend's own game: signed by its server_id. Someone else with the pass cannot speak for it
            if (!ParseHostId(second, game, who) || game != g.id || who.id != fr.serverId) break;
            messages.push_back(first), ids.push_back(second), privateOf[g.id] = fr.serverId;
            break;
        }
    for (const std::string& text : messages) {
        Game g;
        End end;
        if (Parse(text, g, end)) {
            Listed one;
            static_cast<Game&>(one) = g;
            size_t slash = g.version.find('/');
            one.modVersion = g.version.substr(0, slash);
            one.protocol = slash == std::string::npos ? 0 : atoi(g.version.c_str() + slash + 1);
            one.privateGame = privateOf.count(g.id) > 0;
            games[g.id] = one;  // the later message of the same game: its players now (the id holds its key)
        } else if (!end.id.empty()) {
            ends.push_back(end);
        }
    }
    for (const std::string& text : ids) {
        // only the listed games' signatures are worked out: the topic holds the last hours' others
        auto at = text.size() > 24 ? games.find(text.substr(7, 16)) : games.end();
        std::string game;
        HostId one;
        if (at == games.end() || !ParseHostId(text, game, one)) continue;
        std::vector<HostId>& of = at->second.hostIds;
        auto same = std::find_if(of.begin(), of.end(), [&one](const HostId& h) { return h.id == one.id; });
        if (same == of.end()) of.push_back(one);
        else *same = one;  // the later message: the nickname now
    }
    std::vector<Listed> list;
    for (auto& [id, g] : games)
        if (std::none_of(ends.begin(), ends.end(), [&g](const End& e) { return Ends(e, g); })) list.push_back(g);
    std::sort(list.begin(), list.end(), [](const Listed& a, const Listed& b) {
        if (a.Compatible() != b.Compatible()) return a.Compatible();
        return a.players > b.players;
    });
    return list;
}

bool LoadList(std::vector<Listed>& out, const std::vector<Friend>& friends) {
    auto games = nat::SignalPollAsync(kTopic, std::to_string(kKeptSec) + "s");
    auto ids = nat::SignalPollAsync(kIdTopic, std::to_string(kIdKeptSec) + "s");
    // the private topic only for a player with friends' passes: nobody else can open a word of it
    auto privates = friends.empty() ? nullptr : nat::SignalPollAsync(kPrivateTopic, std::to_string(kPrivateKeptSec) + "s");
    for (int i = 0; i < 80 && !(games->Finished() && ids->Finished() && (!privates || privates->Finished())); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    out = Collect(games->ByTime(), ids->ByTime(), privates ? privates->ByTime() : std::vector<std::string>{}, friends);
    return games->ok > 0;
}

std::string Link(const Game& g) {
    return "satogether://join?g=" + g.id + "&k=" + Hex(g.pub, crypto::kPubLen);
}

int ParseLink(const std::string& text, Game& game) {
    size_t at = text.find("satogether://join");
    if (at == std::string::npos) return 0;
    at = text.find("g=", at);
    constexpr size_t kId = 2, kKey = 21, kLen = 85;  // g=<16>&k=<64>
    std::string q = at == std::string::npos ? "" : text.substr(at, kLen + 1);
    for (char& c : q)
        if (c >= 'A' && c <= 'F') c += 'a' - 'A';  // the topics are in lower case
    Game g;
    if (q.size() < kLen || q.compare(18, 3, "&k=") != 0 || (q.size() > kLen && Digit(q[kLen]) >= 0)) return -1;
    g.id = q.substr(kId, 16);
    if (!IsId(g.id, 16) || !UnhexKey(q.substr(kKey, 64), g.pub)) return -1;
    game = g;
    return 1;
}

std::string AskTopic(const std::string& id) { return "satogether-ask-" + id; }
std::string ReplyTopic(const std::string& reply) { return "satogether-reply-" + reply; }

void SignAsk(Ask& a, const identity::Key& me, const std::string& gameId) {
    a.signedByAsker = false;
    if (!me.Valid() || a.serverId.empty()) return;  // a host without an id may be 2.0.2: it takes no longer request
    std::string t = AskerText(gameId, a);
    memcpy(a.askerPub, me.key.pub, crypto::kSignPubLen);
    crypto::Sign(me.key, t.data(), t.size(), a.askerSig);
    a.signedByAsker = true;
}

std::string FormatAsk(const Ask& a) {
    std::string text = "ASK " + Hex(a.nickname.substr(0, 64)) + " " + a.reply + " " + Hex(a.pub, crypto::kPubLen) + (a.serverId.empty() ? "" : " ID");
    if (a.signedByAsker && !a.serverId.empty())
        text += " W" + Hex(a.askerPub, crypto::kSignPubLen) + Hex(a.askerSig, crypto::kSignLen);
    return text;
}

bool ParseAsk(const std::string& text, Ask& a, const std::string& gameId) {
    std::vector<std::string> f = Split(text, ' ');
    const bool proof = f.size() >= 5 && f[4] == "ID";
    const bool asker = f.size() == 6 && proof && f[5].size() == 1 + 2 * (crypto::kSignPubLen + crypto::kSignLen) && f[5][0] == 'W';
    if ((f.size() != 4 && !proof) || (f.size() == 6 && !asker) || f.size() > 6 || f[0] != "ASK" || !IsId(f[2], 24)) return false;
    Ask out;
    out.wantsProof = proof;
    out.reply = f[2];
    if (!UnhexText(f[1], out.nickname, 64) || out.nickname.empty() || !UnhexKey(f[3], out.pub)) return false;
    if (asker) {
        std::vector<uint8_t> pub, sig;
        if (!Unhex(f[5].substr(1, 2 * crypto::kSignPubLen), pub, crypto::kSignPubLen) || pub.size() != crypto::kSignPubLen ||
            !Unhex(f[5].substr(1 + 2 * crypto::kSignPubLen), sig, crypto::kSignLen) || sig.size() != crypto::kSignLen)
            return false;
        memcpy(out.askerPub, pub.data(), pub.size());
        memcpy(out.askerSig, sig.data(), sig.size());
        out.signedByAsker = true;
        std::string t = AskerText(gameId, out);
        // a signature for another game or another request proves nothing: the request stays, without an id
        if (!gameId.empty() && crypto::SignatureValid(out.askerPub, t.data(), t.size(), out.askerSig)) out.askerId = identity::ServerIdOf(out.askerPub);
    }
    a = out;
    return true;
}

std::string Answer(const crypto::KexPair& host, const Ask& ask, const std::string& id, bool yes, const std::string& code,
                   const std::string& password, const identity::Key& key) {
    uint8_t keys[64];
    Keys(host, ask.pub, ask, host.pub, id, keys);
    crypto::Channel ch;
    ch.Begin(keys + 32, keys);
    std::string plain = yes ? "Y" + code.substr(0, 40) + '\x1F' + password.substr(0, 64) : "N";
    if (ask.wantsProof && key.Valid()) {
        std::string text = ProofText(ask, host.pub, id, plain);
        uint8_t sig[crypto::kSignLen];
        crypto::Sign(key.key, text.data(), text.size(), sig);
        plain = "P" + std::string((const char*)key.key.pub, crypto::kSignPubLen) + std::string((const char*)sig, sizeof sig) + plain;
    }
    std::vector<uint8_t> sealed;
    ch.Seal((const uint8_t*)plain.data(), plain.size(), sealed);
    return "ANSWER " + Hex(sealed.data(), sealed.size());
}

int OpenAnswer(const crypto::KexPair& mine, const Ask& ask, const uint8_t hostPub[crypto::kPubLen], const std::string& id,
               const std::string& text, std::string& code, std::string& password) {
    std::vector<std::string> f = Split(text, ' ');
    std::vector<uint8_t> sealed, plain;
    if (f.size() != 2 || f[0] != "ANSWER" || !Unhex(f[1], sealed, 256)) return -1;
    uint8_t keys[64];
    Keys(mine, hostPub, ask, hostPub, id, keys);
    crypto::Channel ch;
    ch.Begin(keys, keys + 32);
    if (!ch.Open(sealed.data(), sealed.size(), plain) || plain.empty()) return -1;
    bool proven = false;
    constexpr size_t kProof = 1 + crypto::kSignPubLen + crypto::kSignLen;
    if (!ask.serverId.empty() && plain[0] == 'P' && plain.size() > kProof) {
        const uint8_t *pub = plain.data() + 1, *sig = pub + crypto::kSignPubLen;
        std::string signedText = ProofText(ask, hostPub, id, std::string(plain.begin() + kProof, plain.end()));
        proven = identity::ServerIdOf(pub) == ask.serverId && crypto::SignatureValid(pub, signedText.data(), signedText.size(), sig);
        plain.erase(plain.begin(), plain.begin() + kProof);
    }
    if (plain[0] == 'N') return 0;
    std::string text2(plain.begin() + 1, plain.end());
    size_t sep = text2.find('\x1F');
    if (plain[0] != 'Y' || sep == std::string::npos || sep == 0 || sep > 40) return -1;
    // both go into coop.ini as they are: a line break there would add keys of the host's choosing, and the code must be
    // an invite code, not an address or a path of the host's choosing (09.12)
    nat::Endpoint ep;
    uint64_t secret;
    if (!nat::ParseInviteCode(text2.substr(0, sep), ep, secret) || !PlainText(text2.substr(sep + 1))) return -1;
    if (!ask.serverId.empty() && !proven) return kNotProven;  // listed under an id its host does not hold
    code = text2.substr(0, sep);
    password = text2.substr(sep + 1);
    return 1;
}

}  // namespace coop::lobby
