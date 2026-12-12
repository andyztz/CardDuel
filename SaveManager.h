#pragma once

#include <QString>

struct GameRecords
{
    bool endlessUnlocked = false;
    int bestEndlessRounds = 0;
};

class SaveManager
{
public:
    static QString filePath();
    static GameRecords load();
    static bool save(const GameRecords& records);
};
