// SPDX-License-Identifier: MIT
#include "config.h"
#include <string.h>
#include "hlp.h"

Settings settings={.show_eta=true, .brightness=100, .theme="auto", .label="Dẫn đường Waze", .revision=1};
static Settings draft;
static uint32_t tx, seen;
static const char *path;
enum SettingId {
    SHOW_ETA, BRIGHTNESS, THEME, OFFSET_X, LABEL, OFFSET_Y,
    MIRROR, ROTATE, INVERT, SPEED_OFFSET, FIXED, SETTING_COUNT
};
static const char *const keys[]={
    "show_eta","brightness","theme","offset_x","label","offset_y","mirror_hud",
    "rotate_display","invert_color","overspeed_offset","fixed_brightness"
};
static const char *const items[]={
    "{\"kind\":\"toggle\",\"label\":\"Hiện thời gian đến\"}",
    "{\"kind\":\"slider\",\"label\":\"Độ sáng\",\"min\":10,\"max\":100,\"step\":5}",
    "{\"kind\":\"selection\",\"label\":\"Giao diện\",\"options\":["
    "{\"value\":\"auto\",\"label\":\"Tự động\"},{\"value\":\"day\",\"label\":\"Ban ngày\"},"
    "{\"value\":\"night\",\"label\":\"Ban đêm\"}]}",
    "{\"kind\":\"integer\",\"label\":\"Hiệu chỉnh ngang\",\"min\":-20,\"max\":20}",
    "{\"kind\":\"text\",\"label\":\"Tên hiển thị\",\"maxLength\":20}",
    "{\"kind\":\"integer\",\"label\":\"Hiệu chỉnh dọc\",\"min\":-5,\"max\":5}",
    "{\"kind\":\"toggle\",\"label\":\"Phản chiếu HUD\"}",
    "{\"kind\":\"toggle\",\"label\":\"Xoay 180 độ\"}",
    "{\"kind\":\"toggle\",\"label\":\"Đảo màu\"}",
    "{\"kind\":\"slider\",\"label\":\"Ngưỡng tốc độ (km/h)\",\"min\":-10,\"max\":5,\"step\":1}",
    "{\"kind\":\"toggle\",\"label\":\"Cố định độ sáng\"}"
};

_Static_assert(SETTING_COUNT == G_N_ELEMENTS(keys), "incomplete HUD keys");
_Static_assert(G_N_ELEMENTS(keys) == G_N_ELEMENTS(items), "incomplete HUD schema");

static int64_t integer(json_object *obj, const char *key)
{
    json_object *v=json_object_object_get(obj,key);
    return json_object_is_type(v,json_type_int) ? json_object_get_int64(v) : -1;
}

static const char *text(json_object *v)
{
    if (!json_object_is_type(v,json_type_string)) return NULL;
    const char *s=json_object_get_string(v);
    if (strlen(s)!=(size_t)json_object_get_string_len(v) || !g_utf8_validate(s,-1,NULL))
        return NULL;
    for (const char *p=s; *p; p=g_utf8_next_char(p))
        if (g_unichar_iscntrl(g_utf8_get_char(p))) return NULL;
    return s;
}

static bool set_value(unsigned i, json_object *v)
{
    const char *s=text(v);
    int64_t n=json_object_is_type(v,json_type_int) ? json_object_get_int64(v) : -100;
    switch (i) {
    case SHOW_ETA:
        if (!json_object_is_type(v,json_type_boolean)) return false;
        draft.show_eta=json_object_get_boolean(v);
        break;
    case BRIGHTNESS:
        if (n<10 || n>100 || n%5) return false;
        draft.brightness=n;
        break;
    case THEME:
        if (!s || (strcmp(s,"auto") && strcmp(s,"day") && strcmp(s,"night"))) return false;
        strcpy(draft.theme,s);
        break;
    case OFFSET_X:
        if (n< -20 || n>20) return false;
        draft.offset=n;
        break;
    case LABEL:
        if (!s || g_utf8_strlen(s,-1)>20) return false;
        // Migrate the old built-in title, preserving user-defined names.
        strcpy(draft.label,!strcmp(s,"Road Relay") ? "Dẫn đường Waze" : s);
        break;
    case OFFSET_Y:
        if (n < -5 || n > 5) return false;
        draft.offset_y = n;
        break;
    case MIRROR: case ROTATE: case INVERT: case FIXED:
        if (!json_object_is_type(v,json_type_boolean)) return false;
        if (i == MIRROR) draft.mirror = json_object_get_boolean(v);
        if (i == ROTATE) draft.rotate = json_object_get_boolean(v);
        if (i == INVERT) draft.invert = json_object_get_boolean(v);
        if (i == FIXED) draft.fixed = json_object_get_boolean(v);
        break;
    case SPEED_OFFSET:
        if (n < -10 || n > 5) return false;
        draft.overspeed_offset = n;
        break;
    default: return false;
    }
    return true;
}

