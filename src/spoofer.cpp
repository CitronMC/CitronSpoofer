#include "citron/spoofer.h"
#include "citron/log.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <tlhelp32.h>
#include <wincred.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>

namespace citron::spoof {

namespace {

constexpr DWORD kAccessRW  = PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION;
constexpr DWORD kAccessRO  = PROCESS_QUERY_INFORMATION | PROCESS_VM_READ;
constexpr SIZE_T kScanCap  = 128ull * 1024 * 1024;
constexpr SIZE_T kSweepCap = 256ull * 1024 * 1024;

unsigned long long NowMs() {
    using namespace std::chrono;
    return (unsigned long long)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

bool IsHex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

// The first run of exactly-32 hex, else a dashed GUID (dashes stripped), else "": the same shapes
// Bedrock's device id takes on the wire and in the credential store.
std::string ExtractId(const std::string& text) {
    const size_t n = text.size();
    for (size_t i = 0; i + 32 <= n; ++i) {
        size_t j = 0;
        while (j < 32 && IsHex(text[i + j])) ++j;
        if (j == 32) {
            // reject a 33rd hex char so we do not clip the middle of a longer token
            if (i + 32 < n && IsHex(text[i + 32])) continue;
            std::string out = text.substr(i, 32);
            for (char& c : out) c = (char)std::tolower((unsigned char)c);
            return out;
        }
    }
    // dashed GUID 8-4-4-4-12
    for (size_t i = 0; i + 36 <= n; ++i) {
        bool ok = true;
        const int dash[4] = { 8, 13, 18, 23 };
        int d = 0;
        for (int k = 0; k < 36 && ok; ++k) {
            if (k == dash[d]) { ok = (text[i + k] == '-'); if (d < 3) ++d; }
            else ok = IsHex(text[i + k]);
        }
        if (ok) {
            std::string out;
            for (int k = 0; k < 36; ++k) if (text[i + k] != '-') out += (char)std::tolower((unsigned char)text[i + k]);
            if (out.size() == 32) return out;
        }
    }
    return {};
}

// Find `needle` in `hay` starting at `from`, or npos.
//
// memchr first, memcmp only at candidates. The obvious loop (memcmp at every byte offset) costs a
// call per byte, which over a process's worth of committed memory is billions of calls and made a
// single sweep take about four seconds. The device id's first byte is one of 16 hex characters, so
// memchr (SIMD in the CRT) skips ~94% of positions at memory bandwidth.
size_t FindBytes(const char* hay, size_t hayLen, const char* needle, size_t nLen, size_t from) {
    if (nLen == 0 || hayLen < nLen) return (size_t)-1;
    const size_t last = hayLen - nLen;
    for (size_t i = from; i <= last; ) {
        const void* hit = std::memchr(hay + i, (unsigned char)needle[0], last - i + 1);
        if (!hit) return (size_t)-1;
        const size_t at = (const char*)hit - hay;
        if (std::memcmp(hay + at, needle, nLen) == 0) return at;
        i = at + 1;
    }
    return (size_t)-1;
}

HANDLE Open(unsigned long pid, DWORD access) {
    return pid ? OpenProcess(access, FALSE, (DWORD)pid) : nullptr;
}

} // namespace

std::string GenerateDeviceId() {
    static thread_local std::mt19937_64 rng(std::random_device{}() ^ (uint64_t)NowMs());
    static const char* hex = "0123456789abcdef";
    std::string out(32, '0');
    for (int i = 0; i < 32; ++i) out[i] = hex[rng() & 0xF];
    return out;
}

std::string SanitizeDeviceId(const std::string& in) {
    // A pasted log line or "DID: …:port" collapses to the id it contains; a half-typed id keeps its
    // hex so the field can show "N of 32 characters".
    std::string extracted = ExtractId(in);
    if (!extracted.empty()) return extracted;
    std::string hexOnly;
    for (char c : in) if (IsHex(c)) { hexOnly += (char)std::tolower((unsigned char)c); if (hexOnly.size() == 32) break; }
    return hexOnly;
}

bool IsValidDeviceId(const std::string& id) {
    if (id.size() != 32) return false;
    for (char c : id) if (!IsHex(c)) return false;
    return true;
}

bool FindMinecraft(unsigned long& pid) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe{}; pe.dwSize = sizeof(pe);
    bool found = false;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"Minecraft.Windows.exe") == 0) { pid = pe.th32ProcessID; found = true; break; }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

