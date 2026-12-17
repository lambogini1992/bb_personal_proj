// SPDX-License-Identifier: GPL-3.0-only
// WazeHUD protocol port for json-c and GLib. See wazehud/NOTICE.
#include "hlp.h"
#include "config.h"
#include <glib.h>
#include <json-c/json.h>
#include <string.h>
#include <math.h>

// HLP/1 uses LF-delimited UTF-8. Lanes are an explicit opt-in.
#define HUD_DECLARATION(mode, rate) \
    "{\"v\":1,\"t\":\"dev\",\"name\":\"" HUD_NAME "\",\"fw\":\"2.1.0\",\"transport\":\"" mode "\",\"proto\":[1]," \
    "\"disp\":{\"w\":480,\"h\":320,\"color\":1}," \
    "\"can\":[\"speed\",\"limit\",\"turn\",\"lanes\",\"street\",\"eta\",\"avgzone\",\"alerts\",\"device_config\"]," \
    "\"want\":{\"rate\":" rate ",\"fields\":[\"nav\",\"spd\",\"lim\",\"over\",\"trn\"," \
    "\"trn2\",\"dst\",\"exit\",\"lan\",\"st\",\"st2\",\"eta\",\"rmin\",\"rm\",\"rkm\"," \
    "\"avg\",\"avgL\",\"avgR\",\"avgP\",\"alr\",\"alrD\",\"alrV\",\"alrS\",\"alrM\",\"alrs\"]}}\n"
const char declaration[] = HUD_DECLARATION("ble", "4");
const char spp_declaration[] = HUD_DECLARATION("spp", "8");
_Static_assert(sizeof(spp_declaration) <= HLP_LINE+1, "SPP declaration too long");
const char pong[] = "{\"v\":1,\"t\":\"pong\"}\n";
_Static_assert(sizeof(declaration) <= HLP_LINE+1, "HLP declaration too long");

static int64_t number(json_object *obj, const char *name, int64_t fallback)
{
    json_object *v = json_object_object_get(obj, name);
    return json_object_is_type(v, json_type_int) ? json_object_get_int64(v) : fallback;
}

static int field(json_object *obj, const char *name, int max, int missing)
{
    int64_t n = number(obj, name, missing);
    return n >= 0 && n <= max ? (int)n : missing;
}

static const char *string_field(json_object *obj, const char *name)
{
    json_object *v = json_object_object_get(obj, name);
    if (!json_object_is_type(v, json_type_string)) return "";
    const char *s = json_object_get_string(v);
    if (strlen(s) != (size_t)json_object_get_string_len(v) || !g_utf8_validate(s, -1, NULL)) return "";
    for (const char *q = s; *q; ++q) if ((unsigned char)*q < 32) return "";
    return s;
}

static bool lanes(HudState *s, json_object *array)
{
    if (!json_object_is_type(array, json_type_array)) return false;
    size_t length = json_object_array_length(array);
    if (length > MAX_LANES) return false;
    for (size_t i = 0; i < length; i++) {
        json_object *pair = json_object_array_get_idx(array, i);
        if (!json_object_is_type(pair, json_type_array) || json_object_array_length(pair) != 2) return false;
        json_object *a = json_object_array_get_idx(pair, 0);
        json_object *b = json_object_array_get_idx(pair, 1);
        if (!json_object_is_type(a, json_type_int) || !json_object_is_type(b, json_type_int)) return false;
        int64_t allowed = json_object_get_int64(a), selected = json_object_get_int64(b);
        if (allowed <= 0 || allowed > 255 || selected < 0 || (selected & ~allowed)) return false;
        s->lanes[i].allowed = allowed;
        s->lanes[i].selected = selected;
    }
    s->count = length;
    return true;
}

void hlp_clear_lanes(HlpParser *p)
{
    p->count = 0;
    p->moving_ms = 0;
    p->checked_ms = 0;
}

static void update_lanes(HlpParser *p, HudState *s, json_object *array, int64_t now)
{
    // An invalid row cannot be shortened without changing lane positions.
    if (!s->navigating || (array && !lanes(s, array))) {
        hlp_clear_lanes(p);
        return;
    }
    if (s->count) {
        memcpy(p->lanes, s->lanes, sizeof p->lanes);
        p->count = s->count;
        p->moving_ms = 0;
    } else if (p->count) {
        if (p->last_turn != s->turn || now - p->checked_ms >= 3000) {
            hlp_clear_lanes(p);
            return;
        }
        if (s->speed >= 25) p->moving_ms += CLAMP(now - p->checked_ms, 0, 1000);
        if (p->moving_ms >= 15000) {
            hlp_clear_lanes(p);
            return;
        }
        s->count = p->count;
        memcpy(s->lanes, p->lanes, sizeof s->lanes);
    }
    p->last_turn = s->turn;
    p->checked_ms = now;
}

