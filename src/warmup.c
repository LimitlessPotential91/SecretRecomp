// SPDX-License-Identifier: GPL-3.0-or-later
#include "pc_cache.h"

// The launcher runs this short-lived process before Play. main has loaded
// the local title and selected its folders, but has not started emulation,
// storage, audio, controllers or a window. Only Vulkan has a persistent
// compiled cache. OpenGL still uses its normal in-context recipe replay.
int pc_warming;
int pc_warmup(void) {
    pc_progress("device",0,1);
    gx_backend_choose();
    if (gx_backend!=&gx_backend_vulkan) {
        fprintf(stderr,"Select Vulkan in PC Settings to warm the Vulkan cache. OpenGL prepares programs during Play.\n");
        return 10;
    }
    gx_backend->window_ready(NULL);
    gx_draw_start();
    return pc_finish_cache();
}
