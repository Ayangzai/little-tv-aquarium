# 依赖库清单

本工程**无第三方库**，依赖极简。所有外设驱动（ST7789、MPU6050）均为自研，不需要从 Library Registry 安装任何 lib。

## 一、构建链依赖（`platformio.ini` 声明，自动下载）

| 依赖 | 版本/值 | 类型 | 作用 |
|---|---|---|---|
| PlatformIO Core | 6.x | 构建工具 | 编译 / 烧录 / 串口监控 |
| `platform` | `espressif32@6.9.0` | 平台包 | 拉取 xtensa-esp32 工具链 + ESP-IDF SDK |
| `board` | `esp32dev` | 板型 | ESP32 4MB Flash 默认分区（与 ESP32-PICO-D4 参数一致） |
| `framework` | `arduino` | 框架 | Arduino-ESP32 核心（3.20017.x） |

> 依赖版本已在 `platformio.ini` 锁定，`pio run` 首次会按需自动下载到 `~/.platformio/`。

## 二、代码直接 `#include` 的头文件

| 头文件 | 来源 | 用途 |
|---|---|---|
| `Arduino.h` | Arduino-ESP32 核心 | `Serial`、`millis`/`delay`、`pinMode`/`digitalWrite`、`ledc`（背光 PWM） |
| `SPI.h` | Arduino 自带库（2.0.0） | LCD ST7789 通信（VSPI） |
| `Wire.h` | Arduino 自带库（2.0.0） | MPU6050 I²C 通信 |
| `stdint.h` / `stdlib.h` / `string.h` / `math.h` / `cmath` / `cstdio` | 编译器标准库 | 基础类型、数学、内存、打印 |

> ⚠️ **没有** Adafruit_GFX / Adafruit_ST7789 / MPU6050 等常见第三方库——LCD 和 IMU 驱动均为 `src/hal/` 下的自研代码。

## 三、自研模块（工程内，非外部依赖）

| 模块 | 文件 | 说明 |
|---|---|---|
| 帧缓冲 + 脏矩形 | `src/engine/framebuffer.*` | RGB565 单缓冲，堆分配 |
| 点阵字体 | `src/engine/font.*` | 5×7 字符 + 亚像素抗锯齿 |
| 字模 | `src/engine/glyph.*` | 气泡/涟漪 12×12 位图 |
| 动画数学 | `src/engine/anim_math.*` | Q14 正弦查表、LCG 随机 |
| 手势 / 敲击 | `src/engine/gesture.*` / `tap.*` | MPU6050 姿态 + 喂食检测 |
| ST7789 驱动 | `src/hal/lcd_st7789.*` | 自研 SPI 初始化 + 刷屏 |
| 背光 | `src/hal/backlight.*` | LEDC PWM 呼吸 |
| MPU6050 驱动 | `src/hal/mpu6050.*` | 自研 I²C 读取 |
| 鱼缸逻辑 | `src/modes/mode_aquarium.*` | 全部画面与行为 |

## 四、PC 端自测依赖（可选，非烧录必需）

| 工具 | 用途 |
|---|---|
| 任意 C++17 编译器（如 Zig clang / g++ / MSVC） | 编译 `test/host/main.cpp` 跑 180 帧逻辑自测 |
| Python + Pillow | （可选）把帧数据合成 GIF 预览 |

## 五、硬件外设（原理图）

| 外设 | 型号 | 备注 |
|---|---|---|
| 主控 | ESP32-PICO-D4 | 240MHz / 320KB SRAM / 4MB Flash / 无 PSRAM |
| 屏 | ST7789V 240×240 SPI | CS 硬接 GND |
| IMU | MPU6050 | AD0 接 3V3 → 地址 0x69 |
| 串口 | CH340C | 自动下载电路（DTR/RTS→EN/GPIO0） |

## 小结

- **烧录只需装 PlatformIO**（IDE 扩展或 Core 二选一），打开工程点 Upload 即可，无需手动安装任何库。
- 全部第三方依赖由 `platformio.ini` 自动拉取；业务代码 0 三方库，便于移植和审查。
