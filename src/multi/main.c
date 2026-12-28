#include "gamepad.h"
#include "hid.h"
#include "io.h"
#include "keyboard.h"
#include "lxio.h"
#include <fx2delay.h>
#include <fx2i2c.h>
#include <fx2ints.h>
#include <fx2lib.h>
#include <fx2regs.h>
#include <fx2usb.h>
#include <string.h>

#define MODE_PIUIO 0
#define MODE_LXIO 1
#define MODE_GAMEPAD 2
#define MODE_KEYBOARD 3
#define MODE_COUNT 4
#define HOLD_TICKS 2500u /* Timer 0 runs at 500 Hz. */
#define USB_DISCONNECT_MS 2000u
#define MODE_BLINK_MS 200u
#define MODE_EEPROM_CHIP 0x51
#define MODE_EEPROM_ADDR 0x1ff0u /* Reserved in an 8 KiB boot EEPROM. */
#define MODE_MAGIC 0xa7

extern void multi_get_descriptor(uint8_t mode, enum usb_descriptor type, uint8_t index);
extern void multi_get_hid_descriptor(uint8_t mode, uint8_t type);

static uint8_t mode;
static volatile __bit pending_setup;
static volatile __bit pending_ep1_in;
static bool lxio_response_due;
static bool hold_latched;
static bool hold_active;
static uint16_t hold_start;
static piuio_output_state_t piuio_lights;
static piuio_input_state_t piuio_reply;

uint8_t __sdcc_external_startup(void)
{
    _XPAGE = 0xe0; /* Medium-model data lives in the FX2 scratch RAM. */
    return 0;
}

static bool read_mode_record(uint8_t *record)
{
    uint8_t address[2] = {MODE_EEPROM_ADDR >> 8, MODE_EEPROM_ADDR & 0xff};
    if (i2c_start((uint8_t)(MODE_EEPROM_CHIP << 1)) && i2c_write(address, 2) &&
        i2c_start((uint8_t)((MODE_EEPROM_CHIP << 1) | 1)))
        return i2c_read(record, 3);
    i2c_stop();
    return false;
}

static bool write_mode_record(uint8_t *record)
{
    uint8_t bytes[5] = {MODE_EEPROM_ADDR >> 8, MODE_EEPROM_ADDR & 0xff, record[0], record[1], record[2]};
    uint8_t attempt;
    if (!i2c_start((uint8_t)(MODE_EEPROM_CHIP << 1)) || !i2c_write(bytes, 5))
    {
        i2c_stop();
        return false;
    }
    i2c_stop();
    for (attempt = 0; attempt < 166; attempt++)
    {
        if (i2c_start((uint8_t)(MODE_EEPROM_CHIP << 1)))
        {
            i2c_stop();
            return true;
        }
    }
    i2c_stop();
    return false;
}

/* The output latches need regular refreshes, including while USB is offline. */
static void wait_with_io(uint16_t milliseconds)
{
    while (milliseconds--)
    {
        io_task();
        delay_ms(1);
    }
}

static void boot_led(bool on)
{
    piuio_lights.raw = 0;
    piuio_lights.lamp_neons.lamp_led = on;
    /* The four corner panels identify modes 1 through 4. */
    if (mode == MODE_PIUIO)
        piuio_lights.p1_lamps.lamp_ul = true;
    else if (mode == MODE_LXIO)
        piuio_lights.p1_lamps.lamp_ur = true;
    else if (mode == MODE_GAMEPAD)
        piuio_lights.p1_lamps.lamp_cn = true;
    else
        piuio_lights.p1_lamps.lamp_ll = true;
    mux_lamp_state(&piuio_lights, true);
    push_lights(&piuio_lights);
}

static void blink_disconnected_mode(void)
{
    uint8_t flashes = mode + 1;
    uint16_t remaining = USB_DISCONNECT_MS - MODE_BLINK_MS;
    boot_led(false);
    wait_with_io(MODE_BLINK_MS);
    while (flashes--)
    {
        boot_led(true);
        wait_with_io(MODE_BLINK_MS);
        boot_led(false);
        wait_with_io(MODE_BLINK_MS);
        remaining -= 2u * MODE_BLINK_MS;
    }
    wait_with_io(remaining);
}

/* EEPROM record includes a marker and complement to reject blank or partial writes. */
static uint8_t load_mode(void)
{
    uint8_t record[3];
    if (read_mode_record(record) && record[0] == MODE_MAGIC && record[1] < MODE_COUNT &&
        record[2] == (uint8_t)~record[1])
        return record[1];
    return MODE_PIUIO;
}

