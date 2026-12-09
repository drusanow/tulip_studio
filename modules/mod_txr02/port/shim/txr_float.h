/*
 * Tulip Studio: included first in every LXR source file (see CMakeLists.txt).
 *
 * The LXR runs on an STM32F7 with a double-precision FPU and uses double
 * freely. The ESP32-S3's FPU is single precision only: every double is
 * emulated in software and the engine then can't keep up (the audio task
 * starves the core and the watchdog fires). So here double is float, and
 * the math library's double functions are their float ones. Together with
 * -fsingle-precision-constant, no double math is left in the engine.
 *
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once
#include <stddef.h>
#include <stdbool.h>
#include <limits.h>
#include <float.h>
#include <assert.h>
#include <time.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>

#define double float
#define fabs  fabsf
#define exp   expf
#define log   logf
#define log10 log10f
#define pow   powf
#define sqrt  sqrtf
#define sin   sinf
#define cos   cosf
#define tan   tanf
#define tanh  tanhf
#define floor floorf
#define ceil  ceilf
#define fmod  fmodf
#define fma   fmaf
#define round roundf
