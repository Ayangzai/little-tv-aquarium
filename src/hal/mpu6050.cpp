#include "mpu6050.h"

#include <Arduino.h>
#include <Wire.h>

#include "config.h"

static bool writeRegister(uint8_t reg, uint8_t value)
{
    Wire.beginTransmission(MPU7BIT_ADDR);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

bool mpuInit()
{
    Wire.begin(PIN_MPU_SDA, PIN_MPU_SCL);
    Wire.setClock(400000);

    if (!writeRegister(0x6B, 0x00)) return false; /* 退出 sleep */
    delay(30);
    if (!writeRegister(0x1A, 0x02)) return false; /* DLPF 94Hz：保留敲击瞬态 */
    if (!writeRegister(0x19, 0x01)) return false; /* 采样率 1kHz/(1+1)=500Hz */
    if (!writeRegister(0x1B, 0x00)) return false; /* ±250°/s */
    if (!writeRegister(0x1C, 0x08)) return false; /* 加速度 ±4g：敲击不削顶 */
    return true;
}

bool mpuReadAccel(int16_t *ax, int16_t *ay, int16_t *az)
{
    Wire.beginTransmission(MPU7BIT_ADDR);
    Wire.write(0x3B); /* ACCEL_XOUT_H */
    if (Wire.endTransmission(false) != 0) return false;

    if (Wire.requestFrom((uint8_t)MPU7BIT_ADDR, (uint8_t)6) < 6) return false;

    uint8_t h = Wire.read();
    uint8_t l = Wire.read();
    *ax = (int16_t)((h << 8) | l);

    h = Wire.read();
    l = Wire.read();
    *ay = (int16_t)((h << 8) | l);

    h = Wire.read();
    l = Wire.read();
    *az = (int16_t)((h << 8) | l);
    return true;
}
