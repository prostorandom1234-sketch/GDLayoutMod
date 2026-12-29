#include "LayoutGenerator.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace {

std::vector<std::string> records(std::string const& value) {
    std::vector<std::string> result;
    size_t start = 0;
    while (start < value.size()) {
        size_t end = value.find(';', start);
        if (end == std::string::npos) {
            end = value.size();
        }
        if (end > start) {
            result.push_back(value.substr(start, end - start));
        }
        start = end + 1;
    }
    return result;
}

std::map<std::string, std::string> properties(std::string const& record) {
    std::map<std::string, std::string> result;
    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= record.size()) {
        size_t end = record.find(',', start);
        if (end == std::string::npos) {
            end = record.size();
        }
        parts.push_back(record.substr(start, end - start));
        if (end == record.size()) {
            break;
        }
        start = end + 1;
    }
    for (size_t i = 0; i + 1 < parts.size(); i += 2) {
        result[parts[i]] = parts[i + 1];
    }
    return result;
}

void expect(bool condition, char const* message) {
    if (!condition) {
        std::cerr << "FAILED: " << message << '\n';
        std::exit(1);
    }
}

void expectNear(double actual, double expected, double tolerance, char const* message) {
    if (std::abs(actual - expected) > tolerance) {
        std::cerr << "FAILED: " << message << " (actual=" << actual << ", expected=" << expected << ")\n";
        std::exit(1);
    }
}

void testHeaderStartAndEnd() {
    gdlayout::LayoutSettings settings;
    settings.bpm = 120;
    settings.maxBeats = 8;
    auto result = gdlayout::generateLayout(settings);
    expect(result.totalBeats == 8, "requested beat count");
    expectNear(result.durationSeconds, 4.0, 0.0001, "duration at 120 BPM");
    expect(result.rawLevelString.rfind("kS38,", 0) == 0, "level header");
    expect(result.rawLevelString.find("1,31,2,15,3,15,155,2,36,1,kA2,0") != std::string::npos, "start position");
    expect(result.rawLevelString.find("kA9,1") != std::string::npos, "start position settings");
    expect(result.rawLevelString.find("1,3600,") != std::string::npos, "end trigger");
    expect(result.objectCount == static_cast<int>(records(result.rawLevelString).size()) - 1, "object count");
}

void testBeatSynchronization() {
    gdlayout::LayoutSettings settings;
    settings.bpm = 120;
    settings.maxBeats = 32;
    auto result = gdlayout::generateLayout(settings);
    double unitsPerSecond = 311.58011;
    bool foundSpike = false;
    bool foundHalfSpike = false;
    bool foundPortal = false;
    for (auto const& record : records(result.rawLevelString)) {
        auto values = properties(record);
        if (values["1"] == "8") {
            double expected = 15.0 + 2.0 * 0.5 * unitsPerSecond;
            foundSpike = foundSpike || std::abs(std::stod(values["2"]) - expected) < 0.01;
        }
        if (values["1"] == "39") {
            double expected = 15.0 + 4.0 * 0.5 * unitsPerSecond;
            if (std::abs(std::stod(values["2"]) - expected) < 0.01) {
                expectNear(std::stod(values["3"]), 6.0, 0.0001, "half spike height");
                foundHalfSpike = true;
            }
        }
        if (values["1"] == "12") {
            double expected = 15.0 + 16.0 * 0.5 * unitsPerSecond;
            if (std::abs(std::stod(values["2"]) - expected) < 0.01) {
                expectNear(std::stod(values["3"]), 150.0, 0.0001, "cube portal height");
                foundPortal = true;
            }
        }
    }
    expect(foundSpike, "full spike generated");
    expect(foundHalfSpike, "half spike generated");
    expect(foundPortal, "cube portal generated");
}

void testDurationCapAndObjectAllowlist() {
    gdlayout::LayoutSettings settings;
    settings.bpm = 60;
    settings.maxBeats = 1000;
    settings.maxDurationSeconds = 10.f;
    auto result = gdlayout::generateLayout(settings);
    expect(result.totalBeats == 10, "duration cap");
    expectNear(result.durationSeconds, 10.0, 0.0001, "capped duration");
    expect(result.objectCount < 1000, "object limit");
    const std::vector<int> allowed = {1, 8, 39, 31, 3600, 12, 13, 47, 111, 660, 745, 1331, 1933};
    for (auto const& record : records(result.rawLevelString)) {
        auto values = properties(record);
        if (values["1"].empty() || values["1"][0] == 'k') {
            continue;
        }
        int id = std::stoi(values["1"]);
        bool found = false;
        for (int allowedID : allowed) {
            found = found || id == allowedID;
        }
        expect(found, "only gameplay objects are generated");
    }
}

void testHeaderContainsRequiredSettings() {
    gdlayout::LayoutSettings settings;
    settings.bpm = 120;
    settings.maxBeats = 8;
    auto result = gdlayout::generateLayout(settings);
    auto header = records(result.rawLevelString).front();
    auto values = properties(header);
    const std::vector<std::string> required = {
        "kA13", "kA14", "kA15", "kA16", "kA2", "kA3", "kA8", "kA10", "kA22", "kA11",
        "kA23", "kA24", "kA4", "kA6", "kA25", "kA7", "kA17", "kA18", "kA9", "kS39",
        "kA19", "kA26", "kA20", "kA21", "kA27", "kA40", "kA48", "kA41", "kA42", "kA28",
        "kA29", "kA31", "kA32", "kA33", "kA34", "kA37", "kA38", "kA39", "kA35", "kA36",
        "kA43", "kA44", "kA45", "kA46", "kA47", "kA57", "kA58", "kA63",
        "kA49", "kA50", "kA51", "kA52", "kA53", "kA54", "kA55", "kA56",
        "kA59", "kA60", "kA61", "kA62",
    };
    for (auto const& key : required) {
        expect(values.find(key) != values.end(), "required header setting");
    }
    expect(header.find("|,kA13,") != std::string::npos, "color header terminator");
}

void testStartPositionSettings() {
    gdlayout::LayoutSettings settings;
    settings.bpm = 120;
    settings.maxBeats = 32;
    auto result = gdlayout::generateLayout(settings);
    bool foundStart = false;
    bool foundEnd = false;
    for (auto const& record : records(result.rawLevelString)) {
        auto values = properties(record);
        if (values["1"] == "31") {
            foundStart = true;
            expect(values["36"] == "1", "start position effect suffix");
            expect(values["kA9"] == "1", "start position marker");
            const std::vector<std::string> required = {
                "kA2", "kA47", "kA57", "kA63", "kA49", "kA53", "kA62", "kA11",
            };
            for (auto const& key : required) {
                expect(values.find(key) != values.end(), "start position setting");
            }
        }
        if (values["1"] == "3600") {
            foundEnd = true;
            expect(values["36"] == "1", "end trigger effect suffix");
        }
    }
    expect(foundStart, "start position generated");
    expect(foundEnd, "end trigger generated");
}

void testInvalidBpmFallback() {
    gdlayout::LayoutSettings settings;
    settings.bpm = 0;
    settings.maxBeats = 1;
    auto result = gdlayout::generateLayout(settings);
    expect(result.bpm == 120, "invalid BPM fallback");
}

}

int main() {
    testHeaderStartAndEnd();
    testHeaderContainsRequiredSettings();
    testStartPositionSettings();
    testBeatSynchronization();
    testDurationCapAndObjectAllowlist();
    testInvalidBpmFallback();
    std::cout << "All layout generator tests passed\n";
    return 0;
}
