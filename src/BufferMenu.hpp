#pragma once

#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/Toggler.hpp>

#include <string>
#include <utility>
#include <vector>

// In-game menu for every setting of the mod.
class BufferMenu : public geode::Popup {
public:
    static BufferMenu* create();
    // Opens the menu, pausing the level first if needed. Does nothing if it's already open.
    static void open();
    // The open menu, if any (used to refresh it after a file is picked).
    static BufferMenu* current();

    void refreshFromSettings();
    void refreshReplayInfo();

protected:
    cocos2d::CCLabelBMFont* m_replayLabel = nullptr;
    cocos2d::CCLabelBMFont* m_replayInfo = nullptr;
    cocos2d::CCLabelBMFont* m_debugLabel = nullptr;
    std::vector<std::pair<std::string, geode::TextInput*>> m_numberInputs;
    std::vector<std::pair<std::string, geode::Toggler*>> m_toggles;

    ~BufferMenu();
    bool init();

    void addToggle(std::string key, char const* name, cocos2d::CCPoint pos);
    void addNumber(std::string key, char const* name, int step, int min, int max, cocos2d::CCPoint pos);
    void pickReplay();
    void updateDebug(float);
};
