#include "citron/model.h"
#include <cstdio>
#include <cstring>

namespace citron {

float FineStep(float step) {
    if (!(step > 0.0f)) return 0.0f;
    return step >= 1.0f ? 1.0f : step;
}

// Format a slider value with as many decimals as its step implies (shared widgets.cpp only).
std::string FormatValue(float value, float step) {
    int decimals = 0;
    if (step < 1.0f) {
        char buffer[32];
        std::snprintf(buffer, sizeof(buffer), "%g", step);
        if (const char* dot = std::strchr(buffer, '.')) decimals = static_cast<int>(std::strlen(dot + 1));
        if (decimals == 0) decimals = 2;
    }
    char output[32];
    std::snprintf(output, sizeof(output), "%.*f", decimals, value);
    return output;
}

}
