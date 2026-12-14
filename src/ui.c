#include "ui.h"
#include <stdint.h>

void enc_init(struct encoder *enc){
    LL_GPIO_SetPinMode(enc->A.pin.port_id, enc->A.pin.pin_id, enc->A.pin.mode);
    LL_GPIO_SetPinMode(enc->B.pin.port_id, enc->B.pin.pin_id, enc->B.pin.mode);

    LL_GPIO_SetPinPull(enc->A.pin.port_id, enc->A.pin.pin_id, enc->A.pin.pull);
    LL_GPIO_SetPinPull(enc->B.pin.port_id, enc->B.pin.pin_id, enc->B.pin.pull);

    exti_enc_setup(&enc->A);
}

static inline uint8_t decode_quad_enc(struct encoder *enc){
    return (enc->B.value[0] << 1) | enc->B.value[1];
}

static inline enum direction
extract_encoder_direction(struct encoder enc[static 1]){
        return (decode_quad_enc(enc) == 1) ? ccw : cw;
}

inline char read_gpio(volatile struct gpio *pin) {
    return (pin->port_id->IDR & (1U << pin->id) ? 1U : 0);
}

bool debounce(volatile struct gpio *g, volatile uint32_t _state){
    uint16_t tmp = _state<<1U | read_gpio(g);
    bool db = (g->pull == LL_GPIO_PULL_UP) ? tmp == 0 : tmp == 3;
    return db;
}

bool button_press(volatile struct button *b){
    return debounce(&b->pin, b->state);
}

static void handle_wave_selection(struct encoder *e, volatile enum direction dir){
    switch (dir) {
    case cw:
        ++e->virtual_wave_button.state;
        break;
    case ccw:
        --e->virtual_wave_button.state;
        break;
    }
    /* bug:: test if this wraps ok with more waves!! */
    e->virtual_wave_button.state &= (WAVE_CTR - 1);
    e->virtual_wave_button.flag = 'i';
}

/*
 *  We may need a better approach here but for now it is acceptable!
 */
static void
handle_distortion_modifier(struct encoder *e, volatile enum direction dir){
        switch (dir) {
        case cw:
                if(e->distortion_modifier < 6)
                        ++e->distortion_modifier;
                else
                        e->distortion_modifier = 6;
                break;

        case ccw:
                if(e->distortion_modifier <= 6)
                        --e->distortion_modifier;
                else
                        e->distortion_modifier = 0;
                break;
        }
}

/* ensure *not inlining* by arm-none-eabi-gcc */
volatile void*
encoder_selection(struct encoder enc[static 1], bool distortion_or_wave){
        enum direction dir = extract_encoder_direction(enc);
        if(!distortion_or_wave)
                handle_wave_selection(enc, dir);
        else
                handle_distortion_modifier(enc, dir);
        return (void*)0;
}

void set_flip_switch(struct flip_switch *f, uint8_t pin_idx){
    set_gpio(f->pins + pin_idx);
    exti_flip_setup(f, pin_idx);
}

static void config_led(struct led *l){
    set_gpio(&l->pin);
    l->state = false;
}

bool toggle_state(struct led *l){
    return !l->state;
}

void
config_display(struct display *d){
        uint8_t led_am = 6, a = 0;
        for(; a < led_am; ++a){
                config_led(&d->leds[a]);
        }
}

static bool
extract_bit(uint8_t number, uint8_t bit){
        return ((number & (1U<<bit)) != 0);
}

#define discard_upper_3b_of_8b     (~0xfe0U)
#define span_in_binary(z)          ((~(0xffU<<(z))) & (0x1fU))
void
octave_recorder(struct display *d, uint8_t span_amount, uint8_t osc){
        d->shift_registers[osc] =
                ((uint16_t)(span_in_binary(span_amount)
                            << (d->octave_shifts[osc] /* - d->backwards_jump[osc] */)))
                & discard_upper_3b_of_8b;
}

void
start_blinker(struct display *d, bool yes_or_no){
        if(yes_or_no)
                (d->blinky->id->DIER) |= (TIM_DIER_UIE); /*enable*/
        else
                (d->blinky->id->DIER) &= ~(TIM_DIER_UIE); /*disable*/
}

static inline void
render_display(struct display *d){
        uint8_t l = 0;
        for(; l < led_numb; ++l){
                write_gpio(&d->leds[l].pin, d->leds[l].state);
        }
}

void
handle_display(struct display *d, uint8_t distortion_level, struct encoder *e, uint8_t osc){
        uint8_t mm_register  = d->shift_registers[osc],
                current_wave = e->virtual_wave_button.state;
        uint8_t a = 0, k = 0, j = 0;

        /* ignore the last led and modify any other from 0-4 (i.e first 5 leds) */
        for(; a < (led_numb - 1); ++a){
                d->leds[a].state = false;
        }
        switch(d->locks[osc]){
        case mode_lock:
                d->view[osc] = wave;
                break;
        case tuner_lock:
                d->view[osc] = tuning;
                break;
        case unlocked_view:
                ;
        }
        switch(d->view[osc]){
        case tuning:
                if(d->tuner_view[osc] == recording){
                        d->octave_shifts[osc] = d->backwards_jump[osc] = 0;
                        d->leds[5].state = true;
                        start_blinker(d, false);
                        /* ^-- bug:: I should clean the blinker in any other case!!
                         *           This flickers led[5] when I exit play mode.
                         *           That means that blinker stays open when exiting from play mode! */
                }else{
                        start_blinker(d, true);
                }
                for(; j<5; ++j){
                        d->leds[j].state = extract_bit(mm_register, j);
                }
                break;

        case dist:
                d->leds[5].state = false;
                if(distortion_level > d->distortion[osc].twenty_percent)
                        d->distortion[osc].change = U8DIVBY25(distortion_level);

                for (; k < d->distortion[osc].change; ++k) {
                        d->leds[k].state = true;
                }
                break;

        case wave:
                d->leds[5].state = false;
                d->leds[current_wave].state = true;
                break;

        case diatonic:
                d->leds[5].state = false;
                d->leds[4].state = true;
                break;
        }

        render_display(d);
}
