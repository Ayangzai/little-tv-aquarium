# 赛博鱼缸 · Arduino IDE 展示版（无 MPU6050，脏矩形优化版）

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
[MEM] SRAM=327680 Flash=4194304 freeHeap=... rectBuf=15360 spi=20000000 rot=1
[OK] Cyber Aquarium (display only, dirty-rect) ready
[STAT] fps=30 work=...us freeHeap=... minFreeHeap=...
```

## 本次修复与优化（2026-12-15）

### 1) 屏幕只亮背光不显示 → 初始化对齐可运行例程

你验证可显示的测试例程关键配置：

```cpp
SPI.begin(18, -1, 23, -1);
SPI.setFrequency(12500000);
tft.init(240, 240, SPI_MODE3);
tft.setRotation(1);
```

旧版展示代码漏了 `SPI.begin` 引脚绑定（默认 SS=GPIO5 还会和背光脚冲突）、用了默认 `SPI_MODE0`、并且把 SPI 设到 40MHz，导致屏只亮背光。现已改为：

- `pinMode(5, OUTPUT); digitalWrite(5, HIGH);` 先点亮背光；
- `SPI.begin(18, -1, 23, -1);`
- `tft.init(240, 240, SPI_MODE3);`
- `tft.setRotation(1);`
- 默认 SPI **20MHz**（`#define LCD_SPI_HZ 20000000L`），兼顾稳定与速度。走线短、想再冲帧率可升到 `26666667L` 或 `40000000L`。

### 2) 21 FPS → 脏矩形局部刷新，目标 30 FPS

旧版每帧重绘整屏两条带并刷 115,200 字节：仅 SPI 传输 @20MHz 就需要 46ms，物理上到不了 30FPS。
新版只为每帧变化的小区域单独渲染并推送：

- 每帧：6 条鱼 + 12 个气泡 → 旧位置∪新位置的小矩形；
- 每 2 帧（15Hz，相位 +2，动画速率不变）：水面焦散带 240×22、3 丛珊瑚、4 株水草；
- 各层绘制函数都按当前脏矩形裁剪，任意小块单独重绘与整屏重绘像素完全一致；
- 启动时整屏画一帧（自动按行拆块），之后只刷脏矩形。

### 3) 内存：静态缓冲从 57.6KB 缩到 15.36KB

| 指标 | 优化前（条带版） | 本版 | 硬件上限 | 占比 |
|---|---|---|---|---|
| 静态 RAM | 80,124 B | **38,796 B** | 327,680 B（320KB） | **11.8%** |
| 动态堆分配 | 0 B | **0 B** | — | 0% |
| 临时图形缓冲 | `s_band[240×120]` 57,600 B | `s_buf[7680]` **15,360 B** | — | 超面积矩形自动按行拆块 |
| Flash（程序） | 284,929 B | **290,485 B** | 4,194,304 B（4MB） | 6.9%（1.31MB APP 分区 22.2%） |

其他保留的省内存措施：Q14 正弦表 / 5×7 字模放 Flash 常量区；抗锯齿覆盖缓冲 192B；全程零 `malloc`、零 `String`。

## 验证结果

- **编译**：xtensa-esp32 GCC 8.4.0（Arduino ESP32 同版本框架）编译链接通过，RAM 38,796 B / Flash 290,485 B。
- **画面正确性**：PC 端桩 `Adafruit_ST7789` 模拟 `setAddrWindow/writePixels`，连续运行 **600 帧**，每帧都与“同状态整屏重绘”逐像素比对：**0 帧差异**（无残影、无漏画、无接缝，含瞬移回底场景）。
- **传输量**：平均 **19,747 像素/帧**（整屏 57,600，下降 66%），最大 26,845 像素/帧；@20MHz SPI 传输平均 **15.8ms**、最大 **21.5ms**（旧版整屏为 46.08ms），留出约 11~17ms 给渲染，30FPS 节拍有富余。
- **预览动图**：`preview/demo_display.gif` 为 160 帧 / 33ms（30 FPS）/ 约 5.3 秒循环。

## 与根目录 PlatformIO 完整版的区别

| 项目 | 完整版（仓库根目录） | 本展示版（`arduino_display/`） |
|---|---|---|
| 构建方式 | PlatformIO（`platformio.ini`） | Arduino IDE 单 `.ino` |
| 屏幕驱动 | 自研 `src/hal/lcd_st7789.*` | `Adafruit_ST7789` 库（MODE3 初始化） |
| 传感器 | MPU6050：倾斜 / 晃动 / 敲击喂食 | 完全不使用 |
| 画面内容 | 鱼群 + 水母 + 气泡 + 水草 + 珊瑚 + 喂食 | 鱼群 + 水母 + 气泡 + 水草 + 珊瑚（同款画面） |
| 内存方案 | 整帧 240×240 帧缓冲（堆分配，113KB） | **静态脏矩形缓冲 15.36KB，零堆分配** |
| 刷新方式 | 帧缓冲 + 脏矩形 | 脏矩形局部重绘 + 局部刷屏，30 FPS |
