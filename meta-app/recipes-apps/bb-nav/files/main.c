// SPDX-License-Identifier: MIT
// BlueZ supplies either an authenticated RFCOMM stream or a GATT service.
#include "display.h"
#include "advert.h"
#include "config.h"
#include <errno.h>
#include <sys/socket.h>
#include <unistd.h>
#include <gio/gio.h>
#include <glib-unix.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

#define ADAPTER "/org/bluez/hci0"
#define ROOT "/org/beagle/Hud"
#define PROFILE ROOT "/serial"
#define SPP_UUID "00001101-0000-1000-8000-00805f9b34fb"
#define PROFILE_IF "org.bluez.Profile1"
#define SERVICE ROOT "/service0"
#define TX SERVICE "/char0"
#define RX SERVICE "/char1"
#define CAPS SERVICE "/char2"
#define OM "org.freedesktop.DBus.ObjectManager"
#define PROPS "org.freedesktop.DBus.Properties"
#define SVC "org.bluez.GattService1"
#define CHR "org.bluez.GattCharacteristic1"
#define MANAGED "a{oa{sa{sv}}}"
#define PROP(k,t) "<property name='" k "' type='" t "' access='read'/>"

static const char xml[] =
    "<node><interface name='" PROFILE_IF "'>"
    "<method name='Release'/>"
    "<method name='NewConnection'><arg type='o'/><arg type='h'/><arg type='a{sv}'/></method>"
    "<method name='RequestDisconnection'><arg type='o'/></method></interface>"
    "<interface name='" OM "'><method name='GetManagedObjects'>"
    "<arg type='" MANAGED "' direction='out'/></method></interface>"
    "<interface name='" SVC "'>" PROP("UUID","s") PROP("Primary","b") "</interface>"
    "<interface name='" CHR "'>" PROP("UUID","s") PROP("Service","o") PROP("Flags","as")
    PROP("Value","ay") PROP("Notifying","b")
    PROP("NotifyAcquired","b")
    "<method name='AcquireNotify'><arg type='a{sv}'/><arg type='h' direction='out'/>"
    "<arg type='q' direction='out'/></method>"
    "<method name='ReadValue'><arg type='a{sv}'/><arg type='ay' direction='out'/></method>"
    "<method name='WriteValue'><arg type='ay'/><arg type='a{sv}'/></method>"
    "<method name='StartNotify'/><method name='StopNotify'/></interface>"
    "</node>";
static const struct { const char *path, *iface; } objects[] = {
    {ROOT, OM}, {SERVICE, SVC}, {TX, CHR}, {RX, CHR}, {CAPS, CHR}
};
static const char caps[] = "{\"v\":1,\"caps\":{\"transport\":\"ble\",\"maxFrame\":512}}\n";
static int mgmt=-1, notify_fd=-1;
static bool spp=true;
static int serial_fd=-1;
static guint16 payload=20;
static unsigned retries;
static bool powered=true;
static GMainLoop *loop;
static GDBusConnection *bus;
static char *owner, *peer;
static guint generation;
static bool registered, advertised, pending, subscribed;
static bool headless;
static unsigned frames;
static gint64 retry_at, last_state, notify_at;
static HlpParser parser;
static HudState latest;
static bool dirty;
static const char *idle;
static uint8_t input[16 * HLP_LINE];
static size_t used;
static GString *out;

static void reset(const char *reason)
{
    if (headless && subscribed)
        printf("%s: kết thúc, %u bản tin dữ liệu\n", spp ? "SPP" : "GATT", frames);
    frames = 0;
    if (serial_fd>=0) close(serial_fd);
    serial_fd=-1;
    if (notify_fd>=0) close(notify_fd);
    notify_fd=-1;
    payload=20;
    notify_at=0;
    retries=0;
    config_cancel();
    g_clear_pointer(&peer, g_free);
    parser = (HlpParser){0};
    subscribed = dirty = false;
    used = last_state = 0;
    g_string_truncate(out, 0);
    idle = reason;
}

