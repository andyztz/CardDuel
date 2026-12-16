#include "Game.h"
#include "Item.h"

// 修改：用本轮配置初始化双方生命。
Game::Game(deque<Shell> shells, int playerHealth, int dealerHealth,
           bool giveItems)
    : player_(playerHealth), dealer_(dealerHealth)
{
    shotgun_.load(shells);
    if (giveItems)
    {
        playerItems_.stock.fill(1);
        dealerItems_.stock.fill(1);
    }
}

void Game::giveStarterItems()
{
    // 标准首轮只给玩家四件道具，保留原来的两发配置。
    for (auto type : {ItemType::Saw, ItemType::Magnifier, ItemType::Handcuffs, ItemType::Cigarette})
    {
        playerItems_.stock[static_cast<size_t>(type)] = 1;
    }
}

int Game::itemCount(Turn side, ItemType type) const
{
    const auto& items = side == Turn::Player ? playerItems_ : dealerItems_;
    const auto index = static_cast<size_t>(type);
    return index < items.stock.size() ? items.stock[index] : 0;
}

//这个里面具体到每个道具使用之后返回的结果是,调用的item.h这个里面每个道具的use这个函数实现的
ItemResult Game::useItem(ItemType type)
{
    if (isOver() || itemCount(turn_, type) == 0)
    {
        return {};
    }

    const bool playerTurn = turn_ == Turn::Player;
    auto& user = playerTurn ? player_ : dealer_;
    auto& items = playerTurn ? playerItems_ : dealerItems_;
    auto& opponentItems = playerTurn ? dealerItems_ : playerItems_;
    const auto index = static_cast<size_t>(type);

    ItemResult result = itemCatalog()[index]->use(
        {shotgun_, user, items.doubleDamage, opponentItems.skipTurn});   //具体到每个道具使用之后返回的结果是,调用的item.h这个里面每个道具的use这个函数实现的

    if (result.used)
    {
        --items.stock[index];
    }
    return result;
}

int Game::remainingShells(Shell type) const
{
    return shotgun_.count(type);
}

//依据当前这一轮目标进行判断(当前的这个turn我们也能访问到,他是game的这个成员)->最终这次开枪的结果(得到的是每次开枪的结果,是每轮游戏这个函数里面依据我们的射击对象,判断当前射击的结果)
//之前基础上加入了锯子和手铐的使用(双倍伤害 和 不改变turn_),锯子和手铐的效果会等到 shoot() 里结算。锯子(下一回合伤害翻倍)用在接下来的一发上，即使这一发是空包弹，效果也会消耗。手铐在下一次本该交给对方行动时生效
ShotResult Game::shoot(Target target)
{
    if (isOver() || shotgun_.empty())
    {
        return ShotResult::NotExecuted;
    }

    Participant& shooter = (turn_ == Turn::Player) ? player_ : dealer_;
    Participant& opponent = (turn_ == Turn::Player) ? dealer_ : player_;
    Participant& recipient = (target == Target::Self) ? shooter : opponent;

    auto& shooterItems = turn_ == Turn::Player ? playerItems_ : dealerItems_;
    auto& opponentItems = turn_ == Turn::Player ? dealerItems_ : playerItems_;
    const int damage = shooterItems.doubleDamage ? 2 : 1;
    shooterItems.doubleDamage = false;
    Shell shell = shotgun_.takeNext();

    if (shell == Shell::Live)
    {
        recipient.takeDamage(damage);
    }

    bool keepsTurn = (target == Target::Self && shell == Shell::Blank);
    if (!isOver() && !keepsTurn)
    {
        if (opponentItems.skipTurn)
        {
            opponentItems.skipTurn = false;  //如果是手铐的话,下一个else会被跳过,也就是turn的交换没有进行,相当于是下一个回合还是使用这个手铐的人继续进行
        }
        else
        {
            turn_ = (turn_ == Turn::Player) ? Turn::Dealer : Turn::Player;
        }
    }

    return (shell == Shell::Live) ? ShotResult::Live : ShotResult::Blank;
}

Turn Game::currentTurn() const
{
    return turn_;
}

int Game::playerHealth() const
{
    return player_.health();
}

int Game::dealerHealth() const
{
    return dealer_.health();
}

bool Game::isOver() const
{
    return playerHealth() == 0 || dealerHealth() == 0;
}

bool Game::needsReload() const
{
    return !isOver() && shotgun_.empty();
}

void Game::reload(deque<Shell> shells)
{
    if (needsReload())
    {
        shotgun_.load(shells);
    }
}
