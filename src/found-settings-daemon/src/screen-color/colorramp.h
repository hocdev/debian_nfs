/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef FOUND_SCREEN_COLOR_RAMP_H
#define FOUND_SCREEN_COLOR_RAMP_H

#include <stdint.h>

typedef struct {
    int temperature;
    float gamma[3];
    float brightness;
} color_setting_t;

void colorramp_fill (uint16_t *red, uint16_t *green, uint16_t *blue,
                     int size, const color_setting_t *setting);

#endif