std::string ReadCredentialDeviceId() {
    PCREDENTIALW cred = nullptr;
    if (!CredReadW(L"Microsoft\\Xbox\\Settings\\DeviceId", CRED_TYPE_GENERIC, 0, &cred) || !cred)
        return {};
    std::string result;
    if (cred->CredentialBlobSize > 0 && cred->CredentialBlob) {
        const BYTE* blob = cred->CredentialBlob;
        const DWORD n = cred->CredentialBlobSize;
        // stored as UTF-16 on this key; fall back to raw bytes if that yields nothing usable
        std::string utf16;
        for (DWORD i = 0; i + 1 < n; i += 2) if (blob[i]) utf16 += (char)blob[i];
        result = ExtractId(utf16);
        if (result.empty()) {
            std::string raw((const char*)blob, n);
            result = ExtractId(raw);
        }
    }
    CredFree(cred);
    return result;
}

std::string DetectVersion(unsigned long pid) {
    HANDLE h = Open(pid, PROCESS_QUERY_LIMITED_INFORMATION);
    if (!h) h = Open(pid, kAccessRO);
    if (!h) return {};
    wchar_t path[MAX_PATH]; DWORD sz = MAX_PATH;
    std::string ver;
    if (QueryFullProcessImageNameW(h, 0, path, &sz)) {
        DWORD dummy = 0;
        DWORD infoSize = GetFileVersionInfoSizeW(path, &dummy);
        if (infoSize) {
            std::vector<BYTE> buf(infoSize);
            if (GetFileVersionInfoW(path, 0, infoSize, buf.data())) {
                VS_FIXEDFILEINFO* ffi = nullptr; UINT len = 0;
                if (VerQueryValueW(buf.data(), L"\\", (void**)&ffi, &len) && ffi) {
                    char out[48];
                    std::snprintf(out, sizeof(out), "%u.%u.%u.%u",
                                  HIWORD(ffi->dwFileVersionMS), LOWORD(ffi->dwFileVersionMS),
                                  HIWORD(ffi->dwFileVersionLS), LOWORD(ffi->dwFileVersionLS));
                    ver = out;
                }
            }
        }
    }
    CloseHandle(h);
    return ver;
}

// Value that follows an ASCII JSON key like "ClientId":"…", read up to the closing quote.
static std::string JsonStringAfter(const std::string& buf, const char* key) {
    size_t at = buf.find(key);
    if (at == std::string::npos) return {};
    at += std::strlen(key);
    size_t end = buf.find('"', at);
    if (end == std::string::npos || end - at > 128) return {};
    return buf.substr(at, end - at);
}

// The device id held by Bedrock's telemetry common property "ClientId", or "".
//
// 1.16 only has the "ClientId":"<id>" JSON while a telemetry event is being serialized, so an attach
// made late in a session found none and the panel sat on "reading..." for good. The property itself
// lives for the whole session, as a map node measured on 1.16.0.2:
//   +0x00  std::string key  "ClientId"   (small-string form: size 8, capacity 15)
//   +0x20  std::string name "ClientId"   (the property repeats its own name)
//   +0x40  Json::Value, a pointer to the id string, with type byte 4 (stringValue) at +0x48
// Every field is checked and the target must be a NUL-terminated id, because whatever this returns
// becomes the id the sweep rewrites everywhere: a looser match that latched onto some other GUID would
// corrupt that GUID across the whole process. A build laid out differently returns "", which just
// leaves the panel reading, as before.
static std::string PropertyClientId(HANDLE h, const char* buf, size_t got) {
    static const char kName[] = "ClientId";          // sizeof() includes the NUL an SSO buffer keeps
    auto ssoName = [&](size_t at) {
        unsigned long long size = 0, cap = 0;
        std::memcpy(&size, buf + at + 16, 8);
        std::memcpy(&cap,  buf + at + 24, 8);
        return std::memcmp(buf + at, kName, sizeof(kName)) == 0 && size == 8 && cap == 15;
    };
    for (size_t from = 0;;) {
        const size_t k = FindBytes(buf, got, kName, sizeof(kName), from);
        if (k == (size_t)-1) return {};
        from = k + 1;
        if (k % 8 != 0 || got - k < 0x50 || !ssoName(k) || !ssoName(k + 0x20) || buf[k + 0x48] != 4)
            continue;
        unsigned long long p = 0;
        std::memcpy(&p, buf + k + 0x40, 8);
        char s[37] = {};
        SIZE_T r = 0;
        if (!ReadProcessMemory(h, (LPCVOID)(ULONG_PTR)p, s, sizeof(s), &r) || r != sizeof(s)) continue;
        const size_t len = s[32] == '\0' ? 32 : s[36] == '\0' ? 36 : 0;
        bool ok = len != 0;
        for (size_t i = 0; ok && i < len; ++i) {
            const bool dash = len == 36 && (i == 8 || i == 13 || i == 18 || i == 23);
            ok = dash ? s[i] == '-' : IsHex(s[i]);
        }
        if (ok) return ExtractId(std::string(s, len));
    }
}

