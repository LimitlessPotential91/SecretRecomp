// SPDX-License-Identifier: GPL-3.0-or-later
// Accumulate adjacent strips until GL state changes. MultiDraw keeps each
// strip's winding and primitive boundaries, even at an odd vertex count.
enum { PC_RUNS=512, PC_BATCH_BYTES=1024*1024 };
static unsigned char stream[PC_BATCH_BYTES];
static GLint first_vertex[PC_RUNS];
static GLsizei length[PC_RUNS];
static int runs;
static size_t bytes_pending;
static const void *next_vertices;
static void flush_strips(void) {
    if (!runs) return;
    glBufferSubData(GL_ARRAY_BUFFER,(GLintptr)stream_at,(GLsizeiptr)bytes_pending,stream);
    if (runs==1) glDrawArrays(GL_TRIANGLE_STRIP,first_vertex[0],length[0]);
    else glMultiDrawArrays(GL_TRIANGLE_STRIP,first_vertex,length,runs);
    stream_at+=bytes_pending;
    runs=0;
    bytes_pending=0;
}
static void vertices_send(const void *data,int count) {
    (void)count;
    next_vertices=data;
}
static void draw(int primitive,int count) {
    size_t bytes=(size_t)count*vertex_bytes;
    if (primitive!=PRIM_STRIP || bytes>PC_BATCH_BYTES) {
        flush_strips();
        send_immediate(next_vertices,count);
        draw_immediate(primitive,count);
        return;
    }
    if (runs==PC_RUNS || bytes_pending+bytes>PC_BATCH_BYTES ||
        stream_at+bytes_pending+bytes>VERTEX_BUFFER_BYTES) flush_strips();
    if (stream_at+bytes>VERTEX_BUFFER_BYTES) {
        glBufferData(GL_ARRAY_BUFFER,VERTEX_BUFFER_BYTES,NULL,GL_STREAM_DRAW);
        stream_at=0;
    }
    first_vertex[runs]=(GLint)((stream_at+bytes_pending)/vertex_bytes);
    length[runs++]=count;
    memcpy(stream+bytes_pending,next_vertices,bytes);
    bytes_pending+=bytes;
}
