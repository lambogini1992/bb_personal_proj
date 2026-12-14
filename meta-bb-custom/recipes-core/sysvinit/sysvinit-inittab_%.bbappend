# g_multi creates ttyGS0 during rc startup, before init starts the gettys.
SERIAL_CONSOLES:append:beaglebone-yocto = " 115200;ttyGS0"
