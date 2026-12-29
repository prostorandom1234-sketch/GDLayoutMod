#include "LayoutGenerator.hpp"

#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using Record = std::map<std::string, std::string>;

void expect(bool condition, std::string const& message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

void expectNear(double actual, double expected, std::string const& message) {
    if (std::abs(actual - expected) > 0.01) {
        throw std::runtime_error(message + ": actual=" + std::to_string(actual) + ", expected=" + std::to_string(expected));
    }
}

std::vector<Record> records(std::string const& levelString) {
    std::vector<Record> result;
    size_t start = 0;
    while (start < levelString.size()) {
        size_t end = levelString.find(';', start);
        if (end == std::string::npos) {
            end = levelString.size();
        }
        std::string item = levelString.substr(start, end - start);
        if (!item.empty()) {
            Record record;
            size_t position = 0;
            while (position < item.size()) {
                size_t comma = item.find(',', position);
                if (comma == std::string::npos) {
                    comma = item.size();
                }
                std::string key = item.substr(position, comma - position);
                position = comma + 1;
                comma = item.find(',', position);
                if (comma == std::string::npos) {
                    comma = item.size();
                }
                std::string value = item.substr(position, comma - position);
                record[key] = value;
                position = comma + 1;
                if (comma == item.size()) {
                    break;
                }
            }
            result.push_back(record);
        }
        start = end + 1;
    }
    return result;
}

double number(Record const& record, std::string const& key) {
    return std::stod(record.at(key));
}

Record const* findRecord(std::vector<Record> const& items, int id) {
    for (auto const& record : items) {
        auto it = record.find("1");
        if (it != record.end() && it->second == std::to_string(id)) {
            return &record;
        }
    }
    return nullptr;
}

bool hasRecord(std::vector<Record> const& items, int id, double x, double y) {
    for (auto const& record : items) {
        auto idIt = record.find("1");
        if (idIt == record.end() || idIt->second != std::to_string(id)) {
            continue;
        }
        if (record.count("2") && record.count("3") &&
            std::abs(number(record, "2") - x) <= 0.01 &&
            std::abs(number(record, "3") - y) <= 0.01) {
            return true;
        }
    }
    return false;
}

void testHeaderStartAndEnd() {
    gdlayout::LayoutSettings settings;
    settings.bpm = 120;
    settings.maxBeats = 32;
    auto generated = gdlayout::generateLayout(settings);
    auto items = records(generated.rawLevelString);
    expect(static_cast<size_t>(generated.objectCount) + 1 == items.size(), "object count does not match records");
    auto start = findRecord(items, 31);
    expect(start != nullptr, "missing start position");
    expect(start->at("kA9") == "1", "start position is not enabled");
    expect(start->at("kA2") == "0", "start position must not be a padlock");
    expect(findRecord(items, 3600) != nullptr, "missing end trigger");
}

void testBeatSynchronization() {
    gdlayout::LayoutSettings settings;
    settings.bpm = 120;
    settings.maxBeats = 32;
    auto generated = gdlayout::generateLayout(settings);
    auto items = records(generated.rawLevelString);
    double unitsPerBeat = 311.58011 * 0.5;
    expect(hasRecord(items, 8, 15.0 + 2 * unitsPerBeat, 45.0), "full spike is not on the expected beat/block");
    expect(hasRecord(items, 39, 15.0 + 4 * unitsPerBeat, 37.5), "half spike is not on the expected beat/block");
    expect(hasRecord(items, 12, 15.0 + 16 * unitsPerBeat, 150.0), "mode portal is not on the expected beat");
}

void testDurationCapAndObjectAllowlist() {
    gdlayout::LayoutSettings settings;
    settings.bpm = 60;
    settings.maxBeats = 64;
    settings.maxDurationSeconds = 10.f;
    auto generated = gdlayout::generateLayout(settings);
    expect(generated.totalBeats == 10, "duration cap was not applied");
    expectNear(generated.durationSeconds, 10.0, "duration is incorrect");
    expect(generated.objectCount < 1000, "object count exceeds the safe limit");
    std::set<int> allowed = {1, 3600, 8, 10, 11, 12, 13, 31, 39, 47, 111, 660, 745, 1331, 1933};
    for (auto const& record : records(generated.rawLevelString)) {
        auto it = record.find("1");
        if (it == record.end() || it->second.empty() || it->second[0] == 'k') {
            continue;
        }
        int id = std::stoi(it->second);
        expect(allowed.count(id) != 0, "unexpected object ID " + std::to_string(id));
    }
}

void testStartPositionSettings() {
    gdlayout::LayoutSettings settings;
    settings.bpm = 120;
    settings.maxBeats = 16;
    auto generated = gdlayout::generateLayout(settings);
    auto items = records(generated.rawLevelString);
    auto start = findRecord(items, 31);
    expect(start != nullptr, "missing start position");
    expect(start->at("kA2") == "0", "padlock setting changed");
    expect(start->at("kA3") == "0", "non-rotate setting changed");
    expect(start->at("kA8") == "0", "no-effect setting changed");
    expect(start->at("kA9") == "1", "start position setting changed");
}

void testGroundBlocksRemainContinuous() {
    gdlayout::LayoutSettings settings;
    settings.bpm = 120;
    settings.maxBeats = 32;
    auto generated = gdlayout::generateLayout(settings);
    auto items = records(generated.rawLevelString);
    double unitsPerBeat = 311.58011 * 0.5;
    double endX = 15.0 + generated.totalBeats * unitsPerBeat;
    int cellCount = static_cast<int>(std::ceil((endX - 15.0) / 30.0));
    for (int i = 1; i <= cellCount; ++i) {
        expect(hasRecord(items, 1, 15.0 + i * 30.0, 15.0), "ground block gap at cell " + std::to_string(i));
    }
    for (auto const& record : items) {
        auto idIt = record.find("1");
        if (idIt == record.end() || (idIt->second != "8" && idIt->second != "39")) {
            continue;
        }
        double spikeY = number(record, "3");
        if (spikeY > 45.0) {
            continue;
        }
        double spikeX = number(record, "2");
        double expectedY = idIt->second == "8" ? 45.0 : 37.5;
        expectNear(spikeY, expectedY, "ground spike height is incorrect");
        bool supported = false;
        for (auto const& block : items) {
            auto blockId = block.find("1");
            if (blockId == block.end() || blockId->second != "1" || !block.count("2") || !block.count("3")) {
                continue;
            }
            if (std::abs(number(block, "3") - 15.0) <= 0.01 &&
                std::abs(number(block, "2") - spikeX) <= 30.0) {
                supported = true;
                break;
            }
        }
        expect(supported, "ground spike has no supporting block");
    }
}

void testAerialObstacles() {
    gdlayout::LayoutSettings settings;
    settings.bpm = 120;
    settings.maxBeats = 64;
    auto generated = gdlayout::generateLayout(settings);
    auto items = records(generated.rawLevelString);
    expect(hasRecord(items, 8, 15.0 + 4 * (311.58011 * 0.5), 105.0), "missing low full spike");
    expect(hasRecord(items, 39, 15.0 + 4 * (311.58011 * 0.5) + 30.0, 97.5), "missing low half spike");
    expect(hasRecord(items, 8, 15.0 + 8 * (311.58011 * 0.5) + 60.0, 240.0), "missing high full spike");
    expect(hasRecord(items, 39, 15.0 + 8 * (311.58011 * 0.5) + 90.0, 232.5), "missing high half spike");
    expect(hasRecord(items, 1, 15.0 + 4 * (311.58011 * 0.5), 75.0), "missing low supporting block");
    expect(hasRecord(items, 1, 15.0 + 8 * (311.58011 * 0.5) + 60.0, 210.0), "missing high supporting block");
}

void testGravityPortals() {
    gdlayout::LayoutSettings settings;
    settings.bpm = 120;
    settings.maxBeats = 32;
    auto generated = gdlayout::generateLayout(settings);
    auto items = records(generated.rawLevelString);
    double unitsPerBeat = 311.58011 * 0.5;
    expect(hasRecord(items, 11, 15.0 + 5 * unitsPerBeat, 75.0), "missing inverse gravity portal");
    expect(hasRecord(items, 10, 15.0 + 9 * unitsPerBeat, 75.0), "missing normal gravity portal");
    for (auto const& record : items) {
        auto it = record.find("1");
        if (it != record.end() && (it->second == "10" || it->second == "11")) {
            expect(record.at("155") == "2" && record.at("36") == "1", "gravity portal settings are missing");
        }
    }
}

}

int main() {
    try {
        testHeaderStartAndEnd();
        testBeatSynchronization();
        testDurationCapAndObjectAllowlist();
        testStartPositionSettings();
        testGroundBlocksRemainContinuous();
        testAerialObstacles();
        testGravityPortals();
        std::cout << "All layout generator tests passed\n";
        return 0;
    } catch (std::exception const& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
