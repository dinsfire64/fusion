#include "gamepad.h"
#include "hid.h"
#include "keyboard.h"
#include "lxio.h"
#include "mode.h"
#include <fx2usb.h>
#include <string.h>

#define LE16(v) ((v) & 0xff), (((v) >> 8) & 0xff)
#define DEVICE(usb, vid, pid, revision) 18, 1, LE16(usb), 0, 0, 0, 64, LE16(vid), LE16(pid), LE16(revision), 1, 2, 0, 1
#define CONFIG_HEADER(size) 9, 2, LE16(size), 1, 1, 0, 0xa0, 50
#define INTERFACE(count, cls, string) 9, 4, 0, 0, count, cls, 0, 0, string
#define HID_HEADER(size) 9, 0x21, 0x11, 0x01, 0, 1, 0x22, LE16(size)
#define ENDPOINT(addr, attributes, size, interval) 7, 5, addr, attributes, LE16(size), interval

static const __code uint8_t piuio_device[] = {DEVICE(0x0200, 0x0547, 0x1002, 0)};
static const __code uint8_t lxio_device[] = {DEVICE(LXIO_USB_VERSION, 0x0d2f, 0x1020, 2)};
static const __code uint8_t gamepad_device[] = {DEVICE(0x0110, 0x0547, 0x1337, 1)};
static const __code uint8_t keyboard_device[] = {DEVICE(0x0110, 0x0547, 0x4b1d, 1)};

static const __code uint8_t piuio_config[] = {CONFIG_HEADER(32), INTERFACE(2, 0xff, 0), ENDPOINT(0x02, 0x02, 512, 0),
                                              ENDPOINT(0x86, 0x02, 512, 0)};
static const __code uint8_t lxio_config[] = {CONFIG_HEADER(41), INTERFACE(2, 3, 1), HID_HEADER(sizeof(HID_LXIO_Report)),
                                             ENDPOINT(0x81, 0x03, 16, 1), ENDPOINT(0x02, 0x03, 16, 1)};
static const __code uint8_t gamepad_config[] = {CONFIG_HEADER(41), INTERFACE(2, 3, 0),
                                                HID_HEADER(sizeof(HID_Gamepad_Report)), ENDPOINT(0x81, 0x03, 32, 1),
                                                ENDPOINT(0x01, 0x03, 32, 1)};
static const __code uint8_t keyboard_config[] = {CONFIG_HEADER(34), INTERFACE(1, 3, 0),
                                                 HID_HEADER(sizeof(HID_Keyboard_Report)), ENDPOINT(0x81, 0x03, 32, 1)};

static const __code uint8_t lxio_hid[] = {HID_HEADER(sizeof(HID_LXIO_Report))};
static const __code uint8_t gamepad_hid[] = {HID_HEADER(sizeof(HID_Gamepad_Report))};
static const __code uint8_t keyboard_hid[] = {HID_HEADER(sizeof(HID_Keyboard_Report))};

static const __code char manufacturer[] = "icedragon.io";
static const __code char product_piuio[] = "fusion-piuio";
static const __code char product_lxio[] = "fusion-lxio";
static const __code char product_gamepad[] = "fusion-gamepad";
static const __code char product_keyboard[] = "fusion-keyboard";
static const __code char light_0[] = "p1 ul-u";
static const __code char light_1[] = "p1 ur-d";
static const __code char light_2[] = "p1 cn-l";
static const __code char light_3[] = "p1 ll-r";
static const __code char light_4[] = "p1 lr";
static const __code char light_5[] = "p2 ul-u";
static const __code char light_6[] = "p2 ur-d";
static const __code char light_7[] = "p2 cn-l";
static const __code char light_8[] = "p2 ll-r";
static const __code char light_9[] = "p2 lr";
static const __code char light_10[] = "neon";
static const __code char light_11[] = "mar ul";
static const __code char light_12[] = "mar ur";
static const __code char light_13[] = "mar ll";
static const __code char light_14[] = "mar lr";
static const __code char light_15[] = "coin";
static const __code char light_16[] = "led";
static const __code char *const __code light_names[] = {light_0,  light_1,  light_2,  light_3,  light_4,  light_5,
                                                        light_6,  light_7,  light_8,  light_9,  light_10, light_11,
                                                        light_12, light_13, light_14, light_15, light_16};

