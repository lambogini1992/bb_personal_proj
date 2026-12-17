/* SPDX-License-Identifier: MIT */
#pragma once
#include "hlp.h"
bool display_init(bool preview);
void display_close(void);
void display_idle(const char *status);
void display_frame(const HudState *state);
bool display_save(const char *path);
void display_tick(void);
