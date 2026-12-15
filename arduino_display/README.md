# 赛博鱼缸 · Arduino IDE 展示版（无 MPU6050）

只播放鱼缸画面的单文件 Arduino 草图：**不调用 MPU6050 / Wire**，没有倾斜视差、晃动惊扰、敲击喂食，仅保留鱼群游动、水母、气泡、水草、珊瑚、水底渐变与标题。

![展示版预览](preview/demo_display.gif)

## 依赖库（Arduino IDE → 库管理器安装）

- **Adafruit GFX Library**
- **Adafruit ST7789 Library**（会自动带上 Adafruit BusIO）

除此之外只用到 Arduino 框架自带的 `SPI` 与标准库 `math` / `string` / `stdlib`。

## 硬件接线（原理图核对：ESP32-PICO-D4，不接传感器）

| 外设 | GPIO |
|---|---|
| LCD SCK / MOSI / DC / RST | IO18 / IO23 / IO2 / IO4 |
| LCD CS | 接 GND（代码里 `PIN_LCD_CS = -1`） |
| 背光 LEDA | IO5 |
| MPU6050 | 不接、不使用 |

屏幕需为 **ST7789V、240×240、SPI**（12P）。主控 **ESP32-PICO-D4：240MHz / 320KB SRAM / 4MB Flash**。

## 烧录

1. Arduino IDE 打开 `aquarium_display.ino`（整个 `arduino_display` 文件夹作为 sketch 目录）。
2. 开发板选 **ESP32 Dev Module**，选择对应串口。
3. 点击上传。串口监视器（115200）应看到类似：

```
[MEM] SRAM=327680 Flash=4194304 freeHeap=... band=57600
[OK] Cyber Aquarium (display only) ready
[STAT] fps=30 freeHeap=... minFreeHeap=...
```

## 与根目录 PlatformIO 完整版的区别

| 项目 | 完整版（仓库根目录） | 本展示版（`arduino_display/`） |
|---|---|---|
| 构建方式 | PlatformIO（`platformio.ini`） | Arduino IDE 单 `.ino` |
| 屏幕驱动 | 自研 `src/hal/lcd_st7789.*` | `Adafruit_ST7789` 库 |
| 传感器 | MPU6050：倾斜 / 晃动 / 敲击喂食 | 完全不使用 |
| 画面内容 | 鱼群 + 水母 + 气泡 + 水草 + 珊瑚 + 喂食 | 鱼群 + 水母 + 气泡 + 水草 + 珊瑚（同款画面） |
| 内存方案 | 整帧 240×240 帧缓冲（堆分配，113KB） | **静态 240×120 条带缓冲（57.6KB），零堆分配** |
| 刷新 | 帧缓冲 + 脏矩形，40 FPS | 每帧上下两条带整屏重绘 + 刷屏，30 FPS 目标 |

## 内存方案（严格按 320KB SRAM / 4MB Flash）

### 为什么不用整屏帧缓冲

实机烧录首版 `malloc(115200)` 失败：

```
[MEM] SRAM=327680 Flash=4194304 freeHeap=349228
[ERR] framebuffer malloc failed
```

原因是 `freeHeap` 是多个不连续内存块的总和，ESP32 启动后堆里**没有 115KB 的连续块**；而把 240×240×2=115200B 改成静态 `.bss` 后，链接器直接报
`dram0_0_seg overflowed by 13720 bytes`（静态 DRAM 放不下）。

### 最终方案：静态条带缓冲

- 只用一块静态缓冲 `s_band[240 × 120]` = **57,600 B**（4 字节对齐，DRAM `.bss`）。
- 每帧把画面分上（y=0..119）/ 下（y=120..239）两条带：逐带渲染背景+珊瑚+鱼群+水母+气泡+水草，再 `startWrite → setAddrWindow(0, y0, 240, 120) → writePixels(57600B) → endWrite` 一次刷到屏幕。
- **全程零 `malloc`**，内存占用固定可预期，不再依赖堆碎片情况。

### 其他内存优化

| 项目 | 优化措施 | 收益 |
|---|---|---|
| Q14 正弦表 | 运行时 256 次 `sin()` + RAM 数组 → Flash 常量表 `SIN_Q14[256]` | 省 512 B RAM，省启动计算 |
| 5×7 点阵字模 | `const char*` 字符串指针表 → 每行 1 字节位图 `FONT_BITS[52][7]` | 省约 3 KB Flash，少一层指针访问 |
| 抗锯齿覆盖缓冲 | `24×24=576B` → `12×16=192B`（1.8 倍字号最大 11×14 像素） | 省 384 B RAM |
| 鱼/气泡/水草结构 | 去掉上一帧包围盒与脏矩形状态机（整带重绘不再需要） | 省 RAM + Flash |

### 实测占用（xtensa-esp32 GCC 8.4.0 / Arduino 框架 3.20017，2026-12-15）

| 指标 | 占用 | 硬件上限 | 占比 |
|---|---|---|---|
| 静态 RAM（含 57,600B 条带缓冲） | **80,124 B** | 327,680 B（320KB） | **24.5%** |
| 动态堆分配 | **0 B** | — | 0% |
| 静态 DRAM 段余量（`dram0_0_seg`） | 约 **44 KB** | — | 可正常链接 |
| Flash（程序） | **284,929 B** | 4,194,304 B（4MB） | **6.8%**（按默认 1.31MB APP 分区算 21.7%） |

## 验证

- 交叉编译通过并成功链接（若把条带缓冲换回整屏 115KB 静态缓冲会溢出 13,720 B，证明当前方案正好落在硬件限制内）。
- PC 端用桩 `Adafruit_ST7789` 模拟 `setAddrWindow/writePixels`，把两条带输出拼回整屏并抓 160 帧：标题、鱼群、水母、气泡、水草、珊瑚、海床渐变正常，条带交界（y=120）无接缝、无残影。
- 预览动图 `preview/demo_display.gif` 为 160 帧 / 33ms（30 FPS）/ 约 5.3 秒循环。
