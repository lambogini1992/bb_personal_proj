// SPDX-License-Identifier: GPL-3.0-only
// LVGL Road Relay with WazeHUD alert icons and display settings. See wazehud/NOTICE.
#include "display.h"
#include "config.h"
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/kd.h>
#include <linux/vt.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <glib.h>
#include <lvgl.h>
#include <src/draw/lv_draw_triangle.h>
#include <src/libs/freetype/lv_freetype.h>

enum { W = 480, H = 320 };
static uint32_t buffer[W * 32], preview[W * H];
static uint8_t *output;
static size_t pitch, map_size;
static int vt = -1;
static struct vt_stat old_vt;
static lv_obj_t *root, *title, *shade, *live, *idle, *message, *indicator;
static lv_obj_t *turn, *distance, *road, *directions, *guidance, *hint;
static lv_obj_t *sign, *limit, *alert, *alert_dist, *speed, *units;
static uint32_t turn_buf[92*96], lanes_buf[300*84];
static HudState prev;
static bool shown = false;
static lv_obj_t *lane_title = NULL, *following = NULL, *trip = NULL, *pictogram = NULL;
static int minute = -1;
static lv_font_t *small = NULL, *caption = NULL, *body = NULL, *heading = NULL, *large = NULL;

// The built-in Montserrat subsets lack Vietnamese vowels with tone marks.
static bool load_fonts(void)
{
    const char *path = getenv("BB_NAV_FONT");
    if (!path) path = "/usr/share/fonts/ttf/LiberationSans-Bold.ttf";
    lv_font_t **fonts[] = {&small, &caption, &body, &heading, &large};
    const unsigned sizes[] = {13, 15, 18, 20, 24};
    for (unsigned i=0; i<G_N_ELEMENTS(fonts); ++i) {
        *fonts[i] = lv_freetype_font_create(path, LV_FREETYPE_FONT_RENDER_MODE_BITMAP,
                                            sizes[i], LV_FREETYPE_FONT_STYLE_NORMAL);
        if (!*fonts[i]) {
            fprintf(stderr,"Cannot load HUD font %s at %u px\n",path,sizes[i]);
            return false;
        }
    }
    return true;
}
extern const uint8_t hud_icons[];
enum { ICON_WIDTH = 44, ICON_INDEX_BYTES = 76 };

static uint32_t clock_ms(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)(now.tv_sec * 1000ULL + now.tv_nsec / 1000000);
}

static void flush(lv_display_t *disp, const lv_area_t *area, uint8_t *src)
{
    size_t bytes = lv_area_get_width(area) * 4;
    bool flip_x = settings.mirror != settings.rotate;
    for (int y = area->y1; y <= area->y2; y++, src += bytes) {
        int row = settings.rotate ? H-1-y : y;
        uint32_t *dst = (uint32_t *)(output + row * pitch);
        if (!flip_x && !settings.invert) {
            memcpy(dst + area->x1, src, bytes);
            continue;
        }
        const uint32_t *pixels = (const uint32_t *)src;
        for (int x = area->x1; x <= area->x2; ++x)
            dst[flip_x ? W-1-x : x] = pixels[x-area->x1] ^ (settings.invert ? 0xffffff : 0);
    }
    lv_display_flush_ready(disp);
}

static bool open_fb(void)
{
    struct fb_var_screeninfo v;
    struct fb_fix_screeninfo f;
    int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (fd < 0) return false;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &f) ||
        v.xres != W || v.yres != H || v.xoffset || v.yoffset ||
        v.bits_per_pixel != 32 || v.red.offset != 16 || v.green.offset != 8 ||
        v.blue.offset || f.line_length < W * 4 || f.smem_len < (size_t)f.line_length * H) {
        close(fd);
        return false;
    }
    pitch = f.line_length;
    output = mmap(NULL, f.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (output == MAP_FAILED) return false;
    map_size = f.smem_len;
    vt = open("/dev/tty2", O_RDWR | O_NOCTTY | O_CLOEXEC);
    return vt >= 0 && !ioctl(vt, VT_GETSTATE, &old_vt) &&
           !ioctl(vt, VT_ACTIVATE, 2) && !ioctl(vt, VT_WAITACTIVE, 2) &&
           !ioctl(vt, KDSETMODE, KD_GRAPHICS);
}

