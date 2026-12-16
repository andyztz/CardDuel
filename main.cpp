#include <algorithm> // 修改：提供 shuffle，打乱弹药顺序。
#include <chrono>
#include <iostream>
#include <random> // 修改：提供随机种子和随机数引擎。
#include <thread>
using namespace std;

#include <string>
#include "Game.h"
#include "RoundRules.h"
#include "Item.h"

// 修改：单轮流程向标准模式返回胜负或退出。
enum class RoundResult
{
    PlayerWon,
    DealerWon,
    Quit
};



/*
useAndAnnounce() 是 main.cpp 里的终端辅助函数。 一轮游戏由 playRound() 管理。当玩家或荷官要用道具时，playRound() 调用它，完成「请 Game 结算 → 在终端播报 → 把结果交回 playRound()」这三步。
playRound()                 决定谁要用哪件道具
  └─ useAndAnnounce()       调用 Game，再根据结果打印提示  使用道具并且播报的部分(在单纯的useitem()的举出上实现了播报,增加与用户的交互播报)
       └─ Game::useItem()   检查库存、执行效果、成功后扣库存

       这个道具的具体使用在game里面的useitem中已经写好了,这个useitem其实具体到每个道具使用之后返回的结果是,调用的item.h这个里面每个道具的use这个函数实现的
*/
ItemResult useAndAnnounce(Game& game, ItemType type, const char* actorName)
{
    const char* name = itemCatalog()[static_cast<size_t>(type)]->name();
    ItemResult result = game.useItem(type);
    if (result.used)
    {
        cout << actorName << "使用了" << name << "。\n";
        if (result.shell && (type == ItemType::Beer || game.currentTurn() == Turn::Player))
        {
            cout << (type == ItemType::Beer ? "退出的是" : "下一发是")
                 << (*result.shell == Shell::Live ? "实弹" : "空包弹") << "。\n";
        }
    }
    return result;
}

/*
playRound() 负责当前这一轮的终端播报和交互。它显示生命值、行动方和道具，读取玩家选择，调用 Game，再把返回的结果播报出来。
Game 负责管理游戏状态和结算操作。 比如射击时，它处理弹药、扣血和行动权，并返回射击结果。使用放大镜时，它检查能否使用，成功后扣掉一个放大镜，再返回看到的弹药类型
*/
//每轮游戏函数(这个过程中会出现射击,调用的是game里面的射击函数,返回射击结果),,返回的是每轮游戏的结果
RoundResult playRound(mt19937& randomEngine, int playerHealth, int dealerHealth,
                      bool giveItems = false)
{
    Game game(makeShells(randomEngine, giveItems), playerHealth, dealerHealth, giveItems);
    if (!giveItems) game.giveStarterItems();

    while (!game.isOver())
    {
        if (game.needsReload())
        {
            game.reload(makeShells(randomEngine, giveItems));
            cout << "已重新装填。\n";
        }
        Turn actor = game.currentTurn();
        bool isPlayerTurn = (actor == Turn::Player);
        const char* actorName = isPlayerTurn ? "玩家" : "荷官";
        const char* opponentName = isPlayerTurn ? "荷官" : "玩家";

        cout << "\n玩家生命: " << game.playerHealth()
             << " | 荷官生命: " << game.dealerHealth()
             << " | 当前行动方: " << actorName << '\n';

        cout << "剩余实弹: " << game.remainingShells(Shell::Live)
             << " | 剩余空包弹: " << game.remainingShells(Shell::Blank) << '\n';

        Target target = Target::Opponent;

        if (isPlayerTurn)
        {
            //打印当前道具的使用情况
            cout << "1. 自己  2. 对方\n";
            for (size_t index = 0; index < itemTypeCount; ++index)
            {
                auto type = static_cast<ItemType>(index);
                if (!giveItems && !game.itemCount(Turn::Player, type)) continue;
                cout << index + 3 << ". " << itemCatalog()[index]->name()
                     << " × " << game.itemCount(Turn::Player, type) << '\n';
            }
            cout << "请选择: ";

            string input;

            if (!(cin >> input))
            {
                return RoundResult::Quit;
            }

            if (input.size() == 1 && input[0] >= '3' && input[0] <= '8')
            {
                auto type = static_cast<ItemType>(input[0] - '3');
                if (!useAndAnnounce(game, type, actorName).used)
                {
                    cout << "库存不足或当前无法使用该道具。\n";
                }
                continue;
            }

            // 输入为 2 时，target 已默认是 Opponent，无需修改。
            if (input == "1")
            {
                target = Target::Self;
            }
            else if (input != "2")
            {
                cout << "输入无效，请选择菜单中的编号。\n";
                continue;
            }
        }

        else
        {
            auto dealerTarget = playDealerTurn(game, giveItems, randomEngine,
                [&](ItemType type) { return useAndAnnounce(game, type, actorName); });
            if (!dealerTarget)
            {
                continue;  // 荷官退掉最后一发，先重装再行动。
            }
            target = *dealerTarget;
            cout << "\n【荷官回合】荷官选择了"
                 << (target == Target::Self ? "自己" : "玩家")
                 << "，准备行动……" << endl;
            this_thread::sleep_for(chrono::seconds(3));
        }

        ShotResult result = game.shoot(target);

        if (result == ShotResult::NotExecuted)
        {
            cout << "本次行动未执行。\n";
        }
        else
        {
            const char* targetName =
                (target == Target::Self) ? "自己" : opponentName;
            const char* shellName =
                (result == ShotResult::Live) ? "实弹" : "空包弹";

            cout << actorName << "选择了" << targetName
                 << "，结果是" << shellName << "。\n";
        }

    }

    cout << "玩家生命: " << game.playerHealth()
         << " | 荷官生命: " << game.dealerHealth() << '\n';
    bool playerWon = (game.dealerHealth() == 0);
    cout << (playerWon ? "玩家赢得本轮。\n" : "荷官赢得本轮。\n");
    return playerWon ? RoundResult::PlayerWon : RoundResult::DealerWon;
}

