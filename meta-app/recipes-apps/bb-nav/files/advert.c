// SPDX-License-Identifier: MIT
// BlueZ 5.72 moves LocalName to the scan response on legacy LE controllers.
// Use the BlueZ management API for the advertising instance only. bluetoothd
// still owns GAP, the connection, CCCD and all GATT operations.
#include "advert.h"
#include "hlp.h"
#include <glib.h>
#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <bluetooth/bluetooth.h>
#include <bluetooth/hci.h>

enum { READ_ADV = 0x3d, ADD_ADV, REMOVE_ADV, ADV_REMOVED = 0x24 };
static uint8_t instance, pending;
static bool active;
static gint64 deadline;

// Management header fields are little-endian. Only hci0 is used here.
static bool command(int fd, uint8_t op, const void *data, size_t size)
{
    uint8_t packet[6+11+31] = {op,0,0,0,(uint8_t)size,0};
    if (size) memcpy(packet+6, data, size);
    if (send(fd, packet, 6+size, MSG_NOSIGNAL) != (ssize_t)(6+size)) {
        g_warning("Advertising command %02x: %s", op, g_strerror(errno));
        return false;
    }
    pending = op;
    deadline = g_get_monotonic_time() + 5000000;
    return true;
}

int advert_open(void)
{
    int fd = socket(AF_BLUETOOTH, SOCK_RAW|SOCK_NONBLOCK|SOCK_CLOEXEC, BTPROTO_HCI);
    if (fd < 0) return -1;
    struct sockaddr_hci addr = {.hci_family=AF_BLUETOOTH, .hci_dev=HCI_DEV_NONE,
                                .hci_channel=HCI_CHANNEL_CONTROL};
    if (bind(fd, (struct sockaddr *)&addr, sizeof addr) == 0) return fd;
    int error = errno;
    close(fd);
    errno = error;
    return -1;
}

static void start(int fd, const uint8_t *features, size_t size)
{
    // Read Advertising Features includes max lengths and occupied IDs.
    if (size < 8 || size < (size_t)8+features[7] || features[4]<30) return;
    // Linux 6.6 reports only contiguous low IDs in Read Advertising
    // Features. Use the lowest available ID so btmgmt can see it.
    unsigned slot=1;
    while (slot<=features[6] && memchr(features+8,slot,features[7])) ++slot;
    if (slot>features[6]) return;
    // Connectable, no timeout, no scan response. The kernel resumes this
    // instance after disconnect. Include both name and UUID in ADV_IND.
    _Static_assert(sizeof HUD_NAME == 8, "Check local name AD length");
    uint8_t params[] = {
        slot, 1,0,0,0, 0,0, 0,0, 30,0,
        2,0x01,0x06, 8,0x09,'W','a','z','e','H','U','D',
        17,0x07,0x01,0x00,0x4c,0x50,0x4c,0x48,0x9d,0x9a,
                0x48,0x4c,0x6e,0x4d,0x01,0x00,0x7e,0x8a
    };
    if (command(fd, ADD_ADV, params, sizeof params)) instance = slot;
}

bool advert_poll(int fd, bool enabled)
{
    gint64 now = g_get_monotonic_time();
    uint8_t b[512];
    for (int i=0; i<32; ++i) {
        ssize_t n = recv(fd,b,sizeof b,MSG_DONTWAIT);
        if (n<0) break;
        if (n<7 || b[1] || b[2] || b[3] || n!=6+b[4]+256*b[5]) continue;
        if (b[0]==ADV_REMOVED && b[6]==instance) {
            instance=0;
            active=false;
            deadline=0;
        }
        if ((b[0]!=1 && b[0]!=2) || n<9 || b[6]!=pending || b[7]) continue;
        uint8_t op = pending;
        pending=0;
        deadline=now+2000000;
        if (b[8]) {
            g_warning("BlueZ advertising command %02x failed: %02x", op,b[8]);
            if (op==ADD_ADV) instance=0;
            continue;
        }
        if (op==READ_ADV && enabled) start(fd,b+9,n-9);
        if (op==ADD_ADV && n==10 && b[9]==instance) {
            active=true;
            deadline=0;
        }
        if (op==REMOVE_ADV) {
            active=false;
            instance=0;
            deadline=0;
        }
    }
    if (pending && now>=deadline) {
        g_warning("Advertising command %02x timed out",pending);
        pending=0;
    }
    if (!pending && active && !enabled && now>=deadline)
        command(fd,REMOVE_ADV,&instance,1);
    if (enabled && !pending && !active && now>=deadline) {
        deadline=now+2000000;
        command(fd,READ_ADV,NULL,0);
    }
    return active && enabled;
}

void advert_close(int fd)
{
    if (fd<0) return;
    if (instance && (active || pending==ADD_ADV) && pending!=REMOVE_ADV)
        command(fd,REMOVE_ADV,&instance,1);
    close(fd);
}
