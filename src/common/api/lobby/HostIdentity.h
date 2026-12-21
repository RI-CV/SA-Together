#pragma once
// The host's lasting identity: an Ed25519 pair made once on this PC and the server_id read off its public half. The
// launcher and the game share the file, %LOCALAPPDATA%\SA-Together\host_identity.ini:
//
//     [identidad]
//     formato = 1
//     clave_privada = <64 hex digits>      never sent, never logged
//     clave_publica = <64 hex digits>
//     server_id = SAT-XXXX-XXXX-XXXX-XXXX  for the reader: the mod reckons it from the key
//
// server_id: 75 bits of HMAC-SHA-512 of the public key in fifteen signs of the alphabet without I, L, O and U, and a
// sixteenth that catches a mistyped one. With its prefix it is longer than any nickname: one field takes both.
#include <cstdint>
#include <string>

#include "common/lib/crypto/Crypto.h"

namespace coop::identity {

struct Key {
    crypto::SignKey key;
    std::string serverId;  // empty: no identity
    bool Valid() const { return !serverId.empty(); }
};

// This PC's: read, or made at the first call. A damaged file is put aside as host_identity.damaged.ini and a new identity
// made; a file that cannot be read or written now gives no identity (a passing one would be no use) and is tried again later.
Key Own();

std::string ServerIdOf(const uint8_t pub[crypto::kSignPubLen]);
// A server_id as people type it (small letters, no hyphens, O for 0) in its one form; empty when it is none
std::string ParseServerId(const std::string& text);
// What the favourites' field takes: a server_id with the nickname after it, or either alone. False: neither is there
bool ParseShared(const std::string& text, std::string& serverId, std::string& host);

}  // namespace coop::identity
