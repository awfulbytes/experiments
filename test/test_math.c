#include <assert.h>
#include <stdbool.h>
#include "nco.h"

struct nco dummy = {.mode=free,
                    .bw={.free.min=100, .free.max=14000, .free.cv_raw_max=0x7fff,
                                .tracking.min=220, .tracking.max=1661, .tracking.cv_raw_max=0x7fff},
                    .dstr.level_range={.min=25, .max=129, .cv_raw_max=0x7fff}};

void test_distortion_amount_mapper(void){
    uint16_t dstr_amount = map_uint(0x7fff, &dummy.dstr.level_range);
    assert(dstr_amount == dummy.dstr.level_range.max);

    dstr_amount = map_uint(0x000, &dummy.dstr.level_range);
    assert(dstr_amount == dummy.dstr.level_range.min);
}

void test_pitch_free_mode_mapper(void){
    uint16_t note = map_uint(0x7fff, &dummy.bw.free);
    assert(note == dummy.bw.free.max);

    note = map_uint(0x000, &dummy.bw.free);
    assert(note == dummy.bw.free.min);
}

int main(void){
    test_distortion_amount_mapper();
    test_pitch_free_mode_mapper();
}
