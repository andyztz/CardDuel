#pragma once

#include <QString>

struct GameRecords
{
    bool endlessUnlocked = false;
    int bestEndlessRounds = 0;
    qint64 totalCoins = 0;  // 所有无尽挑战累计获得的金币。
    int nextStandardRound = 0;
    int nextEndlessRound = 0;
};

class SaveManager
{
public:
    static QString filePath();
    static GameRecords load();
    static bool save(const GameRecords& records);
};
