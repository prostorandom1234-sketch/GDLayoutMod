#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/binding/GameLevelManager.hpp>
#include <Geode/binding/GJGameLevel.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/LevelSettingsObject.hpp>
#include <Geode/binding/LevelTools.hpp>
#include <Geode/binding/LocalLevelManager.hpp>
#include <Geode/binding/MusicDownloadManager.hpp>
#include <Geode/binding/SongInfoObject.hpp>
#include <Geode/cocos/support/zip_support/ZipUtils.h>
#include <Geode/loader/Loader.hpp>

#include <atomic>
#include <cstdlib>
#include <ctime>
#include <memory>
#include <thread>
#include <utility>

#include "LayoutGenerator.hpp"

using namespace geode::prelude;

namespace {

int customSongID(GJGameLevel* level) {
    if (level->m_songID > 0) {
        return level->m_songID;
    }
    if (!level->m_songIDs.empty()) {
        return std::atoi(level->m_songIDs.c_str());
    }
    return 0;
}

int levelLengthKey(float seconds) {
    if (seconds < 10.f) {
        return 0;
    }
    if (seconds < 30.f) {
        return 1;
    }
    if (seconds < 60.f) {
        return 2;
    }
    if (seconds < 120.f) {
        return 3;
    }
    return 4;
}

void showError(std::string const& message) {
    FLAlertLayer::create("GDLayoutMod", message, "OK")->show();
}

std::atomic<bool> generationActive = false;

struct GenerationJob {
    LevelEditorLayer* editor;
    GJGameLevel* source;
    gdlayout::LayoutSettings settings;

    GenerationJob(LevelEditorLayer* editor, GJGameLevel* source, gdlayout::LayoutSettings settings)
        : editor(editor), source(source), settings(settings) {
        this->editor->retain();
        this->source->retain();
    }

    void releaseOnMainThread() {
        if (editor) {
            editor->release();
            editor = nullptr;
        }
        if (source) {
            source->release();
            source = nullptr;
        }
    }
};

struct GenerationJobGuard {
    std::shared_ptr<GenerationJob> job;

    ~GenerationJobGuard() {
        job->releaseOnMainThread();
        generationActive = false;
    }
};

void finishGeneration(std::shared_ptr<GenerationJob> job, gdlayout::GeneratedLayout generated);

void startGeneration(std::shared_ptr<GenerationJob> job) {
    try {
        std::thread([job]() {
            try {
                auto generated = gdlayout::generateLayout(job->settings);
                geode::queueInMainThread([job, generated = std::move(generated)]() mutable {
                    finishGeneration(std::move(job), std::move(generated));
                });
            } catch (...) {
                geode::queueInMainThread([job]() {
                    GenerationJobGuard guard{job};
                    showError("Could not generate the layout.");
                });
            }
        }).detach();
    } catch (...) {
        GenerationJobGuard guard{job};
        showError("Could not start layout generation.");
    }
}

int musicBPM(GJGameLevel* level, LevelSettingsObject* settings, float& songOffset) {
    songOffset = settings ? settings->m_songOffset : 0.f;
    int songID = customSongID(level);
    if (songID > 0) {
        auto* manager = MusicDownloadManager::sharedState();
        auto* song = manager->getSongInfoObject(songID);
        if (!song) {
            manager->getSongInfo(songID, true);
            showError("Song info is loading. Try again in a second.");
            return 0;
        }
        return song->m_BPM;
    }
    songOffset += LevelTools::offsetBPMForTrack(level->m_audioTrack);
    return LevelTools::getAudioBPM(level->m_audioTrack);
}

void finishGeneration(std::shared_ptr<GenerationJob> job, gdlayout::GeneratedLayout generated) {
    GenerationJobGuard guard{job};
    try {
        auto compressed = cocos2d::ZipUtils::compressString(generated.rawLevelString, false, 9, 9);
        if (compressed.empty() || compressed.rfind("H4sI", 0) != 0) {
            showError("Could not compress the generated level.");
            return;
        }

        auto* source = job->source;
        auto* level = GameLevelManager::sharedState()->createNewLevel();
        if (!level) {
            showError("Could not create a new local level.");
            return;
        }
        level->copyLevelInfo(source);
        level->m_levelName = fmt::format("GD Layout {}", std::time(nullptr));
        level->m_levelDesc = "";
        level->m_levelString = compressed;
        level->m_levelType = GJLevelType::Editor;
        level->m_isEditable = true;
        level->m_audioTrack = source->m_audioTrack;
        level->m_songID = source->m_songID;
        level->m_songIDs = source->m_songIDs;
        level->m_sfxIDs = source->m_sfxIDs;
        level->m_songSize = source->m_songSize;
        level->m_objectCount = generated.objectCount;
        level->m_levelLength = levelLengthKey(generated.durationSeconds);
        level->m_twoPlayerMode = false;
        level->m_hasBeenModified = true;

        auto* localManager = LocalLevelManager::sharedState();
        if (localManager && localManager->m_localLevels) {
            if (!localManager->m_localLevels->containsObject(level)) {
                localManager->m_localLevels->insertObject(level, 0);
            }
            localManager->updateLevelOrder();
            localManager->save(false);
        }

        auto* gameManager = GameManager::sharedState();
        if (!gameManager) {
            showError("Could not open the generated level.");
            return;
        }
        gameManager->m_sceneEnum = 3;
        auto* scene = LevelEditorLayer::scene(level, false);
        if (!scene) {
            showError("Could not open the generated level.");
            return;
        }
        cocos2d::CCDirector::sharedDirector()->replaceScene(
            cocos2d::CCTransitionFade::create(0.5f, scene)
        );
    } catch (...) {
        showError("Could not open the generated level.");
    }
}

}

class $modify(GDLayoutEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) {
            return false;
        }
        auto* anchor = m_playtestBtn ? m_playtestBtn : m_playbackBtn;
        if (!anchor || !anchor->getParent()) {
            return true;
        }
        auto* sprite = ButtonSprite::create("Layout", "bigFont.fnt", "GJ_button_04.png", 0.75f);
        auto* button = CCMenuItemSpriteExtra::create(
            sprite,
            this,
            menu_selector(GDLayoutEditorUI::onGenerateLayout)
        );
        button->setID("gdlayout-generate-button"_spr);
        auto position = anchor->getPosition();
        position.x += 55.f;
        button->setPosition(position);
        anchor->getParent()->addChild(button);
        return true;
    }

    void onGenerateLayout(CCObject*) {
        auto* editor = m_editorLayer;
        if (!editor || !editor->m_level) {
            showError("Open a level in the editor first.");
            return;
        }
        auto* source = editor->m_level;
        float songOffset = 0.f;
        int bpm = musicBPM(source, editor->m_levelSettings, songOffset);
        if (bpm <= 0) {
            showError("BPM is unknown for the selected music.");
            return;
        }

        bool expected = false;
        if (!generationActive.compare_exchange_strong(expected, true)) {
            showError("Layout generation is already in progress.");
            return;
        }

        gdlayout::LayoutSettings settings;
        settings.bpm = bpm;
        settings.songOffset = songOffset;
        std::shared_ptr<GenerationJob> job;
        try {
            job = std::make_shared<GenerationJob>(editor, source, settings);
        } catch (...) {
            generationActive = false;
            showError("Could not start layout generation.");
            return;
        }
        startGeneration(std::move(job));
    }
};
