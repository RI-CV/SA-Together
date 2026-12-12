#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace launcher::release {

struct Version {
    int major = -1, minor = 0, patch = 0;
    bool Valid() const { return major >= 0; }
    static Version Parse(std::string_view text);  // "v1.2.0", "1.2", "v1.0"
    int Compare(const Version& o) const;          // <0 older, 0 same, >0 newer
    std::string Str() const;                      // "1.2.0"
};

// A published release of GitHub with its package: the .zip among its assets (SA-Together-vX.Y.Z.zip), never the
// launcher sa_together.exe published beside it nor GitHub's zipball (the source code, no game files)
struct Release {
    std::string tag, name, body, date;  // date: "2026-12-12"
    std::string assetUrl, assetName;    // empty: no package, it cannot be installed
    uint64_t assetSize = 0;
    Version version;
    bool HasPackage() const { return !assetUrl.empty(); }
};

// The newest release with a package (the list as Fetch gives it), nullptr when none has one
const Release* LatestInstallable(const std::vector<Release>& list);

// Every published release (no drafts), newest first. Blocking: GitHub's API over WinHTTP.
bool Fetch(std::vector<Release>& out, std::string& why);

// The release's notes (GitHub's Markdown) as plain text for a text box: headings, bullets, no marks.
std::wstring NotesText(const Release& r);

}  // namespace launcher::release
