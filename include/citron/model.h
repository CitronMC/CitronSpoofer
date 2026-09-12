// Citron Spoofer — minimal model surface. The spoofer has no module model; this exists only to
// satisfy the shared widgets.cpp (its slider rows format numbers through FormatValue).
#pragma once
#include <string>

namespace citron {
std::string FormatValue(float value, float step);
float FineStep(float step);
}
