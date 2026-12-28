#ifndef _IO_H_
#define _IO_H_

#include <stdint.h>
#include "piuio.h"

#include <fx2regs.h>

// TODO: Figure out why this math "makes sense"
#define TIMER0_COUNT (65536 - (48000000 / (24 * 500)))
#define TIMER1_COUNT (65536 - (48000000 / (24 * 1000)))

#define SENSOR_MUX_DELAY 100

// the original firmware delays for ~1us
#define DELAY_OUTPUT_4C 1

// the original firmware delayed for ~7us
#define DELAY_INPUT_4C 18

// used for toggling the usbhs chirp.
_IOR(0xE6FB) CT1;

void init_io(bool en_autopoll);

void push_lights(piuio_output_state_t *light_state);
piuio_input_state_t get_input_state(void);

void create_exchange(void);
void mux_lamp_state(piuio_output_state_t *light_state_from_game, bool is_from_game);

void io_task(void);
void set_reactive_lights(void);

extern piuio_input_state_t volatile current_button_state;
extern piuio_input_state_t volatile all_states[PIUIO_NUM_SENSORS];

#ifdef FUSION_MULTI
extern volatile uint16_t io_half_ms_ticks;
#endif

#endif
