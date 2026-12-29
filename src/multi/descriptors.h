#ifndef FUSION_MULTI_DESCRIPTORS_H
#define FUSION_MULTI_DESCRIPTORS_H

#include <fx2usb.h>
#include <stdint.h>

void multi_get_descriptor(uint8_t mode, enum usb_descriptor type, uint8_t index);
void multi_get_hid_descriptor(uint8_t mode, uint8_t type);

#endif