static Alert read_alert(json_object *obj, bool list)
{
    Alert a = {
        .kind = field(obj, list ? "k" : "alr", INT_MAX, 0),
        .distance = field(obj, list ? "d" : "alrD", 100000000, -1),
        .value = field(obj, list ? "v" : "alrV", 999, 0),
        .delay = -1
    };
    if (a.kind == 6) {
        a.severity = field(obj, list ? "s" : "alrS", 5, 0);
        a.delay = field(obj, list ? "m" : "alrM", 999, -1);
    }
    return a;
}

static int priority(Alert a)
{
    int k = a.kind;
    if (k == 8) return 100; // Speed reduction
    if (k == 9 || k == 10 || k == 22 || (k >= 25 && k <= 39) ||
        (k >= 65 && k <= 74)) return 90;
    if (k == 4 || k == 5 || k == 7) return 70;
    if (k == 75 || k == 2 || k == 3 || (k >= 40 && k <= 46))
        return a.distance >= 0 && a.distance <= 250 ? 60 : k == 75 ? 20 : 10;
    return k == 6 ? 50 : 30;
}

static bool before(Alert a, Alert b)
{
    if (priority(a) != priority(b)) return priority(a) > priority(b);
    if (a.distance != b.distance)
        return a.distance >= 0 && (b.distance < 0 || a.distance < b.distance);
    return a.kind == 8 && b.kind == 8 && a.value > b.value;
}

static void add_alert(HudState *s, Alert a)
{
    if (!a.kind || s->alert_count == G_N_ELEMENTS(s->alerts)) return;
    for (unsigned i = 0; i < s->alert_count; ++i) {
        Alert b = s->alerts[i];
        if (a.kind == b.kind && a.distance == b.distance && a.value == b.value &&
            a.severity == b.severity && a.delay == b.delay) return;
    }
    unsigned pos = s->alert_count++;
    while (pos && before(a, s->alerts[pos-1])) {
        s->alerts[pos] = s->alerts[pos-1];
        --pos;
    }
    s->alerts[pos] = a;
}

static void read_alerts(HudState *s, json_object *obj)
{
    json_object *list = json_object_object_get(obj, "alrs");
    if (json_object_is_type(list, json_type_array)) {
        for (size_t i = 0; i < json_object_array_length(list) && s->alert_count < 4; ++i) {
            json_object *item = json_object_array_get_idx(list, i);
            if (json_object_is_type(item, json_type_object)) add_alert(s, read_alert(item, true));
        }
    }
    if (!s->alert_count) add_alert(s, read_alert(obj, false));
    if (field(obj, "avg", 1, 0)) {
        s->zone_progress = field(obj, "avgP", 100, -1);
        s->zone_speed = field(obj, "avgR", 999, 0);
        add_alert(s, (Alert){.kind=9, .distance=field(obj,"avgL",100000000,-1), .delay=-1});
    }
}

static int remaining_metres(json_object *obj)
{
    int exact = field(obj, "rm", 100000000, -1);
    if (exact >= 0) return exact;
    json_object *km = json_object_object_get(obj, "rkm");
    if (!json_object_is_type(km, json_type_double) && !json_object_is_type(km, json_type_int))
        return -1;
    double value = json_object_get_double(km);
    return value >= 0 && value <= 100000 ? (int)lround(value * 1000) : -1;
}

static void street_name(HudState *s, const char *street)
{
    static const char *const prefixes[] = {
        "Tiếp tục đi thẳng", "tiếp tục đi thẳng", "TIẾP TỤC ĐI THẲNG"
    };
    for (unsigned i = 0; i < G_N_ELEMENTS(prefixes); ++i) {
        if (g_str_has_prefix(street, prefixes[i])) {
            const char *shorter = "Đi thẳng";
            strcpy(s->street, shorter);
            g_utf8_strncpy(s->street + strlen(shorter), street + strlen(prefixes[i]), 36);
            return;
        }
    }
    g_utf8_strncpy(s->street, street, 40);
}

static bool config_supported(json_object *obj)
{
    json_object *caps = json_object_object_get(obj, "caps");
    if (!json_object_is_type(caps, json_type_array)) return false;
    for (size_t i = 0; i < json_object_array_length(caps); ++i) {
        json_object *cap = json_object_array_get_idx(caps, i);
        if (json_object_is_type(cap, json_type_string) &&
            json_object_get_string_len(cap) == (int)sizeof("device_config")-1 &&
            !strcmp(json_object_get_string(cap), "device_config")) return true;
    }
    return false;
}

