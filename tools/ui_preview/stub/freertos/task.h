#pragma once
#include "freertos/FreeRTOS.h"

// the preview runs no tasks: a task made is never started
#define xTaskCreatePinnedToCore(fn, name, stack, arg, prio, handle, core) ((void)(fn), 1)
