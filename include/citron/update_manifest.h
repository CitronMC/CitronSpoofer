// The update manifest Citron Spoofer reads, and the rules for believing it.
//
// A header rather than part of updater.cpp so it can be tested without a network (see
// tools/update_manifest_tests.cpp): the parser decides whether an unsigned file off the internet may
// name the executable this tool downloads and renames over itself, and that decision is worth pinning
// down in tests. The logic is Citron Lite's lite_manifest.h, unchanged; only the wording is shorter,
// because the settings row that shows these errors is narrow.
#pragma once
#include <string>

namespace citron::updater {

// Where a published build must come from. The manifest names a full URL, the same shape Citron's and
// Citron Lite's manifests use, but it may only ever name a file on this one host.
inline constexpr char kUpdateOrigin[] = "https://citron.lol/";

struct Release {
    int version = 0;        // the integer compared against citron::kVersion
    std::string name;       // "1.1.0", for the user to read
    std::string sha256;     // lowercase hex, checked over the download
    std::string path;       // path on the update host, taken from the manifest url
};

namespace detail {

inline bool FieldStart(const std::string& text, const char* key, size_t& pos) {
    const std::string needle = std::string("\"") + key + "\"";
    const size_t at = text.find(needle);
    if (at == std::string::npos) return false;
    size_t i = at + needle.size();
    auto space = [&] { while (i < text.size() && (text[i] == ' ' || text[i] == '\t' ||
                                                  text[i] == '\r' || text[i] == '\n')) ++i; };
    space();
    if (i >= text.size() || text[i] != ':') return false;
    ++i;
    space();
    pos = i;
    return i < text.size();
}

inline bool ReadNumber(const std::string& text, const char* key, int& out) {
    size_t i = 0;
    if (!FieldStart(text, key, i)) return false;
    if (text[i] < '0' || text[i] > '9') return false;
    long long value = 0;
    while (i < text.size() && text[i] >= '0' && text[i] <= '9') {
        value = value * 10 + (text[i++] - '0');
        if (value > 1000000000LL) return false;
    }
    out = (int)value;
    return true;
}

inline bool ReadString(const std::string& text, const char* key, std::string& out) {
    size_t i = 0;
    if (!FieldStart(text, key, i)) return false;
    if (text[i] != '"') return false;
    ++i;
    std::string value;
    while (i < text.size() && text[i] != '"') {
        if (text[i] == '\\') return false;      // no escape is expected in any of these fields
        value.push_back(text[i++]);
        if (value.size() > 512) return false;
    }
    if (i >= text.size()) return false;
    out = value;
    return true;
}

inline bool LooksLikeSha256(const std::string& hex) {
    if (hex.size() != 64) return false;
    for (const char c : hex)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

} // namespace detail

// Reads the four fields the updater needs. Just enough JSON for a flat object, and it refuses anything
// it does not fully understand rather than guessing at it.
inline bool ParseManifest(const std::string& text, Release& out, std::string& error) {
    Release release;
    std::string url;
    if (!detail::ReadNumber(text, "version", release.version) ||
        !detail::ReadString(text, "versionName", release.name) ||
        !detail::ReadString(text, "sha256", release.sha256) ||
        !detail::ReadString(text, "url", url)) {
        error = "Update file is invalid";
        return false;
    }
    if (!detail::LooksLikeSha256(release.sha256)) {
        error = "Update file is invalid";
        return false;
    }
    if (release.version <= 0 || release.name.empty() || release.name.size() > 32) {
        error = "Update file is invalid";
        return false;
    }

    // The download stays on the host the manifest came from. A manifest free to name any URL is a
    // manifest that can point this tool at any file on the internet, and the tool renames what it
    // downloads over its own executable.
    const std::string origin(kUpdateOrigin);
    if (url.size() <= origin.size() || url.compare(0, origin.size(), origin) != 0) {
        error = "Update points off-site";
        return false;
    }
    release.path = url.substr(origin.size() - 1);   // keep the leading slash
    if (release.path.find("..") != std::string::npos ||
        release.path.find('\\') != std::string::npos) {
        error = "Update file is invalid";
        return false;
    }

    out = release;
    return true;
}

} // namespace citron::updater
