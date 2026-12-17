/* SPDX-License-Identifier: MIT */
#pragma once
#include <stdint.h>
#include <glib.h>
#include <stddef.h>
#include <stdbool.h>

#define HLP_SERVICE "8a7e0001-4d6e-4c48-9a9d-484c504c0001"
#define HLP_TX      "8a7e0002-4d6e-4c48-9a9d-484c504c0001"
#define HLP_RX      "8a7e0003-4d6e-4c48-9a9d-484c504c0001"
#define HLP_CAPS "8a7e0004-4d6e-4c48-9a9d-484c504c0001"
#define HUD_NAME "WazeHUD"
#define MAX_LANES 12
#define HLP_LINE 512

typedef struct { uint8_t allowed, selected; } Lane;
typedef struct {
    int kind, distance, value, severity, delay;
} Alert;

typedef struct {
    int speed, limit, turn, then_turn, distance, exit_number;
    bool navigating, over;
    char street[161], eta[16];
    int remaining, minutes, local_minute;
    unsigned count;
    Lane lanes[MAX_LANES];
    Alert alerts[5]; // Up to four Waze alerts plus an active no-passing zone.
    unsigned alert_count;
    int zone_progress, zone_speed;
} HudState;

typedef struct {
    char line[HLP_LINE];
    size_t used;
    bool dropping, has_session, has_time, has_clock, config;
    uint32_t session;
    int64_t timestamp, clock_offset;
    Lane lanes[MAX_LANES];
    unsigned count;
    int64_t checked_ms, moving_ms;
    int last_turn;
} HlpParser;

void hlp_clear_lanes(HlpParser *p);
typedef enum { STATE, PING, SESSION, BYE } HlpEvent;
typedef void (*HlpConsumer)(HlpEvent event, const HudState *state);
void hlp_feed(HlpParser *p, const uint8_t *data, size_t len, HlpConsumer consume, GString *responses);
extern const char declaration[];
extern const char spp_declaration[];
extern const char pong[];
