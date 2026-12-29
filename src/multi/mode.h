#ifndef FUSION_MULTI_MODE_H
#define FUSION_MULTI_MODE_H

#include <stdint.h>

enum fusion_mode
{
    MODE_PIUIO,
    MODE_LXIO,
    MODE_GAMEPAD,
    MODE_KEYBOARD,
    MODE_COUNT
};

uint8_t mode_load(void);
void mode_save(uint8_t mode);

#endif