/* EP0 data pointers must be word aligned. */
static __xdata uint8_t reply[sizeof(HID_Gamepad_Report) + 1];

static __xdata uint8_t *reply_data(void)
{
    return (__xdata uint8_t *)(((uint16_t)reply + 1u) & (uint16_t)~1u);
}

static void send_code(const __code uint8_t *source, uint8_t length)
{
    __xdata uint8_t *buffer = reply_data();
    uint8_t i;
    for (i = 0; i < length; i++)
    {
        buffer[i] = source[i];
    }
    SETUP_EP0_IN_DATA(buffer, length);
}

static void send_string(const __code char *source)
{
    __xdata uint8_t *buffer = reply_data();
    uint8_t length = 2;
    buffer[1] = USB_DESC_STRING;
    while (*source && length < sizeof(reply) - 2)
    {
        buffer[length++] = *source++;
        buffer[length++] = 0;
    }
    buffer[0] = length;
    SETUP_EP0_IN_DATA(buffer, length);
}

void multi_get_descriptor(uint8_t mode, enum usb_descriptor type, uint8_t index)
{
    if (type == USB_DESC_DEVICE && index == 0)
    {
        if (mode == MODE_PIUIO)
        {
            send_code(piuio_device, sizeof(piuio_device));
        }
        else if (mode == MODE_LXIO)
        {
            send_code(lxio_device, sizeof(lxio_device));
        }
        else if (mode == MODE_GAMEPAD)
        {
            send_code(gamepad_device, sizeof(gamepad_device));
        }
        else
        {
            send_code(keyboard_device, sizeof(keyboard_device));
        }
    }
    else if (type == USB_DESC_CONFIGURATION && index == 0)
    {
        if (mode == MODE_PIUIO)
        {
            send_code(piuio_config, sizeof(piuio_config));
        }
        else if (mode == MODE_LXIO)
        {
            send_code(lxio_config, sizeof(lxio_config));
        }
        else if (mode == MODE_GAMEPAD)
        {
            send_code(gamepad_config, sizeof(gamepad_config));
        }
        else
        {
            send_code(keyboard_config, sizeof(keyboard_config));
        }
    }
    else if (type == USB_DESC_STRING)
    {
        if (index == 0)
        {
            __xdata uint8_t *buffer = reply_data();
            buffer[0] = 4;
            buffer[1] = USB_DESC_STRING;
            buffer[2] = 0x09;
            buffer[3] = 0x04;
            SETUP_EP0_IN_DATA(buffer, 4);
        }
        else if (index == 1)
        {
            send_string(manufacturer);
        }
        else if (index == 2)
        {
            if (mode == MODE_PIUIO)
            {
                send_string(product_piuio);
            }
            else if (mode == MODE_LXIO)
            {
                send_string(product_lxio);
            }
            else if (mode == MODE_GAMEPAD)
            {
                send_string(product_gamepad);
            }
            else
            {
                send_string(product_keyboard);
            }
        }
        else if (mode == MODE_GAMEPAD && index >= 4 && index < 4 + TOTAL_LIGHTS)
        {
            send_string(light_names[index - 4]);
        }
        else
        {
            STALL_EP0();
        }
    }
    else
    {
        STALL_EP0();
    }
}

void multi_get_hid_descriptor(uint8_t mode, uint8_t type)
{
    if (type == HID_TYPE_HID_REPORT)
    {
        if (mode == MODE_LXIO)
        {
            send_code(HID_LXIO_Report, sizeof(HID_LXIO_Report));
        }
        else if (mode == MODE_GAMEPAD)
        {
            send_code(HID_Gamepad_Report, sizeof(HID_Gamepad_Report));
        }
        else
        {
            send_code(HID_Keyboard_Report, sizeof(HID_Keyboard_Report));
        }
    }
    else if (type == HID_TYPE_HID)
    {
        if (mode == MODE_LXIO)
        {
            send_code(lxio_hid, sizeof(lxio_hid));
        }
        else if (mode == MODE_GAMEPAD)
        {
            send_code(gamepad_hid, sizeof(gamepad_hid));
        }
        else
        {
            send_code(keyboard_hid, sizeof(keyboard_hid));
        }
    }
    else
    {
        STALL_EP0();
    }
}
