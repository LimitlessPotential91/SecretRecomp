// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "gx_backend.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

extern int pc_warming;
int pc_warmup(void);
int pc_finish_cache(void);
uint64_t pc_recipe_id(void);

static inline void pc_progress(const char *phase, unsigned done, unsigned total) {
    if (pc_warming) {
        fprintf(stderr,"SR-WARM %s %u %u\n",phase,done,total);
        fflush(stderr);
    }
}

static inline int pc_valid_state(const GxRenderState *s) {
    return s->blend_source<=GX_FACTOR_INVERSE_SOURCE1_ALPHA &&
           s->blend_target<=GX_FACTOR_INVERSE_SOURCE1_ALPHA &&
           s->blend_source_alpha<=GX_FACTOR_INVERSE_SOURCE1_ALPHA &&
           s->blend_target_alpha<=GX_FACTOR_INVERSE_SOURCE1_ALPHA &&
           s->cull<=GX_CULL_ALL && s->depth_test<=GX_TEST_ALWAYS;
}
