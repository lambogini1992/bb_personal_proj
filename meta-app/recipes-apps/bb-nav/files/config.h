// SPDX-License-Identifier: MIT
#pragma once
#include <glib.h>
#include <json-c/json.h>
#include <stdbool.h>

typedef struct {
    bool show_eta, mirror, rotate, invert, fixed;
    int brightness, offset, offset_y, overspeed_offset;
    char theme[8], label[81];
    uint32_t revision;
} Settings;

extern Settings settings;
void config_load(void);
void config_cancel(void);
void config_message(json_object *obj, GString *out);
