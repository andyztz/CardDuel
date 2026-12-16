#pragma once

#include "Item.h"
#include "Participant.h"
#include "Shotgun.h"
#include<iostream>


enum  class Turn
{
    Player,
    Dealer
};

enum class Target
{
    Self,
    Opponent
};

enum class ShotResult
{
    Live,
    Blank,
    NotExecuted
};

class Game
{
public:
    // 修改：每轮可以指定双方初始生命，默认各为 2。
    explicit Game(deque<Shell> shells, int playerHealth = 2, int dealerHealth = 2,
                  bool giveItems = false);

    ShotResult shoot(Target target);
    Turn currentTurn() const;
    int playerHealth() const;
    int dealerHealth() const;
    bool isOver() const;
    bool needsReload() const;
    void reload(deque<Shell> shells);
    int itemCount(Turn side, ItemType type) const;
    void giveStarterItems();
    ItemResult useItem(ItemType type);
    int remainingShells(Shell type) const;

private:
    Participant player_;
    Participant dealer_;
    Shotgun shotgun_;
    Turn turn_ = Turn::Player;
    struct Items
    {
        array<int, itemTypeCount> stock{};
        bool doubleDamage = false;
        bool skipTurn = false;
    };
    Items playerItems_;
    Items dealerItems_;
    //道具的库存和状态  给玩家和荷官各保存一份库存，以及两个等待结算的效果
    /*
    时刻	            锯子库存	doubleDamage
    手里有一把，还没用	    1	        false
    用掉锯子，还没开枪	    0	        true
    开完这一枪	           0	       false
    这两个是下一轮才生效,道具现在消耗，效果等对应的时机再结算
    现在这一轮消耗掉这个库存,在下一轮才发挥作用,相当于是用`doubleDamage`来记录一下保存一下使用状态,手铐也是
    */
};
