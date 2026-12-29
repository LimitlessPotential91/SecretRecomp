// SPDX-License-Identifier: GPL-3.0-or-later
// Share the GX graphics queue with SDL. A new frame stays in device memory.
// Only explicit screenshots, headless runs and GL use the CPU frame path.
#include "gx_vulkan.h"
#include "pc.h"
#include "motion.h"
#include <SDL3/SDL_vulkan.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <shaderc/shaderc.h>

int pc_shared;
// SDL may block in RenderPresent for an entire refresh. An ordinary
// mutex lets the display thread immediately take it again indefinitely.
// Issue tickets with a short-lived mutex so a waiting GX submit goes
// before the next present. Waiters sleep, including when minimized.
static pthread_mutex_t queue=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t turn=PTHREAD_COND_INITIALIZER;
static unsigned next_ticket,serving;
void pc_lock(void) {
    if (!pc_shared) return;
    pthread_mutex_lock(&queue);
    unsigned ticket=next_ticket++;
    while (ticket!=serving) pthread_cond_wait(&turn,&queue);
    pthread_mutex_unlock(&queue);
}
void pc_unlock(void) {
    if (!pc_shared) return;
    pthread_mutex_lock(&queue);
    if (++serving!=next_ticket) pthread_cond_broadcast(&turn);
    pthread_mutex_unlock(&queue);
}

// Recording and publication need only the image ring. Never wait for
// the queue while holding this lock. The display owns both during resize.
static pthread_mutex_t images=PTHREAD_MUTEX_INITIALIZER;
void pc_device_idle(void) {
    pc_lock();
    vkDeviceWaitIdle(vk.device);
    pc_unlock();
}
void pc_queue_idle(void) {
    pc_lock();
    vkQueueWaitIdle(vk.queue);
    pc_unlock();
}
const char *const *pc_extensions(uint32_t *count) {
    return pc_shared==1?SDL_Vulkan_GetInstanceExtensions(count):NULL;
}
SDL_Renderer *pc_vulkan_renderer(void) {
    pc_shared=1;
    vk_create_instance_and_surface(NULL);
    if (!SDL_Vulkan_CreateSurface(screen,vk.instance,NULL,&vk.surface)) {
        pc_shared=0;
        return NULL;
    }
    vk_create_device();
    SDL_PropertiesID p=SDL_CreateProperties();
    SDL_SetPointerProperty(p,SDL_PROP_RENDERER_CREATE_WINDOW_POINTER,screen);
    SDL_SetStringProperty(p,SDL_PROP_RENDERER_CREATE_NAME_STRING,"vulkan");
    SDL_SetPointerProperty(p,SDL_PROP_RENDERER_CREATE_VULKAN_INSTANCE_POINTER,vk.instance);
    SDL_SetNumberProperty(p,SDL_PROP_RENDERER_CREATE_VULKAN_SURFACE_NUMBER,(intptr_t)vk.surface);
    SDL_SetPointerProperty(p,SDL_PROP_RENDERER_CREATE_VULKAN_PHYSICAL_DEVICE_POINTER,vk.physical);
    SDL_SetPointerProperty(p,SDL_PROP_RENDERER_CREATE_VULKAN_DEVICE_POINTER,vk.device);
    SDL_SetNumberProperty(p,SDL_PROP_RENDERER_CREATE_VULKAN_GRAPHICS_QUEUE_FAMILY_INDEX_NUMBER,vk.queue_family);
    SDL_SetNumberProperty(p,SDL_PROP_RENDERER_CREATE_VULKAN_PRESENT_QUEUE_FAMILY_INDEX_NUMBER,vk.queue_family);
    SDL_Renderer *result=SDL_CreateRendererWithProperties(p);
    SDL_DestroyProperties(p);
    vk.surface=VK_NULL_HANDLE;
    vk.show_queue=VK_NULL_HANDLE;
    if (!result) {
        fprintf(stderr,"Vulkan presentation unavailable: %s\n",SDL_GetError());
        pc_shared=0;
    } else fprintf(stderr,"Vulkan presentation on shared device\n");
    return result;
}

typedef struct { VkImage image; VkDeviceMemory memory; VkImageView view; SDL_Texture *texture; } Image;
static Image raw[3],extra[2][3],output;
static int width,height,request_w,request_h,head=-1,bank,available,building,count,shown;
static uint64_t arrival,first;
static int history,last_index=-1,last_aa=-1;
static VkPipeline pipeline;
static VkPipelineLayout layout;
static VkDescriptorSet sets[3];
static VkCommandPool pool;
static VkCommandBuffer commands[3];
static VkFence fences[3];
static VkSampler sampler;
static unsigned serial;
static void transition(VkCommandBuffer cmd,Image *i,VkImageLayout before,VkImageLayout after) {
    VkImageMemoryBarrier b={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.image=i->image,
        .srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,
        .oldLayout=before,.newLayout=after,.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1},
        .srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_MEMORY_READ_BIT,
        .dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,NULL,0,NULL,1,&b);
}

