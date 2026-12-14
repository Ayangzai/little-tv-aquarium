#include "mode_aquarium.h"

#include <math.h>
#include <string.h>

#include "engine/anim_math.h"
#include "engine/font.h"
#include "engine/glyph.h"

static const uint16_t COLOR_LABEL = rgb565(45, 105, 130);
static const uint16_t COLOR_BUBBLE = rgb565(70, 145, 185);
static const uint16_t COLOR_BUBBLE_BIG = rgb565(105, 195, 235);
static const uint16_t COLOR_BUBBLE_GLINT = rgb565(200, 245, 255);
static const uint16_t COLOR_RIPPLE = rgb565(120, 230, 255);
static const uint16_t COLOR_WEED = rgb565(30, 130, 85);
static const uint16_t COLOR_WEED_TIP = rgb565(95, 225, 145);
static const uint16_t COLOR_FOOD = rgb565(255, 200, 90);
static const uint16_t COLOR_FOOD_GLINT = rgb565(255, 245, 200);
/* ASCII Aquarium 原版鱼种字符串与配色（标点串，非位图） */
static const char *const FISH_STRINGS[] = {
    "><>", ">)))'>", "oO0", "><((( '>", "><(((o>", "><((((>`", ">(')>", ">'>", "~~{o}", "~~(O)"
};
static const uint16_t FISH_COLORS[] = {
    rgb565(80, 200, 120), rgb565(0, 150, 255), rgb565(255, 130, 190),
    rgb565(255, 184, 0), rgb565(90, 200, 210), rgb565(255, 140, 40),
    rgb565(255, 158, 200), rgb565(255, 230, 60), rgb565(200, 130, 255),
    rgb565(120, 255, 215)
};
static const int FISH_SPECIES_COUNT = (int)(sizeof(FISH_STRINGS) / sizeof(FISH_STRINGS[0]));
static const int JELLYFISH_SPECIES = 8;
static const int JELLYFISH_FLUOR_SPECIES = 9;   /* 荧光水母：薄荷青，辉光更强 */
static_assert(FISH_SPECIES_COUNT > JELLYFISH_FLUOR_SPECIES, "fish species table too short");

/* 固定出场阵容：三条鱼 + 紫水母 + 青鱼 + 荧光水母。 */
static const int FISH_LINEUP[AQUARIUM_FISH_MAX] = {3, 1, 6, JELLYFISH_SPECIES, 4, JELLYFISH_FLUOR_SPECIES};

/* 字号：鱼身 1.25 倍、头部(末字符) 1.8 倍；水母伞盖同头部、触须同鱼身。 */
static float charScaleFor(int species, int len, int ci)
{
    (void)species;
    return (ci == len - 1) ? 1.8f : 1.25f;
}

/* 深度亮度：越深越暗，范围约 150~255。 */
static uint16_t shadeColor(uint16_t c, int level)
{
    if (level < 0) level = 0;
    if (level > 256) level = 256;
    int r = (int)(((c >> 11) & 0x1F) * level / 256);
    int g = (int)((((c >> 5) & 0x3F) * level) / 256);
    int b = (int)((c & 0x1F) * level / 256);
    return (uint16_t)((r << 11) | (g << 5) | b);
}

/* 加色混合：光柱、荧光、高光用，只增不减，模拟发光体。 */
static inline void addGlow(uint16_t *fb, int x, int y, int dr, int dg, int db)
{
    if (x < 0 || x >= LCD_WIDTH || y < 0 || y >= LCD_HEIGHT) return;
    uint16_t c = fb[(size_t)y * LCD_WIDTH + x];
    int r = (int)((c >> 11) & 0x1F) + dr;
    int g = (int)((c >> 5) & 0x3F) + dg;
    int b = (int)(c & 0x1F) + db;
    if (r > 31) r = 31;
    if (g > 63) g = 63;
    if (b > 31) b = 31;
    fb[(size_t)y * LCD_WIDTH + x] = (uint16_t)((r << 11) | (g << 5) | b);
}

/* 抗锯齿 alpha 混合：气泡、涟漪等亚像素图元用。 */
static inline void blendPixel(uint16_t *fb, int x, int y, uint16_t color, int alpha)
{
    if (alpha <= 0 || x < 0 || x >= LCD_WIDTH || y < 0 || y >= LCD_HEIGHT) return;
    if (alpha > 255) alpha = 255;
    uint16_t dst = fb[(size_t)y * LCD_WIDTH + x];
    int sr = (color >> 11) & 0x1F, sg = (color >> 5) & 0x3F, sb = color & 0x1F;
    int dr = (dst >> 11) & 0x1F, dg = (dst >> 5) & 0x3F, db = dst & 0x1F;
    int r = dr + (sr - dr) * alpha / 255;
    int g = dg + (sg - dg) * alpha / 255;
    int b = db + (sb - db) * alpha / 255;
    fb[(size_t)y * LCD_WIDTH + x] = (uint16_t)((r << 11) | (g << 5) | b);
}

/* 珊瑚：简约枝状剪影，根部深、梢部亮，梢头带缓慢呼吸的荧光点。
 * 轻摆：根部固定，摆幅随高度二次增长（梢部约 ±4px），节奏与水草相当、相位错开。
 * 全部静态数据 + 确定性绘制（只依赖 lightPhase），随背景脏区补绘一致，零动态分配。 */
