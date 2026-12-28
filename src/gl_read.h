// SPDX-License-Identifier: GPL-3.0-or-later
// Double-buffer the transfer so the driver can complete a frame while the
// game builds the next. Screenshot requests still read the requested frame.
static void shot(const GxRectangle *from) {
    static GLuint pack[2];
    static int width,height,previous=-1;
    static unsigned previous_frame;
    static int previous_sample;
    int w=from->width*EFB_SCALE,h=from->height*EFB_SCALE;
    if (w<=0 || h<=0) return;
    size_t bytes=(size_t)w*h*4;
    if (!pack[0]) glGenBuffers(2,pack);
    if (w!=width || h!=height) {
        width=w; height=h; previous=-1;
        for (int i=0;i<2;i++) {
            glBindBuffer(GL_PIXEL_PACK_BUFFER,pack[i]);
            glBufferData(GL_PIXEL_PACK_BUFFER,(GLsizeiptr)bytes,NULL,GL_STREAM_READ);
        }
    }
    extern unsigned gx_frame_number(void);
    unsigned frame=gx_frame_number();
    int capture=!pc_sample && gx_shot_wanted();
    int front=previous==0?1:0;
    glBindBuffer(GL_PIXEL_PACK_BUFFER,pack[front]);
    glPixelStorei(GL_PACK_ALIGNMENT,1);
    glReadPixels(from->x*EFB_SCALE,(EFB_HEIGHT-from->y-from->height)*EFB_SCALE,
                 w,h,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
    int delayed=previous>=0 && (previous_frame==frame || previous_frame+1==frame) && !capture;
    if (delayed)
        glBindBuffer(GL_PIXEL_PACK_BUFFER,pack[previous]);
    const void *data=glMapBufferRange(GL_PIXEL_PACK_BUFFER,0,(GLsizeiptr)bytes,GL_MAP_READ_BIT);
    if (data) {
        extern void pc_gl_pixels(const uint8_t *,int,int,int,int);
        pc_gl_pixels(data,w,h,capture,delayed?previous_sample:pc_sample);
        glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER,0);
    previous=capture?-1:front;
    previous_sample=pc_sample;
    previous_frame=frame;
}