static void consume(HlpEvent event, const HudState *state)
{
    switch (event) {
    case STATE:
        if (headless && (++frames == 1 || frames % 40 == 0 || !last_state))
            printf("HLP/1: đã nhận %u bản tin dữ liệu\n", frames);
        latest = *state;
        last_state = g_get_monotonic_time();
        dirty = true;
        idle = NULL;
        break;
    case PING:
        // Insert the keepalive at the next frame boundary, ahead of settings.
        if (subscribed && out->len < 8192) {
            const char *lf=strchr(out->str,'\n');
            if (lf) g_string_insert(out,lf-out->str+1,pong);
            else g_string_append(out,pong);
        }
        break;
    case SESSION:
    case BYE:
        config_cancel();
        g_string_truncate(out,0);
        last_state = 0;
        dirty = false;
        idle = "Đang chờ dữ liệu từ Waze";
        if (event == SESSION && subscribed)
            g_string_assign(out, spp ? spp_declaration : declaration);
        break;
    }
}

// Called by the event loop outside WriteValue. Coalesce complete snapshots
// and service the handshake/keepalive before doing any framebuffer work.
static gboolean work(gpointer unused)
{
    (void)unused;
    if (serial_fd>=0) {
        // One bounded read per tick. The HLP parser retains partial lines.
        ssize_t n=recv(serial_fd,input,sizeof input,MSG_DONTWAIT);
        if (n>0) used=(size_t)n;
        else if (!n || (errno!=EAGAIN && errno!=EINTR)) reset("Đang chờ điện thoại");
    } else if (notify_fd>=0) {
        char byte;
        ssize_t n=recv(notify_fd,&byte,1,MSG_PEEK|MSG_DONTWAIT);
        if (!n || (n<0 && errno!=EAGAIN && errno!=EINTR)) reset("Đang chờ điện thoại");
    }
    if (used) {
        bool had_session = parser.has_session;
        uint32_t revision=settings.revision;
        hlp_feed(&parser, input, used, consume, out);
        if (headless && !had_session && parser.has_session) printf("HLP/1: đã nhận hi\n");
        if (revision!=settings.revision && last_state) dirty=true;
        used = 0;
    }
    if (out->len && subscribed && owner && g_get_monotonic_time() >= notify_at) {
        if (serial_fd>=0) {
            ssize_t n=send(serial_fd,out->str,out->len,MSG_NOSIGNAL|MSG_DONTWAIT);
            if (n>0) {
                g_string_erase(out,0,n);
                retries=0;
            } else if (n<0 && (errno==EAGAIN || errno==EINTR || errno==ENOBUFS)) {
                if (++retries>=400) reset("Mất tín hiệu");
            } else reset("Đang chờ điện thoại");
            return G_SOURCE_CONTINUE;
        }
        // Never combine two HLP lines in the same notification.
        const char *end = strchr(out->str, '\n');
        size_t len = MIN((size_t)payload, end ? (size_t)(end-out->str)+1 : out->len);
        if (notify_fd>=0) {
            ssize_t written=send(notify_fd,out->str,len,MSG_DONTWAIT|MSG_NOSIGNAL);
            if (written==(ssize_t)len) {
                g_string_erase(out,0,len);
                retries=0;
            } else if (written<0 && (errno==EAGAIN || errno==ENOBUFS || errno==ENOMEM)) {
                notify_at = g_get_monotonic_time() + 10000;
                if (++retries >= 50) {
                    g_warning("Notification queue full, dropping remainder of HLP line");
                    g_string_erase(out,0,end ? end-out->str+1 : (gssize)out->len);
                    retries=0;
                }
            } else reset("Đang chờ điện thoại");
            return G_SOURCE_CONTINUE;
        }
        GVariantBuilder changed;
        g_variant_builder_init(&changed, G_VARIANT_TYPE_VARDICT);
        g_variant_builder_add(&changed, "{sv}", "Value",
            g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, out->str, len, 1));
        g_dbus_connection_emit_signal(bus, owner, RX, PROPS, "PropertiesChanged",
            g_variant_new("(sa{sv}as)", CHR, &changed, NULL), NULL);
        g_string_erase(out, 0, len);
    }
    return G_SOURCE_CONTINUE;
}

