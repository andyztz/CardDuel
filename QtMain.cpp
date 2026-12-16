#include "SaveManager.h"
#include "RoundRules.h"
#include "TableWidget.h"
#include "GameAudio.h"

#include <QApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <deque>
#include <QHBoxLayout>
#include <QToolTip>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QStackedWidget>
#include <functional>
#include <utility>


class GameWindow : public QWidget
{
public:
    GameWindow(int health, bool giveItems, GameAudio& audio, std::function<void(bool)> onFinished)
    : audio_(audio), giveItems_(giveItems),
      game_(makeShells(randomEngine_, giveItems_), health, health, giveItems_),
      onFinished_(std::move(onFinished))
    {
        setWindowTitle(QStringLiteral("恶魔轮盘赌"));
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(12, 8, 12, 10);
        layout->setSpacing(7);
        table_ = new TableWidget(health);
        table_->framePresented = [this](const TableWidget::Cue& cue, int frame, bool feedback) {
            audio_.present(cue, frame, feedback);
        };
        audio_.onItemFinished(this, [this] {
            if (steps_.empty() || started_<0) return;
            const int end = table_->itemEndMs();
            const auto now = clock_.elapsed();
            const auto remaining = end - (now - started_);
            // 只校正末尾两次刷新以内的偏差。跳过、设备中断或新动作不会误推进队列。
            if (end>0 && remaining>=-32 && remaining<=32)
            {
                if (remaining>0) started_=now-end;
                tick(false);
            }
        });
        layout->addWidget(table_, 1);

        if (!giveItems_) game_.giveStarterItems();
        table_->chooseTarget = [this](bool self) {
            if (canPlay()) shoot(self ? Target::Self : Target::Opponent);
        };
        table_->chooseItem = [this](ItemType item) {
            if (canPlay() && !useItem(item).used)
            {
                log_->appendPlainText(QStringLiteral("当前无法使用该道具。"));
                QToolTip::showText(table_->mapToGlobal(table_->rect().center()),
                                   QStringLiteral("当前无法使用该道具"), table_);
            }
        };
        auto* footer = new QHBoxLayout;
        auto* help = new QLabel(QStringLiteral("点击荷官或「自己」选择目标 · 点击桌面道具使用"));
        help->setStyleSheet(QStringLiteral("color:#ADC4B9; font-size:13px"));
        help->setMinimumWidth(0);
        help->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        footer->addWidget(help,1);
        auto* history = new QPushButton(QStringLiteral("对局记录 ＋"));
        history->setCheckable(true);
        history->setShortcut(QKeySequence(Qt::Key_H));
        skip_ = new QPushButton(QStringLiteral("跳过动画  Esc"));
        skip_->setShortcut(QKeySequence(Qt::Key_Escape));
        skip_->setAutoRepeat(false);
        connect(skip_,&QPushButton::clicked,this,[this] { if (!steps_.empty()) tick(true); });
        footer->addWidget(skip_);
        footer->addWidget(history);
        layout->addLayout(footer);
        log_ = new QPlainTextEdit;
        log_->setReadOnly(true);
        log_->setPlaceholderText(QStringLiteral("对局记录"));
        log_->setMinimumHeight(60);
        log_->setMaximumHeight(84);
        layout->addWidget(log_);
        log_->hide();
        connect(history,&QPushButton::toggled,this,[this,history](bool open) {
            history->setText(open ? QStringLiteral("收起记录 －") : QStringLiteral("对局记录 ＋"));
            history->setShortcut(QKeySequence(Qt::Key_H));
            log_->setVisible(open);
        });
        dealerTimer_.setSingleShot(true);
        connect(&dealerTimer_, &QTimer::timeout, this, &GameWindow::dealerAction);
        clock_.start();
        frames_.setTimerType(Qt::PreciseTimer);
        connect(&frames_, &QTimer::timeout, this, [this] { tick(false); });
        frames_.start(16);
        enqueue({Action::Opening, snapshot()}, {});
    }

    void shutdown()
    {
        audio_.reset();
        dealerTimer_.stop();
        frames_.stop();
        table_->cancel();
        steps_.clear();
        showResult_={};
    }

    void surrender()
    {
        if (!steps_.empty()) return;
        shutdown();  // 荷官等待期间也可以投降。
        onFinished_(false);
    }