static void release(Image *i) {
    if (i->image) {
        if (i->texture) SDL_DestroyTexture(i->texture);
        vkDestroyImageView(vk.device,i->view,NULL);
        vkDestroyImage(vk.device,i->image,NULL);
        vkFreeMemory(vk.device,i->memory,NULL);
    }
    *i=(Image){0};
}
static void allocate(Image *i,int w,int h,int target) {
    release(i);
    VkFormat fmt=COLOR_FORMAT;
    VkImageUsageFlags usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    if (target) usage|=VK_IMAGE_USAGE_STORAGE_BIT;
    vk_create_image(fmt,usage,w,h,1,&i->image,&i->memory);
    i->view=vk_create_view(i->image,fmt,VK_IMAGE_ASPECT_COLOR_BIT,1,(VkComponentMapping){0});
    if (pc_shared==2) return;
    SDL_PropertiesID p=SDL_CreateProperties();
    SDL_SetNumberProperty(p,SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER,SDL_PIXELFORMAT_RGBA32);
    SDL_SetNumberProperty(p,SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER,w);
    SDL_SetNumberProperty(p,SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER,h);
    SDL_SetNumberProperty(p,SDL_PROP_TEXTURE_CREATE_VULKAN_TEXTURE_NUMBER,(intptr_t)i->image);
    SDL_SetNumberProperty(p,SDL_PROP_TEXTURE_CREATE_VULKAN_LAYOUT_NUMBER,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    i->texture=SDL_CreateTextureWithProperties(canvas,p);
    SDL_DestroyProperties(p);
    if (!i->texture) { fprintf(stderr,"Vulkan texture: %s\n",SDL_GetError()); abort(); }
    SDL_SetTextureBlendMode(i->texture,SDL_BLENDMODE_NONE);
}

static void setup(void) {
    static const char *source=
#include "post.inc"
    ;
    shaderc_compiler_t compiler=shaderc_compiler_initialize();
    shaderc_compilation_result_t code=shaderc_compile_into_spv(compiler,source,strlen(source),
        shaderc_compute_shader,"presentation","main",NULL);
    if (shaderc_result_get_compilation_status(code)!=shaderc_compilation_status_success) {
        fprintf(stderr,"Presentation shader: %s\n",shaderc_result_get_error_message(code));
        abort();
    }
    VkShaderModule shader;
    VkShaderModuleCreateInfo ci={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
        .codeSize=shaderc_result_get_length(code),.pCode=(const uint32_t *)shaderc_result_get_bytes(code)};
    vk_check(vkCreateShaderModule(vk.device,&ci,NULL,&shader),"post shader");
    shaderc_result_release(code);
    shaderc_compiler_release(compiler);
    VkDescriptorSetLayoutBinding bindings[3];
    for (int i=0;i<3;i++) bindings[i]=(VkDescriptorSetLayoutBinding){i,i<2?VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:
        VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,NULL};
    VkDescriptorSetLayoutCreateInfo di={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
        .bindingCount=3,.pBindings=bindings};
    VkDescriptorSetLayout d;
    vk_check(vkCreateDescriptorSetLayout(vk.device,&di,NULL,&d),"post bindings");
    VkPushConstantRange range={VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(int)};
    VkPipelineLayoutCreateInfo li={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,
        .pSetLayouts=&d,.pushConstantRangeCount=1,.pPushConstantRanges=&range};
    vk_check(vkCreatePipelineLayout(vk.device,&li,NULL,&layout),"post layout");
    VkComputePipelineCreateInfo pi={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.layout=layout,
        .stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=shader,.pName="main"}};
    vk_check(vkCreateComputePipelines(vk.device,VK_NULL_HANDLE,1,&pi,NULL,&pipeline),"post pipeline");
    vkDestroyShaderModule(vk.device,shader,NULL);
    VkDescriptorPoolSize sizes[]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,6},{VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,3}};
    VkDescriptorPoolCreateInfo dpi={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=3,.poolSizeCount=2,.pPoolSizes=sizes};
    VkDescriptorPool descriptors;
    vk_check(vkCreateDescriptorPool(vk.device,&dpi,NULL,&descriptors),"post descriptors");
    VkDescriptorSetLayout layouts[]={d,d,d};
    VkDescriptorSetAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=descriptors,
        .descriptorSetCount=3,.pSetLayouts=layouts};
    vk_check(vkAllocateDescriptorSets(vk.device,&ai,sets),"post sets");
    VkCommandPoolCreateInfo cp={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=vk.queue_family,
        .flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};
    vk_check(vkCreateCommandPool(vk.device,&cp,NULL,&pool),"post command pool");
    VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=pool,.commandBufferCount=3};
    vk_check(vkAllocateCommandBuffers(vk.device,&ca,commands),"post commands");
    VkFenceCreateInfo fi={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,.flags=VK_FENCE_CREATE_SIGNALED_BIT};
    for (int i=0;i<3;i++) vk_check(vkCreateFence(vk.device,&fi,NULL,&fences[i]),"post fence");
    VkSamplerCreateInfo si={.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,.magFilter=VK_FILTER_LINEAR,.minFilter=VK_FILTER_LINEAR,
        .addressModeU=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,.addressModeV=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE};
    vk_check(vkCreateSampler(vk.device,&si,NULL,&sampler),"post sampler");
}

