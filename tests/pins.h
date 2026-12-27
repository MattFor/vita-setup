// Small plugins in place of the real ones.
#pragma once

#include "../src/setup.h"

const struct pin pins[PARTS] = {
	{ "1.13", 11, "a90506193da297a2a195dea1f604f9f5f384d537256ab5e1f735a701cbb477bf" },
	{ "1.13", 9, "4941c71a90f9b187b20608dbcbbfb039b2bbf42b6082c89741909c99ed0ec03f" },
	{ "2.5", 11, "62d85380575737e8c0acbbcb8069a259ef8c8ad240a9961646ce0383e5a82a0e" },
};
const struct older olders[] = {
	{ COMPANION_KERNEL, "1.12", "79e77b14c6f4800302b96bb8300546dd5fd9debbbea819e4dd43a7d7c0151f7e" },
	{ COMPANION_USER, "1.12", "7fd0a64dfeb56ca66735b456ed8e8bb89e017aa33c3d7c6ae034ad879bb25332" },
	{ STREAM, "2.4", "3ecb80aee25dfbef8e176343123203a24c08ffff3d7d50f06cff10cfe3ff714d" },
};
const int older_count = 3;

#define FILE_KERNEL "ur0:tai/vitacompanion_kernel.skprx"
#define FILE_USER "ur0:tai/vitacompanion.suprx"
#define FILE_STREAM "ur0:tai/vitastream.skprx"
#define FILE_USB "ur0:tai/" USB_NAME
#define STREAM_SETTINGS "ur0:tai/vitastream.cfg"