MemIdentity ScanIdentity(unsigned long pid) {
    MemIdentity id;
    HANDLE h = Open(pid, kAccessRO);
    if (!h) return id;

    std::string property;          // PropertyClientId's answer, used only if no JSON blob turns up
    MEMORY_BASIC_INFORMATION mbi{};
    unsigned char* addr = nullptr;
    std::vector<char> buf;
    while (VirtualQueryEx(h, addr, &mbi, sizeof(mbi)) == sizeof(mbi)) {
        const SIZE_T region = mbi.RegionSize;
        const bool readable = mbi.State == MEM_COMMIT &&
            (mbi.Protect == PAGE_READWRITE || mbi.Protect == PAGE_EXECUTE_READWRITE || mbi.Protect == PAGE_READONLY);
        if (readable && region <= kScanCap) {
            if (buf.size() < region) buf.resize(region);   // grow only: re-zeroing up to 256 MB per
                                                           // region was most of the sweep's cost
            SIZE_T got = 0;
            if (ReadProcessMemory(h, mbi.BaseAddress, buf.data(), region, &got) && got) {
                // the in-memory blob is "BuildVersion":"1.26.45","ClientId":"<device id>", …
                static const char kKey[] = "\"ClientId\":\"";
                const size_t anchor = FindBytes(buf.data(), got, kKey, sizeof(kKey) - 1, 0);
                if (anchor != (size_t)-1) {
                    // copy only a window around the hit; materializing the whole region as a
                    // std::string was an allocation and a memcpy of up to 128 MB per region
                    const size_t winStart = anchor > 512 ? anchor - 512 : 0;
                    const size_t winLen = (got - winStart) < 4096 ? (got - winStart) : 4096;
                    const std::string s(buf.data() + winStart, winLen);
                    std::string dev = ExtractId(JsonStringAfter(s, "\"ClientId\":\""));
                    if (!dev.empty()) {
                        id.deviceId = dev;
                        std::string bv = JsonStringAfter(s, "\"BuildVersion\":\"");
                        if (!bv.empty()) id.buildVersion = bv;
                        break;
                    }
                }
                if (property.empty()) property = PropertyClientId(h, buf.data(), got);
            }
        }
        unsigned char* next = (unsigned char*)mbi.BaseAddress + region;
        if (next <= addr) break;
        addr = next;
    }
    CloseHandle(h);
    // The JSON blob wins whenever one exists, since it is what 1.26 is proven on. The property is the
    // source left once 1.16 has freed its last serialized event.
    if (id.deviceId.empty()) id.deviceId = property;
    return id;
}

std::string ScanServerAddress(unsigned long pid, unsigned long long& cache) {
    // Match the KEY only, then step over the colon and any spaces. Requiring the exact bytes
    // "ServerAddress":" assumes a formatting the game does not owe us; a single space after the colon
    // would silently mean "never joins a server".
    static const char kKey[] = "\"ServerAddress\"";
    const size_t klen = sizeof(kKey) - 1;

    auto readValue = [klen](const char* p, size_t avail) -> std::string {
        size_t i = klen;
        while (i < avail && (p[i] == ' ' || p[i] == '\t')) ++i;
        if (i >= avail || p[i] != ':') return {};
        ++i;
        while (i < avail && (p[i] == ' ' || p[i] == '\t')) ++i;
        if (i >= avail || p[i] != '"') return {};
        ++i;
        const void* end = std::memchr(p + i, '"', avail - i);
        if (!end) return {};
        return std::string(p + i, (const char*)end - (p + i));
    };

    HANDLE h = Open(pid, kAccessRO);
    if (!h) return {};

    // Re-read the remembered address first: a poll every couple of seconds must not cost a full sweep.
    if (cache) {
        char b[256] = {};
        SIZE_T got = 0;
        if (ReadProcessMemory(h, (void*)cache, b, sizeof(b) - 1, &got) && got > klen &&
            std::memcmp(b, kKey, klen) == 0) {
            std::string v = readValue(b, got);
            if (!v.empty()) { CloseHandle(h); return v; }
        }
        cache = 0;   // gone, empty, or moved: look again properly
    }

    std::string found;
    MEMORY_BASIC_INFORMATION mbi{};
    unsigned char* addr = nullptr;
    std::vector<char> buf;
    while (found.empty() && VirtualQueryEx(h, addr, &mbi, sizeof(mbi)) == sizeof(mbi)) {
        const SIZE_T region = mbi.RegionSize;
        const bool readable = mbi.State == MEM_COMMIT &&
            (mbi.Protect == PAGE_READWRITE || mbi.Protect == PAGE_EXECUTE_READWRITE || mbi.Protect == PAGE_READONLY);
        if (readable && region <= kScanCap) {
            if (buf.size() < region) buf.resize(region);
            SIZE_T got = 0;
            if (ReadProcessMemory(h, mbi.BaseAddress, buf.data(), region, &got) && got > klen) {
                // Keep walking past EMPTY values. The menu leaves "ServerAddress":"" lying around, and
                // stopping at the first hit let one of those hide the populated copy.
                for (size_t i = 0; ; ) {
                    const size_t at = FindBytes(buf.data(), got, kKey, klen, i);
                    if (at == (size_t)-1) break;
                    std::string v = readValue(buf.data() + at, got - at);
                    if (!v.empty()) {
                        found = v;
                        cache = (unsigned long long)((unsigned char*)mbi.BaseAddress + at);
                        break;
                    }
                    i = at + klen;
                }
            }
        }
        unsigned char* next = (unsigned char*)mbi.BaseAddress + region;
        if (next <= addr) break;
        addr = next;
    }
    CloseHandle(h);
    return found;
}