// BlueZ publishes the standard SPP SDP record and owns the listening socket.
// Accept only its inbound connection for this adapter, one phone at a time.
static void profile_call(GDBusConnection *conn, const char *sender, const char *path,
                         const char *iface, const char *method, GVariant *args,
                         GDBusMethodInvocation *reply, gpointer data)
{
    (void)conn; (void)path; (void)iface; (void)data;
    const char *device;
    if (g_strcmp0(sender,owner)) goto reject;
    if (!strcmp(method,"NewConnection")) {
        gint32 index;
        g_variant_get_child(args,0,"&o",&device);
        g_variant_get_child(args,1,"h",&index);
        GUnixFDList *fds=g_dbus_message_get_unix_fd_list(g_dbus_method_invocation_get_message(reply));
        if (!powered || peer || !g_str_has_prefix(device,ADAPTER "/dev_") ||
            !fds || index<0 || index>=g_unix_fd_list_get_length(fds)) goto reject;
        int fd=g_unix_fd_list_get(fds,index,NULL);
        if (fd<0) goto reject;
        int type=0;
        socklen_t len=sizeof type;
        if (getsockopt(fd,SOL_SOCKET,SO_TYPE,&type,&len) || type!=SOCK_STREAM) {
            close(fd);
            goto reject;
        }
        reset("Đang chờ dữ liệu từ Waze");
        peer=g_strdup(device);
        serial_fd=fd;
        subscribed=true;
        g_string_assign(out,spp_declaration);
        if (headless) printf("SPP: đã kết nối\n");
    } else if (!strcmp(method,"RequestDisconnection")) {
        g_variant_get_child(args,0,"&o",&device);
        if (peer && !strcmp(peer,device)) reset("Đang chờ điện thoại");
    } else if (!strcmp(method,"Release")) {
        ++generation;
        pending=registered=false;
        retry_at=g_get_monotonic_time()+1000000;
        reset("Bluetooth đã tắt");
    } else goto reject;
    g_dbus_method_invocation_return_value(reply,NULL);
    return;
reject:
    g_dbus_method_invocation_return_dbus_error(reply,"org.bluez.Error.Rejected","Invalid HUD connection");
}

static GVariant *property(GDBusConnection *conn, const char *sender, const char *path,
                          const char *iface, const char *key, GError **error, gpointer data)
{
    (void)conn; (void)sender; (void)iface; (void)data; (void)error;
    bool rx = !strcmp(path, RX), read = !strcmp(path,CAPS);
    if (!strcmp(key, "UUID"))
        return g_variant_new_string(rx ? HLP_RX : read ? HLP_CAPS : !strcmp(path, TX) ? HLP_TX : HLP_SERVICE);
    if (!strcmp(key, "Service")) return g_variant_new_object_path(SERVICE);
    if (!strcmp(key, "Flags"))
        return g_variant_new_strv((const char *[]){rx ? "notify" : read ? "read" : "write"}, 1);
    if (!strcmp(key, "Notifying")) return g_variant_new_boolean(rx && subscribed);
    if (!strcmp(key, "NotifyAcquired")) return g_variant_new_boolean(rx && notify_fd>=0);
    if (!strcmp(key, "Value"))
        return g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE,read ? caps : NULL,read ? sizeof caps-1 : 0,1);
    return g_variant_new_boolean(TRUE); // Primary
}

static GVariant *managed(GDBusNodeInfo *info)
{
    GVariantBuilder tree;
    g_variant_builder_init(&tree, G_VARIANT_TYPE(MANAGED));
    for (unsigned i = 1; i < G_N_ELEMENTS(objects); i++) {
        const char *path = objects[i].path, *iface = objects[i].iface;
        GDBusInterfaceInfo *spec = g_dbus_node_info_lookup_interface(info, iface);
        GVariantBuilder interfaces, props;
        g_variant_builder_init(&interfaces, G_VARIANT_TYPE("a{sa{sv}}"));
        g_variant_builder_init(&props, G_VARIANT_TYPE_VARDICT);
        for (unsigned k = 0; spec->properties[k]; k++) {
            const char *key = spec->properties[k]->name;
            if (strcmp(path,RX) && !strcmp(key,"NotifyAcquired")) continue;
            g_variant_builder_add(&props, "{sv}", key,
                property(bus, owner, path, iface, key, NULL, NULL));
        }
        g_variant_builder_add(&interfaces, "{sa{sv}}", iface, &props);
        g_variant_builder_add(&tree, "{oa{sa{sv}}}", path, &interfaces);
    }
    return g_variant_new("(" MANAGED ")", &tree);
}

