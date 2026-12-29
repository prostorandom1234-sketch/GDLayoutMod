#include "LayoutGenerator.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <vector>

namespace gdlayout {
namespace {

constexpr double kGridSize = 30.0;
constexpr double kStartX = 15.0;
constexpr double kGroundY = 15.0;
constexpr double kAirY = 75.0;
constexpr double kHighAirY = 210.0;
constexpr double kFullSpikeOffset = 30.0;
constexpr double kHalfSpikeOffset = 22.5;
constexpr double kUnitsPerSecond = 311.58011;

std::string formatNumber(double value) {
    if (!std::isfinite(value)) {
        return "0";
    }
    double rounded = std::round(value);
    if (std::abs(value - rounded) < 0.000001) {
        return std::to_string(static_cast<long long>(rounded));
    }
    std::ostringstream stream;
    stream << std::fixed << std::setprecision(3) << value;
    std::string result = stream.str();
    while (result.size() > 2 && result.back() == '0') {
        result.pop_back();
    }
    if (!result.empty() && result.back() == '.') {
        result.pop_back();
    }
    return result;
}

struct ObjectRecord {
    int id;
    double x;
    double y;
};

std::string encodeObject(ObjectRecord const& object) {
    return "1," + std::to_string(object.id) +
        ",2," + formatNumber(object.x) +
        ",3," + formatNumber(object.y);
}

std::string makeSettings(bool startPosition) {
    std::string out = "kA2,0,kA3,0,kA8,0,kA4,0,kA9,";
    out += (startPosition ? "1" : "0");
    out += ",kA10,0,kA22,0,kA23,0,kA24,0";
    out += ",kA27,1,kA40,1,kA57,1,kA58,1,kA41,1,kA42,1,kA48,1,kA43,0,kA44,0,kA28,0,kA63,0,kA29,0,kA31,1";
    out += ",kA32,1,kA36,0,kA37,1,kA38,1,kA39,1,kA45,1,kA46,0,kA47,0,kA33,1,kA34,1,kA35,0";
    out += ",kA19,0,kA26,0,kA20,0,kA21,0,kA49,0,kA50,0,kA51,0,kA52,0";
    out += ",kA53,,kA54,0,kA55,,kA56,,kA59,,kA60,,kA61,0,kA62,,kA11,0";
    return out;
}

bool isPortal(int id) {
    switch (id) {
        case 10:
        case 11:
        case 12:
        case 13:
        case 47:
        case 111:
        case 660:
        case 745:
        case 1331:
        case 1933:
            return true;
        default:
            return false;
    }
}

std::string makeHeader(float songOffset) {
    const char* colors[] = {
        "1_40_2_125_3_255_11_255_12_255_13_255_4_-1_6_1000_7_1_15_1_18_0_8_1",
        "1_0_2_102_3_255_11_255_12_255_13_255_4_-1_6_1001_7_1_15_1_18_0_8_1",
        "1_255_2_255_3_255_11_255_12_255_13_255_4_-1_6_1002_7_1_15_1_18_0_8_1",
        "1_255_2_255_3_255_11_255_12_255_13_255_4_-1_6_1003_7_1_15_1_18_0_8_1",
        "1_255_2_255_3_255_11_255_12_255_13_255_4_-1_6_1004_7_1_15_1_18_0_8_1",
    };
    std::string out = "kS38,";
    for (size_t i = 0; i < 5; ++i) {
        if (i != 0) {
            out += '|';
        }
        out += colors[i];
    }
    out += '|';
    out += ",kA13," + formatNumber(songOffset);
    out += ",kA15,0,kA16,0,kA14,,kA6,0,kA7,0,kA25,0,kA17,0,kA18,0,kS39,0,";
    out += makeSettings(false) + ";";
    return out;
}

}

GeneratedLayout generateLayout(LayoutSettings const& settings) {
    GeneratedLayout result;
    int bpm = settings.bpm > 0 ? settings.bpm : 120;
    double beatDuration = 60.0 / bpm;
    int maxBeats = std::max(1, settings.maxBeats);
    double maxDuration = settings.maxDurationSeconds > 0.f ? settings.maxDurationSeconds : 60.0;
    int durationBeats = std::max(1, static_cast<int>(maxDuration / beatDuration));
    int totalBeats = std::min(maxBeats, durationBeats);
    double unitsPerBeat = kUnitsPerSecond * beatDuration;
    double endX = kStartX + totalBeats * unitsPerBeat;

    result.bpm = bpm;
    result.totalBeats = totalBeats;
    result.durationSeconds = static_cast<float>(totalBeats * beatDuration);

    std::vector<ObjectRecord> spikes;
    for (int beat = 1; beat < totalBeats; ++beat) {
        double x = kStartX + beat * unitsPerBeat;
        if (beat % 4 == 2) {
            spikes.push_back({8, x, kGroundY + kFullSpikeOffset});
        } else if (beat % 4 == 0) {
            spikes.push_back({39, x, kGroundY + kHalfSpikeOffset});
        }
    }

    std::string objects;
    auto addObject = [&](ObjectRecord const& object) {
        objects += encodeObject(object);
        if (object.id == 31 || object.id == 3600 || isPortal(object.id)) {
            objects += ",155,2,36,1";
        }
        if (object.id == 31) {
            objects += "," + makeSettings(true);
        }
        objects += ';';
        ++result.objectCount;
    };

    addObject({31, kStartX, kGroundY});

    int cellCount = static_cast<int>(std::ceil((endX - kStartX) / kGridSize));
    for (int i = 1; i <= cellCount; ++i) {
        addObject({1, kStartX + i * kGridSize, kGroundY});
    }

    for (auto const& spike : spikes) {
        addObject(spike);
    }

    if (totalBeats > 9) {
        addObject({11, kStartX + 5 * unitsPerBeat, kAirY});
        addObject({10, kStartX + 9 * unitsPerBeat, kAirY});
    }

    const int portals[] = {12, 13, 47, 111, 660, 745, 1331, 1933};
    for (int beat = 16; beat < totalBeats; beat += 16) {
        int portal = portals[((beat / 16) - 1) % 8];
        addObject({portal, kStartX + beat * unitsPerBeat, 150.0});
    }

    for (int beat = 4; beat < totalBeats; beat += 8) {
        double x = kStartX + beat * unitsPerBeat;
        addObject({1, x, kAirY});
        addObject({1, x + kGridSize, kAirY});
        addObject({8, x, kAirY + kFullSpikeOffset});
        addObject({39, x + kGridSize, kAirY + kHalfSpikeOffset});
    }

    for (int beat = 8; beat < totalBeats; beat += 16) {
        double x = kStartX + beat * unitsPerBeat + 2 * kGridSize;
        addObject({1, x, kHighAirY});
        addObject({1, x + kGridSize, kHighAirY});
        addObject({8, x, kHighAirY + kFullSpikeOffset});
        addObject({39, x + kGridSize, kHighAirY + kHalfSpikeOffset});
    }

    double finalX = kStartX + cellCount * kGridSize;
    addObject({3600, finalX + kGridSize, kGroundY});

    result.rawLevelString = makeHeader(settings.songOffset) + objects;
    return result;
}

}
