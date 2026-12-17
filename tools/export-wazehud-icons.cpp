// SPDX-License-Identifier: GPL-3.0-only
// Host tool. Link with WazeHUD's generated_assets.cpp, write a BGRA bank to stdout.
#include "assets/generated_assets.h"
#include <cstdio>

int main()
{
    using namespace waze_hud::assets;
    // The first 76 bytes map HLP codes to 1-based icon slots. Zero means text only.
    unsigned char slots[76] = {};
    if (kAlertAssetCount > 255) return 1;
    for (size_t i = 0; i < kAlertAssetCount; ++i) {
        const auto &entry = kAlertAssets[i];
        if (entry.code >= sizeof slots || slots[entry.code] ||
            entry.large->width != 44 || entry.large->height != 44) return 1;
        slots[entry.code] = i + 1;
    }
    if (std::fwrite(slots, 1, sizeof slots, stdout) != sizeof slots) return 1;
    for (size_t i = 0; i < kAlertAssetCount; ++i) {
        const auto &icon = *kAlertAssets[i].large;
        for (unsigned j = 0; j < 44 * 44; ++j) {
            unsigned rgb = icon.pixels[j];
            std::putchar((rgb & 31) * 255 / 31);
            std::putchar(((rgb >> 5) & 63) * 255 / 63);
            std::putchar((rgb >> 11) * 255 / 31);
            std::putchar(icon.alpha ? icon.alpha[j] : 255);
        }
    }
    return std::fflush(stdout) || std::ferror(stdout);
}