std::vector<ServerHit> ScanServerAddressAll(unsigned long pid) {
    static const char kKey[] = "\"ServerAddress\"";
    const size_t klen = sizeof(kKey) - 1;
    std::vector<ServerHit> hits;
    HANDLE h = Open(pid, kAccessRO);
    if (!h) return hits;

    MEMORY_BASIC_INFORMATION mbi{};
    unsigned char* addr = nullptr;
    std::vector<char> buf;
    while (hits.size() < 64 && VirtualQueryEx(h, addr, &mbi, sizeof(mbi)) == sizeof(mbi)) {
        const SIZE_T region = mbi.RegionSize;
        const bool readable = mbi.State == MEM_COMMIT &&
            (mbi.Protect == PAGE_READWRITE || mbi.Protect == PAGE_EXECUTE_READWRITE || mbi.Protect == PAGE_READONLY);
        if (readable && region <= kScanCap) {
            if (buf.size() < region) buf.resize(region);
            SIZE_T got = 0;
            if (ReadProcessMemory(h, mbi.BaseAddress, buf.data(), region, &got) && got > klen) {
                for (size_t i = 0; hits.size() < 64; ) {
                    const size_t at = FindBytes(buf.data(), got, kKey, klen, i);
                    if (at == (size_t)-1) break;
                    const char* p = buf.data() + at;
                    const size_t avail = got - at;
                    size_t j = klen;
                    std::string val;
                    while (j < avail && (p[j] == ' ' || p[j] == '\t')) ++j;
                    if (j < avail && p[j] == ':') {
                        ++j;
                        while (j < avail && (p[j] == ' ' || p[j] == '\t')) ++j;
                        if (j < avail && p[j] == '"') {
                            ++j;
                            const void* end = std::memchr(p + j, '"', avail - j);
                            if (end) val.assign(p + j, (const char*)end - (p + j));
                        }
                    }
                    hits.push_back({ (unsigned long long)((unsigned char*)mbi.BaseAddress + at), val });
                    i = at + klen;
                }
            }
        }
        unsigned char* next = (unsigned char*)mbi.BaseAddress + region;
        if (next <= addr) break;
        addr = next;
    }
    CloseHandle(h);
    return hits;
}

IdPresence CountLiteral(unsigned long pid, const std::string& text) {
    IdPresence out;
    if (text.empty()) return out;
    std::string wide;
    wide.reserve(text.size() * 2);
    for (char c : text) { wide += c; wide += '\0'; }

    HANDLE h = Open(pid, kAccessRO);
    if (!h) return out;
    MEMORY_BASIC_INFORMATION mbi{};
    unsigned char* addr = nullptr;
    std::vector<char> buf;
    while (VirtualQueryEx(h, addr, &mbi, sizeof(mbi)) == sizeof(mbi)) {
        const SIZE_T region = mbi.RegionSize;
        const DWORD p = mbi.Protect & 0xFF;
        const bool readable = mbi.State == MEM_COMMIT && !(mbi.Protect & PAGE_GUARD) &&
            (p == PAGE_READONLY || p == PAGE_READWRITE || p == PAGE_WRITECOPY ||
             p == PAGE_EXECUTE_READ || p == PAGE_EXECUTE_READWRITE || p == PAGE_EXECUTE_WRITECOPY);
        if (readable && region <= kSweepCap) {
            if (buf.size() < region) buf.resize(region);
            SIZE_T got = 0;
            if (ReadProcessMemory(h, mbi.BaseAddress, buf.data(), region, &got) && got) {
                for (int k = 0; k < 2; ++k) {
                    const std::string& pat = k == 0 ? text : wide;
                    int* n = k == 0 ? &out.ascii : &out.utf16;
                    for (size_t i = 0; got >= pat.size(); ) {
                        const size_t at = FindBytes(buf.data(), got, pat.c_str(), pat.size(), i);
                        if (at == (size_t)-1) break;
                        ++(*n);
                        i = at + pat.size();
                    }
                }
            }
        }
        unsigned char* next = (unsigned char*)mbi.BaseAddress + region;
        if (next <= addr) break;
        addr = next;
    }
    CloseHandle(h);
    return out;
}