static void save_mode(void)
{
    uint8_t record[3];
    record[0] = MODE_MAGIC;
    record[1] = mode;
    record[2] = (uint8_t)~mode;
    write_mode_record(record);
}

void handle_usb_get_descriptor(enum usb_descriptor type, uint8_t index)
{
    multi_get_descriptor(mode, type, index);
}

static void reset_endpoint_toggle(uint8_t endpoint)
{
    TOGCTL = (endpoint & 0x0f) | ((endpoint & 0x80) >> 3);
    TOGCTL |= _R;
}

static void reset_mode_toggles(void)
{
    if (mode == MODE_PIUIO)
    {
        reset_endpoint_toggle(2);
        reset_endpoint_toggle(0x86);
    }
    else
    {
        reset_endpoint_toggle(0x81);
        if (mode == MODE_LXIO)
            reset_endpoint_toggle(2);
        else if (mode == MODE_GAMEPAD)
            reset_endpoint_toggle(1);
    }
}

bool handle_usb_set_configuration(uint8_t value)
{
    if (value > 1)
        return false;
    usb_config_value = value;
    if (value == 1)
        reset_mode_toggles();
    return true;
}

bool handle_usb_set_interface(uint8_t interface, uint8_t alternate)
{
    if (alternate != 0)
        return false;
    if (interface != 0)
        return false;
    reset_mode_toggles();
    return true;
}

void handle_usb_setup(__xdata struct usb_req_setup *req)
{
    if (mode == MODE_PIUIO)
    {
        if (pending_setup)
            STALL_EP0();
        else
            pending_setup = true;
        return;
    }
    multi_get_hid_descriptor(mode, req->wValue >> 8);
}

void isr_IBN(void) __interrupt
{
    pending_ep1_in = true;
    CLEAR_USB_IRQ();
    NAKIRQ = _IBN;
    IBNIRQ = (mode == MODE_PIUIO) ? _IBNI_EP6 : _IBNI_EP1;
}

#define ARM_EP2()                                                                                                      \
    do                                                                                                                 \
    {                                                                                                                  \
        SYNCDELAY;                                                                                                     \
        OUTPKTEND = _SKIP | 2;                                                                                         \
        SYNCDELAY;                                                                                                     \
        OUTPKTEND = _SKIP | 2;                                                                                         \
    } while (0)

static void configure_mode(void)
{
    /* Reconfigure while USB is disconnected, then reset all FIFO state. */
    SYNCDELAY;
    FIFORESET = _NAKALL;
    EP1INCFG &= ~_VALID;
    EP1OUTCFG &= ~_VALID;
    EP2CFG &= ~_VALID;
    EP4CFG &= ~_VALID;
    EP6CFG &= ~_VALID;
    EP8CFG &= ~_VALID;
    EP1INCS = 0;
    EP1OUTCS = 0;
    EP2CS = 0;
    EP6CS = 0;
    IBNIE = 0;
    pending_ep1_in = false;
    pending_setup = false;
    lxio_response_due = false;

    if (mode == MODE_PIUIO)
    {
        EP2CFG = _VALID | _TYPE1 | _BUF1;
        EP6CFG = _VALID | _DIR | _TYPE1 | _BUF1;
        IBNIE = _IBNI_EP6;
        SYNCDELAY;
        FIFORESET = _NAKALL | 2;
        ARM_EP2();
        SYNCDELAY;
        FIFORESET = _NAKALL | 6;
    }
    else if (mode == MODE_LXIO)
    {
        EP1INCFG = _VALID | _TYPE0 | _TYPE1;
        EP2CFG = _VALID | _TYPE0 | _TYPE1 | _BUF1;
        IBNIE = _IBNI_EP1;
        SYNCDELAY;
        FIFORESET = _NAKALL | 2;
        ARM_EP2();
        SYNCDELAY;
        FIFORESET = _NAKALL | 1;
        lxio_init();
    }
    else
    {
        EP1INCFG = _VALID | _TYPE0 | _TYPE1;
        if (mode == MODE_GAMEPAD)
            EP1OUTCFG = _VALID | _TYPE0 | _TYPE1;
        IBNIE = _IBNI_EP1;
        SYNCDELAY;
        FIFORESET = _NAKALL | 1;
        if (mode == MODE_GAMEPAD)
        {
            SYNCDELAY;
            OUTPKTEND = _SKIP | 1;
            SYNCDELAY;
            OUTPKTEND = _SKIP | 1;
            gamepad_init();
        }
        else
            keyboard_init();
    }
    SYNCDELAY;
    FIFORESET = 0;
    NAKIE = _IBN;
    usb_config_value = 0;
    usb_remote_wakeup = false;
    if (mode == MODE_LXIO)
        CT1 |= 0x02;
    else
        CT1 &= (uint8_t)~0x02;
    /* Restore normal lamp control after the startup/switch flash sequence. */
    piuio_lights.raw = 0;
    if (mode == MODE_PIUIO)
        piuio_lights.lamp_neons.lamp_led = true;
    mux_lamp_state(&piuio_lights, false);
}

