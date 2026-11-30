/* SPDX-License-Identifier: GPL-3.0-only */
/* CLEPSYDRA's effects: the ECHO and the ROOM in PARALLEL, each fed by its own send (every tap has its own ECHO and
 * ROOM amount, set on the FX page), neither feeding the other.
 *   out = dry + echo(echo sends) + room(room sends)
 * The delay and the hall are LOOPHEADS' (12-bit, as the old samplers): fx12.h, delay.h, hall.h. */
#include "delay.h"
#include "hall.h"

static void effects_process(int32_t *out, const int32_t *echo_in, const int32_t *room_in, uint32_t frames)
{
    uint8_t delay_active = delay_begin_block();
    uint8_t hall_active = hall_begin_block();
    if (!delay_active && !hall_active) return;

    for (uint32_t frame = 0; frame < frames; frame++) {
        int32_t *pair = &out[2u * frame];
        int32_t echo = delay_active ? delay_render(echo_in[frame]) : 0;
        int32_t hl = 0, hr = 0;
        if (hall_active) hall_render(room_in[frame], &hl, &hr);
        int32_t e = echo * delay_state.mix / FX12_GAIN_ONE;
        pair[0] += e + hl * hall.mix / FX12_GAIN_ONE;
        pair[1] += e + hr * hall.mix / FX12_GAIN_ONE;
    }
}
