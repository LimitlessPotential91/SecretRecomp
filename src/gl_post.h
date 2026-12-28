// SPDX-License-Identifier: GPL-3.0-or-later
// The presentation shaders share the Vulkan filter. GL 3.3 has no compute
// stage, so temporal resolve uses neighbourhood clipping without optical flow.
static void pc_gl_filter(void) {
    static GLuint targets[3],target_fb,program;
    static int w,h,front,valid;
    int aa=pc_wanted_aa();
    if (aa!=2 && aa!=3) { valid=0; return; }
    GLint before,active,viewport[4];
    GLboolean mask[4];
    glGetIntegerv(GL_CURRENT_PROGRAM,&before);
    glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    glGetIntegerv(GL_VIEWPORT,viewport);
    glGetBooleanv(GL_COLOR_WRITEMASK,mask);
    GLenum flags[]={GL_SCISSOR_TEST,GL_CULL_FACE,GL_BLEND,GL_DEPTH_TEST,GL_COLOR_LOGIC_OP};
    GLboolean enabled[5];
    for (int i=0;i<5;i++) {
        enabled[i]=glIsEnabled(flags[i]);
        glDisable(flags[i]);
    }
    if (!program) {
        static const char *vs="void main(){gl_Position=vec4(vec2((gl_VertexID<<1)&2,gl_VertexID&2)*2.-1.,0.,1.);}";
        static const char *fs=
            "uniform sampler2D current,previous; uniform int aa; out vec4 colour;\n"
#include "filter.inc"
            "void main(){pixel=1./vec2(textureSize(current,0));colour=vec4(filterAt(gl_FragCoord.xy*pixel,vec2(0)),1.);}";
        program=shader_link(compile(GL_VERTEX_SHADER,vs),compile(GL_FRAGMENT_SHADER,fs));
        glGenTextures(3,targets);
        glGenFramebuffers(1,&target_fb);
    }
    glUseProgram(program);
    glActiveTexture(GL_TEXTURE0+SETUP_UNIT);
    if (w!=EFB_WIDTH*EFB_SCALE || h!=EFB_HEIGHT*EFB_SCALE) {
        w=EFB_WIDTH*EFB_SCALE; h=EFB_HEIGHT*EFB_SCALE;
        valid=0;
        for (int i=0;i<3;i++) {
            glBindTexture(GL_TEXTURE_2D,targets[i]);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        }
    }
    front^=1;
    glBindTexture(GL_TEXTURE_2D,targets[front]);
    glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,w,h);
    glActiveTexture(GL_TEXTURE0+SETUP_UNIT+1);
    glBindTexture(GL_TEXTURE_2D,targets[valid?1-front:front]);
    glUniform1i(glGetUniformLocation(program,"current"),SETUP_UNIT);
    glUniform1i(glGetUniformLocation(program,"previous"),SETUP_UNIT+1);
    glUniform1i(glGetUniformLocation(program,"aa"),aa);
    glBindFramebuffer(GL_FRAMEBUFFER,target_fb);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,targets[2],0);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glViewport(0,0,w,h);
    glDrawArrays(GL_TRIANGLES,0,3);
    valid=1;
    glUseProgram(before);
    glActiveTexture(active);
    glViewport(viewport[0],viewport[1],viewport[2],viewport[3]);
    glColorMask(mask[0],mask[1],mask[2],mask[3]);
    for (int i=0;i<5;i++) if (enabled[i]) glEnable(flags[i]);
}
