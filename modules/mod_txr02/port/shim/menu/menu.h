/* Tulip Studio shim for the LXR sources (TXR 02). SPDX-License-Identifier: GPL-3.0-only */
#ifndef TXR_SHIM_MENU_H
#define TXR_SHIM_MENU_H
#include <stdint.h>
#include "Parameters.h"
/* The kit's raw 0..127 parameter values, as on the LXR front panel. */
extern uint8_t activeParameters[];
/* The engine only asks which menu page is shown to follow FX type changes. */
#define FX_MODE_PAGE 0xfe
#define menu_activePage 0
static inline uint8_t menu_getSubPage(void) { return 0; }
static inline void menu_switchSubPage(uint8_t p, uint8_t r) { (void)p; (void)r; }
#endif
