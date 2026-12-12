#include "SaveManager.h"
#include "RoundRules.h"
#include "TableWidget.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QStackedWidget>
#include <functional>
#include <utility>


class GameWindow : public QWidget
{
public:
    GameWindow(int health, bool giveItems, std::function<void(bool)> onFinished)
    : giveItems_(giveItems),
      game_(makeShells(randomEngine_, giveItems_), health, health, giveItems_),
      onFinished_(std::move(onFinished))
    {
        setWindowTitle(QStringLiteral("恶魔轮盘赌"));
        resize(640, 440);
        auto* layout = new QVBoxLayout(this);
        table_ = new TableWidget(health);
        layout->addWidget(table_);

        auto* actions = new QHBoxLayout;
        auto* self = new QPushButton(QStringLiteral("选择自己"));
        auto* opponent = new QPushButton(QStringLiteral("选择荷官"));
        actions->addWidget(self);
        actions->addWidget(opponent);
        layout->addLayout(actions);
        actionButtons_ = {self, opponent};
        connect(self, &QPushButton::clicked, this, [this] { shoot(Target::Self); });
        connect(opponent, &QPushButton::clicked, this, [this] { shoot(Target::Opponent); });

        auto* items = new QHBoxLayout;
        for (size_t index = 0; index < itemTypeCount; ++index)
        {
            auto* button = new QPushButton;
            itemButtons_[index] = button;
            items->addWidget(button);
            button->setVisible(giveItems_);
            connect(button, &QPushButton::clicked, this, [this, index] {
                if (!useItem(static_cast<ItemType>(index)).used)
                {
                    log_->appendPlainText(QStringLiteral("当前无法使用该道具。"));
                }
                refresh();
            });
        }
        layout->addLayout(items);
        log_ = new QPlainTextEdit;
        log_->setReadOnly(true);
        layout->addWidget(log_);
        refresh();
    }

private:
    void refresh()
    {
        const bool playerTurn = game_.currentTurn() == Turn::Player;
        const bool active = !game_.isOver();
        // 把本轮公开状态交给牌桌。
        table_->setState({
            game_.playerHealth(),
            game_.dealerHealth(),
            game_.remainingShells(Shell::Live),
            game_.remainingShells(Shell::Blank),
            playerTurn,
            active
        });

        for (auto* button : actionButtons_)
        {
            button->setEnabled(active && playerTurn);
        }
        for (size_t index = 0; index < itemTypeCount; ++index)
        {
            const int count = game_.itemCount(Turn::Player, static_cast<ItemType>(index));
            itemButtons_[index]->setText(QStringLiteral("%1 × %2")
                .arg(QString::fromUtf8(itemCatalog()[index]->name())).arg(count));
            itemButtons_[index]->setEnabled(active && playerTurn && count > 0);
        }
    }

    ItemResult useItem(ItemType type)
    {
        const bool playerTurn = game_.currentTurn() == Turn::Player;
        ItemResult result = game_.useItem(type);
        if (result.used)
        {
            log_->appendPlainText(QStringLiteral("%1使用了%2。").arg(
                playerTurn ? QStringLiteral("玩家") : QStringLiteral("荷官"),
                QString::fromUtf8(itemCatalog()[static_cast<size_t>(type)]->name())));
            if (result.shell && (type == ItemType::Beer || playerTurn))
            {
                log_->appendPlainText(QStringLiteral("%1%2。").arg(
                    type == ItemType::Beer ? QStringLiteral("退掉的是") : QStringLiteral("下一发是"),
                    *result.shell == Shell::Live ? QStringLiteral("实弹") : QStringLiteral("空包弹")));
            }
            if (playerTurn)
            {
                reloadIfNeeded();
            }
        }
        return result;
    }

    void reloadIfNeeded()
    {
        if (game_.needsReload())
        {
            game_.reload(makeShells(randomEngine_, giveItems_));
            log_->appendPlainText(QStringLiteral("已重新装填。"));
        }
    }

