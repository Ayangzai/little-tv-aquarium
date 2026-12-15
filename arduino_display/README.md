# 赛博鱼缸 · Arduino IDE 展示版（无 MPU6050）

只播放鱼缸画面的单文件 Arduino 草图：**不调用 MPU6050 / Wire**，没有倾斜视差、晃动惊扰、敲击喂食，仅保留鱼群游动、水母、气泡、水草、珊瑚、水底渐变与标题。

![展示版预览](preview/demo_display.gif)

## 依赖库（Arduino IDE → 库管理器安装）

- **Adafruit GFX Library**
- **Adafruit ST7789 Library**（会自动带上 Adafruit BusIO）

除此之外只用到 Arduino 框架自带的 `SPI` 与标准库 `math` / `string` / `stdlib`。

## 硬件接线（与原版相同，不接传感器）

| 外设 | GPIO |
|---|---|
| LCD SCK / MOSI / DC / RST | 18 / 23 / 2 / 4 |
| LCD CS | 接 GND（代码里 `PIN_LCD_CS = -1`） |
| 背光 LEDA | 5 |
| MPU6050 | 不接、不使用 |

屏幕需为 **ST7789V、240×240、SPI**。

## 烧录

1. Arduino IDE 打开 `aquarium_display.ino`（整个 `arduino_display` 文件夹作为 sketch 目录）。
2. 开发板选 **ESP32 Dev Module**，选择对应串口。
3. 点击上传。串口监视器（115200）应看到：

```
[OK] Cyber Aquarium (display only) ready
[INFO] freeHeap=...
[STAT] fps=40 dirtyRects=... freeHeap=...
```

## 与根目录 PlatformIO 完整版的区别

| 项目 | 完整版（仓库根目录） | 本展示版（`arduino_display/`） |
|---|---|---|
| 构建方式 | PlatformIO（`platformio.ini`） | Arduino IDE 单 `.ino` |
| 屏幕驱动 | 自研 `src/hal/lcd_st7789.*` | `Adafruit_ST7789` 库 |
| 传感器 | MPU6050：倾斜 / 晃动 / 敲击喂食 | 完全不使用 |
| 画面内容 | 鱼群 + 水母 + 气泡 + 水草 + 珊瑚 + 喂食 | 鱼群 + 水母 + 气泡 + 水草 + 珊瑚（同款画面） |
| 刷新 | 帧缓冲 + 脏矩形，40 FPS | 相同（`startWrite/setAddrWindow/writePixels`） |

## 内存优化（严格按硬件 320KB SRAM / 4MB Flash）

原理图核对：**ESP32-PICO-D4**（240MHz / 320KB SRAM / 4MB Flash）+ **LCD-240x240**（ST7789，12P SPI）。引脚：SCK=IO18、MOSI=IO23、DC=IO2、RES=IO4、BL=IO5、CS=GND。

| 项目 | 优化措施 | 收益 |
|---|---|---|
| Q14 正弦表 | 运行时 256 次 `sin()` + RAM 数组 → Flash 常量表 `SIN_Q14[256]` | 省 **512 B RAM**，省启动计算 |
| 5×7 点阵字模 | `const char*` 字符串指针表 → 每行 1 字节位图 `FONT_BITS[52][7]` | 省约 **3 KB Flash**，少一层指针访问 |
| 抗锯齿覆盖缓冲 | `24×24=576B` → `12×16=192B`（1.8 倍字号最大 11×14 像素） | 省 **384 B RAM** |
| 帧缓冲 | 240×240 RGB565 = **115200 B** 仍走堆分配，不占静态 DRAM | 避开 ESP32 静态 DRAM 上限 |
| 运行时校验 | 启动检查 `freeHeap ≥ 115200 + 16384`，串口打印内存预算 | 内存不足时明确报错不跑飞 |

**实测占用（xtensa-esp32 GCC 8.4.0 / Arduino 框架 3.20017，2026-12-15）：**

| 指标 | 占用 | 硬件上限 | 占比 |
|---|---|---|---|
| 静态 RAM（编译期） | **23,092 B** | 327,680 B（320KB） | **7.0%** |
| 堆：帧缓冲 | **115,200 B** | 320KB SRAM 的一部分 | 35.2% |
| Flash（程序） | **285,977 B** | 4,194,304 B（4MB） | **6.8%**（按默认 1.31MB APP 分区算 21.8%） |

> 优化前后逐帧对比：160 帧画面**逐字节完全一致**（仅内存占用变化，观感零改动）。

## 验证

- 用 ESP32 同版本工具链（xtensa-esp32 GCC 8.4.0）编译通过：Flash ≈ 286 KB，静态 RAM ≈ 23 KB（115 KB 帧缓冲堆分配）。
- PC 桩环境跑 160 帧导出预览动图，画面与优化前完全一致（见 `preview/demo_display.gif`、`preview/contact_sheet.png`）。
- 烧录后串口应输出：
  ```
  [MEM] SRAM=327680 Flash=4194304 freeHeap=...
  [MEM] fb=115200 usedHeap=... freeHeap=...
  [OK] Cyber Aquarium (display only) ready
  ```
