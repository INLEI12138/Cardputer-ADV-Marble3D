# Marble3D for Cardputer ADV

**English** | [中文](#中文)

A tilt-controlled 3D marble maze for the **M5Stack Cardputer ADV**. Tilt the device to roll a glass marble through a randomly generated maze and drop it into the hole. Every level has a new maze and a new background color.

![Six marbles on six levels](images/marbles-grid.png)

> Screenshots are rendered on a PC from the firmware's own drawing code at the real 240×135 resolution. The HUD text was added afterwards.

## Features

- **Tilt to play.** Uses the Cardputer ADV's built-in BMI270 IMU (accelerometer + gyroscope). The original Cardputer has no IMU and is not supported.
- **3D look on a microcontroller.** The maze is a software-rendered 3D board with lit wall faces, wall shadows, corner occlusion and a sunken hole. The marble is shaded per pixel and visibly rolls.
- **Parallax shadow.** The board stays still while its shadow on the ground shifts as you tilt, which makes the board appear to float.
- **Random mazes.** Each maze is generated with a depth-first backtracker. The hole is placed in the cell farthest from the start.
- **Levels.** The level counter goes up each time the marble drops in, and each level gets its own background color.
- **7 marbles.** Red Glass, Chrome, Gold, Cat's Eye (see-through), Pearl, Glow (lights up the floor) and Wood.
- **Saved progress.** Level, chosen marble, best times and IMU calibration are stored on the device.
- Sound effects for wall hits and the goal.

## Install

### With Launcher (from SD card)

1. Copy `firmware/Marble3D-Adv.bin` to the SD card.
2. On the Cardputer ADV, open **Launcher → SD**, pick `Marble3D-Adv.bin` and install it.

### With M5Burner or esptool

Flash `firmware/Marble3D-Adv-full.bin` at offset `0x0`:

```bash
esptool.py --chip esp32s3 write_flash 0x0 Marble3D-Adv-full.bin
```

## First launch: IMU calibration

The ADV's IMU axes are not mapped to the screen by the M5 libraries, so the game asks you to calibrate once:

1. Keep the screen landscape and hold the device **upright**, facing you (keyboard down). Press **Enter**.
2. Turn it **90° clockwise** so the right side faces down. Press **Enter**.

The result is saved. To redo it, open the settings with **S** and press **C**.

## Controls

| Key | Action |
|---|---|
| Tilt | Roll the marble |
| `;` `,` `.` `/` (hold) | Tilt with the arrow keys instead |
| **S** or **`** | Open / close the marble settings (game pauses) |
| `;` / `.` | Move up / down in the settings |
| `1`–`7` | Jump to a marble in the settings |
| **Enter** | Choose the marble |
| **C** (in settings) | Recalibrate the IMU |
| **R** (in settings) | Restart from level 1 |
| **N** | New maze (same level) |
| **B** | Toggle big maze (14×8 instead of 11×6) |
| **F** (hold) | Show frame rate |

## Build from source

The project uses [PlatformIO](https://platformio.org/).

```bash
pio run
```

The app binary is written to `.pio/build/cardputer/firmware.bin`.

### How the rendering stays fast

- The whole 3D board (floor, walls, lighting, shadows, hole) is rasterized with a small software triangle renderer and a depth buffer **once per maze**, then cached.
- Each frame only copies the cached board, fills the background row by row, shifts the board's shadow for parallax, and draws the marble and its shadow.
- The marble is shaded per pixel on a sphere. A rotation matrix accumulated while it rolls maps the surface pattern, so it really rolls.

## License

[MIT](LICENSE) © 2026 INLEI

---

## 中文

一个用 **M5Stack Cardputer ADV** 的陀螺仪来玩的 3D 弹珠迷宫。倾斜机器，让玻璃弹珠滚过随机生成的迷宫，最后掉进洞里。每过一关会换一张新迷宫和一种新的背景色。

> 截图是在电脑上用固件本身的绘图代码、按真实的 240×135 分辨率渲染出来的，左上角的关卡文字是后期加上去的。

### 功能

- **倾斜操控**：使用 Cardputer ADV 内置的 BMI270 六轴传感器（加速度计 + 陀螺仪）。老款 Cardputer 没有这个传感器，不支持。
- **单片机上的 3D 效果**：迷宫由软件 3D 渲染，墙体侧面有光照，地上有墙影，角落有暗部，终点是一个凹下去的洞。弹珠逐像素着色，能看出它在滚动。
- **影子视差**：棋盘本身不动，倾斜时地面上的影子跟着移动，看起来像是棋盘悬在空中。
- **随机迷宫**：用深度优先回溯算法生成，终点放在离起点最远的格子。
- **关卡**：弹珠每进一次洞，关卡数加 1，背景换一种颜色。
- **7 种弹珠**：红玻璃、镜面钢珠、黄金、蓝猫眼（透明）、珍珠、夜光（会照亮地板）、木珠。
- **自动存档**：关卡数、选中的弹珠、最好成绩和陀螺仪校准结果都保存在机器里。
- 撞墙和进洞都有音效。

### 安装

**用 Launcher（从 SD 卡安装）**

1. 把 `firmware/Marble3D-Adv.bin` 复制到 SD 卡。
2. 在 Cardputer ADV 上打开 **Launcher → SD**，选中 `Marble3D-Adv.bin` 安装。

**用 M5Burner 或 esptool**

把 `firmware/Marble3D-Adv-full.bin` 烧录到地址 `0x0`：

```bash
esptool.py --chip esp32s3 write_flash 0x0 Marble3D-Adv-full.bin
```

### 第一次开机：陀螺仪校准

M5 的官方库没有把 ADV 陀螺仪的坐标轴对应到屏幕方向，所以第一次开机需要校准一次：

1. 屏幕保持横着，把机器**立起来**正对自己（键盘在下面），按 **回车**。
2. 把机器**顺时针转 90°**，右边朝下，按 **回车**。

校准结果会自动保存。想重新校准的话，按 **S** 打开设置，再按 **C**。

### 按键

| 按键 | 作用 |
|---|---|
| 倾斜机器 | 让弹珠滚动 |
| 按住 `;` `,` `.` `/` | 用方向键代替倾斜 |
| **S** 或 **`** | 打开 / 关闭弹珠设置（游戏会暂停） |
| `;` / `.` | 在设置里上下选择 |
| `1`–`7` | 在设置里直接选某个弹珠 |
| **回车** | 确定选择 |
| **C**（设置里） | 重新校准陀螺仪 |
| **R**（设置里） | 从第 1 关重新开始 |
| **N** | 换一张新迷宫（关卡数不变） |
| **B** | 切换大迷宫（14×8，默认 11×6） |
| 按住 **F** | 显示帧率 |

### 从源码编译

项目使用 [PlatformIO](https://platformio.org/)：

```bash
pio run
```

编译出的程序在 `.pio/build/cardputer/firmware.bin`。

### 为什么能跑得流畅

- 整个 3D 棋盘（地板、墙、光照、阴影、洞）用一个小型软件三角形光栅化器加深度缓冲来画，**每张迷宫只渲染一次**，然后缓存起来。
- 每一帧只需要：拷贝缓存的棋盘，逐行填充背景，平移棋盘的影子做视差，再画弹珠和它的影子。
- 弹珠在球面上逐像素着色，并用一个随滚动累积的旋转矩阵来贴表面花纹，所以看起来是真的在滚。

### 许可证

[MIT](LICENSE) © 2026 INLEI
