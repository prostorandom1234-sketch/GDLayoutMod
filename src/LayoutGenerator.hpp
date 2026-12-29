#pragma once

#include <string>

namespace gdlayout {

struct LayoutSettings {
    int bpm = 120;
    float songOffset = 0.f;
    int maxBeats = 64;
    float maxDurationSeconds = 60.f;
};

struct GeneratedLayout {
    std::string rawLevelString;
    int objectCount = 0;
    int totalBeats = 0;
    float durationSeconds = 0.f;
    int bpm = 0;
};

GeneratedLayout generateLayout(LayoutSettings const& settings);

}
