// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "gx_backend.h"

// The command thread alone uses the recorder. Compilation, texture creation
// and the game's memory and timing operations still happen exactly once.
extern const GxBackend *pc_recorder;
extern int pc_replaying,pc_sample;
static inline const GxBackend *pc_sink(void) {
    return pc_recorder ? pc_recorder : gx_backend;
}
void pc_player_mesh(uint64_t material);
void pc_start_frame(void);
void pc_flush_frame(void);
void pc_finish_frame(const GxRectangle *from);
void pc_vk_sample(const GxRectangle *from);
int pc_gpu_samples(void);
void pc_shader_reset(void);
