/* SPDX-License-Identifier: GPL-3.0-only */
.section .rodata
.balign 4
.global hud_icons
hud_icons:
.incbin "wazehud/alerts.bgra"
.section .note.GNU-stack,"",%progbits