    void showRules(const QString& text)
    {
        const int remaining = dealerTimer_.remainingTime();
        dealerTimer_.stop();
        QDialog dialog(this);
        dialog.setWindowTitle(QStringLiteral("玩法说明"));
        dialog.resize(600, 440);
        auto* layout = new QVBoxLayout(&dialog);
        auto* rules = new QPlainTextEdit(text);
        rules->setReadOnly(true);
        layout->addWidget(rules);
        auto* back = new QPushButton(QStringLiteral("返回对局"));
        layout->addWidget(back);
        connect(back, &QPushButton::clicked, &dialog, &QDialog::accept);
        dialog.exec();
        // 阅读期间暂停荷官，关闭说明后继续剩余的等待时间。
        if (remaining >= 0) dealerTimer_.start(remaining);
    }

    void setControls(QWidget* controls)
    {
        controls_ = controls;
        controls_->setEnabled(steps_.empty());
        static_cast<QVBoxLayout*>(layout())->insertWidget(0, controls);
    }

    // 结算和存档仍在最后一次射击时执行，只把切换结果页推迟到动画结束。
    void afterPlayback(std::function<void()> showResult)
    {
        if (steps_.empty()) showResult();
        else showResult_ = std::move(showResult);
    }

private:
    using Action = TableWidget::Action;
    struct Step
    {
        TableWidget::Cue cue;
        QString log;
    };

    TableWidget::State snapshot() const
    {
        TableWidget::State state{game_.playerHealth(), game_.dealerHealth(),
            game_.remainingShells(Shell::Live), game_.remainingShells(Shell::Blank),
            game_.currentTurn() == Turn::Player, !game_.isOver()};
        for (size_t i=0;i<itemTypeCount;++i)
            state.inventory[i]=game_.itemCount(Turn::Player,static_cast<ItemType>(i));
        return state;
    }

    bool canPlay() const
    {
        return steps_.empty() && !game_.isOver() && game_.currentTurn()==Turn::Player;
    }

    static QString shellText(bool live)
    {
        return live ? QStringLiteral("<b style='color:#FF8274'>实弹</b>")
                    : QStringLiteral("<span style='color:#AFBFBE'>空包弹</span>");
    }

    // 一次荷官决策可能连用几件道具。按顺序保存快照，不能用最终状态覆盖中途画面。
    void enqueue(TableWidget::Cue cue, const QString& text)
    {
        steps_.push_back({cue,text});
        if (steps_.size()==1)
        {
            if (controls_) controls_->setEnabled(false);
            beginStep();
        }
    }

    void beginStep()
    {
        started_=-1;
        // 连点跳过也不能把退弹结果直接跳掉。下一段恢复原有跳过功能。
        skip_->setEnabled(!steps_.front().cue.isDrop());
        table_->begin(steps_.front().cue);
    }

    void tick(bool skip)
    {
        const qint64 now=clock_.elapsed();
        if (steps_.empty())
        {
            table_->advance(int(now-idleStart_));
            return;
        }

        // 解码完成后才起表；丢帧和跳过都走同一条事件路径，绝不重调业务接口。
        if (!skip && !table_->ready()) return;
        if (started_<0) started_=now;
        const int ms=int(now-started_);
        auto& step=steps_.front();
        if ((skip || ms>=table_->impact()) && !step.log.isEmpty())
        {
            log_->appendHtml(step.log);
            step.log.clear();
        }
        if (!skip && ms<table_->duration())
        {
            table_->advance(ms);
            return;
        }
        // 自然结束和手动跳过都先停掉当前段，再显示下一段，防止连用道具时串音。
        audio_.endAction();
        table_->setState(step.cue.after);
        audio_.updateState(step.cue.after, steps_.size()==1);
        steps_.pop_front();
        if (!steps_.empty())
        {
            beginStep();
            return;
        }
        if (showResult_)
        {
            frames_.stop();
            showResult_();
            return;
        }
        idleStart_=now;
        if (controls_) controls_->setEnabled(true);
        skip_->setEnabled(false);
        if (game_.currentTurn()==Turn::Dealer)
        {
            log_->appendPlainText(QStringLiteral("【荷官回合】荷官准备行动……"));
            dealerTimer_.start(3000);
        }
        else table_->setFocus(Qt::OtherFocusReason);
    }