void display_close(void)
{
    if (vt >= 0) {
        ioctl(vt, KDSETMODE, KD_TEXT);
        if (old_vt.v_active) ioctl(vt, VT_ACTIVATE, old_vt.v_active);
        close(vt);
    }
    if (map_size) munmap(output, map_size);
}

static lv_obj_t *panel(lv_obj_t *parent, int x, int y, int w, int h, int color, int radius)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius, 0);
    return o;
}

static lv_obj_t *label(lv_obj_t *parent, int x, int y, const char *s,
                       const lv_font_t *font, int color)
{
    lv_obj_t *o = lv_label_create(parent);
    lv_obj_set_style_text_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_text_font(o, font, 0);
    lv_label_set_text(o, s);
    lv_obj_set_pos(o, x, y);
    return o;
}


enum { WHITE=0xf9fbff, MINT=0x79f3c2, MUTED=0x8194aa, SLATE=0x293a50, GOLD=0xffca68 };

static lv_obj_t *card(const char *title, int x, int y, int w, int h)
{
    lv_obj_t *o = panel(live, x, y, w, h, 0x152738, 10);
    label(o, 9, 5, title, caption, 0xa9d2e5);
    return panel(o, 0, 27, w, h-31, SLATE, 0);
}

static lv_obj_t *canvas(lv_obj_t *parent, void *buf, int w, int h)
{
    lv_obj_t *o = lv_canvas_create(parent);
    lv_canvas_set_buffer(o, buf, w, h, LV_COLOR_FORMAT_XRGB8888);
    return o;
}

static void segment(lv_layer_t *l, int x1, int y1, int x2, int y2, int width, int color)
{
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.p1 = (lv_point_precise_t){x1,y1};
    line.p2 = (lv_point_precise_t){x2,y2};
    line.width = width;
    line.round_start = line.round_end = 1;
    line.color = lv_color_hex(color);
    lv_draw_line(l, &line);
}

static void tip(lv_layer_t *l, int x, int y, int dx, int dy, int length, int color)
{
    float scale = length / hypotf(dx,dy);
    int u = lroundf(scale*dx), v = lroundf(scale*dy);
    lv_draw_triangle_dsc_t head;
    lv_draw_triangle_dsc_init(&head);
    head.bg_color = lv_color_hex(color);
    head.bg_opa = LV_OPA_COVER;
    head.p[0] = (lv_point_precise_t){x,y};
    head.p[1] = (lv_point_precise_t){x-u-v*3/4,y-v+u*3/4};
    head.p[2] = (lv_point_precise_t){x-u+v*3/4,y-v-u*3/4};
    lv_draw_triangle(l,&head);
}

static void maneuver(int code)
{
    lv_layer_t l;
    lv_canvas_fill_bg(turn,lv_color_hex(SLATE),LV_OPA_COVER);
    lv_canvas_init_layer(turn,&l);
    if (code == 1) {
        segment(&l,46,83,46,28,15,WHITE);
        tip(&l,46,5,0,-1,30,WHITE);
    } else if (code == 2 || code == 3) {
        int x = code==3 ? 22 : 70, d = code==3 ? 1 : -1;
        segment(&l,x,82,x,36,16,WHITE);
        segment(&l,x,36,x+37*d,36,16,WHITE);
        tip(&l,x+66*d,36,d,0,33,WHITE);
    } else if (code == 8 || code == 9) {
        int d = code==9 ? 1 : -1;
        lv_draw_arc_dsc_t arc;
        lv_draw_arc_dsc_init(&arc);
        arc.center=(lv_point_t){46,43};
        arc.start_angle=180; arc.end_angle=360; arc.radius=33;
        arc.width=13; arc.color=lv_color_hex(WHITE);
        lv_draw_arc(&l,&arc);
        segment(&l,46-d*26,43,46-d*26,82,13,WHITE);
        segment(&l,46+d*26,43,46+d*26,58,13,WHITE);
        tip(&l,46+d*26,80,0,1,24,WHITE);
    } else if (code==10 || code==11 || code==12 || code==19 || code==20) {
        lv_draw_arc_dsc_t arc;
        lv_draw_arc_dsc_init(&arc);
        arc.center=(lv_point_t){46,46};
        arc.start_angle=0; arc.end_angle=360; arc.radius=24;
        arc.width=9; arc.color=lv_color_hex(WHITE);
        lv_draw_arc(&l,&arc);
        segment(&l,46,68,46,86,10,WHITE);
        if (code==11) tip(&l,1,46,-1,0,23,WHITE);
        if (code==12) tip(&l,91,46,1,0,23,WHITE);
        if (code==19) tip(&l,46,1,0,-1,23,WHITE);
        if (code==20) tip(&l,24,76,0,1,21,WHITE);
    } else if (code==17) {
        segment(&l,20,12,20,85,8,WHITE);
        for (int i=0;i<4;i++)
            segment(&l,25,14+i*9,75,14+i*9,10,MINT);
    } else if (code>=4 && code<=16) {
        int d = (code==5 || code==7 || code==14 || code==16) ? 1 : -1;
        int x = 46-23*d;
        bool sharp = code==6 || code==7;
        int y = sharp ? 19 : 57;
        if (code>=13) segment(&l,x,58,x,10,9,MUTED);
        segment(&l,x,82,x,y,13,WHITE);
        segment(&l,x,y,x+37*d,y+(sharp?28:-33),13,WHITE);
        tip(&l,x+55*d,y+(sharp?44:-50),d,sharp?1:-1,27,WHITE);
    }
    lv_canvas_finish_layer(turn,&l);
}

