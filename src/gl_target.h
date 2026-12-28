// Included in gx_gl.c after context creation. Keep the single-sample target
// available for GX depth copies and the readback path even with MSAA enabled.
static GLuint pc_resolve, pc_color, pc_depth, pc_ms, pc_ms_color, pc_ms_depth;
static int gl_scale, multisample;
extern int pc_wanted_aa(void);

void pc_gl_resize(void) {
    int ms=pc_wanted_aa()==4;
    GLint max_samples;
    glGetIntegerv(GL_MAX_SAMPLES,&max_samples);
    ms=ms && max_samples>=4;
    if (gl_scale==gx_scale_numerator && multisample==ms) return;
    gl_scale=gx_scale_numerator;
    multisample=ms;
    int w=EFB_WIDTH*EFB_SCALE,h=EFB_HEIGHT*EFB_SCALE;
    if (!pc_resolve) {
        glGenFramebuffers(1,&pc_resolve);
        glGenRenderbuffers(1,&pc_color);
        glGenRenderbuffers(1,&pc_depth);
        glGenFramebuffers(1,&pc_ms);
        glGenRenderbuffers(1,&pc_ms_color);
        glGenRenderbuffers(1,&pc_ms_depth);
    }
    for (int i=0;i<=ms;i++) {
        efb=i?pc_ms:pc_resolve;
        glBindFramebuffer(GL_FRAMEBUFFER,efb);
        for (int d=0;d<2;d++) {
            GLuint target=d?(i?pc_ms_depth:pc_depth):(i?pc_ms_color:pc_color);
            glBindRenderbuffer(GL_RENDERBUFFER,target);
            glRenderbufferStorageMultisample(GL_RENDERBUFFER,i?4:0,d?GL_DEPTH_COMPONENT24:GL_RGBA8,w,h);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER,d?GL_DEPTH_ATTACHMENT:GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,target);
        }
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) abort();
    }
    glDisable(GL_SCISSOR_TEST);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
}

static void pc_readable(GLbitfield mask) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER,efb);
    if (!multisample) return;
    int w=EFB_WIDTH*EFB_SCALE,h=EFB_HEIGHT*EFB_SCALE;
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,pc_resolve);
    glBlitFramebuffer(0,0,w,h,0,0,w,h,mask,GL_NEAREST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,pc_resolve);
}