// 修改：玩家必须连赢三轮，失败或退出时结束标准模式。
RoundResult playStandardMode(mt19937& randomEngine)
{
    constexpr int roundCount = 3;

    for (int round = 1; round <= roundCount; ++round)
    {
        cout << "\n【标准模式 第 " << round << " / " << roundCount << " 轮】\n";
        const int health = round + 1;
        //对当前这轮的游戏进行相关的播报,最后返回这轮游戏的结果
        RoundResult result = playRound(randomEngine, health, health, round >= 2);

        //根据当前这轮的结果对我们这个模式的进程进程在必要时进行一个播报(我们这个模式是由三个每轮组成的,只要其中的一个每轮的结果是Quit,DealerWon,就需要进行播报了)
        if (result == RoundResult::Quit)
        {
            cout << "\n已退出标准模式。\n";
            return RoundResult::Quit;
        }

        if (result == RoundResult::DealerWon)
        {
            cout << "标准模式失败。\n";
            return RoundResult::DealerWon;
        }
    }

    cout << "标准模式通关。\n";
    return RoundResult::PlayerWon;
}

// 新增：连续挑战，只有获胜的轮次计入通过轮数。
//这个思路还是跟上面的这个标准模式是一样的其实,就是上面是for固定了的三轮这里直接while一直进行,遇到这个输了或者需要退出了这个while才break结束掉,然后还是调用每轮游戏函数,进行该轮的游戏过程中的播报的同时最后返回这轮游戏的结果(每轮游戏函数里面调用的才是game的shoot函数对当前的这个射击结果进行判断)
RoundResult playEndlessMode(mt19937& randomEngine)
{
    int roundsWon = 0;

    while (true)
    {
        cout << "\n【无尽模式 第 " << roundsWon + 1 << " 轮】\n";
        const int health = roundsWon == 0 ? 3 : 4;
        RoundResult result = playRound(randomEngine, health, health, true);

        if (result == RoundResult::Quit)
        {
            return RoundResult::Quit;
        }

        if (result == RoundResult::DealerWon)
        {
            cout << "无尽模式结束，通过了 " << roundsWon << " 轮。\n";
            return RoundResult::DealerWon;
        }

        ++roundsWon;
    }
}

// 修改：主菜单管理模式切换和本次运行的解锁状态。
int main()
{
    mt19937 randomEngine(random_device{}());
    bool endlessUnlocked = false;

    while (true)
    {
        cout << "\n【主菜单】\n"
             << "1. 标准模式\n"
             << "2. 无尽模式" << (endlessUnlocked ? "" : "（未解锁）") << '\n'
             << "0. 退出\n"
             << "请选择：";

        string choice;
        if (!(cin >> choice) || choice == "0")
        {
            break;
        }

        if (choice == "1")
        {
            RoundResult result = playStandardMode(randomEngine);
            if (result == RoundResult::Quit)
            {
                break;
            }

            if (result == RoundResult::PlayerWon && !endlessUnlocked)
            {
                endlessUnlocked = true;
                cout << "已解锁无尽模式。\n";
            }
        }
        else if (choice == "2")
        {
            if (!endlessUnlocked)
            {
                cout << "请先通关标准模式。\n";
                continue;
            }

            RoundResult result = playEndlessMode(randomEngine);
            if (result == RoundResult::Quit)
            {
                break;
            }
        }
        else
        {
            cout << "输入无效，请输入 0、1 或 2。\n";
        }
    }

    cout << "\n游戏已退出。\n";
    return 0;
}