    ItemResult useItem(ItemType type)
    {
        const bool playerTurn = game_.currentTurn() == Turn::Player;
        ItemResult result = game_.useItem(type);
        if (!result.used) return result;

        QString text = QStringLiteral("%1使用了<span style='color:#F5CF82'>%2</span>。").arg(
            playerTurn ? QStringLiteral("玩家") : QStringLiteral("荷官"),
            QString::fromUtf8(itemCatalog()[static_cast<size_t>(type)]->name()));
        // 镜片只取已有查看结果。荷官私有信息不向玩家展示，也不在日志重复播报。
        Action action=Action::Item;
        if (playerTurn && type==ItemType::Magnifier && result.shell)
            action=*result.shell==Shell::Live ? Action::LensRed : Action::LensGrey;
        const auto after=snapshot();
        enqueue({action, after, type}, text);
        if (type==ItemType::Beer && result.shell)
        {
            // takeNext() 已在 Beer::use 中执行。固定本次退弹结果，排在重装和后续操作之前。
            const bool live=*result.shell==Shell::Live;
            enqueue({live ? Action::DropLive : Action::DropBlank, after},
                    QStringLiteral("退掉的是%1。").arg(shellText(live)));
        }
        if (playerTurn) reloadIfNeeded();
        return result;
    }

    void reloadIfNeeded()
    {
        if (game_.needsReload())
        {
            game_.reload(makeShells(randomEngine_, giveItems_));
            enqueue({Action::Reload, snapshot()}, QStringLiteral("已重新装填。"));
        }
    }

    void shoot(Target target)
    {
        const bool playerTurn = game_.currentTurn() == Turn::Player;
        const auto result = game_.shoot(target);
        if (result == ShotResult::NotExecuted) return;

        const bool live = result == ShotResult::Live;
        const bool targetPlayer = playerTurn == (target == Target::Self);
        const auto actor = playerTurn ? QStringLiteral("玩家") : QStringLiteral("荷官");
        const auto opponent = playerTurn ? QStringLiteral("荷官") : QStringLiteral("玩家");
        QString text = QStringLiteral("%1选择了%2，结果是%3。").arg(
            actor, target == Target::Self ? QStringLiteral("自己") : opponent, shellText(live));
        const bool playerWon = game_.dealerHealth() == 0;
        if (game_.isOver())
            text += playerWon ? QStringLiteral("<br><b style='color:#F5CF82'>玩家赢得本轮。</b>")
                              : QStringLiteral("<br><b style='color:#FF8274'>荷官赢得本轮。</b>");

        enqueue({live ? Action::Live : Action::Blank, snapshot(), ItemType::Count, targetPlayer}, text);
        reloadIfNeeded();
        if (game_.isOver()) onFinished_(playerWon);
    }

    void dealerAction()
    {
        auto target = playDealerTurn(game_, giveItems_, randomEngine_,
            [this](ItemType type) { return useItem(type); });
        if (target) shoot(*target);
        else reloadIfNeeded();
    }

    GameAudio& audio_;
    QTimer frames_;
    QElapsedTimer clock_;
    qint64 started_ = 0;
    std::deque<Step> steps_;
    QWidget* controls_ = nullptr;
    std::function<void()> showResult_;
    QTimer dealerTimer_;
    mt19937 randomEngine_{random_device{}()};
    bool giveItems_;
    Game game_;
    std::function<void(bool)> onFinished_;
    TableWidget* table_;
    QPlainTextEdit* log_;
    QPushButton* skip_;
    qint64 idleStart_=0;
};

