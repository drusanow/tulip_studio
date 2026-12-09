/* Tulip Studio shim for the LXR sources (TXR 02). SPDX-License-Identifier: GPL-3.0-only */
#ifndef TXR_SHIM_SEQUENCER_H
#define TXR_SHIM_SEQUENCER_H
#include <stdint.h>
#include "Parameters.h"
/* What the sound engine needs from the sequencer (txr_glue.c). */
#define SEQ_DEFAULT_NOTE 60
float seq_getBpm(void);
void seq_setMute(uint8_t trackNr, uint8_t isMuted);
#endif