static void message(HlpParser *p, json_object *obj, HlpConsumer consume, GString *responses)
{
    if (!json_object_is_type(obj, json_type_object) || number(obj, "v", 0) != 1) return;
    const char *type = string_field(obj, "t");
    int64_t now = g_get_monotonic_time() / 1000;
    if (!strcmp(type, "ping")) consume(PING, NULL);
    else if (!strcmp(type, "error")) {
        g_warning("Waze HUD Link error: %.64s", string_field(obj, "code"));
    } else if (!strcmp(type, "bye")) {
        *p = (HlpParser){0};
        consume(BYE, NULL);
    } else if (!strcmp(type, "hi")) {
        int64_t id = number(obj, "sess", 0);
        if (id < 0 || id > UINT32_MAX ||
            (json_object_object_get(obj,"proto") && number(obj,"proto",0) != 1)) return;
        if (!p->has_session || id != p->session) {
            if (p->has_session || p->has_time) consume(SESSION, NULL);
            *p = (HlpParser){.has_session=true, .session=id};
        }
        int64_t epoch = number(obj, "unix", 0);
        int64_t tz = CLAMP(number(obj, "tz", 0), -840, 840);
        if (epoch > 0 && epoch <= 253402300799LL) {
            p->has_clock = true;
            p->clock_offset = epoch + 60*tz - now/1000;
        }
        p->config = config_supported(obj);
        config_cancel();
        if (responses && p->config) config_message(obj,responses);
    } else if (!strncmp(type,"cfg_set",7)) {
        if (responses && p->config) config_message(obj,responses);
    } else if (!strcmp(type, "s")) {
        int64_t ts = number(obj, "ts", -1);
        if (json_object_object_get(obj,"ts") && ts < 0) return;
        if (ts >= 0 && p->has_time) {
            if (p->timestamp <= UINT32_MAX && ts <= UINT32_MAX) {
                uint32_t elapsed = (uint32_t)ts - (uint32_t)p->timestamp;
                if (!elapsed || elapsed > INT32_MAX) return;
            } else if (ts <= p->timestamp) return;
        }
        if (ts >= 0) {
            p->timestamp = ts;
            p->has_time = true;
        }
        HudState s = {
            .speed = field(obj, "spd", 999, -1), .limit = field(obj, "lim", 999, 0),
            .navigating = field(obj, "nav", 1, 0), .over = field(obj, "over", 1, 0),
            .turn = field(obj, "trn", 20, 0), .distance = field(obj, "dst", 100000000, -1),
            .exit_number = field(obj, "exit", 99, 0), .then_turn = field(obj, "trn2", 20, 0),
            .remaining = remaining_metres(obj), .minutes = field(obj,"rmin",9999,0),
            .zone_progress = -1, .local_minute = -1
        };
        if (p->has_clock)
            s.local_minute = ((now/1000 + p->clock_offset) % 86400 + 86400) % 86400 / 60;
        const char *street = string_field(obj, "st2");
        if (!*street || !s.navigating) street = string_field(obj, "st");
        street_name(&s, street);
        const char *eta = string_field(obj, "eta");
        if (strlen(eta)<sizeof s.eta) strcpy(s.eta,eta);
        read_alerts(&s, obj);
        update_lanes(p, &s, json_object_object_get(obj, "lan"), now);
        consume(STATE, &s);
    }
}

void hlp_feed(HlpParser *p, const uint8_t *data, size_t len, HlpConsumer consume, GString *responses)
{
    for (size_t i = 0; i < len; i++) {
        if (data[i] != '\n') {
            if (p->used >= HLP_LINE - 1 || !data[i]) p->dropping = true;
            if (!p->dropping) p->line[p->used++] = data[i];
            continue;
        }
        if (!p->dropping && p->used) {
            if (p->line[p->used-1] == '\r') p->used--;
            p->line[p->used] = 0;
            json_tokener *tok = json_tokener_new_ex(12);
            json_tokener_set_flags(tok, JSON_TOKENER_STRICT | JSON_TOKENER_VALIDATE_UTF8);
            json_object *obj = json_tokener_parse_ex(tok, p->line, p->used + 1);
            if (obj) {
                message(p, obj, consume, responses);
                json_object_put(obj);
            }
            json_tokener_free(tok);
        }
        p->used = 0;
        p->dropping = false;
    }
}
