// 只用于移植验收，正式游戏不编译此文件，不加入作弊入口。
#include "../SaveManager.h"
#include "../RoundRules.h"
#include "../TableWidget.h"
#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QEventLoop>
#include <QDir>
#include <QFile>
#include <functional>
#include <utility>
#include <iostream>
#include <stdexcept>
// 在独立验收程序中访问界面状态，保持原项目类结构及源码不变。
#define private public
#define main card_duel_original_main
#include "../QtMain.cpp"
#undef main
#undef private
#include "../SaveManager.cpp"
#include "../TableWidget.cpp"

void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
    std::cout << "PASS: " << message << std::endl;
}
void waitFor(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}
QPushButton* button(QWidget* page, const QString& text) {
    for (auto* b : page->findChildren<QPushButton*>()) if (b->text() == text) return b;
    throw std::runtime_error("button missing");
}
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    // 测试使用独立应用名及 Qt 测试存档目录，不接触玩家的 CardDuel 存档。
    app.setApplicationName("CardDuelMigrationVerification");
    QStandardPaths::setTestModeEnabled(true);
    try {
        if (argc > 1 && std::string(argv[1]) == "--reload") {
            MainWindow restored;
            check(restored.records_.endlessUnlocked && restored.records_.bestEndlessRounds == 2,
                  "separate process restores unlock and best rounds");
            check(restored.endlessButton_->isEnabled() && restored.endlessPrize_ == 0,
                  "restored menu unlocked, session prize resets");
            return 0;
        }
        check(SaveManager::save({false, 0}), "initialize isolated test save");
        MainWindow w;
        w.show();
        QApplication::processEvents();
        QDir().mkpath("evidence");
        check(w.grab().save("evidence/windows-menu.png"), "render Windows menu screenshot");
        check(!w.endlessButton_->isEnabled(), "endless initially locked");
        button(w.menu_, QStringLiteral("玩法说明"))->click();
        check(w.currentWidget()->findChild<QPlainTextEdit*>()->toPlainText().contains(QStringLiteral("逆转器")),
              "Chinese rules include all item instructions");
        button(w.currentWidget(), QStringLiteral("返回主菜单"))->click();
        button(w.menu_, QStringLiteral("标准模式"))->click();
        for (int round = 1; round <= 3; ++round) {
            auto* table = static_cast<GameWindow*>(w.currentWidget());
            check(table->game_.playerHealth() == round + 1, "standard round initial health");
            check(table->giveItems_ == (round >= 2), "items begin in round two");
            // 固定最后一发以验证真实射击回调、结算和下一轮页面。
            table->game_ = Game({Shell::Live}, round + 1, 1, round >= 2);
            table->shoot(Target::Opponent);
            check(w.currentWidget() == w.resultPage_, "shot transitions to result page");
            check(!w.nextRound_->isHidden() == (round < 3), "standard next-round visibility");
            if (round < 3) w.nextRound_->click();
        }
        check(w.endlessButton_->isEnabled() && SaveManager::load().endlessUnlocked,
              "three victories unlock and persist endless mode");
        button(w.resultPage_, QStringLiteral("返回主菜单"))->click();
        w.endlessButton_->click();
        for (int round = 1; round <= 2; ++round) {
            auto* table = static_cast<GameWindow*>(w.currentWidget());
            table->game_ = Game({Shell::Live}, 2, 1, round >= 2);
            table->shoot(Target::Opponent);
            check(w.endlessPrize_ == 100 * round * (round + 1) / 2, "endless cumulative prize");
            check(SaveManager::load().bestEndlessRounds == round, "best record saved immediately");
            w.nextRound_->click();
        }
        auto* losingTable = static_cast<GameWindow*>(w.currentWidget());
        losingTable->game_ = Game({Shell::Live}, 1, 4, true);
        losingTable->shoot(Target::Self);
        check(w.endlessPrize_ == 300 && w.records_.bestEndlessRounds == 2 && w.nextRound_->isHidden(),
              "losing round adds no prize or completed round");
        QApplication::processEvents();
        check(w.grab().save("evidence/windows-result.png"), "render Windows result screenshot");
        button(w.resultPage_, QStringLiteral("返回主菜单"))->click();
        check(w.menuPrizeLabel_->text().contains("300"), "menu shows session prize");
        button(w.menu_, QStringLiteral("最佳纪录"))->click();
        bool foundRecord = false;
        for (auto* label : w.currentWidget()->findChildren<QLabel*>())
            foundRecord |= label->text().contains(QStringLiteral("2 轮"));
        check(foundRecord, "records page displays latest result");
        button(w.currentWidget(), QStringLiteral("返回主菜单"))->click();
        w.endlessButton_->click();
        check(w.endlessPrize_ == 0 && w.round_ == 1, "new endless session resets prize and round");

        bool ended = false;
        GameWindow timed(2, false, [&](bool) { ended = true; });
        timed.game_ = Game({Shell::Blank, Shell::Live}, 2, 2);
        timed.show();
        timed.shoot(Target::Opponent);
        check(!timed.actionButtons_[0]->isEnabled(), "player input disabled during dealer delay");
        waitFor(3400);
        check(!ended && timed.game_.playerHealth() == 1 && timed.game_.currentTurn() == Turn::Player,
              "real QTimer executes dealer turn and returns control");
        check(timed.actionButtons_[0]->isEnabled(), "player input restored after dealer turn");
        check(timed.grab().save("evidence/windows-table.png"), "render Windows table screenshot");

        Game items({Shell::Live, Shell::Blank}, 4, 4, true);
        check(items.useItem(ItemType::Magnifier).shell == Shell::Live, "magnifier reports next live shell");
        check(items.useItem(ItemType::Inverter).used, "inverter flips next shell");
        check(items.useItem(ItemType::Beer).shell == Shell::Blank, "beer removes flipped blank shell");
        check(items.useItem(ItemType::Saw).used && items.useItem(ItemType::Handcuffs).used, "saw and handcuffs apply");
        check(items.shoot(Target::Self) == ShotResult::Blank && items.needsReload(), "blank preserves turn and triggers reload");
        items.reload({Shell::Live, Shell::Live});
        items.shoot(Target::Self);
        check(items.playerHealth() == 3 && items.currentTurn() == Turn::Player, "blank consumes saw, handcuffs skip next handoff");
        check(items.useItem(ItemType::Cigarette).used && items.playerHealth() == 4, "cigarette heals to initial maximum");
        std::cout << "SAVE_PATH: " << SaveManager::filePath().toStdString() << std::endl;
        std::cout << "ALL WINDOWS MIGRATION CHECKS PASSED" << std::endl;
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "FAIL: " << e.what() << std::endl;
        return 1;
    }
}