static json_object *value(const Settings *s, unsigned i)
{
    switch (i) {
    case SHOW_ETA: return json_object_new_boolean(s->show_eta);
    case BRIGHTNESS: return json_object_new_int(s->brightness);
    case THEME: return json_object_new_string(s->theme);
    case OFFSET_X: return json_object_new_int(s->offset);
    case LABEL: return json_object_new_string(s->label);
    case OFFSET_Y: return json_object_new_int(s->offset_y);
    case MIRROR: return json_object_new_boolean(s->mirror);
    case ROTATE: return json_object_new_boolean(s->rotate);
    case INVERT: return json_object_new_boolean(s->invert);
    case SPEED_OFFSET: return json_object_new_int(s->overspeed_offset);
    case FIXED: return json_object_new_boolean(s->fixed);
    default: return NULL;
    }
}

void config_load(void)
{
    path=g_getenv("BB_NAV_SETTINGS");
    if (!path) path="/var/lib/bb-nav/settings.json";
    if (!g_file_test(path,G_FILE_TEST_EXISTS)) return;
    json_object *obj=json_object_from_file(path);
    if (!obj) return;
    int64_t rev=integer(obj,"rev");
    bool ok=rev>0 && rev<=UINT32_MAX;
    bool legacy = json_object_object_get(obj,"offset") != NULL;
    draft = settings;
    for (unsigned i=0; ok && i<(legacy ? LABEL+1 : G_N_ELEMENTS(keys)); i++)
        ok=set_value(i,json_object_object_get(obj,legacy && i==OFFSET_X ? "offset" : keys[i]));
    if (legacy) draft.fixed = true;
    if (ok) {
        draft.revision=rev;
        settings=draft;
    }
    json_object_put(obj);
}

static bool save(void)
{
    g_autofree char *dir=g_path_get_dirname(path);
    if (g_mkdir_with_parents(dir,0700)) return false;
    json_object *obj=json_object_new_object();
    json_object_object_add(obj,"rev",json_object_new_int64(draft.revision));
    for (unsigned i=0; i<G_N_ELEMENTS(keys); i++)
        json_object_object_add(obj,keys[i],value(&draft,i));
    const char *data=json_object_to_json_string_ext(obj,JSON_C_TO_STRING_PLAIN);
    bool ok=g_file_set_contents_full(path,data,-1,G_FILE_SET_CONTENTS_CONSISTENT,0600,NULL);
    json_object_put(obj);
    return ok;
}

static void emit(GString *out, const char *kind, json_object *obj)
{
    json_object_object_add(obj,"v",json_object_new_int(1));
    json_object_object_add(obj,"t",json_object_new_string(kind));
    json_object_object_add(obj,"rev",json_object_new_int64(settings.revision));
    const char *line=json_object_to_json_string_ext(obj,JSON_C_TO_STRING_PLAIN);
    if (strlen(line)<HLP_LINE) g_string_append_printf(out,"%s\n",line);
    json_object_put(obj);
}

static void publish(GString *out)
{
    json_object *obj=json_object_new_object();
    json_object_object_add(obj,"count",json_object_new_int(G_N_ELEMENTS(keys)));
    json_object_object_add(obj,"title",json_object_new_string("Cấu hình thiết bị HUD"));
    emit(out,"cfg_begin",obj);
    for (unsigned i=0; i<G_N_ELEMENTS(keys); i++) {
        obj=json_tokener_parse(items[i]);
        json_object_object_add(obj,"id",json_object_new_string(keys[i]));
        json_object_object_add(obj,"value",value(&settings,i));
        emit(out,"cfg_item",obj);
    }
    emit(out,"cfg_end",json_object_new_object());
}

void config_cancel(void)
{
    tx=seen=0;
}

static void ack(GString *out, const char *error)
{
    json_object *obj=json_object_new_object();
    json_object_object_add(obj,"tx",json_object_new_int64(tx));
    json_object_object_add(obj,"ok",json_object_new_boolean(!error));
    if (error) json_object_object_add(obj,"error",json_object_new_string(error));
    emit(out,"cfg_ack",obj);
    config_cancel();
}

void config_message(json_object *obj, GString *out)
{
    const char *type=text(json_object_object_get(obj,"t"));
    if (!type || out->len>6000) return;
    if (!strcmp(type,"hi")) {
        config_cancel();
        publish(out);
        return;
    }
    int64_t id=integer(obj,"tx");
    if (id<=0 || id>UINT32_MAX) return;
    if (!strcmp(type,"cfg_set_begin")) {
        tx=id;
        seen=0;
        draft=settings;
        if (integer(obj,"rev")!=settings.revision || integer(obj,"count")!=(int)G_N_ELEMENTS(keys))
            ack(out,"Sai phiên bản hoặc số mục");
        return;
    }
    if (tx!=id) return;
    if (!strcmp(type,"cfg_set")) {
        const char *key=text(json_object_object_get(obj,"id"));
        unsigned i=0;
        while (i<G_N_ELEMENTS(keys) && g_strcmp0(keys[i],key)) ++i;
        if (i==G_N_ELEMENTS(keys) || (seen & (1u<<i)) ||
            !set_value(i,json_object_object_get(obj,"value"))) ack(out,"Mục không hợp lệ hoặc bị trùng");
        else seen|=1u<<i;
    } else if (!strcmp(type,"cfg_set_commit")) {
        if (seen!=(1u<<G_N_ELEMENTS(keys))-1) {
            ack(out,"Thiếu mục cài đặt");
            return;
        }
        if (++draft.revision==0) draft.revision=1;
        if (!save()) {
            ack(out,"Không lưu được cài đặt");
            return;
        }
        settings=draft;
        ack(out,NULL);
    }
}