static void resize(void) {
    vk_check(vkDeviceWaitIdle(vk.device),"resize presentation images");
    width=request_w; height=request_h;
    fprintf(stderr,"GX frame size %d x %d (GPU)\n",width,height);
    for (int i=0;i<3;i++) {
        allocate(&raw[i],width,height,0);
        for (int k=0;k<2;k++) release(&extra[k][i]);
    }
    allocate(&output,width,height,1);
    head=-1;
    arrival=available=building=count=0;
    if (!pipeline) setup();
}

int pc_gpu_samples(void) {
    pthread_mutex_lock(&images);
    int n=available;
    pthread_mutex_unlock(&images);
    return n;
}

// Called between ending the GX render pass and submitting its command buffer.
// Publication happens only after submission, using the same queue as SDL.
int pc_copy_gpu(VkCommandBuffer cmd,VkImage src,VkRect2D area) {
    pthread_mutex_lock(&images);
    int w=area.extent.width,h=area.extent.height;
    if (!w || !h || width!=w || height!=h) {
        request_w=w; request_h=h;
        pthread_mutex_unlock(&images);
        return -1;
    }
    int slot=(head+1)%3;
    Image *target=raw+slot;
    if (pc_sample) {
        if (pc_sample>available) {
            pthread_mutex_unlock(&images);
            return -1;
        }
        target=&extra[!bank][pc_sample-1];
        building=pc_sample;
    }
    transition(cmd,target,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkImageCopy copy={.srcSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.srcOffset={area.offset.x,area.offset.y,0},
        .dstSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.extent={w,h,1}};
    vkCmdCopyImage(cmd,src,VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,target->image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&copy);
    transition(cmd,target,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    pthread_mutex_unlock(&images);
    return slot;
}
void pc_publish(int slot) {
    if (slot<0) return;
    pthread_mutex_lock(&images);
    uint64_t now=SDL_GetTicksNS();
    history=arrival && now-arrival<80000000;
    count=history?building:0;
    arrival=now;
    head=slot; bank=!bank;
    shown=building=0;
    last_index=-1;
    pthread_mutex_unlock(&images);
}

static SDL_Texture *view_locked(uint64_t now) {
    if (request_w && request_h && (width!=request_w || height!=request_h)) resize();
    if (head<0 || pc_wanted_backend()) return NULL;
    if (pc_gameplay()) while (available<pc_samples()) {
        for (int k=0;k<2;k++) allocate(&extra[k][available],width,height,0);
        ++available;
    }
    int index=pc_choose_sample(count,&shown,&first,arrival,now);
    Image *source=index?&extra[bank][index-1]:raw+head;
    if (index!=last_index) pc_presented(index,arrival,now);
    int aa=pc_wanted_aa();
    int reuse=last_index==index && last_aa==aa;
    last_index=index;
    last_aa=aa;
    if (aa!=FXAA && aa!=TAA) return source->texture;
    if (reuse) return output.texture;
    unsigned n=serial++%3;
    VkCommandBuffer cmd=commands[n];
    vk_check(vkWaitForFences(vk.device,1,&fences[n],VK_TRUE,UINT64_MAX),"post wait");
    // Descriptors belong to an individual submission. Only rewrite
    // them after its fence, including when the selected sample changes.
    Image *old=index>1?&extra[bank][index-2]:index==0 && count?&extra[bank][count-1]:raw+(head+2)%3;
    if (!history) old=source;
    VkDescriptorImageInfo info[]={{sampler,source->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {sampler,old->view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{0,output.view,VK_IMAGE_LAYOUT_GENERAL}};
    VkWriteDescriptorSet writes[3];
    for (int j=0;j<3;j++) writes[j]=(VkWriteDescriptorSet){.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
        .dstSet=sets[n],.dstBinding=j,.descriptorCount=1,.descriptorType=j<2?
        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER:VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,.pImageInfo=&info[j]};
    vkUpdateDescriptorSets(vk.device,3,writes,0,NULL);
    vk_check(vkResetFences(vk.device,1,&fences[n]),"post fence reset");
    vk_check(vkResetCommandBuffer(cmd,0),"post command reset");
    VkCommandBufferBeginInfo begin={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vk_check(vkBeginCommandBuffer(cmd,&begin),"post begin");
    transition(cmd,&output,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL);
    vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
    vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,sets+n,0,NULL);
    vkCmdPushConstants(cmd,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof aa,&aa);
    vkCmdDispatch(cmd,(width+7)/8,(height+7)/8,1);
    transition(cmd,&output,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_check(vkEndCommandBuffer(cmd),"post end");
    VkSubmitInfo submit={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cmd};
    vk_check(vkQueueSubmit(vk.queue,1,&submit,fences[n]),"post dispatch");
    return output.texture;
}

SDL_Texture *pc_gpu_view(uint64_t now) {
    pthread_mutex_lock(&images);
    SDL_Texture *result=view_locked(now);
    pthread_mutex_unlock(&images);
    return result;
}
