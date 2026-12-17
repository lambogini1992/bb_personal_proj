/* SPDX-License-Identifier: MIT */
#include "hlp.h"
#include <assert.h>
#include <string.h>

static HlpParser parser = {0};
static HudState state = {0};
static unsigned frames = 0;
static gint64 now = 1000000;

gint64 __wrap_g_get_monotonic_time(void) { return now; }

static void collect(HlpEvent e, const HudState *s)
{
    if (e == STATE) {
        ++frames;
        state = *s;
    }
}

static void send_line(const char *line)
{
    hlp_feed(&parser, (const uint8_t *)line, strlen(line), collect, NULL);
}

#define SNAP(fields) send_line("{\"v\":1,\"t\":\"s\",\"nav\":1," fields "}\n")

int main(void)
{
    send_line("{\"v\":1,\"t\":\"hi\",\"unix\":86400,\"tz\":420,\"sess\":1}\n");
    SNAP("\"ts\":4294967290,\"trn\":3,\"trn2\":2,\"rm\":820,\"rkm\":1.2,"
         "\"st2\":\"Tiếp tục đi thẳng về phía Bắc\",\"lan\":[[1,0],[17,16]]");
    assert(state.local_minute == 420 && state.remaining == 820 && state.then_turn == 2);
    assert(strcmp(state.street, "Đi thẳng về phía Bắc") == 0 && state.count == 2);
    SNAP("\"ts\":5,\"trn\":3,\"rkm\":1.2,\"lan\":[]");
    assert(frames == 2 && state.remaining == 1200 && state.count == 2);
    SNAP("\"ts\":5");
    SNAP("\"ts\":4294967289");
    assert(frames == 2);
    for (int i=0; i<20; ++i) {
        now += 1000000;
        SNAP("\"trn\":3,\"spd\":24");
        assert(state.count == 2);
    }
    for (int i=1; i<=15; ++i) {
        now += 1000000;
        SNAP("\"trn\":3,\"spd\":25");
        assert(state.count == (i<15 ? 2 : 0));
    }
    SNAP("\"trn\":3,\"lan\":[[1,1]]");
    SNAP("\"trn\":2");
    assert(!state.count);
    SNAP("\"trn\":2,\"lan\":[[17,1]]");
    SNAP("\"trn\":2,\"lan\":[[1,1],[1,8]]");
    assert(!state.count);
    SNAP("\"trn\":2,\"lan\":[[1,1]]");
    send_line("{\"v\":1,\"t\":\"hi\",\"sess\":2}\n");
    SNAP("\"ts\":1,\"trn\":2");
    assert(!state.count && state.local_minute == -1);
    SNAP("\"alr\":1,\"alrs\":[{\"k\":6,\"s\":4,\"m\":7},{\"k\":8,\"d\":80,\"v\":40},"
         "{\"k\":8,\"d\":80,\"v\":60},{\"k\":8,\"d\":80,\"v\":60}],"
         "\"avg\":1,\"avgL\":640,\"avgP\":38,\"avgR\":50");
    assert(state.alert_count == 4 && state.alerts[0].value == 60 && state.alerts[1].value == 40);
    assert(state.alerts[2].kind == 9 && state.alerts[2].distance == 640);
    assert(state.zone_progress == 38 && state.zone_speed == 50);
    assert(state.alerts[3].severity == 4 && state.alerts[3].delay == 7);
    SNAP("\"alr\":6,\"alrM\":12,\"alrS\":5,\"alrs\":[]");
    assert(state.alert_count == 1 && state.alerts[0].delay == 12 && state.alerts[0].severity == 5);
    SNAP("\"alrs\":[{\"k\":2,\"d\":251},{\"k\":6}]");
    assert(state.alerts[0].kind == 6);
    SNAP("\"alrs\":[{\"k\":2,\"d\":250},{\"k\":6}]");
    assert(state.alerts[0].kind == 2);
    SNAP("\"spd\":0");
    assert(!state.alert_count && state.speed == 0 && state.zone_progress == -1);
    return 0;
}
