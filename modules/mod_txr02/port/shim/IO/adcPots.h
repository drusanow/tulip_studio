/* Tulip Studio shim for the LXR sources (TXR 02). SPDX-License-Identifier: GPL-3.0-only */
#ifndef TXR_SHIM_ADCPOTS_H
#define TXR_SHIM_ADCPOTS_H
#include <stdint.h>
/* The LXR-02 has a fader per voice; TXR 02 uses the kit volume alone. */
static inline float adc_getFaderVolume(uint8_t voice) { (void)voice; return 1.0f; }
#endif
