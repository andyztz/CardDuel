#pragma once

#include "TableWidget.h"
#include <QAudioOutput>
#include <QMediaPlayer>
#include <QSoundEffect>

// 整个窗口共用一份预加载音效，换局时不重启背景音乐。
class GameAudio
{
public:
    GameAudio();
    void onItemFinished(QObject* context, const std::function<void()>& finish);
    void present(const TableWidget::Cue& cue, int frame, bool feedback);
    void endAction();
    void updateState(const TableWidget::State& state, bool queueFinished);
    void result(bool won);
    void reset();
    void shutdown();

private:
    QAudioOutput output_;
    QMediaPlayer music_;
    std::array<QSoundEffect, itemTypeCount> items_;
    QSoundEffect lens_, load_, reload_, pump_, fire_, dry_, hit_, laugh_;
    QSoundEffect heartbeat_, turn_, win_, lose_;
    bool played_ = false, playerTurn_ = true;
    void heartbeat(const TableWidget::State& state);
};
