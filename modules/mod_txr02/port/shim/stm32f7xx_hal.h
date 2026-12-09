/*
 * Tulip Studio shim for the LXR sources (TXR 02): stands in for the STM32 HAL.
 * Plain C versions of the Cortex-M DSP intrinsics the engine uses, with the
 * same results as the ARM instructions.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#ifndef TXR_SHIM_STM32F7XX_HAL_H
#define TXR_SHIM_STM32F7XX_HAL_H

#include <stdint.h>
#include <stddef.h>

typedef struct { int dummy; } RNG_HandleTypeDef;

static inline int32_t __SSAT(int32_t x, uint32_t bits)
{
    const int32_t hi = (int32_t)((1u << (bits - 1)) - 1u);
    const int32_t lo = -hi - 1;
    return x > hi ? hi : (x < lo ? lo : x);
}

static inline int32_t txr_sat16(int32_t x)
{
    return x > 32767 ? 32767 : (x < -32768 ? -32768 : x);
}

static inline uint32_t txr_pack16(int32_t lo, int32_t hi)
{
    return ((uint32_t)(uint16_t)lo) | ((uint32_t)(uint16_t)hi << 16);
}

static inline uint32_t __QADD16(uint32_t a, uint32_t b)
{
    return txr_pack16(txr_sat16((int16_t)a + (int16_t)b),
                      txr_sat16((int16_t)(a >> 16) + (int16_t)(b >> 16)));
}

static inline uint32_t __QSUB16(uint32_t a, uint32_t b)
{
    return txr_pack16(txr_sat16((int16_t)a - (int16_t)b),
                      txr_sat16((int16_t)(a >> 16) - (int16_t)(b >> 16)));
}

static inline uint32_t __SADD16(uint32_t a, uint32_t b)
{
    return txr_pack16((int16_t)a + (int16_t)b,
                      (int16_t)(a >> 16) + (int16_t)(b >> 16));
}

#define __PKHBT(a, b, sh) \
    ((((uint32_t)(a)) & 0x0000FFFFu) | ((((uint32_t)(b)) << (sh)) & 0xFFFF0000u))

static inline int32_t __QADD(int32_t a, int32_t b)
{
    int64_t s = (int64_t)a + b;
    return s > INT32_MAX ? INT32_MAX : (s < INT32_MIN ? INT32_MIN : (int32_t)s);
}

static inline int32_t __QSUB(int32_t a, int32_t b)
{
    int64_t s = (int64_t)a - b;
    return s > INT32_MAX ? INT32_MAX : (s < INT32_MIN ? INT32_MIN : (int32_t)s);
}

static inline uint8_t __CLZ(uint32_t x)
{
    return x ? (uint8_t)__builtin_clz(x) : 32;
}

static inline uint64_t __SMLALD(uint32_t a, uint32_t b, uint64_t acc)
{
    int64_t s = (int64_t)acc;
    s += (int32_t)(int16_t)a * (int32_t)(int16_t)b;
    s += (int32_t)(int16_t)(a >> 16) * (int32_t)(int16_t)(b >> 16);
    return (uint64_t)s;
}

#ifndef I2S_AUDIOFREQ_44K
#define I2S_AUDIOFREQ_44K 44100u
#endif

#endif
