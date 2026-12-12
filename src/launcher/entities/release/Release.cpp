#include "entities/release/Release.h"

#include <algorithm>
#include <cstdlib>

#include "common/lib/util/Util.h"
#include "shared/api/http/Http.h"
#include "shared/config/Settings.h"
#include "shared/lib/json/Json.h"

namespace launcher::release {

Version Version::Parse(std::string_view text) {
    Version v;
    while (!text.empty() && (text[0] == 'v' || text[0] == 'V' || text[0] == ' ')) text.remove_prefix(1);
    int parts[3] = {0, 0, 0};
    int n = 0;
    size_t i = 0;
    while (n < 3 && i < text.size() && text[i] >= '0' && text[i] <= '9') {
        int value = 0;
        while (i < text.size() && text[i] >= '0' && text[i] <= '9') value = value * 10 + (text[i++] - '0');
        parts[n++] = value;
        if (i < text.size() && text[i] == '.') ++i;
        else break;
    }
    if (n) {
        v.major = parts[0];
        v.minor = parts[1];
        v.patch = parts[2];
    }
    return v;
}

int Version::Compare(const Version& o) const {
    if (major != o.major) return major < o.major ? -1 : 1;
    if (minor != o.minor) return minor < o.minor ? -1 : 1;
    if (patch != o.patch) return patch < o.patch ? -1 : 1;
    return 0;
}

std::string Version::Str() const {
    return std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch);
}

bool Fetch(std::vector<Release>& out, std::string& why) {
    out.clear();
    http::Response r = http::Get(kReleasesApi, L"Accept: application/vnd.github+json\r\n");
    if (r.error) return why = "WinHTTP " + std::to_string(r.error), false;
    if (r.status != 200) return why = "HTTP " + std::to_string(r.status), false;
    json::Value root;
    if (!json::Parse(r.body, root) || root.type != json::Value::Array) return why = "JSON", false;
    for (const json::Value& item : root.items) {
        if (item.Flag("draft")) continue;
        Release rel;
        rel.tag = item.Str("tag_name");
        rel.name = item.Str("name");
        rel.body = item.Str("body");
        rel.date = item.Str("published_at").substr(0, 10);
        rel.version = Version::Parse(rel.tag);
        if (!rel.version.Valid()) continue;
        // the package: SA-Together-vX.Y.Z.zip, else the first .zip
        for (const json::Value& a : item["assets"].items) {
            std::string name = a.Str("name");
            std::string lower = coop::ToLower(name);
            if (lower.size() < 4 || lower.compare(lower.size() - 4, 4, ".zip")) continue;
            bool ours = lower.rfind("sa-together-", 0) == 0;
            if (rel.assetUrl.empty() || ours) {
                rel.assetName = name;
                rel.assetUrl = a.Str("browser_download_url");
                rel.assetSize = (uint64_t)a.Num("size");
                if (ours) break;
            }
        }
        out.push_back(std::move(rel));
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const Release& a, const Release& b) { return a.version.Compare(b.version) > 0; });
    return true;
}

std::wstring NotesText(const Release& r) {
    std::string out;
    for (std::string line : coop::Split(r.body, '\n')) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        // links: [text](url) -> text
        for (size_t open; (open = line.find('[')) != std::string::npos;) {
            size_t close = line.find("](", open);
            size_t end = close == std::string::npos ? close : line.find(')', close);
            if (end == std::string::npos) break;
            line = line.substr(0, open) + line.substr(open + 1, close - open - 1) + line.substr(end + 1);
        }
        std::string clean;
        for (size_t i = 0; i < line.size(); ++i) {
            if (line[i] == '`' || (line[i] == '*' && i + 1 < line.size() && line[i + 1] == '*')) {
                if (line[i] == '*') ++i;
                continue;
            }
            clean += line[i];
        }
        size_t hashes = 0;
        while (hashes < clean.size() && clean[hashes] == '#') ++hashes;
        if (hashes && hashes < clean.size() && clean[hashes] == ' ') {
            std::string title = coop::Trim(clean.substr(hashes));
            if (!out.empty()) out += "\r\n";
            out += title + "\r\n" + std::string(title.size() < 60 ? title.size() : 60, '-') + "\r\n";
            continue;
        }
        size_t indent = clean.find_first_not_of(' ');
        if (indent != std::string::npos && (clean[indent] == '-' || clean[indent] == '*') && indent + 1 < clean.size() &&
            clean[indent + 1] == ' ') {
            out += std::string(indent + 2, ' ') + "\xE2\x80\xA2 " + clean.substr(indent + 2) + "\r\n";  // a bullet
            continue;
        }
        out += clean + "\r\n";
    }
    return coop::Utf8ToWide(out);
}

}  // namespace launcher::release