//主菜单栏,点击相关的按钮切换到子页面(上面的GameWindow对象)
//SaveManager 负责读写文件，而 MainWindow 决定什么时候读、什么时候存，以及读到的数据显示在哪里
class MainWindow : public QStackedWidget
{
public:
    MainWindow()
    {
        setWindowTitle(QStringLiteral("恶魔轮盘赌"));
        // 让牌桌占据主要空间，同时给较小屏幕留出标题栏和任务栏的位置。
        const QSize area = screen()->availableGeometry().size();
        const int initialHeight = qMin(790, area.height() - 56);
        resize(qMin(area.width() - 32, qMax(640, (initialHeight - 100) * 16 / 9 + 24)), initialHeight);
        setStyleSheet(QStringLiteral(R"(
            QWidget {
                color: #F5F1E6; font-size: 15px;
                font-family: "Microsoft YaHei UI", "Noto Sans CJK SC", sans-serif;
            }
            QToolTip { color: #F5F1E6; background: #163A34; border: 1px solid #F5CF82; }
            QStackedWidget, QDialog { background-color: #081B19; }
            QPushButton {
                background: #163A34; color: #F5F1E6;
                border: 1px solid #46665A; border-radius: 3px;
                padding: 6px 12px; min-height: 20px;
            }
            QPushButton#surrender { color: #EFB8A2; }
            QPushButton:enabled:hover, QPushButton:enabled:focus {
                border-color: #F5CF82; background: #245045; color: #F5CF82;
            }
            QPushButton:enabled:pressed { background: #081B19; }
            QPushButton:disabled,
            QPushButton#surrender:disabled {
                background: #0E2421; color: #81948E; border-color: #263D38;
            }
            QLabel#round { color: #F5CF82; font-weight: bold; font-size: 17px; }
            QPlainTextEdit {
                background: #061210; color: #F5F1E6; border: 1px solid #36564D;
                padding: 4px 8px; selection-background-color: #356559;
            }
            QScrollBar:vertical { background: #102724; width: 9px; }
            QScrollBar::handle:vertical { background: #8A794E; min-height: 18px; }
            QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        )"));

        menu_ = new QWidget;
        auto* menuLayout = new QVBoxLayout(menu_);
        standardButton_ = new QPushButton;
        endlessButton_ = new QPushButton(QStringLiteral("无尽模式（未解锁）"));
        auto* recordsButton = new QPushButton(QStringLiteral("最佳纪录"));
        auto* rulesButton = new QPushButton(QStringLiteral("玩法说明"));
        auto* quit = new QPushButton(QStringLiteral("退出"));

        updateEndlessButton();
        auto* prizeBadge = new QWidget;
        auto* prizeLayout = new QHBoxLayout(prizeBadge);
        prizeLayout->setContentsMargins(0, 0, 0, 0);
        prizeLayout->setSpacing(6);
        auto* coinIcon = new QLabel;
        coinIcon->setPixmap(drawPrizeCoin());
        menuPrizeLabel_ = new QLabel;
        prizeLayout->addWidget(coinIcon);
        prizeLayout->addWidget(menuPrizeLabel_);
        menuLayout->addWidget(prizeBadge, 0, Qt::AlignRight);  // 硬币和金额一起靠右。
        updateMenuPrize();
        menuLayout->addStretch();
        menuLayout->addWidget(standardButton_);
        menuLayout->addWidget(endlessButton_ );
        menuLayout->addWidget(recordsButton);  // 添加最佳纪录入口
        menuLayout->addWidget(rulesButton);
        menuLayout->addWidget(quit);
        menuLayout->addStretch();
        addWidget(menu_);

        auto* recordsPage = new QWidget;  // 创建独立纪录页
        auto* recordsLayout = new QVBoxLayout(recordsPage);
        auto* bestRoundsLabel = new QLabel;
        auto* recordsBack = new QPushButton(QStringLiteral("返回主菜单"));
        recordsLayout->addStretch();
        recordsLayout->addWidget(bestRoundsLabel);
        recordsLayout->addWidget(recordsBack);
        recordsLayout->addStretch();
        addWidget(recordsPage);  // 加入主窗口的页面容器

        connect(recordsButton, &QPushButton::clicked, this,
                [this, recordsPage, bestRoundsLabel] {
            // 每次打开都读取当前纪录，刚刷新的成绩也能显示。
            bestRoundsLabel->setText(QStringLiteral("无尽模式最佳纪录：%1 轮")
                                         .arg(records_.bestEndlessRounds));
            setCurrentWidget(recordsPage);  // 切到纪录页
        });
        connect(recordsBack, &QPushButton::clicked, this, [this] {
            setCurrentWidget(menu_);  // 切回原来的主菜单
        });

        // 只读说明页支持滚动，内容放不下时仍能完整阅读。
        auto* rulesPage = new QWidget;
        auto* rulesLayout = new QVBoxLayout(rulesPage);
        auto* rulesText = new QPlainTextEdit;
        rulesText->setReadOnly(true);
        rulesText->setPlainText(QStringLiteral(
            "行动规则\n"
            "双方轮流选择自己或对方。实弹使目标失去 1 点生命，空包弹无伤害。\n"
            "选择自己且打出空包弹时可再行动一次。其余情况通常交给对方。\n"
            "一方生命归零即结束本轮。弹药用尽且本轮未结束时重新装填。\n"
            "\n游戏模式\n"
            "标准模式连赢三轮后解锁无尽模式。无尽模式每赢一轮可继续，输掉即结束。\n"
            "无尽模式赢下第 N 轮获得 %2 × N 游戏币。每轮获胜后自动保存金币总额。\n"
            "标准模式免费，通关奖励 %1 金币。新开无尽挑战需支付 %3 金币，续玩免费。\n"
            "赢完一轮可返回菜单，之后从下一轮继续。投降会结束挑战，本轮不计入成绩，已得金币保留，入场费不退。\n"
            "标准首轮双方各 2 点生命，只有玩家获得锯子、放大镜、手铐和香烟各一件。\n"
            "标准第 2 轮和无尽第 1 轮双方各 3 点生命，之后各 4 点。除标准首轮外，双方每轮各获得六种道具各一件。\n"
            "\n道具（使用道具不消耗行动权）\n"
            "放大镜：查看下一发类型，保留这发弹药。\n"
            "锯子：下一次射击的实弹伤害翻倍，打出空包弹也会消耗该效果。\n"
            "啤酒：退掉下一发。\n"
            "香烟：恢复 1 点生命，最多恢复到本轮初始生命。\n"
            "手铐：跳过对方下一次本该获得的行动机会。\n"
            "逆转器：把下一发实弹变为空包弹，或把空包弹变为实弹。")
            .arg(standardClearReward_).arg(endlessPrizePerRound_).arg(endlessEntryFee_));
        rulesContent_ = rulesText->toPlainText();
        auto* rulesBack = new QPushButton(QStringLiteral("返回主菜单"));
        rulesLayout->addWidget(rulesText);
        rulesLayout->addWidget(rulesBack);
        addWidget(rulesPage);

        // 两个按钮在同一个窗口内切换页面。
        connect(rulesButton, &QPushButton::clicked, this, [this, rulesPage] {
            setCurrentWidget(rulesPage);
        });
        connect(rulesBack, &QPushButton::clicked, this, [this] {
            setCurrentWidget(menu_);
        });

        resultPage_ = new QWidget;
        auto* resultLayout = new QVBoxLayout(resultPage_);
        resultText_ = new QLabel;
        nextRound_ = new QPushButton(QStringLiteral("下一轮"));
        auto* back = new QPushButton(QStringLiteral("返回主菜单"));

        resultLayout->addStretch();
        resultLayout->addWidget(resultText_);
        resultLayout->addWidget(nextRound_);
        resultLayout->addWidget(back);
        resultLayout->addStretch();
        addWidget(resultPage_);

        connect(standardButton_, &QPushButton::clicked, this, [this] {
            endlessMode_ = false;
            round_ = qMax(1, records_.nextStandardRound);
            startRound();
        });
        connect(endlessButton_, &QPushButton::clicked, this, [this] {
            endlessMode_ = true;
            round_ = qMax(1, records_.nextEndlessRound);
            endlessPrize_ = endlessPrizePerRound_ * (round_ - 1) * round_ / 2;
            startRound();
        });
        connect(nextRound_, &QPushButton::clicked, this, [this] {
            round_ = endlessMode_ ? records_.nextEndlessRound : records_.nextStandardRound;
            startRound();
        });
        connect(back, &QPushButton::clicked, this, [this] {
            audio_.reset();
            setCurrentWidget(menu_);
        });
        connect(quit, &QPushButton::clicked, this, [this] {
            close();
        });

        setCurrentWidget(menu_);
    }

protected:
    void closeEvent(QCloseEvent* event) override
    {
        if (auto* table=dynamic_cast<GameWindow*>(currentWidget())) table->shutdown();
        audio_.shutdown();
        QStackedWidget::closeEvent(event);
    }

private:
    static QPixmap drawPrizeCoin()
    {
        QPixmap coin(48, 48);
        coin.setDevicePixelRatio(2.0);  // 用 48 像素绘制，按 24 像素的界面尺寸显示。
        coin.fill(Qt::transparent);

        QPainter painter(&coin);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor("#996317"), 1.5));
        painter.setBrush(QColor("#F6C85F"));
        painter.drawEllipse(QRectF(2, 2, 20, 20));

        painter.setPen(QColor("#795011"));
        QFont font = painter.font();
        font.setBold(true);
        font.setPixelSize(13);
        painter.setFont(font);
        painter.drawText(QRect(2, 2, 20, 20), Qt::AlignCenter, QStringLiteral("¥"));
        painter.end();
        return coin;
    }

    void updateMenuPrize()
    {
        menuPrizeLabel_->setText(
            QStringLiteral("累计金币：%1 游戏币").arg(records_.totalCoins));
    }

    void updateEndlessButton()
    {
        standardButton_->setText(records_.nextStandardRound
            ? QStringLiteral("继续标准挑战（第 %1 轮）").arg(records_.nextStandardRound)
            : QStringLiteral("标准模式"));
        endlessButton_->setText(records_.endlessUnlocked
            ? (records_.nextEndlessRound
                ? QStringLiteral("继续无尽挑战（第 %1 轮）").arg(records_.nextEndlessRound)
                : QStringLiteral("无尽模式（入场 %1 金币）").arg(endlessEntryFee_))
            : QStringLiteral("无尽模式（未解锁）"));
        endlessButton_->setEnabled(records_.endlessUnlocked);
    }

    void startRound()
    {
        auto updated = records_;
        int& checkpoint = endlessMode_ ? updated.nextEndlessRound : updated.nextStandardRound;
        if (endlessMode_ && round_ == 1)
        {
            if (updated.totalCoins < endlessEntryFee_)
            {
                QMessageBox::information(this, QStringLiteral("金币不足"),
                    QStringLiteral("入场需要 %1 金币。通关标准模式可以获得金币。").arg(endlessEntryFee_));
                return;
            }
            updated.totalCoins -= endlessEntryFee_;
        }
        // 消耗轮间进度，避免退出正在进行的对局后重打这一轮。
        if (checkpoint || (endlessMode_ && round_ == 1) || recordsNeedSaving_)
        {
            checkpoint = 0;
            if (!SaveManager::save(updated))
            {
                QMessageBox::warning(this, QStringLiteral("存档失败"), QStringLiteral("无法保存进度，本轮尚未开始。"));
                return;
            }
            records_ = updated;
            recordsNeedSaving_ = false;
            updateMenuPrize();
            updateEndlessButton();
        }

        const int health = endlessMode_ ? (round_ == 1 ? 3 : 4) : qMin(4, round_ + 1);
        audio_.reset();
        auto* gameTable = new GameWindow(health, endlessMode_ || round_ >= 2, audio_,
            [this](bool playerWon) {
                finishRound(playerWon);
            });
        auto* surrender = new QPushButton(QStringLiteral("直接投降"), gameTable);
        auto* controls = new QWidget(gameTable);
        auto* row = new QHBoxLayout(controls);
        row->setContentsMargins(0, 0, 0, 0);
        auto* rules = new QPushButton(QStringLiteral("玩法说明"));
        auto* title = new QLabel(QStringLiteral("%1   /   第 %2 轮")
            .arg(endlessMode_ ? QStringLiteral("无尽模式") : QStringLiteral("标准模式")).arg(round_));
        title->setObjectName(QStringLiteral("round"));
        surrender->setObjectName(QStringLiteral("surrender"));
        row->addWidget(title);
        row->addStretch();
        row->addWidget(rules);
        row->addWidget(surrender);
        gameTable->setControls(controls);
        connect(rules, &QPushButton::clicked, gameTable, [this, gameTable] {
            gameTable->showRules(rulesContent_);
        });
        connect(surrender, &QPushButton::clicked, gameTable, [this, gameTable] {
            gameTable->surrender();  // 复用失败结算，保留已完成轮次和已发奖金。
            resultText_->setText(QStringLiteral("第 %1 轮已投降，本轮奖励 0 金币。\n").arg(round_)
                + (endlessMode_ ? resultText_->text()
                                : QStringLiteral("标准模式结束，通过了 %1 轮。").arg(round_ - 1))
                + QStringLiteral("\n金币余额：%1").arg(records_.totalCoins));
        });

        addWidget(gameTable);
        setCurrentWidget(gameTable);
    }

    void finishRound(bool playerWon)
    {
        auto* finishedTable = static_cast<GameWindow*>(currentWidget());  // 记住刚打完的游戏桌
        const bool hasNextRound = playerWon && (endlessMode_ || round_ < 3);
        if (hasNextRound)
        {
            (endlessMode_ ? records_.nextEndlessRound : records_.nextStandardRound) = round_ + 1;
        }
        bool recordsChanged = hasNextRound;

        if (endlessMode_)
        {
            // 赢了就计入当前轮，输掉的这一轮不计入。
            const int completedRounds = playerWon ? round_ : round_ - 1;
            if (completedRounds > records_.bestEndlessRounds)
            {
                records_.bestEndlessRounds = completedRounds;
                recordsChanged = true;
            }

            // 本轮获胜才计入奖金，轮次越高奖励越多。
            const qint64 roundPrize = playerWon ? endlessPrizePerRound_ * round_ : 0;
            endlessPrize_ += roundPrize;
            if (playerWon)
            {
                records_.totalCoins += roundPrize;
                recordsChanged = true;  // 即使没有刷新最高纪录，也要保存金币。
            }
            updateMenuPrize();

            const auto summary = playerWon
                ? QStringLiteral("赢得第 %1 轮。\n本轮奖金：%2 游戏币。")
                    .arg(round_).arg(roundPrize)
                : QStringLiteral("无尽模式结束，通过了 %1 轮。").arg(completedRounds);
            resultText_->setText(summary
                + QStringLiteral("\n本局累计奖金：%1 游戏币。").arg(endlessPrize_)
                + QStringLiteral("\n最佳纪录：%1 轮。").arg(records_.bestEndlessRounds));
        }
        else if (!playerWon)
        {
            resultText_->setText(
                QStringLiteral("第 %1 轮失败，标准模式结束。").arg(round_));
        }
        else if (hasNextRound)
        {
            resultText_->setText(QStringLiteral("赢得第 %1 轮。").arg(round_));
        }
        else
        {
            resultText_->setText(QStringLiteral("连赢三轮，标准模式通关！\n通关奖励：%1 游戏币。").arg(standardClearReward_));
            records_.totalCoins += standardClearReward_;
            recordsChanged = true;
            records_.endlessUnlocked = true;
            updateMenuPrize();
        }
        updateEndlessButton();

        if (recordsChanged)
        {
            recordsNeedSaving_ = true;
        }
        if (recordsNeedSaving_)
        {
            recordsNeedSaving_ = !SaveManager::save(records_);  // 失败时留待下次结算重试
            if (recordsNeedSaving_)
            {
                resultText_->setText(resultText_->text()
                    + QStringLiteral("\n纪录保存失败。"));
            }
        }

        nextRound_->setVisible(hasNextRound);  // 有下一轮才显示按钮
        finishedTable->afterPlayback([this, finishedTable, playerWon] {
            setCurrentWidget(resultPage_);
            audio_.result(playerWon);
            removeWidget(finishedTable);
            finishedTable->deleteLater();
        });
    }

    GameAudio audio_;
    GameRecords records_ = SaveManager::load();
    QString rulesContent_;
    bool recordsNeedSaving_ = false;
    QWidget* menu_;
    QWidget* resultPage_;
    QLabel* resultText_;
    QPushButton* nextRound_;
    QPushButton* standardButton_;
    int round_ = 1;
    QPushButton* endlessButton_ = nullptr;
    bool endlessMode_ = false;
    QLabel* menuPrizeLabel_;
    qint64 endlessPrize_ = 0;  // 当前无尽挑战的累计奖金。
    static constexpr qint64 standardClearReward_ = 400;
    static constexpr qint64 endlessEntryFee_ = 200;
    static constexpr qint64 endlessPrizePerRound_ = 50;
};

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("CardDuel"));
    MainWindow window;
    window.show();
    return app.exec();
}