static void lane_row(const HudState *s)
{
    static const int dx[]={0,-1,-1,-1,1,1,1,-1}, dy[]={-1,-1,0,1,-1,0,1,1};
    lv_layer_t l;
    lv_canvas_fill_bg(guidance,lv_color_hex(SLATE),LV_OPA_COVER);
    lv_canvas_init_layer(guidance,&l);
    for (unsigned i=0;i<s->count;i++) {
        int step=300/s->count, cx=(2*i+1)*150/s->count;
        int size=MIN(27,step/2-2), thickness=MAX(3,size/4);
        int sel=s->lanes[i].selected, mask=s->lanes[i].allowed;
        if (!mask) continue;
        for (int pass=0;pass<=1;pass++) {
            for (int j=0;j<8;j++) {
                if (!(mask & (1<<j)) || !!(sel & (1<<j))!=pass) continue;
                int color=pass?MINT:MUTED;
                int x=cx, y=42;
                if (j==7) {
                    x+=size/2;
                    segment(&l,x,68,x,23,thickness,color);
                    segment(&l,x,23,cx-size/2,23,thickness,color);
                    segment(&l,cx-size/2,23,cx-size/2,43,thickness,color);
                    tip(&l,cx-size/2,54,0,1,MIN(size,15),color);
                    continue;
                }
                if ((mask & (mask-1))==0 && dx[j]) x -= dx[j]*size/3;
                segment(&l,x,68,x,y,thickness,color);
                int ex=cx+dx[j]*size, ey=y+dy[j]*(dx[j]?size:30);
                int head=MIN(size-1,15);
                segment(&l,x,y,ex-dx[j]*head/2,ey-dy[j]*head/2,thickness,color);
                tip(&l,ex,ey,dx[j],dy[j],head,color);
            }
        }
    }
    lv_canvas_finish_layer(guidance,&l);

}