struct CoralSeg { int8_t x0, y0, x1, y1; };
static const CoralSeg CORAL_A[] = {   /* 粉珊瑚：双叉分枝 */
    {0,0,0,-9},{0,-9,-4,-16},{0,-9,4,-15},{-4,-16,-7,-21},{-4,-16,-2,-22},{4,-15,7,-20},{4,-15,2,-21}
};
static const CoralSeg CORAL_B[] = {   /* 橙珊瑚：扇形展开 */
    {0,0,0,-7},{0,-7,-5,-13},{0,-7,5,-13},{-5,-13,-8,-18},{5,-13,8,-18},{0,-7,0,-16}
};
static const CoralSeg CORAL_C[] = {   /* 珊瑚红：斜干分枝 */
    {0,0,-2,-8},{-2,-8,-6,-14},{-2,-8,3,-13},{3,-13,6,-19},{-6,-14,-9,-18},{-6,-14,-4,-19}
};
struct CoralDef {
    int baseX, baseY, height;
    const CoralSeg *segs;
    int segCount;
    uint16_t color;
};
static const CoralDef CORALS[] = {
    {62, 225, 22, CORAL_A, 7, rgb565(255, 120, 165)},
    {120, 227, 18, CORAL_B, 6, rgb565(255, 170, 90)},
    {180, 224, 19, CORAL_C, 6, rgb565(255, 105, 125)}
};
static const int CORAL_COUNT = (int)(sizeof(CORALS) / sizeof(CORALS[0]));

static void drawCorals(uint16_t *fb, int x, int y, int w, int h, uint8_t lightPhase)
{
    for (int ci = 0; ci < CORAL_COUNT; ++ci) {
        const CoralDef &c = CORALS[ci];
        /* 包围盒粗筛：脏区不沾珊瑚就直接跳过。 */
        if (c.baseX + 12 < x || c.baseX - 12 >= x + w) continue;
        if (c.baseY + 2 < y || c.baseY - c.height - 3 >= y + h) continue;

        for (int s = 0; s < c.segCount; ++s) {
            const CoralSeg &sg = c.segs[s];
            int ax = c.baseX + sg.x0, ay = c.baseY + sg.y0;
            int bx = c.baseX + sg.x1, by = c.baseY + sg.y1;
            int steps = abs(bx - ax) > abs(by - ay) ? abs(bx - ax) : abs(by - ay);
            if (steps < 1) steps = 1;
            for (int k = 0; k <= steps; ++k) {
                int px = ax + (bx - ax) * k / steps;
                int py = ay + (by - ay) * k / steps;
                /* 轻摆：慢相位 + 沿高度轻微行波，摆幅随高度二次增长。 */
                int hgt = c.baseY - py;
                if (hgt < 0) hgt = 0;
                int sway = ((int32_t)sinQ14((uint8_t)(lightPhase + ci * 70 + hgt * 3))
                            * (4 * hgt * hgt / (c.height * c.height))) >> 14;
                px += sway;
                if (px < x || px >= x + w || py < y || py >= y + h) continue;
                if (px < 0 || px >= LCD_WIDTH || py < 0 || py >= LCD_HEIGHT) continue;
                /* 根深梢亮：亮度随离底高度从 110 渐变到 255。 */
                int level = 110 + hgt * 145 / c.height;
                if (level > 255) level = 255;
                fb[(size_t)py * LCD_WIDTH + px] = shadeColor(c.color, level);
            }
            /* 枝梢荧光点：只给末端枝段，随光相位缓慢呼吸，位置跟随枝梢轻摆。 */
            if (sg.y1 <= -13) {
                int tipH = -sg.y1;
                int tipSway = ((int32_t)sinQ14((uint8_t)(lightPhase + ci * 70 + tipH * 3))
                               * (4 * tipH * tipH / (c.height * c.height))) >> 14;
                int pulse = 96 + ((int32_t)sinQ14((uint8_t)(lightPhase + ci * 80)) >> 8);
                for (int oy = -2; oy <= 2; ++oy) {
                    for (int ox = -2; ox <= 2; ++ox) {
                        int d2 = ox * ox + oy * oy;
                        if (d2 > 4) continue;
                        int gx = bx + tipSway + ox, gy = by + oy;
                        if (gx < x || gx >= x + w || gy < y || gy >= y + h) continue;
                        int strength = (4 - d2) * pulse / 16;
                        addGlow(fb, gx, gy, strength / 6, strength / 10, strength / 6);
                    }
                }
            }
        }
    }
}

/* 背景 = 平滑水色渐变 + 海床暖沙过渡 + 水面焦散 + 珊瑚（无扫描线条纹）。
 * 全部由 m_lightPhase 决定，任意脏区补绘都能得到一致画面。 */
void Aquarium::paintBackground(uint16_t *fb, int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > LCD_WIDTH) w = LCD_WIDTH - x;
    if (y + h > LCD_HEIGHT) h = LCD_HEIGHT - y;
    if (w <= 0 || h <= 0) return;

    for (int py = y; py < y + h; ++py) {
        int t = py * 255 / LCD_HEIGHT;
        int br = 1 + t / 128;
        int bg = 3 + t / 40;
        int bb = 7 + t / 22;
        /* 海床过渡带：190~222 行从水色平滑沉入暖沙色，无生硬分界线。 */
        int sandMix = 0;
        if (py > 190) {
            sandMix = (py - 190) * 256 / 32;
            if (sandMix > 256) sandMix = 256;
            /* 目标沙色：底部偏暖的暗青沙 (r=4,g=10,b=12)，顶部保持水色。 */
            br = br + (4 - br) * sandMix / 256;
            bg = bg + (10 - bg) * sandMix / 256;
            bb = bb + (12 - bb) * sandMix / 256;
        }

        const int causticFade = (py >= 24 && py < 46) ? (46 - py) : 0;

        for (int px = x; px < x + w; ++px) {
            int r = br, g = bg, b = bb;

            /* 沙粒质感随过渡带渐入，避免颗粒突然出现。 */
            if (sandMix > 96 && ((px * 7 + py * 13) % 31) == 0) {
                int grain = sandMix / 256;
                g += 2 + grain; b += 3 + grain;
            }

            if (causticFade > 0) {
                int s = (int)sinQ14((uint8_t)(px * 11 + m_lightPhase * 2))
                      + (int)sinQ14((uint8_t)(px * 5 - m_lightPhase * 3 + py * 9));
                if (s > 20000) {
                    int add = ((s - 20000) >> 11) * causticFade / 22;
                    g += add / 2;
                    b += add;
                }
            }

            if (r > 31) r = 31;
            if (g > 63) g = 63;
            if (b > 31) b = 31;
            fb[(size_t)py * LCD_WIDTH + px] = (uint16_t)((r << 11) | (g << 5) | b);
        }
    }

    /* 珊瑚属于背景层：随脏区一起补绘，鱼游过后不留残影。 */
    drawCorals(fb, x, y, w, h, m_lightPhase);

    /* 静态标题随脏区补回，棱镜上保持高对比、少装饰。 */
    if (y < 20 && y + h > 10) {
        fontDrawText(fb, "CYBER AQUARIUM", 14, 12, 1, COLOR_LABEL);
        fontDrawText(fb, "MODE A", 188, 12, 1, COLOR_LABEL);
    }
}

