# CardDuel

一款用 C++ 面向对象方法实现的桌面小游戏，灵感来自独立游戏《Buckshot Roulette》（恶魔轮盘）。玩家与 AI 荷官轮流使用一把装有实弹与空包弹的霰弹枪博弈，可以选择朝对方或朝自己开枪，并使用道具改变局势。

## 玩法

- 共 3 轮对局，生命值逐轮增加，先把对方生命打到 0 的一方赢下该轮。
- 每轮开始时霰弹枪随机装填实弹与空包弹，双方都能看到两种子弹的数量，但不知道顺序。
- 朝自己开枪打出空包弹时可以继续行动；打出实弹则扣生命并交换回合。
- 6 种道具：放大镜（查看当前子弹）、锯子（下一发伤害翻倍）、啤酒（退出当前子弹）、香烟（恢复生命）、手铐（跳过对方回合）、逆转器（反转当前子弹）。
- Qt 版支持战绩存档，记录保存在程序目录下的 `records.json`。

## 项目结构

核心逻辑与界面分离，命令行版与 Qt 图形版共用同一套规则代码：

- `card_duel_core` 静态库：`Game`（对局状态与结算）、`Participant`（参与者）、`Shotgun`（装弹与射击）、`RoundRules`（轮次规则）、`Item` 及 6 个道具派生类（多态实现道具效果）。
- 命令行版：`main.cpp`，不需要 Qt 即可编译运行。
- Qt 图形版：`QtMain.cpp`（主窗口与交互）、`TableWidget`（牌桌绘制）、`SaveManager`（战绩存档）。

## 编译运行

需要 CMake 3.16+ 和支持 C++17 的编译器；图形版另需 Qt 6 Widgets。

```bash
cmake -S . -B build
cmake --build build
./build/card_duel_qt   # Qt 图形版
./build/card_duel_cli  # 命令行版
```

没有 Qt 环境时可以只编译命令行版：

```bash
cmake -S . -B build -DBUILD_QT_GAME=OFF
cmake --build build
./build/card_duel_cli
```

## 开发进度

- v1：核心逻辑、命令行版与 Qt 图形版首版。
- 后续计划：像素贴图前端与帧动画、开枪反馈效果、最终打包与演示。
