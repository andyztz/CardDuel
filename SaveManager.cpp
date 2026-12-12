#include "SaveManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

QString SaveManager::filePath()
{
    const auto directory = QStandardPaths::writableLocation(
        QStandardPaths::AppLocalDataLocation);
    if (directory.isEmpty())
    {
        return {};
    }
    return QDir(directory).filePath(QStringLiteral("records.json"));
}

GameRecords SaveManager::load()
{
    QFile file(filePath());
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }

    const auto document = QJsonDocument::fromJson(file.readAll());
    const auto object = document.object();
    const int rounds = object.value(QStringLiteral("bestEndlessRounds")).toInt();
    return {object.value(QStringLiteral("endlessUnlocked")).toBool(),
            qMax(0, rounds),
            qMax<qint64>(0, object.value(QStringLiteral("totalCoins")).toInteger()),
            qBound(0, object.value(QStringLiteral("nextStandardRound")).toInt(), 3),
            qMax(0, object.value(QStringLiteral("nextEndlessRound")).toInt())};
}

bool SaveManager::save(const GameRecords& records)
{
    const auto path = filePath();
    if (path.isEmpty() || !QDir().mkpath(QFileInfo(path).absolutePath()))
    {
        return false;
    }

    const QJsonObject object{
        {QStringLiteral("endlessUnlocked"), records.endlessUnlocked},
        {QStringLiteral("bestEndlessRounds"), records.bestEndlessRounds},
        {QStringLiteral("totalCoins"), records.totalCoins},
        {QStringLiteral("nextStandardRound"), records.nextStandardRound},
        {QStringLiteral("nextEndlessRound"), records.nextEndlessRound}
    };
    const auto data = QJsonDocument(object).toJson();

    // 写完临时文件后再替换旧存档。
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size())
    {
        return false;
    }
    return file.commit();
}