void Aquarium::init(Framebuffer &fb)
{
    m_tiltX = 0.0f;
    m_boostFrames = 0;
    m_lightPhase = 0;
    /* 出场位置错开，避免一开始叠在一起；速度交替对冲，画面更有生气。 */
    static const int FISH_X0[AQUARIUM_FISH_MAX] = {62, 168, 108, 196, 46, 130};
    static const int FISH_Y0[AQUARIUM_FISH_MAX] = {96, 78, 142, 118, 168, 176};
    for (int i = 0; i < AQUARIUM_FISH_MAX; ++i) {
        Fish &f = m_fish[i];
        f.species = FISH_LINEUP[i];
        f.len = (int)strlen(FISH_STRINGS[f.species]);
        float tw = 0.0f;
        for (int j = 0; j < f.len; ++j) tw += 6.0f * charScaleFor(f.species, f.len, j);
        f.textW = (int)(tw + 0.5f);
        f.x = (float)FISH_X0[i] + (float)randRange(-8, 8);
        f.y = (float)FISH_Y0[i] + (float)randRange(-6, 6);
        f.tx = f.x + ((i & 1) ? -40.0f : 40.0f);
        f.ty = f.y + (float)randRange(-20, 20);
        f.vx = ((i & 1) ? -1.0f : 1.0f) * (0.45f + (float)(randNext() % 30) / 100.0f);
        f.vy = (float)(randNext() % 20 - 10) / 100.0f;
        f.speed = (f.species >= JELLYFISH_SPECIES) ? 0.22f
                                                   : (0.55f + (float)(randNext() % 45) / 100.0f);
        f.dir = (i & 1) ? -1.0f : 1.0f;
        f.phase = (uint8_t)randRange(0, 255);
        f.wagPhase = (uint8_t)randRange(0, 255);
        f.wagAmp = 170;
        f.retarget = (uint8_t)randRange(40, 150);
        f.cruiseTimer = (uint8_t)randRange(40, 160);
        f.dartTimer = 0;
        f.brightness = 230;
        f.flip = (i & 1) != 0;
        f.px = f.py = f.pw = f.ph = 0;
        f.drawn = false;
    }

    for (int i = 0; i < AQUARIUM_BUBBLE_MAX; ++i) {
        Bubble &b = m_bubbles[i];
        b.scale = (i < 2) ? 2 : 1;
        b.x = (float)randRange(20, 220);
        b.y = (float)randRange(20, 230);
        b.term = (b.scale == 2) ? 0.42f : 0.20f + (float)(randNext() % 18) / 100.0f;
        b.vy = b.term * 0.4f;
        b.radius = (b.scale == 2) ? 4.6f : 2.2f + (float)(randNext() % 10) / 10.0f;
        b.phase = (uint8_t)randRange(0, 255);
        b.px = b.py = b.pw = b.ph = 0;
        b.drawn = false;
    }

    for (int i = 0; i < AQUARIUM_RIPPLE_MAX; ++i) {
        Ripple &r = m_ripples[i];
        r.active = false;
        r.drawn = false;
        r.cx = r.cy = r.radius = r.life = 0;
        r.px = r.py = r.pw = r.ph = 0;
    }

    for (int i = 0; i < AQUARIUM_FOOD_MAX; ++i) {
        Food &fd = m_food[i];
        fd.active = false;
        fd.claimedBy = -1;
        fd.px = fd.py = fd.pw = fd.ph = 0;
        fd.drawn = false;
        EatSpark &sp = m_sparks[i];
        sp.active = false;
        sp.px = sp.py = sp.pw = sp.ph = 0;
        sp.drawn = false;
    }

    static const int WEED_X[AQUARIUM_WEED_MAX] = {38, 86, 144, 206};
    static const int WEED_H[AQUARIUM_WEED_MAX] = {46, 62, 38, 54};
    for (int i = 0; i < AQUARIUM_WEED_MAX; ++i) {
        Seaweed &weed = m_weeds[i];
        weed.baseX = WEED_X[i];
        weed.height = WEED_H[i];
        weed.phase = (uint8_t)randRange(0, 255);
        weed.px = weed.py = weed.pw = weed.ph = 0;
        weed.drawn = false;
    }

    uint16_t *data = fb.data();
    paintBackground(data, 0, 0, LCD_WIDTH, LCD_HEIGHT);
    fb.markDirty(0, 0, LCD_WIDTH, LCD_HEIGHT);
}

/* 敲击喂食：水面撒 3~5 粒暖黄饲料，带一圈小涟漪；满池忽略（防过度喂食）。 */
void Aquarium::spawnFood()
{
    int freeCount = 0;
    for (int i = 0; i < AQUARIUM_FOOD_MAX; ++i) {
        if (!m_food[i].active) ++freeCount;
    }
    if (freeCount == 0) return;

    int want = 3 + (int)(randNext() % 3);
    if (want > freeCount) want = freeCount;
    int cx = randRange(60, 180);
    int spawned = 0;
    for (int i = 0; i < AQUARIUM_FOOD_MAX && spawned < want; ++i) {
        Food &fd = m_food[i];
        if (fd.active) continue;
        fd.active = true;
        fd.x = (float)(cx + randRange(-16, 16));
        fd.y = 26.0f + (float)(randNext() % 6);
        fd.sink = (0.15f + (float)(randNext() % 15) / 100.0f) * 1.3f;  /* 0.195~0.377 px/帧 */
        fd.radius = 1.5f + (float)(randNext() % 10) / 10.0f;
        fd.phase = (uint8_t)randRange(0, 255);
        fd.life = 480;          /* 12 秒未吃掉则渐隐溶解 */
        fd.claimedBy = -1;
        ++spawned;
    }

    for (int i = 0; i < AQUARIUM_RIPPLE_MAX; ++i) {
        Ripple &r = m_ripples[i];
        if (r.active) continue;
        r.active = true;
        r.cx = cx;
        r.cy = 30;
        r.radius = 4;
        r.life = 26;
        break;
    }
}