static const char *alert_name(unsigned n)
{
    // HLP/1 alert codes 0..81 in wire order.
    static const char *const names[] = {
        "", "Cảnh sát giao thông", "Camera tốc độ", "Camera đèn đỏ", "Nguy hiểm",
        "Tai nạn", "Ùn tắc", "Đường đóng", "Giảm tốc độ", "Cấm vượt",
        "Hết cấm vượt", "Giao cắt đường sắt", "Trạm thu phí", "Xe dừng trên làn", "Đang thi công",
        "Ổ gà", "Thời tiết xấu", "Làn bị chặn", "Đường nguy hiểm", "Lối ra cao tốc",
        "Trạm dừng nghỉ", "Điểm dừng nghỉ", "Hết giới hạn tốc độ", "Khu đông dân cư", "Hết khu đông dân cư",
        "Hết lệnh cấm", "Cấm ô tô", "Cấm xe máy", "Cấm rẽ trái", "Cấm rẽ phải",
        "Cấm quay đầu", "Cấm đi thẳng", "Chỉ đi thẳng", "Chỉ rẽ phải", "Chỉ rẽ trái",
        "Làn ô tô", "Làn xe máy", "Đường một chiều", "Đường cấm", "Cấm rẽ và quay đầu",
        "Camera điện thoại", "Camera mô hình", "Camera dây an toàn", "Camera khoảng cách", "Camera làn xe buýt",
        "Camera tiếng ồn", "Camera biển dừng", "Động vật", "Chướng ngại vật", "Xác động vật",
        "Ngập nước", "Sương mù", "Mưa đá", "Tuyết rơi", "Đường đóng băng",
        "Đường trơn", "Gờ giảm tốc", "Trường học", "Nhập làn", "Cua gấp",
        "Đường phân nhánh", "Đèn tín hiệu hỏng", "Người đi xe đạp", "Xe ưu tiên", "Cảnh báo an ninh",
        "Cấm đi thẳng và rẽ phải", "Cấm rẽ trái và quay đầu", "Cấm đi thẳng và rẽ trái",
        "Cấm rẽ trái và phải", "Ô tô cấm rẽ trái và quay đầu", "Ô tô cấm rẽ phải và quay đầu",
        "Cấm rẽ phải và quay đầu", "Ô tô cấm rẽ trái", "Ô tô cấm rẽ phải", "Ô tô cấm quay đầu",
        "Đèn giao thông", "Hết làn trái", "Hết làn phải", "Lề đường hẹp", "Cầu hẹp",
        "Vạch nổi qua đường", "Vạch qua đường"
    };
    _Static_assert(G_N_ELEMENTS(names)==82, "HLP alert table incomplete");
    return n<G_N_ELEMENTS(names)?names[n]:"Cảnh báo";
}

static void format_distance(char *buf, size_t cap, int metres)
{
    if (metres<0) *buf=0;
    else if (metres<1000) snprintf(buf,cap,"%d m",metres);
    else if (metres<100000) snprintf(buf,cap,"%d,%d km",metres/1000,metres/100%10);
    else snprintf(buf,cap,"%d km",metres/1000);
}

static int daylight_percent(int m)
{
    if (m < 0) return 100;
    if (m < 300 || m >= 1140) return 20;
    if (m < 360) return 20 + ((m-300)*80 + 30)/60;
    if (m < 1050) return 100;
    return 100 - ((m-1050)*80 + 45)/90;
}

static void apply_settings(void)
{
    static uint32_t revision = 0;
    static int last_light = -1;
    int light = settings.brightness;
    if (!settings.fixed && !strcmp(settings.theme,"auto"))
        light = MAX(10, light * daylight_percent(minute) / 100);
    if (!strcmp(settings.theme,"night")) light = MAX(10,light*65/100);
    if (revision==settings.revision && last_light==light) return;
    revision=settings.revision;
    last_light=light;
    lv_label_set_text(title,settings.label);
    lv_obj_set_pos(root,settings.offset,settings.offset_y);
    if (!strcmp(settings.theme,"day")) lv_obj_set_style_bg_color(root,lv_color_hex(0x21425e),0);
    else lv_obj_set_style_bg_color(root,lv_color_hex(0x081521),0);
    lv_obj_set_style_bg_opa(shade,255-light*255/100,0);
    lv_obj_invalidate(lv_screen_active());
}

