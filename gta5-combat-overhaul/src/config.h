// User settings, saved to BlacktopCombat.ini.
#pragma once
#include <string>

struct Config {
    bool enabled = true;
    bool melee = true;
    bool guns = true;
    bool enemyAi = true;
    bool crowd = true;         // bystanders gather, film and scatter
    bool aiMissions = false;   // let the enemy brain drive mission characters too
    int  difficulty = 1;       // 0 easy, 1 normal, 2 hard, 3 brutal
    int  style[4] = {0, 1, 2, 3};  // which style Franklin, Michael, Trevor and everyone else fights with
    int  shake = 70;           // percent
    int  volume = 80;          // percent
    int  blood = 1;            // 0 off, 1 normal, 2 heavy
    bool slowmo = true;
    bool finisherCam = true;
    bool hud = true;
    bool cues = true;          // incoming attack markers
    int  knockback = 100;      // percent
    bool tutorialDone = false;
    int  keyMenu = 0x76;       // F7
    int  keyToggle = 0x77;     // F8

    void load();
    void save() const;
    void parse(const std::string& text);
    std::string serialize() const;
    static std::string path;   // set at startup
};
extern Config cfg;

void logLine(const char* fmt, ...);