void Aquarium::update(uint32_t nowMs, float tiltX, GestureEvent gesture)
{
    (void)nowMs;
    m_tiltX = tiltX;
    m_lightPhase = (uint8_t)(m_lightPhase + 1);

    if (gesture == GESTURE_TAP) spawnFood();

    for (int i = 0; i < AQUARIUM_FISH_MAX; ++i) {
        Fish &f = m_fish[i];
        const bool jelly = (f.species >= JELLYFISH_SPECIES);

        /* 水母：喷射式脉动——收缩相推进、舒张相滑行，亮度随脉动呼吸。 */
        if (jelly) {
            f.phase = (uint8_t)(f.phase + (f.species == JELLYFISH_FLUOR_SPECIES ? 3 : 2));
            f.wagPhase = (uint8_t)(f.wagPhase + 2);
            int32_t pulse = sinQ14(f.phase);
            float thrust = pulse > 0 ? (float)pulse / 16384.0f : 0.0f;
            f.x += (float)sinQ14((uint8_t)(f.phase / 2)) * 0.30f / 16384.0f;
            f.y -= 0.05f + thrust * 0.24f;
            if (f.y < 34.0f) {
                f.y = 190.0f;
                f.x = (float)randRange(24, 210);
            }
            if (f.x < 24.0f) f.x = 24.0f;
            if (f.x > 216.0f) f.x = 216.0f;
            f.brightness = 200 + (int)(((int32_t)sinQ14((uint8_t)(f.phase + 128)) * 32) >> 14);
            f.wagAmp = 192;
            f.dir += ((f.flip ? -1.0f : 1.0f) - f.dir) * 0.10f;
            continue;
        }

        /* 抢食：认领最近无主饲料（或自己已认领的），追食期间保持冲刺。 */
        int foodIdx = -1;
        /* 屏幕 240x240，距离平方最大约 11.5 万；1e6f 足够大且规避
         * GCC 8.4.0 在 -Os 下对 1e9f 常量加载的编译器内部错误(ICE)。 */
        float bestD2 = 1000000.0f;
        for (int k = 0; k < AQUARIUM_FOOD_MAX; ++k) {
            Food &fd = m_food[k];
            if (!fd.active) continue;
            if (fd.claimedBy != -1 && fd.claimedBy != i) continue;
            float fx = fd.x - f.x, fy = fd.y - f.y;
            float d2 = fx * fx + fy * fy;
            if (d2 < bestD2) { bestD2 = d2; foodIdx = k; }
        }
        if (foodIdx >= 0) {
            Food &fd = m_food[foodIdx];
            fd.claimedBy = i;
            f.tx = fd.x;
            f.ty = fd.y;
            f.retarget = 60;
            if (f.dartTimer < 4) f.dartTimer = 4;   /* 追食冲刺，摆尾自动加快 */
            /* 吃到：颗粒消失 + 亮点闪散 + 鱼身短暂提亮。 */
            if (bestD2 < 49.0f) {
                fd.active = false;
                fd.claimedBy = -1;
                f.brightness = 255;
                for (int s = 0; s < AQUARIUM_FOOD_MAX; ++s) {
                    EatSpark &sp = m_sparks[s];
                    if (sp.active) continue;
                    sp.active = true;
                    sp.x = fd.x;
                    sp.y = fd.y;
                    sp.life = 12;
                    break;
                }
                foodIdx = -1;
            }
        } else {
            /* 自己认领的饲料被吃掉/溶解后解除状态。 */
            for (int k = 0; k < AQUARIUM_FOOD_MAX; ++k) {
                if (m_food[k].claimedBy == i && !m_food[k].active) m_food[k].claimedBy = -1;
            }
        }

        /* 巡航/冲刺状态机：慢游一段后突然加速冲刺，再滑行减速，像真鱼。 */
        if (f.dartTimer > 0) {
            --f.dartTimer;
            if (f.dartTimer == 0) f.cruiseTimer = (uint8_t)randRange(90, 220);
        } else if (f.cruiseTimer > 0) {
            --f.cruiseTimer;
        }
        if (foodIdx < 0 && f.dartTimer == 0 && f.cruiseTimer == 0) {
            f.dartTimer = (uint8_t)randRange(14, 26);
            f.tx = (float)randRange(34, 202);
            f.ty = (float)randRange(70, 180);
            float ddx = f.tx - f.x, ddy = f.ty - f.y;
            if (ddx * ddx + ddy * ddy < 3600.0f) {
                f.tx = 240.0f - f.x + (float)randRange(-24, 24);
                if (f.tx < 34.0f) f.tx = 34.0f;
                if (f.tx > 202.0f) f.tx = 202.0f;
            }
            f.retarget = 200;
        }
        const bool dart = f.dartTimer > 0;

        /* 目标点：到达或超时后换一个，避免固定轨迹的机械感。 */
        --f.retarget;
        float dx = f.tx - f.x;
        float dy = f.ty - f.y;
        if (foodIdx < 0 && (f.retarget == 0 || (dx * dx + dy * dy) < 100.0f)) {
            f.tx = (float)randRange(30, 206);
            f.ty = (float)randRange(66, 182);
            f.retarget = (uint8_t)randRange(70, 190);
            dx = f.tx - f.x;
            dy = f.ty - f.y;
        }

        float len = sqrtf(dx * dx + dy * dy);
        if (len < 1.0f) len = 1.0f;
        float cruiseSpeed = dart ? f.speed * 2.2f : f.speed * 0.65f;
        float dvx = dx / len * cruiseSpeed;
        float dvy = dy / len * cruiseSpeed;

        /* 鱼群：近距离分离 + 弱聚合；体型变大，分离半径同步加大。 */
        float sepX = 0.0f, sepY = 0.0f;
        float cohX = 0.0f, cohY = 0.0f;
        int neighbors = 0;
        for (int j = 0; j < AQUARIUM_FISH_MAX; ++j) {
            if (j == i || m_fish[j].species >= JELLYFISH_SPECIES) continue;
            float ox = f.x - m_fish[j].x;
            float oy = f.y - m_fish[j].y;
            float d2 = ox * ox + oy * oy;
            if (d2 < 1936.0f && d2 > 0.01f) {
                float d = sqrtf(d2);
                float push = (44.0f - d) / 44.0f * 1.1f;
                sepX += ox / d * push;
                sepY += oy / d * push;
            }
            cohX += m_fish[j].x;
            cohY += m_fish[j].y;
            ++neighbors;
        }
        if (neighbors > 0) {
            cohX /= (float)neighbors;
            cohY /= (float)neighbors;
            dvx += sepX + (cohX - f.x) * 0.0018f;
            dvy += sepY + (cohY - f.y) * 0.0018f;
        }

        /* 边界：按半个体宽提前向内转，大鱼不贴边、不"弹墙"。 */
        float margin = f.textW * 0.5f + 10.0f;
        if (f.x < margin) dvx += 0.9f;
        if (f.x > 240.0f - margin) dvx -= 0.9f;
        if (f.y < 66.0f) dvy += 0.7f;
        if (f.y > 178.0f) dvy -= 0.7f;

        /* 速度平滑 + 限速：冲刺转向更果断，巡航更松弛。 */
        float gain = dart ? 0.10f : 0.05f;
        f.vx += (dvx - f.vx) * gain;
        f.vy += (dvy - f.vy) * gain;
        float vlen = sqrtf(f.vx * f.vx + f.vy * f.vy);
        float vmax = dart ? f.speed * 2.6f : f.speed * 1.15f;
        if (vlen > vmax && vlen > 0.001f) {
            f.vx = f.vx / vlen * vmax;
            f.vy = f.vy / vlen * vmax;
            vlen = vmax;
        }
        f.x += f.vx;
        f.y += f.vy;

        /* 摆尾频率跟随推进速度：游得快摆得快，冲刺时幅度更大。 */
        f.wagPhase = (uint8_t)(f.wagPhase + 3 + (int)(vlen * 6.0f));
        int ampTarget = dart ? 240 : 170;
        f.wagAmp = (uint8_t)((int)f.wagAmp + (ampTarget - (int)f.wagAmp) / 8);

        /* 朝向带迟滞判定，dir 平滑追踪目标朝向：
         * 转身时身体先水平压缩成"侧身"，再展开成镜像，不再瞬间翻面。 */
        if (f.vx > 0.12f) f.flip = false;
        else if (f.vx < -0.12f) f.flip = true;
        f.dir += ((f.flip ? -1.0f : 1.0f) - f.dir) * 0.10f;

        /* 越深越暗，像真的沉在水里。 */
        int level = 255 - (int)((f.y - 40.0f) * 0.45f);
        if (level < 150) level = 150;
        if (level > 255) level = 255;
        f.brightness = level;
    }

    for (int i = 0; i < AQUARIUM_WEED_MAX; ++i) {
        m_weeds[i].phase = (uint8_t)(m_weeds[i].phase + 1);
    }

    float boost = m_boostFrames > 0 ? 0.25f : 0.0f;
    for (int i = 0; i < AQUARIUM_BUBBLE_MAX; ++i) {
        Bubble &b = m_bubbles[i];
        /* 浮力物理：速度向终端速度收敛；大泡更快；上升减压缓慢膨胀。 */
        b.vy += (b.term + boost - b.vy) * 0.03f;
        b.y -= b.vy;
        b.radius += 0.004f;
        if (b.radius > (b.scale == 2 ? 6.0f : 3.6f)) b.radius = (b.scale == 2 ? 6.0f : 3.6f);
        b.phase = (uint8_t)(b.phase + 2 + b.scale);
        /* 摆幅与尺寸相关：小泡轻晃，大泡近乎直上（每帧 <0.1px）。 */
        float swayAmp = 0.5f / b.radius;
        b.x += (float)sinQ14(b.phase) * swayAmp / 16384.0f;
        if (b.y < 22.0f || b.x < 8.0f || b.x > 232.0f) {
            b.y = 224.0f;
            b.x = (float)randRange(14, 226);
            b.vy = b.term * 0.35f;
            b.radius = (b.scale == 2) ? 4.6f : 2.2f + (float)(randNext() % 10) / 10.0f;
            b.phase = (uint8_t)randRange(0, 255);
        }
    }

    if (gesture == GESTURE_SHAKE || gesture == GESTURE_DOUBLE_SHAKE) {
        m_boostFrames = 32;
        int spawned = 0;
        for (int i = 0; i < AQUARIUM_RIPPLE_MAX && spawned < 2; ++i) {
            Ripple &r = m_ripples[i];
            if (r.active) continue;
            r.active = true;
            r.cx = 70 + spawned * 95;
            r.cy = 120;
            r.radius = 6;
            r.life = 34;
            ++spawned;
        }
        for (int i = 0; i < 3; ++i) {
            m_bubbles[i].y = 220.0f - (float)i * 14.0f;
            m_bubbles[i].x = (float)randRange(16, 224);
            m_bubbles[i].vy = m_bubbles[i].term * 0.5f;
        }
        /* 受惊：全鱼群立即冲刺四散。 */
        for (int i = 0; i < AQUARIUM_FISH_MAX; ++i) {
            Fish &f = m_fish[i];
            if (f.species >= JELLYFISH_SPECIES) continue;
            f.dartTimer = 24;
            f.cruiseTimer = 0;
            f.tx = (float)randRange(34, 202);
            f.ty = (float)randRange(70, 178);
            f.retarget = 200;
        }
    }

    if (m_boostFrames > 0) --m_boostFrames;

    for (int i = 0; i < AQUARIUM_RIPPLE_MAX; ++i) {
        Ripple &r = m_ripples[i];
        if (!r.active) continue;
        r.radius += 2;
        --r.life;
        if (r.life <= 0) r.active = false;
    }

    /* 饲料：缓慢下沉 + 轻微横漂（比水重但受阻力），到底停住等溶解。 */
    for (int i = 0; i < AQUARIUM_FOOD_MAX; ++i) {
        Food &fd = m_food[i];
        if (!fd.active) continue;
        fd.phase = (uint8_t)(fd.phase + 2);
        if (fd.y < 216.0f) {
            fd.y += fd.sink;
            /* 横漂幅度随沉速走（约 ±0.02px/帧），只轻晃不绕圈；到底静止。 */
            fd.x += (float)sinQ14(fd.phase) * fd.sink * 0.12f / 16384.0f;
        }
        if (fd.life > 0) --fd.life;
        if (fd.life == 0) { fd.active = false; fd.claimedBy = -1; }
    }

    for (int i = 0; i < AQUARIUM_FOOD_MAX; ++i) {
        EatSpark &sp = m_sparks[i];
        if (!sp.active) continue;
        if (sp.life > 0) --sp.life;
        if (sp.life == 0) sp.active = false;
    }
}

