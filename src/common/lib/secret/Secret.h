#pragma once
// Secrets kept in the player's files (the game's password in coop.ini, the host identity's keys) sealed by Windows for this
// user on this PC (DPAPI, CryptProtectData): another account or another PC reads nothing. Stored as "dpapi:<hex>"; a value
// without the prefix is an older version's plain one, read as it is and sealed at the next write.
#include <string>

namespace coop::secret {

constexpr const char* kPrefix = "dpapi:";

// "dpapi:<hex>"; an empty value stays empty. If Windows cannot seal it, the plain value (logged): a lost password is worse
std::string Protect(const std::string& plain);

enum class Read {
    Plain,      // no prefix: a value of an older version, taken as it is
    Protected,  // opened
    Failed,     // sealed for another user or PC, or damaged: out is empty
};
Read Reveal(const std::string& stored, std::string& out);
std::string RevealOrEmpty(const std::string& stored);  // the value, empty when it cannot be opened
bool IsProtected(const std::string& stored);

}  // namespace coop::secret