IdPresence CountIdVariants(unsigned long pid, const std::string& id) {
    IdPresence out;
    if (!IsValidDeviceId(id)) return out;

    // the shapes the same id can wear in memory
    std::string lower = id, upper = id, wide, dashed;
    for (char& c : upper) c = (char)std::toupper((unsigned char)c);
    for (char c : lower) { wide += c; wide += '\0'; }                 // UTF-16LE
    for (size_t i = 0; i < 32; ++i) {
        if (i == 8 || i == 12 || i == 16 || i == 20) dashed += '-';
        dashed += lower[i];
    }
    struct V { const std::string* s; int* n; };
    const V vars[] = { { &lower, &out.ascii }, { &upper, &out.asciiUpper },
                       { &wide, &out.utf16 },  { &dashed, &out.dashed } };

    HANDLE h = Open(pid, kAccessRO);
    if (!h) return out;
    MEMORY_BASIC_INFORMATION mbi{};
    unsigned char* addr = nullptr;
    std::vector<char> buf;
    while (VirtualQueryEx(h, addr, &mbi, sizeof(mbi)) == sizeof(mbi)) {
        const SIZE_T region = mbi.RegionSize;
        const DWORD p = mbi.Protect & 0xFF;
        const bool readable = mbi.State == MEM_COMMIT && !(mbi.Protect & PAGE_GUARD) &&
            (p == PAGE_READONLY || p == PAGE_READWRITE || p == PAGE_WRITECOPY ||
             p == PAGE_EXECUTE_READ || p == PAGE_EXECUTE_READWRITE || p == PAGE_EXECUTE_WRITECOPY);
        if (readable && region <= kSweepCap) {
            if (buf.size() < region) buf.resize(region);
            SIZE_T got = 0;
            if (ReadProcessMemory(h, mbi.BaseAddress, buf.data(), region, &got) && got) {
                for (const V& v : vars) {
                    const size_t nlen = v.s->size();
                    for (size_t i = 0; got >= nlen; ) {
                        const size_t at = FindBytes(buf.data(), got, v.s->c_str(), nlen, i);
                        if (at == (size_t)-1) break;
                        ++(*v.n);
                        i = at + nlen;
                    }
                }
            }
        }
        unsigned char* next = (unsigned char*)mbi.BaseAddress + region;
        if (next <= addr) break;
        addr = next;
    }
    CloseHandle(h);
    return out;
}

int CountId(unsigned long pid, const std::string& id) {
    if (id.empty()) return 0;
    HANDLE h = Open(pid, kAccessRO);
    if (!h) return -1;
    // Count every form the sweep would rewrite, so this number actually predicts a spoof. Counting
    // only the hyphenless form reported 0 on 1.16 while 18 dashed copies sat there untouched.
    std::vector<std::string> pats;
    {
        auto wide = [](const std::string& s) {
            std::string w; w.reserve(s.size() * 2);
            for (char c : s) { w += c; w += '\0'; }
            return w;
        };
        pats.push_back(id);
        pats.push_back(wide(id));
        if (id.size() == 32) {
            std::string d;
            for (size_t i = 0; i < 32; ++i) {
                if (i == 8 || i == 12 || i == 16 || i == 20) d += '-';
                d += id[i];
            }
            pats.push_back(d);
            pats.push_back(wide(d));
        }
    }
    int count = 0;
    MEMORY_BASIC_INFORMATION mbi{};
    unsigned char* addr = nullptr;
    std::vector<char> buf;
    while (VirtualQueryEx(h, addr, &mbi, sizeof(mbi)) == sizeof(mbi)) {
        const SIZE_T region = mbi.RegionSize;
        const bool writable = mbi.State == MEM_COMMIT &&
            (mbi.Protect == PAGE_READWRITE || mbi.Protect == PAGE_EXECUTE_READWRITE);
        if (writable && region <= kSweepCap) {
            if (buf.size() < region) buf.resize(region);   // grow only: re-zeroing up to 256 MB per
                                                           // region was most of the sweep's cost
            SIZE_T got = 0;
            if (ReadProcessMemory(h, mbi.BaseAddress, buf.data(), region, &got) && got) {
                for (const auto& p : pats) {
                    for (size_t i = 0; got >= p.size(); ) {
                        const size_t at = FindBytes(buf.data(), got, p.c_str(), p.size(), i);
                        if (at == (size_t)-1) break;
                        ++count;
                        i = at + p.size();
                    }
                }
            }
        }
        unsigned char* next = (unsigned char*)mbi.BaseAddress + region;
        if (next <= addr) break;
        addr = next;
    }
    CloseHandle(h);
    return count;
}