static void call(GDBusConnection *conn, const char *sender, const char *path,
                 const char *iface, const char *method, GVariant *args,
                 GDBusMethodInvocation *reply, gpointer data)
{
    (void)conn; (void)iface;
    if (g_strcmp0(owner, sender)) goto reject;
    if (!strcmp(method,"GetManagedObjects")) {
        g_dbus_method_invocation_return_value(reply, managed(data));
        return;
    }
    if (!strcmp(path,CAPS) && !strcmp(method,"ReadValue")) {
        g_autoptr(GVariant) opts = g_variant_get_child_value(args,0);
        guint16 offset=0;
        g_variant_lookup(opts,"offset","q",&offset);
        if (offset>sizeof caps-1) {
            g_dbus_method_invocation_return_dbus_error(reply,"org.bluez.Error.InvalidOffset","Past end");
            return;
        }
        GVariant *value=g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE,caps+offset,sizeof caps-1-offset,1);
        g_dbus_method_invocation_return_value(reply,g_variant_new("(@ay)",value));
        return;
    }
    if (!strcmp(path,RX) && !strcmp(method,"AcquireNotify")) {
        // BlueZ supplies the peer and negotiated ATT MTU on subscription.
        g_autoptr(GVariant) opts = g_variant_get_child_value(args,0);
        const char *device;
        guint16 mtu=23;
        g_variant_lookup(opts,"mtu","q",&mtu);
        if (!g_variant_lookup(opts,"device","&o",&device) ||
            !g_str_has_prefix(device,ADAPTER "/dev_") || mtu<23 || mtu>517 ||
            (peer && strcmp(peer,device))) goto reject;
        int fd[2];
        if (socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_NONBLOCK|SOCK_CLOEXEC,0,fd)) goto reject;
        g_autoptr(GUnixFDList) list=g_unix_fd_list_new_from_array(&fd[1],1);
        reset("Đang chờ dữ liệu từ Waze");
        notify_fd=fd[0];
        payload=MIN(mtu-3,HLP_LINE);
        subscribed=true;
        peer=g_strdup(device);
        notify_at = g_get_monotonic_time() + 150000;
        g_string_assign(out,declaration);
        if (headless) printf("GATT: đã đăng ký thông báo, MTU %u\n", mtu);
        g_dbus_method_invocation_return_value_with_unix_fd_list(reply,g_variant_new("(hq)",0,mtu),list);
        return;
    }
    if (!strcmp(path, TX) && !strcmp(method,"WriteValue")) {
        g_autoptr(GVariant) bytes = g_variant_get_child_value(args, 0);
        g_autoptr(GVariant) opts = g_variant_get_child_value(args, 1);
        gsize n;
        const guint8 *p = g_variant_get_fixed_array(bytes, &n, 1);
        const char *device;
        guint16 offset = 0;
        g_variant_lookup(opts, "offset", "q", &offset);
        if (!subscribed || !g_variant_lookup(opts,"device","&o",&device) ||
            !g_str_has_prefix(device, ADAPTER "/dev_") || (peer && strcmp(peer, device)) ||
            offset || !n || n > HLP_LINE) goto reject;
        if (n > sizeof input - used) {
            g_dbus_method_invocation_return_dbus_error(reply, "org.bluez.Error.InProgress","Busy");
            return;
        }
        if (!peer) peer = g_strdup(device);
        guint16 mtu;
        if (g_variant_lookup(opts,"mtu","q",&mtu) && mtu>=23 && mtu<=517)
            payload=MIN(mtu-3,HLP_LINE);
        memcpy(input + used, p, n);
        used += n;
    } else if (!strcmp(path, RX) && !strcmp(method,"StartNotify")) {
        if (notify_fd>=0) goto reject;
        reset("Đang chờ dữ liệu từ Waze");
        subscribed = true;
        notify_at = g_get_monotonic_time() + 150000; // Android MTU negotiation
        g_string_assign(out, declaration);
        if (headless) printf("GATT: đã đăng ký thông báo\n");
    } else if (!strcmp(path, RX) && !strcmp(method,"StopNotify")) {
        reset("Đang chờ điện thoại");
    } else goto reject;
    g_dbus_method_invocation_return_value(reply, NULL);
    return;
reject:
    g_dbus_method_invocation_return_dbus_error(reply,"org.bluez.Error.NotPermitted","Invalid HUD write");
}

