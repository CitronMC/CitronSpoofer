#pragma once
namespace citron {
// Citron Lite's scheme: major * 100 + minor * 10 + patch. The updater only takes a published build
// whose kVersion is higher than this, so bump it (and the name) before every tools/publish.py run.
inline constexpr int         kVersion     = 111;
inline constexpr const char* kVersionName = "1.1.1";

// Set only for the build that goes to citron.lol (SPOOF_OFFICIAL=1 ./build_mingw.sh). It turns auto
// update on by default. A copy built from source starts with it off, because turning it on swaps that
// build for the official one at the next release. tools/publish.py refuses an exe built without it.
#if defined(CITRON_OFFICIAL_BUILD)
inline constexpr bool kOfficialBuild = true;
#else
inline constexpr bool kOfficialBuild = false;
#endif
}