    void shoot(Target target)
    {
        const bool playerTurn = game_.currentTurn() == Turn::Player;
        const auto result = game_.shoot(target);
        if (result == ShotResult::NotExecuted)
        {
            return;
        }
        const auto actor = playerTurn ? QStringLiteral("玩家") : QStringLiteral("荷官");
        const auto opponent = playerTurn ? QStringLiteral("荷官") : QStringLiteral("玩家");
        log_->appendPlainText(QStringLiteral("%1选择了%2，结果是%3。").arg(
            actor, target == Target::Self ? QStringLiteral("自己") : opponent,
            result == ShotResult::Live ? QStringLiteral("实弹") : QStringLiteral("空包弹")));
        reloadIfNeeded();
        refresh();

        if (game_.isOver())
        {
            const bool playerWon = game_.dealerHealth() == 0;
            log_->appendPlainText(playerWon
                ? QStringLiteral("玩家赢得本轮。")
                : QStringLiteral("荷官赢得本轮。"));

            onFinished_(playerWon);
        }
        else if (game_.currentTurn() == Turn::Dealer)
        {
            scheduleDealer();
        }
    }

    void scheduleDealer()
    {
        log_->appendPlainText(QStringLiteral("【荷官回合】荷官准备行动……"));
        QTimer::singleShot(3000, this, [this] {
            auto target = playDealerTurn(game_, giveItems_, randomEngine_,
                [this](ItemType type) { return useItem(type); });
            if (target)
            {
                shoot(*target);
            }
            else
            {
                reloadIfNeeded();
                refresh();
                scheduleDealer();
            }
        });
    }

    mt19937 randomEngine_{random_device{}()};
    bool giveItems_;
    Game game_;
    std::function<void(bool)> onFinished_;
    TableWidget* table_;
    QPlainTextEdit* log_;
    array<QPushButton*, 2> actionButtons_;
    array<QPushButton*, itemTypeCount> itemButtons_{};
};

//主菜单栏,点击相关的按钮切换到子页面(上面的GameWindow对象)
//SaveManager 负责读写文件，而 MainWindow 决定什么时候读、什么时候存，以及读到的数据显示在哪里
class MainWindow : public QStackedWidget
{
public:
    MainWindow()
    {
        setWindowTitle(QStringLiteral("恶魔轮盘赌"));
        resize(640, 440);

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
            "标准模式免费，通关奖励 %1 金币。新开无尽挑战需支付 %1 金币，续玩免费。\n"
            "赢完一轮可返回菜单，之后从下一轮继续。对局中返回菜单视为投降。\n"
            "第 1 轮双方各有 2 点生命，第 2 轮各 3 点，第 3 轮起各 4 点。\n"
            "\n道具（第 2 轮起发放，使用道具不消耗行动权）\n"
            "放大镜：查看下一发类型，保留这发弹药。\n"
            "锯子：下一次射击的实弹伤害翻倍，打出空包弹也会消耗该效果。\n"
            "啤酒：退掉下一发。\n"
            "香烟：恢复 1 点生命，最多恢复到本轮初始生命。\n"
            "手铐：跳过对方下一次本该获得的行动机会。\n"
            "逆转器：把下一发实弹变为空包弹，或把空包弹变为实弹。").arg(endlessEntryFee_).arg(endlessPrizePerRound_));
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
            setCurrentWidget(menu_);
        });
        connect(quit, &QPushButton::clicked, this, [this] {
            close();
        });

        setCurrentWidget(menu_);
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

        const int health = round_ >= 3 ? 4 : round_ + 1;
        auto* gameTable = new GameWindow(health, round_ >= 2,
            [this](bool playerWon) {
                finishRound(playerWon);
            });
        auto* surrender = new QPushButton(QStringLiteral("投降并返回主菜单"), gameTable);
        gameTable->layout()->addWidget(surrender);
        connect(surrender, &QPushButton::clicked, gameTable, [this, gameTable] {
            setCurrentWidget(menu_);
            removeWidget(gameTable);
            gameTable->deleteLater();  // 销毁牌桌时，绑定到它的荷官计时器回调也会取消。
        });

        addWidget(gameTable);
        setCurrentWidget(gameTable);
    }

    void finishRound(bool playerWon)
    {
        auto* finishedTable = currentWidget();  // 记住刚打完的游戏桌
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
            resultText_->setText(QStringLiteral("连赢三轮，标准模式通关！\n通关奖励：%1 游戏币。").arg(endlessEntryFee_));
            records_.totalCoins += endlessEntryFee_;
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
        setCurrentWidget(resultPage_);  // 切到结算页，显示结算文字
        removeWidget(finishedTable);  // 移出旧游戏桌
        finishedTable->deleteLater();  // 等当前调用结束后再销毁
    }

    GameRecords records_ = SaveManager::load();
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
