// SPDX-License-Identifier: MIT
#pragma once
#include <stdbool.h>
int advert_open(void);
bool advert_poll(int fd, bool enabled);
void advert_close(int fd);
