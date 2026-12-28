// Private GPU handles cannot cross API boundaries. Each renderer retains
// its own programs and decoded texture cache while inactive.
extern int pc_wanted_scale(void),pc_wanted_backend(void),pc_wanted_aa(void);
extern void pc_swap_shaders(void),pc_swap_copies(void);
extern void pc_vk_resize(void),pc_gl_resize(void);
static void pc_reconfigure(void) {
    static int aa=-1;
    int next=pc_wanted_backend(),scale=pc_wanted_scale(),mode=pc_wanted_aa();
    int was_gl=gx_backend==&gx_backend_opengl;
    if (next==was_gl && gx_scale_numerator==scale && aa==mode) return;
    aa=mode;
    if (next!=was_gl) {
        pc_swap_copies();
        pc_swap_shaders();
        cache=pc_caches[next];
        gx_backend=next?&gx_backend_opengl:&gx_backend_vulkan;
        if (!initialized[next]) {
            gx_backend->window_ready(NULL);
            start();
        }
    }
    gx_scale_numerator=scale;
    if (next) pc_gl_resize();
    else pc_vk_resize();
    for (int i=0;i<XF_PARTS;i++) ++gx_xf_written[i];
}
