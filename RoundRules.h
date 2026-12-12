#pragma once

#include "Game.h"
#include <functional>
#include <random>

deque<Shell> makeShells(mt19937& randomEngine, bool giveItems);

// 道具回调负责结算和播报。退掉最后一发时返回空值，等待重装。
optional<Target> playDealerTurn(Game& game, bool giveItems, mt19937& randomEngine,
                                const function<ItemResult(ItemType)>& useItem);
