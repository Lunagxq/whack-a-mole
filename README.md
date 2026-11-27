# 四个 C 语言小游戏 · Win32 GDI 手写

一个用 **C 语言** 写的桌面小游戏合集：贪吃蛇、打砖块、2048、打地鼠。

四个游戏全部**不依赖任何游戏引擎、不加载任何外部图片和素材**——天空、草地、地鼠、锤子、砖块、星星、方块、数字，全是用 GDI 的圆、圆角矩形、椭圆、线段一行一行画出来的。所以整个仓库只有 4 个 `.c` 文件加一个 `.h`，编译出来每个都是几十 KB 的 exe，双击就能玩。

| 贪吃蛇 | 打砖块 |
| :---: | :---: |
| ![贪吃蛇](screenshots/snake.png) | ![打砖块](screenshots/breakout.png) |

| 2048 | 打地鼠 |
| :---: | :---: |
| ![2048](screenshots/game2048.png) | ![打地鼠](screenshots/whack-a-mole.png) |

## 游戏与操作

| 游戏 | 玩法一句话 | 操作 | 源码位置 |
| --- | --- | --- | --- |
| 贪吃蛇 | 吃苹果变长，撞墙或撞到自己就结束 | 方向键 / WASD 转向，空格开局 | `games/snake/snake.c` |
| 打砖块 | 用挡板接球，把 6 行砖块全打掉过关 | 鼠标移动挡板，左键 / 空格发球 | `games/breakout/breakout.c` |
| 2048 | 相同数字撞在一起翻倍，合到 2048 | 方向键 / WASD 移动，空格重开 | `games/game2048/game2048.c` |
| 打地鼠 | 砸冒头的地鼠，30 秒一局，连击加分 | 鼠标左键砸，空格开局 | `games/whack-a-mole/`（main.c + mole.c + game.h） |

每个游戏里按 `Esc` 都是退出。最高分会自动存在 exe 旁边的 txt 里，关掉再开还在。

## 编译环境

- Windows（全部用 Win32 API，只能在 Windows 上编译运行）
- 任意一个 C 编译器：MinGW-w64 的 `gcc`、`tcc`（Tiny C Compiler）、或者 Visual Studio 的 `MSVC`

## 编译与运行命令

每个游戏都在自己的目录里单独编译，编译完在同一个目录直接运行。下面三种编译器任选一种。

> 三个链接参数的作用：`-lgdi32 -luser32 -lkernel32` 是画图和窗口要用的系统库；`-mwindows`（TCC 写 `-Wl,-subsystem=windows`、MSVC 写 `/SUBSYSTEM:WINDOWS`）告诉链接器这是窗口程序，运行时不会弹一个黑色命令行窗口。

### 1. 贪吃蛇

```bash
cd games/snake
gcc snake.c -o snake.exe -lgdi32 -luser32 -lkernel32 -mwindows
./snake.exe
```

TCC：`tcc snake.c -o snake.exe -lgdi32 -luser32 -lkernel32 -Wl,-subsystem=windows`
MSVC：`cl snake.c /Fe:snake.exe /link user32.lib gdi32.lib /SUBSYSTEM:WINDOWS`

### 2. 打砖块

```bash
cd games/breakout
gcc breakout.c -o breakout.exe -lgdi32 -luser32 -lkernel32 -mwindows
./breakout.exe
```

TCC：`tcc breakout.c -o breakout.exe -lgdi32 -luser32 -lkernel32 -Wl,-subsystem=windows`
MSVC：`cl breakout.c /Fe:breakout.exe /link user32.lib gdi32.lib /SUBSYSTEM:WINDOWS`

### 3. 2048

```bash
cd games/game2048
gcc game2048.c -o game2048.exe -lgdi32 -luser32 -lkernel32 -mwindows
./game2048.exe
```

TCC：`tcc game2048.c -o game2048.exe -lgdi32 -luser32 -lkernel32 -Wl,-subsystem=windows`
MSVC：`cl game2048.c /Fe:game2048.exe /link user32.lib gdi32.lib /SUBSYSTEM:WINDOWS`

### 4. 打地鼠

```bash
cd games/whack-a-mole
gcc main.c mole.c -o whack-a-mole.exe -lgdi32 -luser32 -lkernel32 -mwindows
./whack-a-mole.exe
```

TCC：`tcc main.c mole.c -o whack-a-mole.exe -lgdi32 -luser32 -lkernel32 -Wl,-subsystem:windows`
MSVC：`cl main.c mole.c /Fe:whack-a-mole.exe /link user32.lib gdi32.lib /SUBSYSTEM:WINDOWS`

### 一键全部编译（装了 gcc 的话）

在仓库根目录双击 `build.bat`，或者命令行执行 `build.bat`，四个游戏会依次编译到各自的目录里。

## 仓库结构

```
.
├── README.md                 本文件（游戏索引 + 编译命令）
├── build.bat                 一键编译四个游戏
├── screenshots/              四个游戏的运行截图
└── games/
    ├── snake/
    │   └── snake.c           贪吃蛇（单文件）
    ├── breakout/
    │   └── breakout.c        打砖块（单文件）
    ├── game2048/
    │   └── game2048.c        2048（单文件）
    └── whack-a-mole/
        ├── main.c            窗口创建与主循环
        ├── mole.c            画面绘制与游戏规则
        ├── game.h            结构体与可调参数
        └── README.md         这个游戏单独的说明
```

## 各游戏的实现要点

**共同部分**：四个游戏都是同样的骨架——开一个固定大小的窗口、跑一个 `PeekMessage` 消息循环、每帧按 `GetTickCount` 算出的时间差更新一次逻辑，再用**双缓冲**绘制（先画进内存位图，画完一次性贴到窗口，所以不闪）。画面先按 2 倍尺寸画，再用 `HALFTONE` 缩回窗口大小，等于做了一次超采样抗锯齿，圆角和斜线不会有明显锯齿。

- **贪吃蛇**：蛇身是一个坐标数组，每走一步把身体往前挪一格。吃到苹果时长度 +1、移动间隔从 150ms 逐步减到 70ms，所以越吃越难。蛇身按位置做颜色渐变，蛇头带一对会跟着方向转的眼睛。
- **打砖块**：球每一帧分 4 个子步移动，避免速度快的时候穿过砖块。撞砖块用"球心到矩形的最近点距离 < 半径"判断，再按穿透方向决定反弹哪一轴。挡板反弹角度由击中位置决定，越靠边角度越斜，所以能打出弧线。
- **2048**：把 4×4 的移动统一成"抽出一条线 → 合并相同数字 → 补零 → 写回去"，四个方向只是取线的顺序不同，所以核心逻辑只有 20 行。新方块出现时有一下轻微的内缩动画。
- **打地鼠**：地鼠用状态机（隐藏 → 冒出 → 停留 → 缩回 → 被打晕）加计时器驱动，露出比例 0~100 控制"钻出来"的过渡。打中判定只在挥锤动画落到最低点那一帧做一次，避免一次点击重复计分。

## 关于开发方式

这个仓库是**在 AI 辅助下完成**的：我提出需求和美术方向（比如"地鼠要圆头、锤子要有抬起再砸下的动作、砸空要在地上留一团土"），AI 负责把需求落成 C 代码、编译、跑起来截图给我看，反复几轮改到满意。

我参与并读懂的部分：需求拆解、`game.h` 里的参数化设计（改宏就能改洞的数量、单局秒数、窗口大小）、双缓冲和超采样为什么能解决闪烁与锯齿。

## 许可

课程作业项目，随便看随便改。
