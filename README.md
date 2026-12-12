# 恶魔轮盘赌（CardDuel）

一个使用 C++17 和 Qt 6 Widgets 编写的双人回合制游戏，包含图形界面版和终端版。

## 游戏内容

- 标准模式：连续赢下三轮即可解锁无尽模式。
- 无尽模式：每轮生命和奖励随轮数变化，失败后结束挑战。
- 六种道具、荷官概率决策、回合日志与延时行动。
- 图形版保存无尽模式解锁状态和最高通过轮数。

## 构建

需要 C++17 编译器、CMake 和 Qt 6 Widgets。

```powershell
cmake -S . -B build -DCMAKE_PREFIX_PATH="C:/Qt/6.x.x/mingw_64"
cmake --build build --config Release
```

如果只需要终端版：

```powershell
cmake -S . -B build-cli -DBUILD_QT_GAME=OFF
cmake --build build-cli --config Release
```

Windows MSYS2 UCRT64 用户可运行 `build-windows.ps1`；添加 `-Package` 会收集运行依赖并生成 ZIP。运行说明见 `Windows-PLAY.txt`。

## 目录

- `Game.*`、`Shotgun.*`、`Participant.*`、`Item.h`：游戏状态和规则。
- `RoundRules.*`：弹药装填及荷官决策。
- `QtMain.cpp`、`TableWidget.*`、`SaveManager.*`：图形界面、绘制和存档。
- `main.cpp`：终端版入口。