bool display_init(bool save)
{
    if (save) {
        output = (uint8_t *)preview;
        pitch = W * 4;
    } else if (!open_fb()) return false;

    lv_init();
    if (!load_fonts()) return false;
    lv_tick_set_cb(clock_ms);
    lv_display_t *disp = lv_display_create(W, H);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_XRGB8888);
    lv_display_set_flush_cb(disp, flush);
    lv_display_set_buffers(disp, buffer, NULL, sizeof buffer, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_obj_set_style_bg_color(lv_screen_active(),lv_color_hex(0),0);
    root = panel(lv_screen_active(), 0, 0, W, H, 0x081521, 0);
    label(root, 12, 9, LV_SYMBOL_GPS, &lv_font_montserrat_18, 0x68e5ff);
    indicator = label(root, 0, 0, "", caption, 0x7bf5c2);
    live = panel(root, 0, 38, W, 282, 0x081521, 0);

    lv_obj_t *next = card("HƯỚNG ĐI",10,0,300,144);
    following=label(lv_obj_get_parent(next),0,0,"",caption,MINT);
    lv_obj_align(following,LV_ALIGN_TOP_RIGHT,-9,5);
    turn=canvas(next,turn_buf,92,96);
    lv_obj_set_pos(turn,4,8);
    distance=label(next,101,10,"",&lv_font_montserrat_28,WHITE);
    title=label(root,40,7,"",heading,0x68e5ff);
    lv_obj_set_size(title,194,26);
    lv_label_set_long_mode(title,LV_LABEL_LONG_DOT);
    road=label(next,102,49,"",heading,WHITE);
    lv_obj_set_size(road,194,53);
    lv_label_set_long_mode(road,LV_LABEL_LONG_DOT);
    directions=card("LÀN ĐƯỜNG",10,154,300,118);
    lane_title=lv_obj_get_child(lv_obj_get_parent(directions),0);
    trip=label(lv_obj_get_parent(directions),0,0,"",caption,0xa9d2e5);
    lv_obj_align(trip,LV_ALIGN_TOP_RIGHT,-9,5);
    guidance=canvas(directions,lanes_buf,300,84);
    hint=label(directions,0,0,"Chưa có chỉ dẫn làn đường",body,0xa9bfd6);
    lv_obj_set_width(hint,284);
    lv_obj_set_style_text_align(hint,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_center(hint);
    lv_obj_t *right=card("BIỂN BÁO",320,0,150,132);
    pictogram=lv_canvas_create(right);
    lv_obj_add_flag(pictogram,LV_OBJ_FLAG_HIDDEN);
    sign=panel(right,0,0,90,90,0xf43f52,45);
    lv_obj_center(sign);
    lv_obj_center(panel(sign,0,0,76,76,WHITE,38));
    limit=label(sign,0,0,"",&lv_font_montserrat_28,0x101720);
    alert=label(right,0,0,"",caption,GOLD);
    lv_obj_set_width(alert,144);
    lv_obj_set_style_text_align(alert,LV_TEXT_ALIGN_CENTER,0);
    alert_dist=label(right,0,0,"",caption,WHITE);
    lv_obj_t *gauge=card("TỐC ĐỘ",320,140,150,132);
    speed=label(gauge,0,0,"",&lv_font_montserrat_48,WHITE);
    units=label(gauge,0,0,"km/h",&lv_font_montserrat_18,0xc1d6e5);
    lv_obj_align(units,LV_ALIGN_BOTTOM_MID,0,-10);
    idle = panel(root, 10, 42, 460, 266, 0x112536, 15);
    lv_obj_t *icon = panel(idle, 198, 29, 64, 64, 0x204561, 32);
    lv_obj_center(label(icon, 0, 0, LV_SYMBOL_BLUETOOTH, &lv_font_montserrat_24, 0x68e5ff));
    message = label(idle, 0, 0, "", large, 0xf6fcff);
    lv_obj_t *help = label(idle, 0, 0, "Trong Waze Mod, mở mục Thiết bị.\nChọn WazeHUD để kết nối qua Bluetooth.",
                           body, 0xb5cfdf);
    lv_obj_set_style_text_align(help, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_line_space(help, 6, 0);
    lv_obj_align(help, LV_ALIGN_TOP_MID, 0, 159);
    shade=panel(lv_screen_active(),0,0,W,H,0,0);
    apply_settings();
    display_idle("Đang chờ điện thoại");
    return true;
}

void display_idle(const char *status)
{
    lv_obj_add_flag(live, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(idle, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(message, status);
    lv_obj_align(message, LV_ALIGN_TOP_MID, 0, 109);
    lv_label_set_text(indicator, "ĐANG CHỜ");
    lv_obj_align(indicator, LV_ALIGN_TOP_RIGHT, -12, 12);
    shown = false;
    minute = -1;
    apply_settings();
}

static void route_details(const HudState *s)
{
    static const char *const turns[] = {
        "", "đi thẳng", "rẽ trái", "rẽ phải", "chếch trái", "chếch phải", "ngoặt trái",
        "ngoặt phải", "quay đầu", "quay đầu bên phải", "vào vòng xuyến", "ra bên trái",
        "ra bên phải", "giữ trái", "giữ phải", "thoát bên trái", "thoát bên phải",
        "đến nơi", "qua phà", "đi thẳng", "quay đầu"
    };
    if (s->navigating && s->then_turn)
        lv_label_set_text_fmt(following,"Sau đó %s",turns[s->then_turn]);
    else lv_label_set_text(following,"");
    char dist[24] = {0}, text[48] = {0};
    if (s->navigating) {
        format_distance(dist,sizeof dist,s->remaining);
        if (s->minutes) snprintf(text,sizeof text,"%s%s%d phút",dist,*dist?"   /   ":"",s->minutes);
        else g_strlcpy(text,dist,sizeof text);
    }
    lv_label_set_text(trip,text);
}

static void signs(const HudState *s)
{
    const Alert *a = &s->alerts[0];
    unsigned slot = (unsigned)a->kind < ICON_INDEX_BYTES ? hud_icons[a->kind] : 0;
    bool compact = a->kind != 0;
    static const char *const traffic[] = {
        "Ùn tắc", "Ùn nhẹ", "Di chuyển chậm", "Ùn tắc nặng", "Kẹt cứng", "Đường đóng"
    };
    const char *name = a->kind==6 ? traffic[a->severity] : alert_name(a->kind);
    bool long_name = lv_text_get_width(name,strlen(name),caption,0)>144;
    bool wrap = long_name && lv_text_get_width(name,strlen(name),small,0)>144;
    lv_obj_set_style_text_font(alert,long_name?small:caption,0);
    if (slot) {
        const uint8_t *pixels = hud_icons + ICON_INDEX_BYTES + (slot-1)*ICON_WIDTH*ICON_WIDTH*4;
        lv_canvas_set_buffer(pictogram,(void *)pixels,ICON_WIDTH,ICON_WIDTH,LV_COLOR_FORMAT_ARGB8888);
        lv_obj_align(pictogram,LV_ALIGN_TOP_MID,s->limit?34:0,wrap?1:8);
        lv_obj_remove_flag(pictogram,LV_OBJ_FLAG_HIDDEN);
        lv_obj_invalidate(pictogram);
    } else lv_obj_add_flag(pictogram,LV_OBJ_FLAG_HIDDEN);
    if (s->limit) {
        lv_obj_remove_flag(sign,LV_OBJ_FLAG_HIDDEN);
        int size=wrap?46:compact?58:90;
        lv_obj_set_size(sign,size,size);
        lv_obj_set_size(lv_obj_get_child(sign,0),size-12,size-12);
        lv_obj_align(sign,LV_ALIGN_TOP_MID,slot?-27:0,compact?1:5);
        lv_obj_set_style_text_font(limit,wrap?caption:compact?&lv_font_montserrat_18:&lv_font_montserrat_28,0);
        lv_label_set_text_fmt(limit,"%d",s->limit);
        lv_obj_center(limit);
    } else lv_obj_add_flag(sign,LV_OBJ_FLAG_HIDDEN);

    char meters[24] = {0}, text[48] = {0};
    lv_label_set_text(alert, compact ? name : s->limit ? "" : "--");
    int y = (s->limit || slot) ? (wrap?47:61) : (wrap?20:29);
    lv_obj_align(alert,LV_ALIGN_TOP_MID,0,y);
    format_distance(meters,sizeof meters,a->distance);
    if (a->value && (a->kind==8 || a->kind==22))
        snprintf(text,sizeof text,"%d km/h  %s",a->value,meters);
    else if (a->kind==6 && a->delay>=0)
        snprintf(text,sizeof text,"%s  +%d phút",meters,a->delay);
    else if (a->kind==9 && s->zone_progress>=0)
        snprintf(text,sizeof text,"%s  %d%%",meters,s->zone_progress);
    else if (compact) g_strlcpy(text,meters,sizeof text);
    lv_obj_set_style_text_font(alert_dist,
        lv_text_get_width(text,strlen(text),caption,0)>144?small:caption,0);
    lv_label_set_text(alert_dist,text);
    lv_obj_align(alert_dist,LV_ALIGN_TOP_MID,0,y+(wrap?33:19));
    int color = a->distance<0 ? WHITE : a->distance<100 ? 0xff807b :
                a->distance<=300 ? GOLD : a->distance<=600 ? WHITE : MINT;
    lv_obj_set_style_text_color(alert_dist,lv_color_hex(color),0);
    bool extra = s->alert_count>1 || (a->kind==9 && s->zone_speed);
    lv_label_set_text(lane_title, !s->count && extra ? "PHÍA TRƯỚC" : "LÀN ĐƯỜNG");
    if (s->count) {
        lv_obj_add_flag(hint,LV_OBJ_FLAG_HIDDEN);
    } else {
        if (s->alert_count>1) {
            const Alert *second = &s->alerts[1];
            format_distance(meters,sizeof meters,second->distance);
            lv_label_set_text_fmt(hint,"%s   %s",alert_name(second->kind),meters);
        } else if (a->kind==9 && s->zone_speed)
            lv_label_set_text_fmt(hint,"Tốc độ đề xuất   %d km/h",s->zone_speed);
        else lv_label_set_text(hint,"Chưa có chỉ dẫn làn đường");
        lv_obj_remove_flag(hint,LV_OBJ_FLAG_HIDDEN);
    }
}

void display_frame(const HudState *s)
{
    char buf[48] = {0}, meters[24] = {0};
    minute = s->local_minute;
    apply_settings();
    if (!shown || s->then_turn!=prev.then_turn || s->navigating!=prev.navigating ||
        s->remaining!=prev.remaining || s->minutes!=prev.minutes) route_details(s);
    if (!shown) {
        lv_obj_add_flag(idle,LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(live,LV_OBJ_FLAG_HIDDEN);
    }
    static uint32_t header_revision;
    if (!shown || strcmp(prev.eta,s->eta) || s->navigating!=prev.navigating ||
        minute!=prev.local_minute || settings.revision!=header_revision) {
        header_revision=settings.revision;
        if (settings.show_eta && s->navigating && *s->eta)
            lv_label_set_text_fmt(indicator,"Dự kiến đến lúc %s",s->eta);
        else if (!s->navigating && minute>=0)
            lv_label_set_text_fmt(indicator,"Đã kết nối   /   %02d:%02d",minute/60,minute%60);
        else lv_label_set_text(indicator,"Đã kết nối");
        lv_obj_align(indicator,LV_ALIGN_TOP_RIGHT,-12,12);
    }
    if (!shown || s->turn!=prev.turn || s->navigating!=prev.navigating ||
        s->distance!=prev.distance || s->exit_number!=prev.exit_number ||
        strcmp(s->street,prev.street)) {
        int code=s->navigating?s->turn:0;
        maneuver(code);
        format_distance(meters,sizeof meters,s->distance);
        if (!s->navigating) strcpy(buf,"Chưa có lộ trình");
        else if (code==17 && !*meters) strcpy(buf,"Đã đến nơi");
        else if (code==18) strcpy(buf,"Qua phà");
        else snprintf(buf,sizeof buf,"%s",*meters?meters:"--");
        lv_obj_set_style_text_font(distance,*meters && code!=18 && s->navigating ?
                                   &lv_font_montserrat_28 : large,0);
        lv_label_set_text(distance,buf);
        if (s->exit_number && ((code>=10 && code<=12)||code==19||code==20))
            lv_label_set_text_fmt(road,"Lối ra %d  %s",s->exit_number,s->street);
        else lv_label_set_text(road,s->street);
    }
    if (!shown || s->count!=prev.count || memcmp(s->lanes,prev.lanes,sizeof s->lanes))
        lane_row(s);
    if (!shown || s->limit!=prev.limit || s->count!=prev.count ||
        s->zone_progress!=prev.zone_progress || s->zone_speed!=prev.zone_speed ||
        memcmp(s->alerts,prev.alerts,sizeof s->alerts)) signs(s);
    static int previous_offset = 0;
    if (!shown || s->speed!=prev.speed || s->over!=prev.over || s->limit!=prev.limit ||
        previous_offset!=settings.overspeed_offset) {
        previous_offset=settings.overspeed_offset;
        bool over = s->limit ? s->speed > MAX(0,s->limit+settings.overspeed_offset) : s->over;
        if (s->speed>=0) lv_label_set_text_fmt(speed,"%d",s->speed);
        else lv_label_set_text(speed,"--");
        lv_obj_set_style_text_color(speed,lv_color_hex(over?0xff807b:WHITE),0);
        lv_obj_align(speed,LV_ALIGN_TOP_MID,0,5);
    }
    prev=*s;
    shown=true;
}

void display_tick(void)
{
    apply_settings();
    lv_timer_handler();
}

bool display_save(const char *path)
{
    lv_refr_now(NULL);
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) {
        fputc(preview[i] >> 16, f);
        fputc(preview[i] >> 8, f);
        fputc(preview[i], f);
    }
    return fclose(f) == 0;
}