int SweepReplace(unsigned long pid, const std::vector<std::string>& oldIds,
                 const std::string& newId, std::string* err) {
    if (!IsValidDeviceId(newId)) { if (err) *err = "Generated id was not 32 hex"; return -1; }
    HANDLE h = Open(pid, kAccessRW);
    if (!h) { if (err) *err = "Could not attach, run as administrator"; return -1; }

    // (pattern, replacement) pairs in both encodings. Every rewrite is the same length, so nothing is
    // reallocated. The UTF-16 form matters: a copy the game renders in its own UI is held as a wide
    // string, and an ASCII-only sweep leaves the real id sitting there in plain view.
    struct Pair { std::string from, to; };
    auto wide = [](const std::string& s) {
        std::string w; w.reserve(s.size() * 2);
        for (char c : s) { w += c; w += '\0'; }
        return w;
    };
    // 1.16 stores the device id as a DASHED uuid (36 chars), not the hyphenless 32 hex of 1.26. The
    // scan strips the dashes and reports a clean id, so without these patterns the sweep searches for
    // bytes that appear nowhere in the process, matches zero and silently does nothing. Dashed is
    // still a same-length rewrite, so it stays an in-place overwrite.
    auto dashed = [](const std::string& s) {
        std::string d;
        if (s.size() != 32) return d;
        for (size_t i = 0; i < 32; ++i) {
            if (i == 8 || i == 12 || i == 16 || i == 20) d += '-';
            d += s[i];
        }
        return d;
    };
    std::vector<Pair> pairs;
    for (const auto& id : oldIds) {
        if (id.size() != newId.size() || id == newId) continue;
        pairs.push_back({ id, newId });
        pairs.push_back({ wide(id), wide(newId) });
        const std::string od = dashed(id), nd = dashed(newId);
        if (!od.empty() && !nd.empty()) {
            pairs.push_back({ od, nd });
            pairs.push_back({ wide(od), wide(nd) });
        }
    }
    if (pairs.empty()) { CloseHandle(h); return 0; }
    int written = 0;
    MEMORY_BASIC_INFORMATION mbi{};
    unsigned char* addr = nullptr;
    std::vector<char> buf;
    while (VirtualQueryEx(h, addr, &mbi, sizeof(mbi)) == sizeof(mbi)) {
        const SIZE_T region = mbi.RegionSize;
        const bool writable = mbi.State == MEM_COMMIT &&
            (mbi.Protect == PAGE_READWRITE || mbi.Protect == PAGE_EXECUTE_READWRITE);
        if (writable && region <= kSweepCap) {
            if (buf.size() < region) buf.resize(region);   // grow only: re-zeroing up to 256 MB per
                                                           // region was most of the sweep's cost
            SIZE_T got = 0;
            if (ReadProcessMemory(h, mbi.BaseAddress, buf.data(), region, &got) && got) {
                for (const auto& p : pairs) {
                    const size_t plen = p.from.size();
                    for (size_t i = 0; ; ) {
                        const size_t at = FindBytes(buf.data(), got, p.from.c_str(), plen, i);
                        if (at == (size_t)-1) break;
                        void* dst = (unsigned char*)mbi.BaseAddress + at;
                        SIZE_T wrote = 0;
                        if (WriteProcessMemory(h, dst, p.to.c_str(), plen, &wrote) && wrote == plen) ++written;
                        i = at + plen;
                    }
                }
            }
        }
        unsigned char* next = (unsigned char*)mbi.BaseAddress + region;
        if (next <= addr) break;
        addr = next;
    }
    CloseHandle(h);
    return written;
}

bool IsSupported(const std::string& version) {
    // No version ceiling, deliberately. The sweep searches for the device id as an ASCII string, so it
    // is version-agnostic and keeps working on builds newer than this one. If a future Bedrock ever
    // changes the identity format the sweep simply matches nothing, and "Current ID not found in
    // memory" is the truthful signal for that. Refusing to run on a version number we have merely not
    // seen yet would block working setups for no reason.
    (void)version;
    return true;
}

// ── Engine ───────────────────────────────────────────────────────────────────

void Engine::Start() {
    if (run_.exchange(true)) return;
    thread_ = std::thread(&Engine::Worker, this);
}