static void changed(GDBusConnection *conn, const char *sender, const char *path,
                    const char *iface, const char *name, GVariant *args, gpointer data)
{
    (void)conn; (void)iface; (void)name; (void)data;
    if (g_strcmp0(owner, sender)) return;
    g_autoptr(GVariant) props = g_variant_get_child_value(args, 1);
    gboolean active;
    if (peer && !strcmp(peer,path) && g_variant_lookup(props,"Connected","b",&active) && !active)
        reset("Đang chờ điện thoại");
    if (!strcmp(path, ADAPTER) && g_variant_lookup(props,"Powered","b",&active)) {
        powered=active;
        if (!powered) reset("Bluetooth đã tắt");
    }
}

static void removed(GDBusConnection *conn, const char *sender, const char *path,
                    const char *iface, const char *name, GVariant *args, gpointer data)
{
    (void)conn; (void)path; (void)iface; (void)name; (void)data;
    const char *device;
    g_variant_get_child(args,0,"&o",&device);
    if (g_strcmp0(owner,sender) || strcmp(device,ADAPTER)) return;
    ++generation;
    registered=pending=false;
    powered=true; // retry registration when hci0 reappears
    retry_at=g_get_monotonic_time()+1000000;
    reset("Bluetooth đã tắt");
}

static void done(GObject *conn, GAsyncResult *result, gpointer token)
{
    g_autoptr(GError) err = NULL;
    g_autoptr(GVariant) res = g_dbus_connection_call_finish(G_DBUS_CONNECTION(conn), result, &err);
    if (GPOINTER_TO_UINT(token) != generation) return;
    pending = false;
    if (!res && !g_dbus_error_is_remote_error(err)) goto failed;
    if (!res) {
        g_autofree char *code = g_dbus_error_get_remote_error(err);
        if (g_strcmp0(code, "org.bluez.Error.AlreadyExists")) goto failed;
    }
    registered=true;
    return;
failed:
    g_warning("HUD registration: %s", err->message);
    retry_at = g_get_monotonic_time() + 3000000;
    idle = "Bluetooth chưa sẵn sàng";
}

static gboolean tick(gpointer unused)
{
    (void)unused;
    gint64 now = g_get_monotonic_time();
    // Registration must be asynchronous: BlueZ calls GetManagedObjects
    // before completing RegisterApplication.
    bool ready=owner && powered && registered;
    if (!spp) ready=advert_poll(mgmt,ready);
    if (ready!=advertised) {
        advertised=ready;
        if (ready) printf("%s\n",spp ? "SPP: đã đăng ký WazeHUD" : "BLE: đang quảng bá WazeHUD");
        if (!subscribed) idle=ready ? "Đang chờ điện thoại" : "Bluetooth đã tắt";
    }
    if (owner && powered && !pending && !registered && now >= retry_at) {
        pending = true;
        if (spp) {
            GVariantBuilder opts;
            g_variant_builder_init(&opts,G_VARIANT_TYPE_VARDICT);
            g_variant_builder_add(&opts,"{sv}","Name",g_variant_new_string(HUD_NAME));
            g_variant_builder_add(&opts,"{sv}","Role",g_variant_new_string("server"));
            g_variant_builder_add(&opts,"{sv}","RequireAuthentication",g_variant_new_boolean(TRUE));
            g_variant_builder_add(&opts,"{sv}","RequireAuthorization",g_variant_new_boolean(TRUE));
            g_dbus_connection_call(bus,owner,"/org/bluez",
                "org.bluez.ProfileManager1","RegisterProfile",
                g_variant_new("(osa{sv})",PROFILE,SPP_UUID,&opts),NULL,
                G_DBUS_CALL_FLAGS_NONE,8000,NULL,done,GUINT_TO_POINTER(generation));
        } else g_dbus_connection_call(bus, owner, ADAPTER,
            "org.bluez.GattManager1","RegisterApplication",
            g_variant_new("(oa{sv})", ROOT, NULL), NULL,
            G_DBUS_CALL_FLAGS_NONE, 8000, NULL, done, GUINT_TO_POINTER(generation));
    }
    if (last_state && now - last_state >= 3000000) {
        last_state = 0;
        dirty = false;
        hlp_clear_lanes(&parser);
        idle = "Mất tín hiệu";
        if (headless) printf("HLP/1: mất tín hiệu\n");
    }
    if (headless) return G_SOURCE_CONTINUE;
    if (idle) {
        display_idle(idle);
        idle = NULL;
    } else if (dirty) {
        display_frame(&latest);
        dirty = false;
    }
    display_tick();
    return G_SOURCE_CONTINUE;
}

