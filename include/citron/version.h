#pragma once
namespace citron {
// Citron Lite's scheme: major * 100 + minor * 10 + patch. The updater only takes a published build
// whose kVersion is higher than this, so bump it (and the name) before every tools/publish.py run.
inline constexpr int         kVersion     = 110;
inline constexpr const char* kVersionName = "1.1.0";
}