void Engine::Stop() {
    if (!run_.exchange(false)) return;
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

Snapshot Engine::Get() {
    std::lock_guard<std::mutex> g(mx_);
    return snap_;
}

void Engine::SpoofNow() {
    {
        std::lock_guard<std::mutex> g(mx_);
        // Rate limit. The hotkey is read globally with no focus check, so a modifier-less bind on a
        // key the game uses (someone bound a bare D) fires on every press while walking, and each one
        // would queue another full memory sweep. Nobody wants two sweeps 50 ms apart.
        if (NowMs() - lastManualMs_ < 1000) return;
        lastManualMs_ = NowMs();
        queue_.push_back({ Act::SpoofNow, {} });
    }
    cv_.notify_all();
}

void Engine::ApplyManual(const std::string& id) {
    { std::lock_guard<std::mutex> g(mx_); queue_.push_back({ Act::ApplyManual, SanitizeDeviceId(id) }); }
    cv_.notify_all();
}

void Engine::SetAutoJoin(bool on) { autoJoin_.store(on); }

void Engine::DoSweep(const std::string& newId, bool manual) {
    unsigned long pid;
    { std::lock_guard<std::mutex> g(mx_); pid = snap_.pid; snap_.sweeping = true; }

    // gather every id worth overwriting: the real one, the last spoof, and any seen before
    std::vector<std::string> targets = knownIds_;
    std::string err;
    int n = SweepReplace(pid, targets, newId, &err);

    std::lock_guard<std::mutex> g(mx_);
    snap_.sweeping = false;
    if (n < 0) {
        snap_.error = err;
        snap_.resultText = err;
        snap_.resultWarn = true;
        return;
    }
    snap_.spoofedId = newId;
    if (std::find(knownIds_.begin(), knownIds_.end(), newId) == knownIds_.end()) knownIds_.push_back(newId);
    snap_.lastMatches = n;
    snap_.applied = true;
    snap_.error.clear();
    if (n == 0) {
        snap_.resultText = "Current ID not found in memory";
        snap_.resultWarn = true;
    } else {
        char line[96];
        std::snprintf(line, sizeof(line), "Spoof applied to %d copies, reconnect to use it", n);
        snap_.resultText = line;
        snap_.resultWarn = false;
    }
    lastAutoSweepMs_ = NowMs();
    Log("[spoof] swept %d copies -> %s (%s)", n, newId.c_str(), manual ? "manual" : "auto");
}

void Engine::Refresh() {
    unsigned long pid = 0;
    if (!FindMinecraft(pid)) {
        std::lock_guard<std::mutex> g(mx_);
        snap_ = Snapshot{};              // NotRunning; forget session state
        knownIds_.clear();
        lastServer_.clear(); serverSeen_ = false; serverCache_ = 0;
        return;
    }

    std::string version = DetectVersion(pid);
    const bool supported = IsSupported(version);

    // can we open for writing?
    HANDLE test = Open(pid, kAccessRW);
    const bool canWrite = test != nullptr;
    if (test) CloseHandle(test);

    std::string original, buildVer;
    {
        std::lock_guard<std::mutex> g(mx_);
        original = snap_.originalId;
    }
    if (original.empty()) {
        original = ReadCredentialDeviceId();
        if (original.empty()) {
            MemIdentity mem = ScanIdentity(pid);
            original = mem.deviceId;
            buildVer = mem.buildVersion;
        }
    }

    std::lock_guard<std::mutex> g(mx_);
    const bool wasRunning = snap_.attach != Attach::NotRunning;
    snap_.pid = pid;
    if (!version.empty()) snap_.version = version;
    else if (!buildVer.empty() && snap_.version.empty()) snap_.version = buildVer;
    if (!original.empty()) {
        snap_.originalId = original;
        if (std::find(knownIds_.begin(), knownIds_.end(), original) == knownIds_.end())
            knownIds_.push_back(original);
    }
    if (!wasRunning) { snap_.applied = false; snap_.spoofedId.clear(); snap_.lastMatches = -1; }

    if (!canWrite)        { snap_.attach = Attach::NoAccess;    snap_.error = "Could not attach, run as administrator"; }
    else if (!supported)  { snap_.attach = Attach::Unsupported; snap_.error.clear(); }
    else                  { snap_.attach = Attach::Ready;       snap_.error.clear(); }

    // status line (auto mode)
    if (snap_.attach == Attach::Ready) {
        if (snap_.applied) {
            char line[96];
            std::snprintf(line, sizeof(line), "Spoof applied to %d copies, reconnect to use it", snap_.lastMatches);
            snap_.statusLine = line;
        }
        else if (autoJoin_.load()) snap_.statusLine = "Ready, next spoof on server join";
        else snap_.statusLine = "Ready";
    } else {
        snap_.statusLine.clear();
    }
}

void Engine::Worker() {
    while (run_.load()) {
        // 1. drain queued UI actions
        std::vector<Action> todo;
        {
            std::lock_guard<std::mutex> g(mx_);
            todo.swap(queue_);
        }
        for (const auto& a : todo) {
            if (a.kind == Act::SpoofNow)     DoSweep(GenerateDeviceId(), false);
            else if (a.kind == Act::ApplyManual && IsValidDeviceId(a.arg)) DoSweep(a.arg, true);
        }

        // 2. refresh live state
        Refresh();

        // 3. auto keep-applied: once a spoof is live, the game keeps re-deriving the ORIGINAL id in
        //    memory. When those copies reappear, sweep them back to the SAME spoofed id (the block
        //    after 2b). A new id per join comes from the join watch in 2b, not from here.
        bool ready, applied, autoOn; unsigned long pid; std::string original, spoofed;
        {
            std::lock_guard<std::mutex> g(mx_);
            ready = snap_.attach == Attach::Ready; applied = snap_.applied;
            pid = snap_.pid; original = snap_.originalId; spoofed = snap_.spoofedId;
        }
        autoOn = autoJoin_.load();

        // 2b. join watch. A new id per server join is the whole point of auto mode, and ServerAddress
        //     changing is the signal for it. The first poll only records a baseline, so attaching
        //     while already in a game is not mistaken for a join, and leaving a server (the field goes
        //     empty) updates the baseline without spoofing.
        if (ready && autoOn && (NowMs() - lastJoinPollMs_) > 2000) {
            lastJoinPollMs_ = NowMs();
            // Force a full rescan periodically. The cached address can keep reading a stale host out
            // of freed-but-not-yet-reused memory after a disconnect, which would leave the watcher
            // blind to leaving a server, and therefore blind to rejoining the same one.
            if (NowMs() - serverFullScanMs_ > 10000) { serverCache_ = 0; serverFullScanMs_ = NowMs(); }
            const std::string server = ScanServerAddress(pid, serverCache_);
            const bool baseline = !serverSeen_;
            serverSeen_ = true;
            if (server != lastServer_) {
                lastServer_ = server;
                if (!baseline && !server.empty()) {
                    Log("[spoof] server join: %s", server.c_str());
                    DoSweep(GenerateDeviceId(), false);
                }
            }
        }
        if (ready && applied && autoOn && !original.empty() && (NowMs() - lastAutoSweepMs_) > 5000) {
            int back = CountId(pid, original);
            // Re-pin the SAME id instead of rolling a new one. The real id reappears constantly
            // because the game re-derives and re-caches it, not only on a server join, so rolling
            // here burned through a fresh id every few seconds: the panel's "Current" was already
            // stale by the time it was read, discarded ids piled up in memory, and a device id that
            // changes every few seconds is itself a flag. One id per session, held in place. A new
            // one comes from an explicit Spoof now.
            if (back > 0 && !spoofed.empty()) DoSweep(spoofed, false);
            else { std::lock_guard<std::mutex> g(mx_); lastAutoSweepMs_ = NowMs(); }
        }

        // 4. sleep, wake early on a new action
        std::unique_lock<std::mutex> lk(mx_);
        cv_.wait_for(lk, std::chrono::milliseconds(500), [&]{ return !queue_.empty() || !run_.load(); });
    }
}

Engine::ProbeResult Engine::Probe(bool doSpoof) {
    ProbeResult r;
    unsigned long pid = 0;
    if (!FindMinecraft(pid)) return r;
    r.running = true;

    HANDLE test = Open(pid, kAccessRW);
    r.canWrite = test != nullptr;
    if (test) CloseHandle(test);
    HANDLE ro = Open(pid, kAccessRO);
    r.attached = ro != nullptr;
    if (ro) CloseHandle(ro);

    r.version = DetectVersion(pid);
    r.supported = IsSupported(r.version);
    r.credentialId = ReadCredentialDeviceId();
    unsigned long long serverCache = 0;
    r.serverAddress = ScanServerAddress(pid, serverCache);
    MemIdentity mem = ScanIdentity(pid);
    r.scannedId = mem.deviceId;
    if (r.version.empty() && !mem.buildVersion.empty()) r.version = mem.buildVersion;

    const std::string original = !r.credentialId.empty() ? r.credentialId : r.scannedId;
    if (!original.empty()) r.matchesBefore = CountId(pid, original);

    if (doSpoof && !original.empty()) {
        std::string newId = GenerateDeviceId();
        std::string err;
        int n = SweepReplace(pid, { original }, newId, &err);
        r.error = err;
        if (n >= 0) {
            r.spoofedId = newId;
            r.matchesAfterOld = CountId(pid, original);
            r.matchesAfterNew = CountId(pid, newId);
        }
    }
    return r;
}

} // namespace citron::spoof