static void down(GDBusConnection *conn, const gchar *name, gpointer data)
{
    (void)conn; (void)name; (void)data;
    generation++;
    g_clear_pointer(&owner,g_free);
    registered = advertised = pending = false;
    retry_at = 0;
    reset("Bluetooth đã tắt");
}

static void up(GDBusConnection *conn, const gchar *name, const gchar *unique, gpointer data)
{
    down(conn,name,data);
    powered=true;
    owner = g_strdup(unique);
    idle = "Đang khởi động Bluetooth";
}

static gboolean quit(gpointer unused)
{
    (void)unused;
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

static int render(const char *path, const char *dest)
{
    if (!display_init(true)) return 1;
    out = g_string_new(NULL);
    if (strcmp(path,"idle")) {
        FILE *f = fopen(path, "rb");
        if (!f) return 1;
        size_t n;
        while ((n = fread(input, 1, sizeof input, f))) hlp_feed(&parser, input, n, consume, NULL);
        fclose(f);
        if (!dirty) return 1;
        display_frame(&latest);
    }
    g_string_free(out, TRUE);
    return !display_save(dest);
}

int main(int argc, char **argv)
{
    config_load();
    if (argc == 4 && !strcmp(argv[1],"--render")) return render(argv[2], argv[3]);
    bool selected=false;
    for (int i=1; i<argc; ++i) {
        if (!headless && !strcmp(argv[i],"--headless")) headless=true;
        else if (!selected && (!strcmp(argv[i],"--spp") || !strcmp(argv[i],"--ble"))) {
            selected=true;
            spp=!strcmp(argv[i],"--spp");
        } else {
            fprintf(stderr,"Usage: bb-nav [--spp | --ble] [--headless] | --render HLP.jsonl|idle OUTPUT.ppm\n");
            return 2;
        }
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    GError *error = NULL;
    if (!spp) {
        mgmt=advert_open();
        if (mgmt<0) g_error("BlueZ management: %s",g_strerror(errno));
    }
    bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, &error);
    if (!bus) g_error("System bus: %s", error->message);
    GDBusNodeInfo *node = g_dbus_node_info_new_for_xml(xml, &error);
    if (!node) g_error("Introspection: %s", error->message);
    static const GDBusInterfaceVTable handlers = {.method_call = call, .get_property = property};
    if (spp) {
        static const GDBusInterfaceVTable profile = {.method_call = profile_call};
        GDBusInterfaceInfo *spec=g_dbus_node_info_lookup_interface(node,PROFILE_IF);
        if (!g_dbus_connection_register_object(bus,PROFILE,spec,&profile,NULL,NULL,&error))
            g_error("Register SPP: %s",error->message);
    } else for (unsigned i=0; i<G_N_ELEMENTS(objects); i++) {
        GDBusInterfaceInfo *spec = g_dbus_node_info_lookup_interface(node, objects[i].iface);
        if (!g_dbus_connection_register_object(bus, objects[i].path, spec, &handlers, node, NULL, &error))
            g_error("Register: %s",error->message);
    }
    loop = g_main_loop_new(NULL,FALSE);
    out = g_string_new(NULL);
    g_unix_signal_add(SIGTERM,quit,NULL);
    g_unix_signal_add(SIGINT,quit,NULL);
    if (!headless && !display_init(false)) {
        fprintf(stderr,"Need /dev/tty2 and 480x320 XRGB8888 /dev/fb0\n");
        display_close();
        return 1;
    }
    g_dbus_connection_signal_subscribe(bus,"org.bluez",PROPS,"PropertiesChanged",NULL,NULL,
                                       G_DBUS_SIGNAL_FLAGS_NONE,changed,NULL,NULL);
    g_dbus_connection_signal_subscribe(bus,"org.bluez",OM,"InterfacesRemoved",NULL,NULL,
                                       G_DBUS_SIGNAL_FLAGS_NONE,removed,NULL,NULL);
    g_bus_watch_name_on_connection(bus,"org.bluez",G_BUS_NAME_WATCHER_FLAGS_NONE,up,down,NULL,NULL);
    g_timeout_add(5,work,NULL);
    g_timeout_add(25,tick,NULL);
    g_main_loop_run(loop);
    advert_close(mgmt);
    reset(NULL);
    g_dbus_connection_close_sync(bus,NULL,NULL);
    if (!headless) display_close();
    return 0;
}
