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

## 验证

- 使用 ESP32 Arduino 框架同版本工具链（xtensa-esp32 GCC 8.4.0）编译通过：Flash ≈ 292 KB，静态 RAM ≈ 24 KB（115 KB 帧缓冲堆分配）。
- PC 桩环境跑 160 帧导出预览动图，画面正常（见 `preview/demo_display.gif`、`preview/contact_sheet.png`）。