#define SETUP_EP0_OUT_BUF()                                                                                            \
    do                                                                                                                 \
    {                                                                                                                  \
        SUDPTRCTL = _SDPAUTO;                                                                                          \
        EP0BCH = 0;                                                                                                    \
        EP0BCL = 0;                                                                                                    \
    } while (0)

static void piuio_task(void)
{
    __xdata struct usb_req_setup *req;
    if (!pending_setup)
        return;
    req = (__xdata struct usb_req_setup *)SETUPDAT;
    if (req->bRequest != PIUIO_MSG_REQ || req->wLength < 4 || req->wLength > 8)
    {
        pending_setup = false;
        STALL_EP0();
        return;
    }
    if ((req->bmRequestType & USB_DIR_MASK) == USB_DIR_OUT)
    {
        pending_setup = false;
        SETUP_EP0_OUT_BUF();
        while (EP0CS & _BUSY)
            ;
        memcpy(&piuio_lights.buff[0], &EP0BUF[0], 4);
        mux_lamp_state(&piuio_lights, true);
        ACK_EP0();
    }
    else
    {
        while (EP0CS & _BUSY)
            ;
        piuio_reply.raw = current_button_state.raw;
        memset(&EP0BUF[0], 0xff, (uint8_t)req->wLength);
        memcpy(&EP0BUF[0], &piuio_reply.buff[0], 4);
        EP0BUF[6] = 0;
        EP0BUF[7] = 0;
        SETUP_EP0_BUF((uint8_t)req->wLength);
        pending_setup = false;
    }
}

static void protocol_task(void)
{
    if (mode == MODE_PIUIO)
    {
        piuio_task();
    }
    else if (mode == MODE_LXIO)
    {
        if (!(EP2CS & _EMPTY))
        {
            uint16_t length = ((uint16_t)EP2BCH << 8) | EP2BCL;
            if (length == HID_LXIO_EPSIZE)
            {
                memcpy(&lxio_fromgame.raw_buff[0], EP2FIFOBUF, HID_LXIO_EPSIZE);
                lxio_parsereport();
                lxio_response_due = true;
            }
            EP2BCL = 0;
        }
        if (!(EP1INCS & _BUSY) && lxio_response_due)
        {
            lxio_genreport();
            memcpy(&EP1INBUF[0], &lxio_togame.raw_buff[0], HID_LXIO_EPSIZE);
            EP1INBC = HID_LXIO_EPSIZE;
            lxio_response_due = false;
        }
    }
    else if (mode == MODE_GAMEPAD)
    {
        if (!(EP1OUTCS & _EMPTY))
        {
            if (EP1OUTBC == HID_LIGHTS_REPORT_SIZE)
                gamepad_parsereport();
            EP1OUTBC = 0;
        }
        if (pending_ep1_in && gamepad_genreport())
        {
            EP1INBC = HID_GAMEPAD_REPORT_SIZE;
            pending_ep1_in = false;
        }
    }
    else if (pending_ep1_in && keyboard_genreport())
    {
        EP1INBC = HID_KEYBOARD_REPORT_SIZE;
        pending_ep1_in = false;
    }
}

static void mode_button_task(void)
{
    bool both = !current_button_state.cabinet1.btn_TEST && !current_button_state.cabinet1.btn_SERVICE;
    uint16_t now;
    EA = 0;
    now = io_half_ms_ticks;
    EA = 1;
    if (!both)
    {
        hold_active = false;
        hold_latched = false;
        return;
    }
    if (!hold_active)
    {
        hold_active = true;
        hold_start = now;
    }
    else if (!hold_latched && (uint16_t)(now - hold_start) >= HOLD_TICKS)
    {
        hold_latched = true;
        USBCS |= _DISCON;
        mode++;
        if (mode >= MODE_COUNT)
            mode = MODE_PIUIO;
        blink_disconnected_mode();
        configure_mode();
        save_mode();
        USBCS &= ~_DISCON;
    }
}

int main(void)
{
    CPUCS = _CLKSPD1;
    REVCTL = _ENH_PKT | _DYN_OUT;
    USBCS |= _DISCON;
    mode = load_mode();
    EA = 0;
    init_io(true);
    blink_disconnected_mode();
    configure_mode();
    EA = 1;
    usb_init(false);
    for (;;)
    {
        io_task();
        mode_button_task();
        protocol_task();
    }
}
