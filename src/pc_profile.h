// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

// Host wall time. The Windows getrusage shim does not report preemptions.
enum { PC_SHADER, PC_PIPELINE, PC_CACHE_IO, PC_ALLOCATION, PC_FENCE, PC_DECODE, PC_UPLOAD, PC_GROW, PC_PHASES };
uint64_t pc_profile_start(void);
void pc_profile_end(int phase, uint64_t start);
