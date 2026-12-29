// Included by gx_vulkan.c. Finish the current batch before replacing any
// framebuffer that may still be referenced by a submitted command buffer.
void pc_vk_resize(void) {
    if (vk_scale==gx_scale_numerator) return;
    finish_commands();
    pc_device_idle();
    VkFramebuffer fb[]={vk.efb_framebuffer,visible_framebuffer,depthless_framebuffer,visible_depthless_framebuffer};
    for (int i=0;i<4;i++) vkDestroyFramebuffer(vk.device,fb[i],NULL);
    VkImageView views[]={vk.efb_color_view,vk.efb_depth_view,scratch_depth_view};
    VkImage images[]={vk.efb_color,vk.efb_depth,scratch_depth};
    VkDeviceMemory memory[]={color_memory,depth_memory,scratch_memory};
    for (int i=0;i<3;i++) {
        vkDestroyImageView(vk.device,views[i],NULL);
        vkDestroyImage(vk.device,images[i],NULL);
        vkFreeMemory(vk.device,memory[i],NULL);
    }
    if (picture_ring.buffer) {
        vkUnmapMemory(vk.device,picture_ring.memory);
        vkDestroyBuffer(vk.device,picture_ring.buffer,NULL);
        vkFreeMemory(vk.device,picture_ring.memory,NULL);
        picture_ring=(Ring){0};
    }
    create_efb();
    blank_efb(vk.frame->draw);
}

// Capture each extra exposure in the same command buffer as the game
// image. One submission and one publication per tick even with VSync.
void pc_vk_sample(const GxRectangle *from) {
    extern void pc_copy_gpu(VkCommandBuffer,VkImage,VkRect2D);
    flush_run();
    record_reads();
    give_up_layer();
    leave_strip();
    end_pass();
    efb_color_to_source(vk.frame->draw);
    pc_copy_gpu(vk.frame->draw,vk.efb_color,clip_to_efb(from));
    efb_color_to_target(vk.frame->draw);
}
