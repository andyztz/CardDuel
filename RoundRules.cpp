#include "RoundRules.h"
#include <algorithm>

// 修改：每次生成等量的空包弹和实弹，并用同一个随机数引擎打乱顺序。
deque<Shell> makeShells(mt19937& randomEngine, bool giveItems)
{
    deque<Shell> shells{Shell::Blank, Shell::Live};
    if (giveItems)
    {
        shells.push_back(Shell::Blank);
        shells.push_back(Shell::Live);
    }
    shuffle(shells.begin(), shells.end(), randomEngine);
    return shells;
}

// 荷官优先使用放大镜提供的信息，否则只看公开的剩余数量。
Target chooseDealerTarget(const Game& game, optional<Shell> knownNext,
                          mt19937& randomEngine)
{
    if (knownNext)
    {
        return *knownNext == Shell::Blank ? Target::Self : Target::Opponent;
    }

    const int blanks = game.remainingShells(Shell::Blank);
    const int lives = game.remainingShells(Shell::Live);
    const double liveProbability = static_cast<double>(lives) / (lives + blanks);
    if (liveProbability >= 0.65)
    {
        return Target::Opponent;
    }
    if (liveProbability <= 0.35)
    {
        return Target::Self;
    }
    return bernoulli_distribution(0.5)(randomEngine)
        ? Target::Self : Target::Opponent;
}

optional<Target> playDealerTurn(Game& game, bool giveItems, mt19937& randomEngine,
                                const function<ItemResult(ItemType)>& useItem)
{
    optional<Shell> knownNext;
    if (giveItems)
    {
        auto chance = [&randomEngine](double probability)
        {
            return bernoulli_distribution(probability)(randomEngine);
        };

        if (chance(0.6))
        {
            useItem(ItemType::Cigarette);
        }
        // 只剩实弹时直接进攻，留住第二发供手铐连击。
        const int live = game.remainingShells(Shell::Live);
        if (live > 0 && game.remainingShells(Shell::Blank) == 0)
        {
            const bool usedSaw = game.playerHealth() > 1 && useItem(ItemType::Saw).used;
            if (live >= 2 && game.playerHealth() > (usedSaw ? 2 : 1))
            {
                useItem(ItemType::Handcuffs);
            }
            return Target::Opponent;
        }
        if (game.playerHealth() <= 2 && chance(0.5))
        {
            useItem(ItemType::Handcuffs);
        }
        if (chance(0.3))
        {
            useItem(ItemType::Beer);
            if (game.needsReload())
            {
                return nullopt;
            }
        }

        const int total = game.remainingShells(Shell::Live)
            + game.remainingShells(Shell::Blank);
        if (total >= 3 && chance(0.4))
        {
            knownNext = useItem(ItemType::Magnifier).shell;
        }
        if (knownNext == Shell::Blank && game.playerHealth() == 1 &&
            useItem(ItemType::Inverter).used)
        {
            knownNext = Shell::Live;
        }

        if (knownNext == Shell::Live ||
            (!knownNext && game.remainingShells(Shell::Live) >= 0.65 * total))
        {
            if (chance(0.8))
            {
                useItem(ItemType::Saw);
            }
        }
    }

    return chooseDealerTarget(game, knownNext, randomEngine);
}