void Aquarium::render(Framebuffer &fb)
{
    uint16_t *data = fb.data();

    for (int i = 0; i < AQUARIUM_FISH_MAX; ++i) {
        Fish &f = m_fish[i];
        if (!f.drawn) continue;
        paintBackground(data, f.px, f.py, f.pw, f.ph);
        fb.markDirty(f.px, f.py, f.pw, f.ph);
        f.drawn = false;
    }
    for (int i = 0; i < AQUARIUM_BUBBLE_MAX; ++i) {
        Bubble &b = m_bubbles[i];
        if (!b.drawn) continue;
        paintBackground(data, b.px, b.py, b.pw, b.ph);
        fb.markDirty(b.px, b.py, b.pw, b.ph);
        b.drawn = false;
    }
    for (int i = 0; i < AQUARIUM_RIPPLE_MAX; ++i) {
        Ripple &r = m_ripples[i];
        if (!r.drawn) continue;
        paintBackground(data, r.px, r.py, r.pw, r.ph);
        fb.markDirty(r.px, r.py, r.pw, r.ph);
        r.drawn = false;
    }
    for (int i = 0; i < AQUARIUM_WEED_MAX; ++i) {
        Seaweed &weed = m_weeds[i];
        if (!weed.drawn) continue;
        paintBackground(data, weed.px, weed.py, weed.pw, weed.ph);
        fb.markDirty(weed.px, weed.py, weed.pw, weed.ph);
        weed.drawn = false;
    }
    for (int i = 0; i < AQUARIUM_FOOD_MAX; ++i) {
        Food &fd = m_food[i];
        if (!fd.drawn) continue;
        paintBackground(data, fd.px, fd.py, fd.pw, fd.ph);
        fb.markDirty(fd.px, fd.py, fd.pw, fd.ph);
        fd.drawn = false;
    }
    for (int i = 0; i < AQUARIUM_FOOD_MAX; ++i) {
        EatSpark &sp = m_sparks[i];
        if (!sp.drawn) continue;
        paintBackground(data, sp.px, sp.py, sp.pw, sp.ph);
        fb.markDirty(sp.px, sp.py, sp.pw, sp.ph);
        sp.drawn = false;
    }

    /* 鱼：亚像素抗锯齿 + 行波摆尾（头稳尾摆）+ 俯仰 + 压缩式转身。
     * 身体中心线为基准，各字符按字号居中对齐，头部放大。 */
    for (int i = 0; i < AQUARIUM_FISH_MAX; ++i) {
        Fish &f = m_fish[i];
        const bool jelly = (f.species >= JELLYFISH_SPECIES);

        /* 转身压缩：|dir| 从 1 → 0 → 1，身体先收成侧身再展开成镜像。 */
        float squash = fabsf(f.dir);
        if (squash < 0.14f) squash = 0.14f;
        const bool mirror = f.dir < 0.0f;

        int totalW = (int)((float)f.textW * squash + 0.5f);
        const int mx = jelly ? 8 : 4;   /* 水母辉光半径大，余量同步加大 */
        const int my = jelly ? 14 : 16;
        int dx = (int)(f.x + m_tiltX * 18.0f) - totalW / 2;
        int dy = (int)f.y;
        if (dx < mx) dx = mx;
        if (dy < my) dy = my;
        if (dx + totalW + mx > LCD_WIDTH) dx = LCD_WIDTH - totalW - mx;
        if (dy + 21 + my > LCD_HEIGHT) dy = LCD_HEIGHT - 21 - my;

        float bob = (float)sinQ14(f.phase) * (jelly ? 2.0f : 1.0f) / 16384.0f;

        /* 俯仰：身体沿速度方向倾斜，限幅防止过度变形。 */
        float pitchSlope = 0.0f;
        if (!jelly && fabsf(f.vx) > 0.15f) {
            pitchSlope = f.vy / f.vx;
            if (pitchSlope > 0.22f) pitchSlope = 0.22f;
            if (pitchSlope < -0.22f) pitchSlope = -0.22f;
        }
        const float halfW = f.textW * 0.5f;

        /* 各字符缩放后的横向偏移（未镜像布局），再按朝向映射。 */
        float off[9];
        float adv = 0.0f;
        for (int j = 0; j < f.len; ++j) {
            off[j] = adv;
            adv += 6.0f * (float)charScaleFor(f.species, f.len, j);
        }

        const char *text = FISH_STRINGS[f.species];
        float bellCx = 0.0f, bellCy = 0.0f;
        for (int j = 0; j < f.len; ++j) {
            int ci = mirror ? (f.len - 1 - j) : j;
            int tailDist = mirror ? j : (f.len - 1 - j);
            float sc = charScaleFor(f.species, f.len, ci);
            float sx = sc * squash;
            float sy = sc;
            float w = 6.0f * sc;
            float u = mirror ? (f.textW - off[ci] - w) : off[ci];
            float cx = dx + u * squash;
            float centerU = u + w * 0.5f - halfW;

            /* 行波：相位沿身体传递，头稳尾摆；幅度随字号缩放。 */
            float weight = 0.25f + (f.len > 1 ? (float)tailDist / (float)(f.len - 1) * 0.75f : 0.75f);
            float amp = (float)f.wagAmp / 64.0f * ((float)sc / 2.0f);
            float wave = (float)sinQ14((uint8_t)(f.wagPhase - tailDist * 30)) * amp * weight / 16384.0f;
            float pitch = pitchSlope * centerU;
            if (pitch > 9.0f) pitch = 9.0f;
            if (pitch < -9.0f) pitch = -9.0f;
            float cy = (float)dy + bob + wave + pitch;

            int level = f.brightness;
            if (tailDist == 0) level += 28;
            if (tailDist == f.len - 1) level -= 22;
            if (sinQ14((uint8_t)(f.wagPhase * 2 + j * 45)) > 13000) level += 18;
            if (level < 40) level = 40;
            if (level > 256) level = 256;
            uint16_t color = shadeColor(FISH_COLORS[f.species], level);

            fontDrawCharAA(data, text[ci], cx, cy, sx, sy, color, mirror);
            if (jelly && ci == f.len - 1) {
                bellCx = cx + 2.5f * sx;
                bellCy = cy + 3.5f * sy;
            }
        }

        /* 水母伞盖辉光随脉动呼吸：紫水母柔紫光，荧光水母薄荷青、更亮更大。 */
        if (jelly) {
            const bool fluor = (f.species == JELLYFISH_FLUOR_SPECIES);
            int bcx = (int)bellCx, bcy = (int)bellCy;
            int pulse = (fluor ? 168 : 128)
                      + (((int32_t)sinQ14((uint8_t)(f.phase + 128))) >> 8);
            const int rad = fluor ? 10 : 8;
            const int rad2 = rad * rad;
            for (int oy = -rad; oy <= rad; ++oy) {
                for (int ox = -rad; ox <= rad; ++ox) {
                    int d2 = ox * ox + oy * oy;
                    if (d2 >= rad2) continue;
                    int fall = rad2 - d2;
                    int strength = fall * fall * pulse / (rad2 * rad2);
                    if (fluor) {
                        addGlow(data, bcx + ox, bcy + oy,
                                strength / 72, strength / 30, strength / 44);
                    } else {
                        addGlow(data, bcx + ox, bcy + oy,
                                strength / 44, strength / 60, strength / 24);
                    }
                }
            }
        }

        f.px = dx - mx;
        f.py = dy - my;
        f.pw = totalW + mx * 2;
        f.ph = 21 + my * 2;
        fb.markDirty(f.px, f.py, f.pw, f.ph);
        f.drawn = true;
    }

    /* 气泡：抗锯齿圆环 + 左上高光弧 + 近水面淡出，浮力加速在 update 中。 */
    for (int i = 0; i < AQUARIUM_BUBBLE_MAX; ++i) {
        Bubble &b = m_bubbles[i];
        float r = b.radius;
        int fade = 255;
        if (b.y < 44.0f) {
            fade = (int)((b.y - 20.0f) * 255.0f / 24.0f);
            if (fade < 0) fade = 0;
        }
        uint16_t ring = shadeColor((b.scale == 2) ? COLOR_BUBBLE_BIG : COLOR_BUBBLE, fade);
        uint16_t glint = shadeColor(COLOR_BUBBLE_GLINT, fade);
        int ext = (int)r + 2;
        int cx = (int)b.x, cy = (int)b.y;
        for (int oy = -ext; oy <= ext; ++oy) {
            for (int ox = -ext; ox <= ext; ++ox) {
                float d = sqrtf((float)(ox * ox + oy * oy));
                float cov = r + 0.5f - d;
                if (cov <= 0.0f) continue;
                if (cov > 1.0f) cov = 1.0f;
                float band = d - (r - 1.3f);
                if (band < 0.0f) band = 0.0f;
                if (band > 1.0f) band = 1.0f;
                int alpha = (int)(cov * band * 255.0f);
                blendPixel(data, cx + ox, cy + oy, ring, alpha);
            }
        }
        /* 高光弧：左上 135° 方向的一小段亮弧，玻璃质感。 */
        for (int k = 0; k < 3; ++k) {
            float ang = 2.1f + (float)k * 0.28f;
            float hx = b.x - cosf(ang) * (r - 0.6f);
            float hy = b.y - sinf(ang) * (r - 0.6f);
            blendPixel(data, (int)hx, (int)hy, glint, 230);
        }
        b.px = cx - ext;
        b.py = cy - ext;
        b.pw = b.ph = ext * 2 + 1;
        fb.markDirty(b.px, b.py, b.pw, b.ph);
        b.drawn = true;
    }

    /* 水草：根部固定、梢部大摆，颜色从根部深绿渐变到梢部亮绿，带侧叶。 */
    for (int i = 0; i < AQUARIUM_WEED_MAX; ++i) {
        Seaweed &weed = m_weeds[i];
        const int baseY = 218;
        int wr = (COLOR_WEED >> 11) & 0x1F, wg = (COLOR_WEED >> 5) & 0x3F, wb = COLOR_WEED & 0x1F;
        int tr = (COLOR_WEED_TIP >> 11) & 0x1F, tg = (COLOR_WEED_TIP >> 5) & 0x3F, tb = COLOR_WEED_TIP & 0x1F;
        for (int seg = 0; seg < weed.height; ++seg) {
            int py = baseY - seg;
            if (py < 0 || py >= LCD_HEIGHT) continue;
            int swayAmp = 2 + (seg * 5) / weed.height;
            int sway = ((int32_t)sinQ14((uint8_t)(weed.phase + seg * 3)) * swayAmp) >> 14;
            int px = weed.baseX + sway;
            if (px < 1 || px + 1 >= LCD_WIDTH) continue;
            uint8_t t = (uint8_t)(seg * 255 / weed.height);
            uint16_t c = (uint16_t)((lerp8(wr, tr, t) << 11) | (lerp8(wg, tg, t) << 5) | lerp8(wb, tb, t));
            data[(size_t)py * LCD_WIDTH + px] = c;
            if (seg < weed.height / 3) {
                data[(size_t)py * LCD_WIDTH + px + 1] = c;
            }
            if ((seg % 5) == 2) {
                int leafX = px + (((seg / 5) & 1) ? 2 : -1);
                if (leafX >= 0 && leafX < LCD_WIDTH) {
                    data[(size_t)py * LCD_WIDTH + leafX] = c;
                }
            }
        }
        weed.px = weed.baseX - 10;
        weed.py = baseY - weed.height - 2;
        weed.pw = 22;
        weed.ph = weed.height + 5;
        fb.markDirty(weed.px, weed.py, weed.pw, weed.ph);
        weed.drawn = true;
    }

    /* 涟漪：椭圆双环扩散，随寿命渐隐。 */
    for (int i = 0; i < AQUARIUM_RIPPLE_MAX; ++i) {
        Ripple &r = m_ripples[i];
        if (!r.active) continue;

        int fade = r.life * 255 / 34;
        uint16_t c1 = shadeColor(COLOR_RIPPLE, fade);
        uint16_t c2 = shadeColor(COLOR_RIPPLE, fade / 2);
        for (int k = 0; k < 24; ++k) {
            uint8_t phase = (uint8_t)(k * 256 / 24);
            int ox = ((int32_t)sinQ14(phase) * r.radius) >> 14;
            int oy = ((int32_t)sinQ14((uint8_t)(phase + 64)) * (r.radius * 5 / 8)) >> 14;
            int px = r.cx + ox - 1;
            int py = r.cy + oy - 1;
            for (int sy = 0; sy < 2; ++sy) {
                int yy = py + sy;
                if (yy < 0 || yy >= LCD_HEIGHT) continue;
                for (int sx = 0; sx < 2; ++sx) {
                    int xx = px + sx;
                    if (xx < 0 || xx >= LCD_WIDTH) continue;
                    data[(size_t)yy * LCD_WIDTH + xx] = c1;
                }
            }
        }
        int inner = r.radius * 2 / 3;
        if (inner > 2) {
            for (int k = 0; k < 12; ++k) {
                uint8_t phase = (uint8_t)(k * 256 / 12 + 10);
                int ox = ((int32_t)sinQ14(phase) * inner) >> 14;
                int oy = ((int32_t)sinQ14((uint8_t)(phase + 64)) * (inner * 5 / 8)) >> 14;
                int xx = r.cx + ox;
                int yy = r.cy + oy;
                if (xx >= 0 && xx < LCD_WIDTH && yy >= 0 && yy < LCD_HEIGHT) {
                    data[(size_t)yy * LCD_WIDTH + xx] = c2;
                }
            }
        }

        int rx = r.radius + 3;
        int ry = r.radius * 5 / 8 + 3;
        int x0 = r.cx - rx;
        int y0 = r.cy - ry;
        int x1 = r.cx + rx;
        int y1 = r.cy + ry;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > LCD_WIDTH) x1 = LCD_WIDTH;
        if (y1 > LCD_HEIGHT) y1 = LCD_HEIGHT;
        r.px = x0;
        r.py = y0;
        r.pw = x1 - x0;
        r.ph = y1 - y0;
        fb.markDirty(r.px, r.py, r.pw, r.ph);
        r.drawn = true;
    }

    /* 饲料：暖黄实心小圆点 + 中心高光，末 60 帧渐隐溶解。 */
    for (int i = 0; i < AQUARIUM_FOOD_MAX; ++i) {
        Food &fd = m_food[i];
        if (!fd.active) continue;
        int fade = 255;
        if (fd.life < 60) fade = (int)fd.life * 255 / 60;
        uint16_t c = shadeColor(COLOR_FOOD, fade);
        uint16_t glint = shadeColor(COLOR_FOOD_GLINT, fade);
        int ext = (int)fd.radius + 2;
        int cx = (int)fd.x, cy = (int)fd.y;
        for (int oy = -ext; oy <= ext; ++oy) {
            for (int ox = -ext; ox <= ext; ++ox) {
                float d = sqrtf((float)(ox * ox + oy * oy));
                float cov = fd.radius + 0.5f - d;
                if (cov <= 0.0f) continue;
                if (cov > 1.0f) cov = 1.0f;
                blendPixel(data, cx + ox, cy + oy, c, (int)(cov * 255.0f));
            }
        }
        blendPixel(data, cx, cy, glint, fade);
        fd.px = cx - ext;
        fd.py = cy - ext;
        fd.pw = fd.ph = ext * 2 + 1;
        fb.markDirty(fd.px, fd.py, fd.pw, fd.ph);
        fd.drawn = true;
    }

    /* 吃食闪光：6 个小亮点向四周闪散，随寿命渐隐。 */
    for (int i = 0; i < AQUARIUM_FOOD_MAX; ++i) {
        EatSpark &sp = m_sparks[i];
        if (!sp.active) continue;
        int fade = (int)sp.life * 255 / 12;
        uint16_t c = shadeColor(COLOR_FOOD_GLINT, fade);
        int spread = 2 + (12 - (int)sp.life);
        for (int k = 0; k < 6; ++k) {
            uint8_t ph = (uint8_t)(k * 256 / 6 + i * 20);
            int ox = ((int32_t)sinQ14(ph) * spread) >> 14;
            int oy = ((int32_t)sinQ14((uint8_t)(ph + 64)) * spread) >> 14;
            blendPixel(data, (int)sp.x + ox, (int)sp.y + oy, c, fade);
        }
        int ext = spread + 2;
        sp.px = (int)sp.x - ext;
        sp.py = (int)sp.y - ext;
        sp.pw = sp.ph = ext * 2 + 1;
        fb.markDirty(sp.px, sp.py, sp.pw, sp.ph);
        sp.drawn = true;
    }
}
