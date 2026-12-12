#pragma once

#include "Participant.h"
#include "Shotgun.h"
#include <array>
#include <cstddef>

enum class ItemType { Magnifier, Saw, Beer, Cigarette, Handcuffs, Inverter, Count };
inline constexpr auto itemTypeCount = static_cast<size_t>(ItemType::Count);

struct ItemResult
{
    bool used = false;
    optional<Shell> shell = nullopt;   //只有调用了这个放大镜的use,才会shell变成相应的下一发弹药的具体内容
};

struct ItemContext
{
    Shotgun& shotgun;
    Participant& user;
    bool& doubleDamage;
    bool& skipOpponent;
};
//保存每个道具的状态,每次直接在每个道具的use里面传入这个类的对象context,对应的道具类直接使用这个context里面的对应状态量
//这里每个成员都有 &，表示它是 Game(他的private里面) 里已有状态的别名。比如玩家用手铐时，skipOpponent 绑定到荷官的 dealerItems_.skipTurn。道具执行 context.skipOpponent = true;，就直接设置了荷官的跳过标记。等到本该轮到荷官时，Game::shoot() 会处理这个标记。

class Item
{
public:
    virtual ~Item() = default;
    virtual const char* name() const = 0;
    virtual ItemResult use(ItemContext context) const = 0;
};

class Magnifier final : public Item
{
public:
    const char* name() const override { return "放大镜"; }
    ItemResult use(ItemContext context) const override
    {
        auto shell = context.shotgun.peekNext();
        return {shell.has_value(), shell};
    }
};

class Saw final : public Item
{
public:
    const char* name() const override { return "锯子"; }
    ItemResult use(ItemContext context) const override
    {
        if (context.doubleDamage)
        {
            return {};
        }
        context.doubleDamage = true;
        return {true};
    }
};

class Beer final : public Item
{
public:
    const char* name() const override { return "啤酒"; }
    ItemResult use(ItemContext context) const override
    {
        if (context.shotgun.empty())
        {
            return {};
        }
        return {true, context.shotgun.takeNext()};
    }
};

class Cigarette final : public Item
{
public:
    const char* name() const override { return "香烟"; }
    ItemResult use(ItemContext context) const override
    {
        return {context.user.restoreOneHealth()};
    }
};

class Handcuffs final : public Item
{
public:
    const char* name() const override { return "手铐"; }
    ItemResult use(ItemContext context) const override
    {
        if (context.skipOpponent)
        {
            return {};
        }
        context.skipOpponent = true;
        return {true};
    }
};

class Inverter final : public Item
{
public:
    const char* name() const override { return "逆转器"; }
    ItemResult use(ItemContext context) const override
    {
        return {context.shotgun.invertNext()};
    }
};

inline const array<const Item*, itemTypeCount>& itemCatalog()
{
    static const Magnifier magnifier;
    static const Saw saw;
    static const Beer beer;
    static const Cigarette cigarette;
    static const Handcuffs handcuffs;
    static const Inverter inverter;
    static const array<const Item*, itemTypeCount> items{
        &magnifier, &saw, &beer, &cigarette, &handcuffs, &inverter
    };
    return items;
}
