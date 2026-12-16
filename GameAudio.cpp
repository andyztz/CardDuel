#include "GameAudio.h"

namespace
{
void preload(QSoundEffect& sound, const char* name, float volume)
{
    const QUrl url(QStringLiteral("qrc:/audio/sfx_%1.wav").arg(QString::fromLatin1(name)));
    QObject::connect(&sound, &QSoundEffect::statusChanged, &sound, [&sound] {
        if (sound.status()==QSoundEffect::Error)
            qWarning() << "Cannot load sound:" << sound.source();
    });
    sound.setVolume(volume);
    sound.setSource(url);
}

void play(QSoundEffect& sound)
{
    // 不在加载时排队，避免一段已被跳过的动画在解码完成后突然出声。
    if (sound.isLoaded()) sound.play();
}
}

GameAudio::GameAudio()
{
    preload(items_[size_t(ItemType::Magnifier)], "item_magnifier", .80f);
    preload(items_[size_t(ItemType::Saw)], "item_saw", .80f);
    preload(items_[size_t(ItemType::Beer)], "item_beer", .80f);
    preload(items_[size_t(ItemType::Cigarette)], "item_cigarette", 1.f);
    preload(items_[size_t(ItemType::Handcuffs)], "item_handcuffs", 1.f);
    preload(items_[size_t(ItemType::Inverter)], "item_inverter", .80f);
    preload(lens_, "lens", .85f);
    preload(load_, "shell_load", .76f);
    preload(reload_, "reload", .76f);
    preload(pump_, "pump", .75f);
    preload(fire_, "shotgun_fire", .95f);
    preload(dry_, "dry_fire", .85f);
    preload(hit_, "dealer_hit", .72f);
    preload(laugh_, "dealer_laugh", .55f);
    preload(heartbeat_, "heartbeat", .42f);
    heartbeat_.setLoopCount(QSoundEffect::Infinite);
    preload(turn_, "turn", .55f);
    preload(win_, "win", 1.f);
    preload(lose_, "lose", .85f);

    output_.setVolume(.30f);
    music_.setAudioOutput(&output_);
    music_.setLoops(QMediaPlayer::Infinite);
    QObject::connect(&music_, &QMediaPlayer::errorOccurred, &music_,
                     [](QMediaPlayer::Error, const QString& message) { qWarning() << message; });
    music_.setSource(QUrl(QStringLiteral("qrc:/audio/bgm_horror_loop_5.ogg")));
    music_.play();
}

void GameAudio::onItemFinished(QObject* context, const std::function<void()>& finish)
{
    // 排队交给当前牌桌，避免 stop() 发出同步信号时重入动画队列。
    auto watch = [context, &finish](QSoundEffect& sound) {
        QObject::connect(&sound, &QSoundEffect::playingChanged, context, [&sound, finish] {
            if (!sound.isPlaying()) finish();
        }, Qt::QueuedConnection);
    };
    for (auto& sound : items_) watch(sound);
    watch(lens_);
}

void GameAudio::present(const TableWidget::Cue& cue, int frame, bool feedback)
{
    using Action = TableWidget::Action;
    if (feedback) heartbeat(cue.after);
    const bool lens = cue.action==Action::LensRed || cue.action==Action::LensGrey;
    // 红灰两段使用各自的局部帧号。第 9 帧镜片入画，第 56 帧已退出。
    if (lens && frame>=TableWidget::lensExit)
    {
        if (lens_.isPlaying()) lens_.stop();
        return;
    }
    // 重绘、翻牌和窗口缩放可能反复画同一帧。每段只触发一次。
    if (played_) return;
    switch (cue.action)
    {
    case Action::Item:
        // 普通道具图标显示 720 ms，六个对应的 WAV 都是 31752 个采样帧。
        if (cue.item==ItemType::Count) return;
        play(items_[size_t(cue.item)]);
        break;
    case Action::LensRed:
    case Action::LensGrey:
        if (frame<TableWidget::lensEnter) return;
        play(lens_);
        break;
    case Action::Opening:
        if (frame<13 || frame>58) return; // 托盘进入桌面
        play(load_);
        break;
    case Action::Reload:
        play(reload_);
        break;
    case Action::DropLive:
    case Action::DropBlank:
        play(pump_);
        break;
    case Action::Live:
    case Action::Blank:
        if (!feedback) return; // 与当前动作的反馈帧及计数器共用同一个信号
        if (cue.action==Action::Live)
        {
            output_.setVolume(.15f);
            play(fire_);
            if (!cue.targetPlayer) play(hit_);
            else if (cue.after.active) play(laugh_);
        }
        else play(dry_);
        break;
    case Action::Idle:
        return;
    }
    played_=true;
}

void GameAudio::endAction()
{
    for (auto& item : items_) if (item.isPlaying()) item.stop();
    for (auto* sound : {&lens_, &load_, &reload_, &pump_, &fire_, &dry_, &hit_, &laugh_, &turn_})
        if (sound->isPlaying()) sound->stop();
    output_.setVolume(.30f);
    played_=false;
}

void GameAudio::heartbeat(const TableWidget::State& state)
{
    const bool low = state.active && state.playerHealth==1;
    if (low && !heartbeat_.isPlaying()) play(heartbeat_);
    if (!low && heartbeat_.isPlaying()) heartbeat_.stop();
}

void GameAudio::updateState(const TableWidget::State& state, bool queueFinished)
{
    heartbeat(state);
    if (!queueFinished) return;
    if (state.active && playerTurn_!=state.playerTurn) play(turn_);
    playerTurn_=state.playerTurn;
}

void GameAudio::reset()
{
    endAction();
    heartbeat_.stop();
    win_.stop();
    lose_.stop();
    playerTurn_=true;
}

void GameAudio::result(bool won)
{
    reset();
    play(won ? win_ : lose_);
}

void GameAudio::shutdown()
{
    reset();
    music_.stop();
}
