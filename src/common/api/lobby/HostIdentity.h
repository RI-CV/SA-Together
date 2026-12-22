#pragma once
// The host's lasting identity: an Ed25519 pair made once on this PC and the server_id read off its public half. The
// launcher and the game share the file, %LOCALAPPDATA%\SA-Together\host_identity.ini:
//
//     [identidad]
//     formato = 1
//     clave_privada = dpapi:<hex>           never sent, never logged; sealed for this Windows user (common/lib/secret)
//     clave_publica = <64 hex digits>
//     server_id = SAT-XXXX-XXXX-XXXX-XXXX  for the reader: the mod reckons it from the key
//     secreto_confianza = dpapi:<hex>       the friends' pass: it opens our private games' announcements (2.0.3)
//     pase_compartido = 1                   the pass was copied: a private game is announced to its holders
//
// A file of the first builds of 2.0.3 holds the private key as 64 hex digits: read so and sealed at once. One sealed on
// another PC or for another user cannot be opened here: it is put aside as host_identity.otro-pc.ini and a new identity
// made (the old server_id was that PC's).
//
// server_id: 75 bits of HMAC-SHA-512 of the public key in fifteen signs of the alphabet without I, L, O and U, and a
// sixteenth that catches a mistyped one. With its prefix it is longer than any nickname: one field takes both.
#include <cstdint>
#include <string>

#include "common/lib/crypto/Crypto.h"

namespace coop::identity {

constexpr size_t kTrustLen = 16;

struct Key {
    crypto::SignKey key;
    std::string serverId;  // empty: no identity
    uint8_t trust[kTrustLen] = {};
    bool passShared = false;
    bool Valid() const { return !serverId.empty(); }
};

// This PC's: read, or made at the first call. A damaged file is put aside as host_identity.damaged.ini and a new identity
// made; a file that cannot be read or written now gives no identity (a passing one would be no use) and is tried again later.
Key Own();
// A new trust secret: every pass given before stops opening our private games. False: the file could not be written
bool RegenerateTrust();
void MarkPassShared();

// The friend's pass: "SATPASE1 <server_id> <trust secret, 32 hex digits> <nickname>". Whoever pastes it keeps us as a
// trusted friend and sees our private games; the server_id is proven by the HOSTID signed inside each of them.
std::string PassOf(const Key& key, const std::string& nickname);
struct Pass {
    std::string serverId, host;
    uint8_t trust[kTrustLen] = {};
};
bool ParsePass(const std::string& text, Pass& out);

std::string ServerIdOf(const uint8_t pub[crypto::kSignPubLen]);
// A server_id as people type it (small letters, no hyphens, O for 0) in its one form; empty when it is none
std::string ParseServerId(const std::string& text);
// What the favourites' field takes: a server_id with the nickname after it, or either alone. False: neither is there
bool ParseShared(const std::string& text, std::string& serverId, std::string& host);

}  // namespace coop::identity
