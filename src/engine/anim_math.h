#pragma once

#include <stdint.h>

/* 全部为 Arduino 无关代码，PC 端可直接编译测试。 */

void animInit();

/* phase: 0..255 对应一个完整正弦周期；返回 Q14 定点值 [-16384, 16383]。 */
int16_t sinQ14(uint8_t phase);

/* t8: 0..255；t16: 0..65535。 */
int lerp8(int a, int b, uint8_t t8);
int lerp16(int a, int b, uint16_t t16);

/* 轻量 LCG，避免 <random> 与动态分配。 */
uint32_t randNext();
int randRange(int lo, int hi);
