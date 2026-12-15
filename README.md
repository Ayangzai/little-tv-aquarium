# 赛博鱼缸 · Cyber Aquarium

![运行效果](docs/demo.gif)

一块 **ESP32-PICO-D4**（240MHz / 320KB SRAM / 4MB Flash / 无 PSRAM）+ 240×240 ST7789 屏 + MPU6050 的桌面鱼缸。字符鱼会摆尾、结群、冲刺和掉头；倾斜屏幕改变视差，晃动惊动鱼群，敲击投喂。画面为近黑深蓝底、高对比字符，适配分光棱镜小电视。

## 功能

- **鱼群动画**：速度驱动转向、分离/聚合结群、逐字符摆尾、俯仰浮动、深度亮度、带迟滞的镜像掉头
- **生物**：5 只字符鱼（含黄色款、青色款）和一只缓慢上浮的紫色水母 `~~{o}`
- **环境**：气泡上浮、涟漪、摆动水草、光柱与焦散、海床光斑
- **交互**：倾角视差 / 晃动惊扰 / 敲击投喂（鱼会抢食）
- **渲染**：RGB565 双缓冲脏矩形刷新，40 FPS 节拍，背光呼吸

## 硬件接线

| 外设 | GPIO |
|---|---|
| LCD SCK / MOSI / DC / RES | 18 / 23 / 2 / 4 |
| LCD CS | 接 GND（软件不控制） |
| 背光 LEDA | 5 |
| MPU6050 SDA / SCL | 32 / 33 |
| MPU6050 AD0 | 接 3V3（地址 0x69） |

屏幕需为 **ST7789V、240×240、SPI**。

## 编译与烧录

1. 安装 [PlatformIO](https://platformio.org/)（VS Code 插件或 CLI）。
2. 用 PlatformIO 打开本目录（含 `platformio.ini`）。
3. 连接 ESP32 开发板，点击 **Upload**（或命令行 `pio run -t upload`）。
4. 打开串口监视器（115200），应看到 `[OK] Cyber Aquarium ready` 和每 2 秒的 FPS 统计。

## 交互

| 动作 | 效果 |
|---|---|
| 倾斜屏幕 | 鱼群分层视差 + 左下角深度读数变化 |
| 晃动 | 涟漪放大、气泡激增、鱼群短暂加速 |
| 敲击机身 | 水面撒粮，鱼群游向饲料；2 秒冷却防误触 |

## 目录

```
.
├── platformio.ini          # PlatformIO 工程配置
├── DEPENDENCIES.md         # 依赖库清单（无第三方库，详见内文）
├── src/
│   ├── main.cpp            # 主循环（25ms 节拍、手势、喂食）
│   ├── config.h            # 引脚 / 帧率 / 对象池常量
│   ├── hal/                # ST7789、背光、MPU6050 驱动
│   ├── engine/             # 帧缓冲+脏矩形、点阵字体、字模、动画数学、手势、敲击检测
│   └── modes/mode_aquarium.*  # 鱼缸全部画面与行为逻辑
├── test/host/main.cpp      # PC 端逻辑自测（不依赖硬件）
└── docs/demo.gif           # 4.5 秒循环效果预览
```

## 依赖

本工程**零第三方库**：ST7789 与 MPU6050 驱动均为自研，唯一外部依赖是 Arduino 框架自带的 `SPI` / `Wire`（随框架自动提供）。完整依赖表见 [DEPENDENCIES.md](DEPENDENCIES.md)。烧录只需装 PlatformIO，无需手动装任何库。

## 编译与验证

**已实测通过（2026-12-14）：**

| 指标 | 占用 | 上限 | 结论 |
|---|---|---|---|
| 静态 RAM | 25.3 KB | 320 KB | ✅ 余量 92% |
| Flash | 326 KB | 4 MB | ✅ 余量 91% |
| 帧缓冲 | 113 KB（堆分配） | — | 运行时堆分配，不占静态段 |

> ESP32-PICO-D4 的静态数据区 `dram0_0_seg` 只有 **121.7 KB**，而整帧缓冲（240×240×RGB565）本身就要 113 KB。若把帧缓冲放静态 `.bss`，会与 Arduino 运行时（约 180 KB）叠加导致 **DRAM 溢出约 15.6 KB**。本工程将帧缓冲改为**运行时堆分配**，静态段只留少量元数据，彻底解决内存超限。

**编译命令：**
```
pio run
```

产物在 `.pio/build/little_tv_aquarium/firmware.bin`（约 320 KB），烧录：
```
pio run -t upload
```

## Arduino IDE 展示版（无 MPU6050）

`arduino_display/` 目录下提供了一份**单文件 Arduino 草图**，只依赖 `Adafruit GFX`、`Adafruit ST7789` 和 `SPI`，完全不使用 MPU6050：只循环播放鱼缸画面（鱼群 / 水母 / 气泡 / 水草 / 珊瑚 / 水底渐变），没有倾斜、晃动与敲击喂食。

![展示版预览](arduino_display/preview/demo_display.gif)

用 Arduino IDE 打开 `arduino_display/aquarium_display.ino`，开发板选 **ESP32 Dev Module**，库管理器装好 Adafruit GFX + Adafruit ST7789 后直接上传即可。详见 [arduino_display/README.md](arduino_display/README.md)。

## PC 端自测（可选）

无需硬件，验证动画逻辑与敲击判定。用任意 C++17 编译器，例如在仓库根目录：

```bash
zig c++ -std=c++17 -O2 -Isrc -o aquarium_test.exe \
  test/host/main.cpp \
  src/engine/anim_math.cpp src/engine/framebuffer.cpp src/engine/font.cpp \
  src/engine/gesture.cpp src/engine/glyph.cpp src/engine/tap.cpp \
  src/modes/mode_aquarium.cpp
aquarium_test.exe
```

预期输出 `host test OK: 180 frames, taps=2`；生成 `frames.bin` 和 4 张 `frame_*.ppm`。

## 常见问题

- **屏幕无显示**：确认 CS 接地、接线与上表一致；若屏幕非 ST7789V，改 `src/hal/lcd_st7789.cpp` 的初始化表。
- **画面镜像/旋转**：改 `lcdInit()` 中 0x36（MADCTL）参数。
- **倾斜/晃动无反应**：确认 MPU6050 地址 0x69（AD0 接 3V3）；串口若出现 `[WARN] MPU6050 init failed` 则为接线或地址问题。
- **敲击不灵敏**：`src/config.h` 中 `TAP_SPIKE_THRESHOLD` / `TAP_MAX_JERK` 需按实际机身材质标定。
