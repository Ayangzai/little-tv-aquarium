#pragma once

#include <stdint.h>

#include "config.h"
#include "engine/framebuffer.h"
#include "engine/gesture.h"

/* 模式 A：赛博鱼缸。字符字模构成，近黑底 + 大主体 + 清晰读数，适配分光棱镜。
 * 生物姿态：亚像素抗锯齿渲染 + 逐字符行波摆尾 + 俯仰 + 冲刺滑行 + 压缩式转身。
 * 光影：体积光柱、水面焦散、海床光斑、深度衰减、生物荧光。 */
class Aquarium
{
public:
    void init(Framebuffer &fb);
    void update(uint32_t nowMs, float tiltX, GestureEvent gesture);
    void render(Framebuffer &fb);

private:
    struct Fish {
        float x, y;
        float tx, ty;
        float vx, vy;
        float speed;
        float dir;             /* 朝向 -1(左)..+1(右)，平滑过渡实现压缩式转身 */
        uint8_t phase;
        uint8_t wagPhase;      /* 摆尾相位，推进速度越快摆得越快 */
        uint8_t wagAmp;        /* 摆尾幅度平滑值（Q8） */
        uint8_t retarget;
        uint8_t cruiseTimer;   /* 巡航剩余帧 */
        uint8_t dartTimer;     /* 冲刺剩余帧 */
        int brightness;
        int species;
        int textW;             /* 满朝向时的总宽度（含头部放大） */
        int len;
        bool flip;             /* 目标朝向（带迟滞） */
        int px, py, pw, ph;    /* 上一帧包围盒（含摆尾/俯仰/头部余量） */
        bool drawn;
    };

    struct Bubble {
        float x, y;
        float vy;              /* 当前上浮速度（浮力加速到终端速度） */
        float term;            /* 终端速度，尺寸越大越快 */
        float radius;          /* 当前半径，随上升缓慢膨胀 */
        uint8_t phase;
        int scale;             /* 1 小泡 / 2 大泡 */
        int px, py, pw, ph;
        bool drawn;
    };

    struct Ripple {
        bool active;
        int cx, cy;
        int radius;
        int life;
        int px, py, pw, ph;
        bool drawn;
    };

    struct Seaweed {
        int baseX;
        int height;
        uint8_t phase;
        int px, py, pw, ph;
        bool drawn;
    };

    struct Food {
        bool active;
        float x, y;
        float sink;            /* 下沉速度（受阻力，缓慢） */
        float radius;
        uint8_t phase;         /* 横漂相位 */
        uint16_t life;         /* 剩余寿命（帧），到期渐隐溶解 */
        int claimedBy;         /* 正在追食的鱼索引，-1 无主 */
        int px, py, pw, ph;
        bool drawn;
    };

    struct EatSpark {
        bool active;
        float x, y;
        uint8_t life;          /* 吃食亮点闪散剩余帧 */
        int px, py, pw, ph;
        bool drawn;
    };

    Fish m_fish[AQUARIUM_FISH_MAX];
    Bubble m_bubbles[AQUARIUM_BUBBLE_MAX];
    Ripple m_ripples[AQUARIUM_RIPPLE_MAX];
    Seaweed m_weeds[AQUARIUM_WEED_MAX];
    Food m_food[AQUARIUM_FOOD_MAX];
    EatSpark m_sparks[AQUARIUM_FOOD_MAX];

    uint8_t m_lightPhase;      /* 光柱摇曳/水面焦散共用时钟 */

    float m_tiltX;
    uint16_t m_boostFrames;

    void paintBackground(uint16_t *fb, int x, int y, int w, int h);
    void spawnFood();          /* 敲击喂食：水面撒粮 + 涟漪 */
};
