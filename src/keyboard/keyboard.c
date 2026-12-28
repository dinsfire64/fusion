#include "keyboard.h"
#include "io.h"

#include <fx2regs.h>

// for changing endpoints in the future.
#define EPIN_BUFFER EP1INBUF

// keeps track of the last state sent to the CPU.
uint8_t prev_keyboard_tocpu[HID_KEYBOARD_REPORT_SIZE];

static piuio_output_state_t outgoing_piuio_lights;

// pump P1 qeszc
// pump P2 NUM 79513
static const __code uint8_t pad_scans[10] = {KEYBOARD_SCAN_Q,        KEYBOARD_SCAN_E,        KEYBOARD_SCAN_S,
                                             KEYBOARD_SCAN_Z,        KEYBOARD_SCAN_C,        KEYBOARD_SCAN_KEYPAD_7,
                                             KEYBOARD_SCAN_KEYPAD_9, KEYBOARD_SCAN_KEYPAD_5, KEYBOARD_SCAN_KEYPAD_1,
                                             KEYBOARD_SCAN_KEYPAD_3};

void keyboard_init(void)
{
    // active high.
    memset(&prev_keyboard_tocpu[0], 0, HID_KEYBOARD_REPORT_SIZE);

    // all lights off on start.
    outgoing_piuio_lights.raw = 0;

    outgoing_piuio_lights.lamp_neons.lamp_led = true;

    // force the usb enable to be on all the time in this mode.
    outgoing_piuio_lights.cabinet_lamps.lamp_usb_en = true;
    mux_lamp_state(&outgoing_piuio_lights, false);
}

bool keyboard_genreport(void)
{
    bool changed = false;

    memset(&EPIN_BUFFER[0], 0, HID_KEYBOARD_REPORT_SIZE);

    EPIN_BUFFER[0] = KEYBOARD_REPORTID;

    // active low, so true is "off"

    uint8_t mask = 1;
    for (uint8_t i = 0; i < 5; i++)
    {
        EPIN_BUFFER[1 + i] = (current_button_state.player1.raw & mask) ? 0 : pad_scans[i];
        mask <<= 1;
    }
    mask = 1;
    for (uint8_t i = 0; i < 5; i++)
    {
        EPIN_BUFFER[6 + i] = (current_button_state.player2.raw & mask) ? 0 : pad_scans[5 + i];
        mask <<= 1;
    }

    // pump test/service/coin F1/2/3
    EPIN_BUFFER[11] = current_button_state.cabinet1.btn_SERVICE ? 0x00 : KEYBOARD_SCAN_F1;
    EPIN_BUFFER[12] = current_button_state.cabinet1.btn_TEST ? 0x00 : KEYBOARD_SCAN_F2;
    EPIN_BUFFER[13] = current_button_state.cabinet1.btn_COIN ? 0x00 : KEYBOARD_SCAN_F3;

    // Update the previous report while checking for changes.
    for (uint8_t i = 0; i < HID_KEYBOARD_REPORT_SIZE; i++)
    {
        if (prev_keyboard_tocpu[i] != EPIN_BUFFER[i])
        {
            changed = true;
        }
        prev_keyboard_tocpu[i] = EPIN_BUFFER[i];
    }

    return changed;
}
