#include "marching_cubes.h"

static Arena_State magma_transient_arena;
static Arena_State magma_persistent_arena;

/*
    sdf is negative if inside the sphere
*/
static float sphere_sdf(Vec3f c, float rho, Vec3f p) {
    Vec3f cp = sub3f(p, c);
    float cp_length = length3f(cp);
    return cp_length - rho;
}

static void magma_make_perspective_mat4f(float n, float f, float aspect, float fov, Mat4f *mat4f_out) {
    float theta = (float)(fov/180.0f*PI);
    float t = 1.0f/tanf(theta*0.5f);
    float x = t/aspect;
    float y = t;
    float z = f/(f - n);
    float u = -n*z;
    float w = 1.0;
    // NOTE: glsl expects matrices to be column major, so just gonna
    // do a sneaky little u <-> w switcheroo
    *mat4f_out = (Mat4f){
        x, 0.0f, 0.0f, 0.0f,
        0.0f, y, 0.0f, 0.0f,
        0.0f, 0.0f, z,    w,
        0.0f, 0.0f, u, 0.0f
    };
}

/*
      y       
      ^       
      |       
      o --> x 
     / 
    z 
*/
static void magma_make_view_mat4f(Magma_Camera *cam, Mat4f *mat4f_out) {
    Vec3f r = cam->local_basis.x;
    Vec3f u = cam->local_basis.y;
    Vec3f f = cam->local_basis.z;
    Vec3f p = cam->position;
    float x = -dot3f(r, p);
    float y =  dot3f(u, p);
    float z = -dot3f(f, p);
    *mat4f_out = (Mat4f){
        r.x, -u.x,  f.x, 0.0f,
        r.y, -u.y,  f.y, 0.0f,
        r.z, -u.z,  f.z, 0.0f,
          x,    y,    z, 1.0f
    };
}

static Magma_Gizmo_Vertex *magma_push_gizmo_vertices(Magma_Context *magma, uint32_t count) {
    Magma_Gizmo_Vertex *result = 0;
    if (magma->gizmo_vertices && magma->gizmo_vertices_count + count < magma->gizmo_vertices_capacity) {
        result = magma->gizmo_vertices + magma->gizmo_vertices_count;
        magma->gizmo_vertices_count += count;
    }
    return result;
}

/*
    pos is the minimum corner such that you can add dim to find the opposite corner.
    col and shape are flat attributes and index 0 is the provoking index.
*/
static void magma_push_gizmo_quad(Magma_Context *magma, Vec3f pos, Vec2f dim, Vec3f basis_x, Vec3f basis_y, Magma_Color col, float shape) {

    // pre-filled index buffer assumes:
    //  
    //  3 ---- 2
    //  |      |
    //  |      |
    //  0 ---- 1
    //
    // Counter-clockwise with 0 as the provoking index.
    // Flat attributes: shape, color

    Magma_Gizmo_Vertex *verts = magma_push_gizmo_vertices(magma, 4);

    if (verts) {

        verts[0].position = pos;
        verts[0].color = col;
        verts[0].texcoord = (Vec2f){ .x = 0.0f, .y = 0.0f };
        verts[0].shape = shape;

        verts[1].position = add3f(pos, scale3f(basis_x, dim.x));
        verts[1].texcoord = (Vec2f){ .x = 1.0f, .y = 0.0f };

        verts[2].position = add3f(pos, add3f(scale3f(basis_x, dim.x), scale3f(basis_y, dim.y)));
        verts[2].texcoord = (Vec2f){ .x = 1.0f, .y = 1.0f };

        verts[3].position = add3f(pos, scale3f(basis_y, dim.y));
        verts[3].texcoord = (Vec2f){ .x = 0.0f, .y = 1.0f };

        magma->gizmo_indices_count += 6;

    }
}

// TODO: figure out how to not hard code the camera...
static inline void magma_gizmo_push_circle(Magma_Context *magma, Vec3f pos, float radius, Magma_Color col) {
    Vec2f dim = { radius, radius };
    magma_push_gizmo_quad(magma, pos, dim, magma->debug_camera.local_basis.x, magma->debug_camera.local_basis.y, col, MAGMA_GIZMO_SHAPE_CIRCLE);
}

static inline void magma_gizmo_push_square(Magma_Context *magma, Vec3f pos, float radius, Magma_Color col) {
    Vec2f dim = { radius, radius };
    magma_push_gizmo_quad(magma, pos, dim, magma->debug_camera.local_basis.x, magma->debug_camera.local_basis.y, col, MAGMA_GIZMO_SHAPE_SQUARE);
}

bool magma_update(Magma_Context *magma, Controller *controller, float dt) {

    /*
        Reset the frame buffers
    */
    {
        ARENA_RESET(&magma_transient_arena);
        magma->gizmo_vertices_count = 0;
        magma->gizmo_vertices_capacity = MAGMA_VERTICES_CAPACITY;
        magma->gizmo_indices_count = 0;
        magma->gizmo_indices_capacity = MAGMA_INDICES_CAPACITY;
    }

    /*
        Update the input and camera
    */
    {
        float horizontal_speed = 5.0f;
        float vertical_speed = 8.0f;

        float move_x = 0.0f;
        float move_y = 0.0f;
        float move_z = 0.0f;

        if (key_is_down(controller, Input_Key_Code_D)) {
            move_x += 1.0f;
        }
        if (key_is_down(controller, Input_Key_Code_A)) {
            move_x -= 1.0f;
        }
        if (key_is_down(controller, Input_Key_Code_Space)) {
            move_y += 1.0f;
        }
        if (key_is_down(controller, Input_Key_Code_Shift)) {
            move_y -= 1.0f;
        }
        if (key_is_down(controller, Input_Key_Code_W)) {
            move_z += 1.0f;
        }
        if (key_is_down(controller, Input_Key_Code_S)) {
            move_z -= 1.0f;
        }

        float look_x = 0.0f;
        float look_y = 0.0f;
        if (key_is_down(controller, Input_Key_Code_Arrow_Down)) {
            look_y -= 1.0f;
        }
        if (key_is_down(controller, Input_Key_Code_Arrow_Up)) {
            look_y += 1.0f;
        }
        if (key_is_down(controller, Input_Key_Code_Arrow_Left)) {
            look_x -= 1.0f;
        }
        if (key_is_down(controller, Input_Key_Code_Arrow_Right)) {
            look_x += 1.0f;
        }

        if (key_was_pressed(controller, Input_Key_Code_Mouse_Right)) {
            platform_hide_mouse(controller, true);
        } else if (key_was_released(controller, Input_Key_Code_Mouse_Right)) {
            platform_hide_mouse(controller, false);
        }

        if (key_is_down(controller, Input_Key_Code_Mouse_Right) && dot2f(controller->right_axis, controller->right_axis) > 0.0001f) {
            look_x = controller->right_axis.x;
            look_y = controller->right_axis.y;
        }

        float look_speed_x = 270.0f;
        float look_speed_y = 200.0f;
        if (look_x > 0.001f || look_x < -0.001f) {
            magma->debug_camera.yaw -= look_x*look_speed_x*dt;
        }
        if (look_y > 0.001f || look_y < -0.001f) {
            magma->debug_camera.pitch += look_y*look_speed_y*dt;
            magma->debug_camera.pitch = CLAMP(magma->debug_camera.pitch, -80.0f, 80.0f);
        }

        Quaternion yaw_q = QUAT(-RADIANS(magma->debug_camera.yaw), (Vec3f){.y = 1.0f});
        magma->debug_camera.local_basis.x = rotate(yaw_q, (Vec3f){.x = 1.0f});
        Quaternion pitch_q = QUAT(-RADIANS(magma->debug_camera.pitch), magma->debug_camera.local_basis.x);
        magma->debug_camera.local_basis.y = rotate(pitch_q, (Vec3f){.y = 1.0f});
        magma->debug_camera.local_basis.z = cross(magma->debug_camera.local_basis.x, magma->debug_camera.local_basis.y);

        float dir_x = magma->debug_camera.local_basis.z.x*move_z + magma->debug_camera.local_basis.x.x*move_x;
        float dir_y = move_y;
        float dir_z = magma->debug_camera.local_basis.z.z*move_z + magma->debug_camera.local_basis.x.z*move_x;

        float dir_norm_sqrt = sqrtf(dir_x*dir_x + dir_y*dir_y + dir_z*dir_z);
        float dir_norm_factor = dir_norm_sqrt > 0.0001f ? 1.0f/dir_norm_sqrt : 0.0f;
        magma->debug_camera.position.x += dir_x*dir_norm_factor*horizontal_speed*dt;
        magma->debug_camera.position.y += dir_y*dir_norm_factor*vertical_speed*dt;
        magma->debug_camera.position.z += dir_z*dir_norm_factor*horizontal_speed*dt;
    }
    
    /*
        Draw vertex positions
    */
    if (0) {

        int grid_width = 8;
        int grid_height = 8;
        int grid_depth = 8;

        int half_grid_width = grid_width/2;
        int half_grid_height = grid_height/2;
        int half_grid_depth = grid_depth/2;

        float hs = 0.5f; // cube half side length

        for (int k = 0; k < grid_depth; ++k) {
            for (int j = 0; j < grid_height; ++j) {
                for (int i = 0; i < grid_width; ++i) {
                    Vec3f c = (Vec3f){ 
                        .x = (float)(i - half_grid_width),
                        .y = (float)(j - half_grid_height),
                        .z = (float)(k - half_grid_depth)
                    };

                    Vec3f positions[8];
                    positions[0] = add3f(c, (Vec3f){ .x = -hs, .y = -hs, .z = -hs });
                    positions[1] = add3f(c, (Vec3f){ .x =  hs, .y = -hs, .z = -hs });
                    positions[2] = add3f(c, (Vec3f){ .x =  hs, .y = -hs, .z =  hs });
                    positions[3] = add3f(c, (Vec3f){ .x = -hs, .y = -hs, .z =  hs });
                    positions[4] = add3f(c, (Vec3f){ .x = -hs, .y =  hs, .z = -hs });
                    positions[5] = add3f(c, (Vec3f){ .x =  hs, .y =  hs, .z = -hs });
                    positions[6] = add3f(c, (Vec3f){ .x =  hs, .y =  hs, .z =  hs });
                    positions[7] = add3f(c, (Vec3f){ .x = -hs, .y =  hs, .z =  hs });

                    float radius = 0.01f;
                    for (uint32_t i = 0; i < ARRAY_COUNT(positions); ++i) {
                        magma_gizmo_push_square(magma, positions[i], radius, MAGMA_COLOR_WHITE);
                    }
                }
            }
        }
    }

    return true;
}

VKAPI_ATTR VkBool32 VKAPI_CALL magma_vulkan_debug_callback(VkDebugUtilsMessageSeverityFlagBitsEXT severity, 
                                                           VkDebugUtilsMessageTypeFlagsEXT type, 
                                                           const VkDebugUtilsMessengerCallbackDataEXT *callback_data, 
                                                           void *user_data) {
    (void)user_data;
    char *vulkan_debug_severity_strings[] = {
        "VERBOSE", "INFO", "WARNING", "ERROR"
    };
    char *vulkan_debug_type_strings[] = {
        "General", "Validation", "Performance", "DAB"
    };

    int severity_index = -1;
    switch (severity) {
        case VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT: {
            severity_index = 0;
        } break;
        case VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT: {
            severity_index = 1;
        } break;
        case VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT: {
            severity_index = 2;
        } break;
        case VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT: {
            severity_index = 3;
        } break;
        default: {}
    }

    int type_index = -1;
    switch (type) {
        case VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT: {
            type_index = 0;
        } break;
        case VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT: {
            type_index = 1;
        } break;
        case VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT: {
            type_index = 2;
        } break;
        case VK_DEBUG_UTILS_MESSAGE_TYPE_DEVICE_ADDRESS_BINDING_BIT_EXT: {
            type_index = 3;
        } break;
        default: {}
    }
    PRINT_ERROR("Vulkan (%s: %s): %s", vulkan_debug_severity_strings[severity_index], vulkan_debug_type_strings[type_index], callback_data->pMessage);
    return VK_TRUE;
}

static bool magma_create_swapchain(Magma_Context *magma) {

    uint32_t window_width, window_height;
    platform_get_window_extent(&window_width, &window_height);

    VkSurfaceCapabilitiesKHR surface_capabilities;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(magma->phys_device, magma->surface, &surface_capabilities);
    magma->swapchain_extent = surface_capabilities.currentExtent;
    if (magma->swapchain_extent.width == UINT32_MAX) {
        magma->swapchain_extent.width = CLAMP(window_width, surface_capabilities.minImageExtent.width, surface_capabilities.maxImageExtent.width);
        magma->swapchain_extent.height = CLAMP(window_height, surface_capabilities.minImageExtent.height, surface_capabilities.maxImageExtent.height);
    }

    uint32_t requested_image_count = surface_capabilities.minImageCount + 1;

    if (vkCreateSwapchainKHR(
            magma->device, 
            &(VkSwapchainCreateInfoKHR){
                .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR,
                .surface = magma->surface,
                .minImageCount = requested_image_count,
                .imageFormat = magma->swapchain_image_format,
                .imageColorSpace = magma->swapchain_image_color_space,
                .imageExtent = magma->swapchain_extent,
                .imageArrayLayers = 1,
                .imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
                .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
                .queueFamilyIndexCount = 0,
                .pQueueFamilyIndices = 0,
                .preTransform = surface_capabilities.currentTransform,
                .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
                .presentMode = magma->swapchain_present_mode,
                .clipped = VK_TRUE,
                .oldSwapchain = VK_NULL_HANDLE,
            }, 
            0, &magma->swapchain
        ) != VK_SUCCESS) {
        PRINT_ERROR("vkCreateSwapchainKHR Failed.");
        return false;
    }

    vkGetSwapchainImagesKHR(magma->device, magma->swapchain, &magma->swapchain_image_count, 0);
    magma->swapchain_images = (VkImage *)malloc(sizeof(VkImage)*magma->swapchain_image_count);
    vkGetSwapchainImagesKHR(magma->device, magma->swapchain, &magma->swapchain_image_count, magma->swapchain_images);

    magma->swapchain_image_views = (VkImageView *)malloc(sizeof(VkImageView)*magma->swapchain_image_count);
    magma->swapchain_framebuffers = (VkFramebuffer *)malloc(sizeof(VkFramebuffer)*magma->swapchain_image_count);

    for (uint32_t i = 0; i < magma->swapchain_image_count; ++i) {
        if (vkCreateImageView(
                magma->device,
                &(VkImageViewCreateInfo){
                    .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                    .image = magma->swapchain_images[i],
                    .viewType = VK_IMAGE_VIEW_TYPE_2D,
                    .format = magma->swapchain_image_format,
                    .components.r = VK_COMPONENT_SWIZZLE_IDENTITY,
                    .components.g = VK_COMPONENT_SWIZZLE_IDENTITY,
                    .components.b = VK_COMPONENT_SWIZZLE_IDENTITY,
                    .components.a = VK_COMPONENT_SWIZZLE_IDENTITY,
                    .subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                    .subresourceRange.baseMipLevel = 0,
                    .subresourceRange.levelCount = 1,
                    .subresourceRange.baseArrayLayer = 0,
                    .subresourceRange.layerCount = 1,
                }, 0, &magma->swapchain_image_views[i]
            ) != VK_SUCCESS) {
            PRINT_ERROR("Failed to create image view for swapchain.");
            return false;
        }

        if (vkCreateFramebuffer(
                magma->device, 
                &(VkFramebufferCreateInfo){
                    .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
                    .renderPass = magma->swapchain_render_pass,
                    .attachmentCount = 1,
                    .pAttachments = &magma->swapchain_image_views[i],
                    .width  = magma->swapchain_extent.width,
                    .height = magma->swapchain_extent.height,
                    .layers = 1,
                }, 
                0, &magma->swapchain_framebuffers[i]
            ) != VK_SUCCESS) {
            PRINT_ERROR("vkCreateFramebuffer failed.");
            return false;
        }
    }

    magma->swapchain_ready = true;

    return true;
}

static bool magma_allocate_video_memory(VkDevice device, 
                                        VkPhysicalDevice phys_device, 
                                        VkMemoryRequirements *requirements, 
                                        VkMemoryPropertyFlags desired_props, 
                                        VkDeviceMemory *memory_out) {

    VkPhysicalDeviceMemoryProperties device_memory_props;
    vkGetPhysicalDeviceMemoryProperties(phys_device, &device_memory_props);
    uint32_t filter = requirements->memoryTypeBits;
    uint32_t memory_type_index = UINT32_MAX;
    for (uint32_t i = 0; i < device_memory_props.memoryTypeCount; ++i) {
        if ((filter & (1 << i)) && (device_memory_props.memoryTypes[i].propertyFlags & desired_props) == desired_props)
            memory_type_index = i;
    }

    if (memory_type_index == UINT32_MAX) {
        PRINT_ERROR("Failed to find required memory index");
        return false;
    }

    if (vkAllocateMemory(
            device,
            &(VkMemoryAllocateInfo){
                .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
                .allocationSize = requirements->size,
                .memoryTypeIndex = memory_type_index,
            }, 0, memory_out
        ) != VK_SUCCESS) {
        PRINT_ERROR("Failed to allocate video memory.");
        return false;
    }

    return true;
}

static bool magma_begin_blocking_commands(VkDevice device,
                                          VkCommandPool transient_pool,
                                          VkCommandBuffer *cmd_out) {
    if (vkAllocateCommandBuffers(
            device, 
            &(VkCommandBufferAllocateInfo){
                .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                .commandPool = transient_pool,
                .commandBufferCount = 1,
            }, cmd_out
        ) != VK_SUCCESS) {
        PRINT_ERROR("vkAllocateCommandBuffers");
        return false;
    }
    if (vkBeginCommandBuffer(
            *cmd_out, 
            &(VkCommandBufferBeginInfo){
                .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
            }
        ) != VK_SUCCESS) {
        PRINT_ERROR("vkBeginCommandBuffer");
        return false;
    }
    return true;
}

static bool magma_end_blocking_commands(VkDevice device,
                                        VkCommandBuffer cmd,
                                        VkCommandPool transient_pool, 
                                        VkQueue queue) {

    if (vkEndCommandBuffer(cmd) != VK_SUCCESS) {
        PRINT_ERROR("vkEndCommandBuffer");
        return false;
    }
    if (vkQueueSubmit(
            queue, 1, 
            &(VkSubmitInfo){
                .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                .commandBufferCount = 1,
                .pCommandBuffers = &cmd,
            }, VK_NULL_HANDLE) != VK_SUCCESS) {
        PRINT_ERROR("vkQueueSubmit (0x%x)", queue);
        return false;
    }
    vkQueueWaitIdle(queue);
    vkFreeCommandBuffers(device, transient_pool, 1, &cmd);
    return true;
}

static bool magma_create_buffer(VkDevice device,
                                VkPhysicalDevice phys_device,
                                VkDeviceSize size,
                                VkBufferUsageFlags usage,
                                VkMemoryPropertyFlags props,
                                VkBuffer *buffer_out,
                                VkDeviceMemory *memory_out) {

    if (vkCreateBuffer(
            device, 
            &(VkBufferCreateInfo){
                .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
                .size = size,
                .usage = usage,
                .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
            }, 0, buffer_out
        ) != VK_SUCCESS) {
        PRINT_ERROR("vkCreateBuffer");
        return false;
    }

    VkMemoryRequirements requirements;
    vkGetBufferMemoryRequirements(device, *buffer_out, &requirements);

    if (!magma_allocate_video_memory(
            device,
            phys_device,
            &requirements,
            props,
            memory_out
        )) {
        return false;
    }
    vkBindBufferMemory(device, *buffer_out, *memory_out, 0);
    return true;
}

static bool magma_create_device_local_buffer(VkDevice device, 
                                             VkPhysicalDevice phys_device,
                                             VkCommandPool transient_pool,
                                             VkQueue graphics_queue,
                                             void *src,
                                             VkDeviceSize size,
                                             VkBufferUsageFlags usage,
                                             VkBuffer *buffer_out,
                                             VkDeviceMemory *memory_out) {

    VkBuffer        staging_buffer;
    VkDeviceMemory  staging_buffer_memory;
    if (!magma_create_buffer(
            device, 
            phys_device, 
            size, 
            VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
            &staging_buffer,
            &staging_buffer_memory
        )) {
        PRINT_ERROR("Failed to create staging buffer for vertex buffer.");
        return false;
    }

    void *dest;
    vkMapMemory(device, staging_buffer_memory, 0, size, 0, &dest);
    memcpy(dest, src, size);
    vkUnmapMemory(device, staging_buffer_memory);

    if (!magma_create_buffer(
            device, 
            phys_device, 
            size, 
            VK_BUFFER_USAGE_TRANSFER_DST_BIT|usage,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
            buffer_out,
            memory_out
        )) {
        PRINT_ERROR("Failed to create voxel uniform buffer.");
        return false;
    }

    VkCommandBuffer cmd;
    if (!magma_begin_blocking_commands(device, transient_pool, &cmd)) {
        return false;
    }
    vkCmdCopyBuffer(cmd, staging_buffer, *buffer_out, 1, &(VkBufferCopy){ .size = size });
    if (!magma_end_blocking_commands(device, cmd, transient_pool, graphics_queue)) {
        return false;
    }

    vkDestroyBuffer(device, staging_buffer, 0);
    vkFreeMemory(device, staging_buffer_memory, 0);
    return true;
}

static bool magma_create_image(VkDevice device,
                               VkPhysicalDevice phys_device,
                               uint32_t width, uint32_t height,
                               VkFormat format,
                               VkImageTiling tiling,
                               VkImageUsageFlagBits usage,
                               VkMemoryPropertyFlags props,
                               VkSampleCountFlagBits sample_count,
                               VkImageAspectFlagBits aspect_mask,
                               VkImage *image_out,
                               VkDeviceMemory *memory_out,
                               VkImageView *view_out) {

    if (vkCreateImage(
            device,
            &(VkImageCreateInfo){
                .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                .imageType = VK_IMAGE_TYPE_2D,
                .extent.width = width,
                .extent.height = height,
                .extent.depth = 1,
                .mipLevels = 1,
                .arrayLayers = 1,
                .format = format,
                .tiling = tiling,
                .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                .usage = usage,
                .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
                .samples = sample_count,
                .flags = 0,
            }, 0, image_out
        ) != VK_SUCCESS) {
        PRINT_ERROR("vkCreateImage");
        return false;
    }

    VkMemoryRequirements requirements;
    vkGetImageMemoryRequirements(device, *image_out, &requirements);

    if (!magma_allocate_video_memory(
            device, 
            phys_device, 
            &requirements,
            props,
            memory_out
        )) {
        PRINT_ERROR("Failed to allocate image memory.");
        return false;
    }
    vkBindImageMemory(device, *image_out, *memory_out, 0);

    if (vkCreateImageView(
            device,
            &(VkImageViewCreateInfo){
                .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,
                .image = *image_out,
                .viewType = VK_IMAGE_VIEW_TYPE_2D,
                .format = format,
                .components.r = VK_COMPONENT_SWIZZLE_IDENTITY,
                .components.g = VK_COMPONENT_SWIZZLE_IDENTITY,
                .components.b = VK_COMPONENT_SWIZZLE_IDENTITY,
                .components.a = VK_COMPONENT_SWIZZLE_IDENTITY,
                .subresourceRange.aspectMask = aspect_mask,
                .subresourceRange.baseMipLevel = 0,
                .subresourceRange.levelCount = 1,
                .subresourceRange.baseArrayLayer = 0,
                .subresourceRange.layerCount = 1,
            }, 0, view_out
        ) != VK_SUCCESS) {
        PRINT_ERROR("vkCreateImageView");
        return false;
    }

    return true;
}

static bool magma_create_pipeline(VkDevice device,
                                  Magma_Program *program,
                                  Magma_Pipeline_Options *opts,
                                  VkPipelineLayout *layout_out,
                                  VkPipeline *pipeline_out) {

    VkShaderModule vert_module;
    {
        if (vkCreateShaderModule(
                device, 
                &(VkShaderModuleCreateInfo){
                    .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
                    .codeSize = program->vert_spv_len,
                    .pCode = (uint32_t *)program->vert_spv,
                }, 0, &vert_module
            ) != VK_SUCCESS) {
            PRINT_ERROR("vkCreateShaderModule failed.");
            return false;
        }
    }

    VkShaderModule frag_module;
    {
        if (vkCreateShaderModule(
                device, 
                &(VkShaderModuleCreateInfo){
                    .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
                    .codeSize = program->frag_spv_len,
                    .pCode = (uint32_t *)program->frag_spv,
                }, 0, &frag_module
            ) != VK_SUCCESS) {
            PRINT_ERROR("vkCreateShaderModule failed.");
            return false;
        }
    }

    VkPipelineShaderStageCreateInfo shader_stage_infos[] = {
        (VkPipelineShaderStageCreateInfo) {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_VERTEX_BIT,
            .module = vert_module,
            .pName = "main",
        },
        (VkPipelineShaderStageCreateInfo) {
            .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
            .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
            .module = frag_module,
            .pName = "main",
        },
    };

    VkPipelineVertexInputStateCreateInfo vert_input_info = {};
    vert_input_info.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vert_input_info.vertexBindingDescriptionCount = opts->binding_description_count;
    vert_input_info.pVertexBindingDescriptions = opts->binding_descriptions;
    vert_input_info.vertexAttributeDescriptionCount = opts->attribute_count;
    vert_input_info.pVertexAttributeDescriptions = opts->attributes;

    VkPipelineInputAssemblyStateCreateInfo input_assembly_info = {};
    input_assembly_info.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    input_assembly_info.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    input_assembly_info.primitiveRestartEnable = VK_FALSE;

    VkViewport viewport = {};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width  = (float)opts->target_width;
    viewport.height = (float)opts->target_height;
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;

    VkRect2D scissor = {};
    scissor.offset = (VkOffset2D){ 0, 0 };
    scissor.extent = (VkExtent2D){ opts->target_width, opts->target_height };

    VkDynamicState dynamic_states[] = {
        VK_DYNAMIC_STATE_VIEWPORT,
        VK_DYNAMIC_STATE_SCISSOR,
    };
    VkPipelineDynamicStateCreateInfo dynamic_state_info = {};
    dynamic_state_info.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic_state_info.dynamicStateCount = ARRAY_COUNT(dynamic_states);
    dynamic_state_info.pDynamicStates = dynamic_states;

    VkPipelineViewportStateCreateInfo viewport_state_info = {};
    viewport_state_info.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport_state_info.viewportCount = 1;
    viewport_state_info.pViewports = &viewport;
    viewport_state_info.scissorCount = 1;
    viewport_state_info.pScissors = &scissor;

    VkPipelineRasterizationStateCreateInfo rasterizer = {};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.depthClampEnable = VK_FALSE; // needs feature. useful for shadow maps.
    rasterizer.rasterizerDiscardEnable = VK_FALSE; // useful for compute-like geometry shaders. process vertices for later use.
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL; // needs feature. other options VK_POLYGON_MODE_LINE for edges and VK_POLYGON_MODE_POINT for just the vertices
    rasterizer.lineWidth = 1.0f;
    rasterizer.cullMode = opts->cull_mode;
    rasterizer.frontFace = opts->front_face;
    rasterizer.depthBiasEnable = VK_FALSE;

    VkPipelineMultisampleStateCreateInfo multisample_info = {};
    multisample_info.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisample_info.sampleShadingEnable = VK_FALSE;
    multisample_info.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    multisample_info.minSampleShading = 1.0f;

    VkPipelineDepthStencilStateCreateInfo depth_stencil_info = {};
    if (opts->depth_op != VK_COMPARE_OP_NEVER) {
        depth_stencil_info.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depth_stencil_info.depthTestEnable = VK_TRUE;
        depth_stencil_info.depthWriteEnable = VK_TRUE;
        depth_stencil_info.depthCompareOp = opts->depth_op;
        depth_stencil_info.depthBoundsTestEnable = VK_FALSE;
        depth_stencil_info.minDepthBounds = 0.0f;
        depth_stencil_info.maxDepthBounds = 1.0f;
        depth_stencil_info.stencilTestEnable = VK_FALSE;
        depth_stencil_info.front = (VkStencilOpState){};
        depth_stencil_info.back = (VkStencilOpState){};
    }

    VkPipelineColorBlendAttachmentState color_blend_attachment = {};
    color_blend_attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    if (opts->has_transparency) {
        color_blend_attachment.blendEnable = VK_TRUE;
        color_blend_attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        color_blend_attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        color_blend_attachment.colorBlendOp = VK_BLEND_OP_ADD;
        color_blend_attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        color_blend_attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        color_blend_attachment.alphaBlendOp = VK_BLEND_OP_ADD;
    } else {
        color_blend_attachment.blendEnable = VK_FALSE;
        color_blend_attachment.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        color_blend_attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ZERO;
        color_blend_attachment.colorBlendOp = VK_BLEND_OP_ADD;
        color_blend_attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        color_blend_attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        color_blend_attachment.alphaBlendOp = VK_BLEND_OP_ADD;
    }

    VkPipelineColorBlendStateCreateInfo color_blend_info = {};
    color_blend_info.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    color_blend_info.logicOpEnable = VK_FALSE;
    color_blend_info.logicOp = VK_LOGIC_OP_COPY;
    color_blend_info.attachmentCount = 1;
    color_blend_info.pAttachments = &color_blend_attachment;

    if (vkCreatePipelineLayout(
            device, 
            &(VkPipelineLayoutCreateInfo){
                .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
                .setLayoutCount = opts->descriptor_set_layout_count,
                .pSetLayouts = opts->descriptor_set_layouts,
                .pushConstantRangeCount = 0,
                .pPushConstantRanges = 0,
            }, 0, layout_out
        ) != VK_SUCCESS) {
        PRINT_ERROR("vkCreatePipelineLayout");
        return false;
    }

    if (vkCreateGraphicsPipelines(
            device, 
            VK_NULL_HANDLE, 
            1, 
            &(VkGraphicsPipelineCreateInfo){
                .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
                .stageCount = ARRAY_COUNT(shader_stage_infos),
                .pStages = shader_stage_infos,
                .pVertexInputState = &vert_input_info,
                .pInputAssemblyState = &input_assembly_info,
                .pViewportState = &viewport_state_info,
                .pRasterizationState = &rasterizer,
                .pMultisampleState = &multisample_info,
                .pDepthStencilState = opts->depth_op == VK_COMPARE_OP_NEVER ? 0 : &depth_stencil_info,
                .pColorBlendState = &color_blend_info,
                .pDynamicState = &dynamic_state_info,
                .layout = *layout_out,
                .renderPass = opts->render_pass,
                .subpass = 0,
                .basePipelineHandle = VK_NULL_HANDLE,
                .basePipelineIndex = -1,
            }, 0, pipeline_out
        ) != VK_SUCCESS) {
        PRINT_ERROR("vkCreateGraphicsPipelines");
        return false;
    }

    vkDestroyShaderModule(device, vert_module, 0);
    vkDestroyShaderModule(device, frag_module, 0);
    return true;
}

bool magma_resize(Magma_Context *magma) {

    if (!magma) return true;

    uint32_t window_width, window_height;
    platform_get_window_extent(&window_width, &window_height);

    if (window_width == 0 || window_height == 0) {
        magma->is_minimized = true;
        win32_process_events();
        return true;
    } else {
        magma->is_minimized = false;
    }

    if (magma->swapchain_ready) {
        magma->swapchain_ready = false;

        vkDeviceWaitIdle(magma->device);
        for (uint32_t i = 0; i < magma->swapchain_image_count; ++i) {
            vkDestroyFramebuffer(magma->device, magma->swapchain_framebuffers[i], 0);
            vkDestroyImageView(magma->device, magma->swapchain_image_views[i], 0);
        }
        vkDestroySwapchainKHR(magma->device, magma->swapchain, 0);
        free(magma->swapchain_images);
        free(magma->swapchain_image_views);
        free(magma->swapchain_framebuffers);

        if (!magma_create_swapchain(magma)) {
            PRINT_ERROR("Failed to recreate swapchain.");
            return false;
        }

    }
    return true;
}

bool magma_init(Magma_Context **instance_out) {
    arena_init(kiB(64), GiB(1), &magma_persistent_arena);
    arena_init(MiB(32), GiB(2), &magma_transient_arena);

    Magma_Context *magma = PUSH_STRUCT(&magma_persistent_arena, Magma_Context);

    if (!(magma)) {
        PRINT_ERROR("Failed to allocate context.");
        return false;
    }

    magma->frames_in_flight_count = 2;
    magma->frame_in_flight_fences = PUSH_ARRAY(&magma_persistent_arena, VkFence, magma->frames_in_flight_count);
    magma->image_available_semaphores = PUSH_ARRAY(&magma_persistent_arena, VkSemaphore, magma->frames_in_flight_count);
    magma->forward_render_command_buffers = PUSH_ARRAY(&magma_persistent_arena, VkCommandBuffer, magma->frames_in_flight_count);
    magma->final_render_command_buffers = PUSH_ARRAY(&magma_persistent_arena, VkCommandBuffer, magma->frames_in_flight_count);
    magma->forward_render_finished_semaphores = PUSH_ARRAY(&magma_persistent_arena, VkSemaphore, magma->frames_in_flight_count);
    magma->forward_render_ready_fences = PUSH_ARRAY(&magma_persistent_arena, VkFence, magma->frames_in_flight_count);

    magma->debug_camera.position = (Vec3f){ .y = 7.0f, .z = -10.0f };
    magma->debug_camera.yaw = 0.0f;
    magma->debug_camera.pitch = -34.0f;

    if (volkInitialize() != VK_SUCCESS) {
        PRINT_ERROR("Volk failed to initialize.");
        return false;
    }

    /*
        Create Vulkan instance and setup debug callback.
    */
    {
        char *layers[] = { "VK_LAYER_KHRONOS_validation" };
        char *extensions[] = { "VK_KHR_surface", VK_PLATFORM_SURFACE, "VK_EXT_debug_utils" }; 

        if (vkCreateInstance(
                &(VkInstanceCreateInfo){
                    .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
                    .enabledLayerCount = ARRAY_COUNT(layers),
                    .ppEnabledLayerNames = layers,
                    .enabledExtensionCount = ARRAY_COUNT(extensions),
                    .ppEnabledExtensionNames = extensions,
                }, NULL, &magma->instance
            ) != VK_SUCCESS) {
            PRINT_ERROR("vkCreateInstance Failed.");
            return false;
        }

        PFN_vkCreateDebugUtilsMessengerEXT vkCreateDebugUtilsMessengerEXT = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(magma->instance, "vkCreateDebugUtilsMessengerEXT");
        if (!vkCreateDebugUtilsMessengerEXT) {
            PRINT_ERROR("Failed to load debug util messenger.");
            return false;
        }

        VkDebugUtilsMessengerEXT debug_messenger;
        if (vkCreateDebugUtilsMessengerEXT(
                magma->instance, 
                &(VkDebugUtilsMessengerCreateInfoEXT){
                    .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
                    .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
                    .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
                    .pfnUserCallback = magma_vulkan_debug_callback,
                }, 0, &debug_messenger
            ) != VK_SUCCESS) {
            PRINT_ERROR("vkCreateDebugUtilsMessengerEXT failed.");
            return false;
        }

        volkLoadInstance(magma->instance);
    }

    if (!platform_vulkan_create_surface(magma->instance, &magma->surface)) {
        PRINT_ERROR("Failed to create Vulkan surface.");
        return false;
    }

    magma->swapchain_image_format = VK_FORMAT_B8G8R8A8_SRGB;
    magma->swapchain_image_color_space = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    //magma->swapchain_present_mode = VK_PRESENT_MODE_FIFO_KHR;
    magma->swapchain_present_mode = VK_PRESENT_MODE_MAILBOX_KHR;

    magma->target_resolution_width = 1920;
    magma->target_resolution_height = 1080;
    magma->forward_render_albedo_image_format = VK_FORMAT_B8G8R8A8_SRGB;
    magma->forward_render_depth_image_format = VK_FORMAT_D24_UNORM_S8_UINT;

    /*
        Pick a device. TODO: do this more robustly.
    */
    {
        uint32_t device_count = 0;
        vkEnumeratePhysicalDevices(magma->instance, &device_count, 0);
        VkPhysicalDevice *phys_devices = PUSH_ARRAY(&magma_transient_arena, VkPhysicalDevice, device_count);
        vkEnumeratePhysicalDevices(magma->instance, &device_count, phys_devices);

        for (uint32_t i = 0; i < device_count; ++i) {
            VkPhysicalDeviceProperties device_props;
            vkGetPhysicalDeviceProperties(phys_devices[i], &device_props);
            if (device_props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
                PRINT_INFO("Discrete GPU found: %s", device_props.deviceName);
                magma->phys_device = phys_devices[i];
                break;
            }
        }

        if (!magma->phys_device) {
            PRINT_ERROR("Couldn't find suitable device.");
            return false;
        }

        vkGetPhysicalDeviceProperties(magma->phys_device, &magma->device_props);

        uint32_t queue_family_count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(magma->phys_device, &queue_family_count, 0);
        VkQueueFamilyProperties *queue_family_properties = PUSH_ARRAY(&magma_transient_arena, VkQueueFamilyProperties, queue_family_count);
        vkGetPhysicalDeviceQueueFamilyProperties(magma->phys_device, &queue_family_count, queue_family_properties);
        for (uint32_t i = 0; i < queue_family_count; ++i) {
            VkBool32 present_support = false;
            vkGetPhysicalDeviceSurfaceSupportKHR(magma->phys_device, i, magma->surface, &present_support);
            if (queue_family_properties[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)
                magma->graphics_index = i;
            if (present_support)
                magma->present_index = i;
            if (magma->graphics_index != UINT_MAX && magma->present_index != UINT_MAX)
                break;
        }
        if (magma->graphics_index == UINT_MAX) {
            PRINT_ERROR("Device %s does not support graphics.", magma->device_props.deviceName);
            return false;
        }
        if (magma->present_index == UINT_MAX) {
            PRINT_ERROR("Device %s does not support presentation.", magma->device_props.deviceName);
            return false;
        }

        // TODO: check device extensions, features, formats and present modes.
        float queue_priority = 1.0f;
        VkDeviceQueueCreateInfo queue_create_info = {};
        queue_create_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queue_create_info.queueFamilyIndex = magma->graphics_index;
        queue_create_info.queueCount = 1;
        queue_create_info.pQueuePriorities = &queue_priority;

        char *device_extensions[] = { "VK_KHR_swapchain" };
        magma->device_features.samplerAnisotropy = VK_TRUE;

        if (vkCreateDevice(
                magma->phys_device, &(VkDeviceCreateInfo){
                    .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
                    .pQueueCreateInfos = &queue_create_info,
                    .queueCreateInfoCount = 1,
                    .pEnabledFeatures = &magma->device_features,
                    .enabledExtensionCount = ARRAY_COUNT(device_extensions),
                    .ppEnabledExtensionNames = device_extensions,
                }, 0, &magma->device
            ) != VK_SUCCESS) {
            PRINT_ERROR("vkCreateDevice Failed.");
            return false;
        }

        vkGetDeviceQueue(magma->device, magma->graphics_index, 0, &magma->graphics_queue);
        vkGetDeviceQueue(magma->device, magma->present_index, 0, &magma->present_queue);
    }

    /*
        Create transient command pool
    */
    {
        if (vkCreateCommandPool(
                magma->device, 
                &(VkCommandPoolCreateInfo){
                    .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                    .flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
                    .queueFamilyIndex = magma->graphics_index,
                }, 0, &magma->transient_command_pool
            ) != VK_SUCCESS) {
            PRINT_ERROR("vkCreateCommandPool failed.");
            return false;
        }
    }

    /*
        Create the voxel render target images
    */
    {
        if (!magma_create_image(
                magma->device,
                magma->phys_device,
                magma->target_resolution_width,
                magma->target_resolution_height,
                magma->forward_render_albedo_image_format,
                VK_IMAGE_TILING_OPTIMAL,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                VK_SAMPLE_COUNT_1_BIT,
                VK_IMAGE_ASPECT_COLOR_BIT,
                &magma->forward_render_albedo_image,
                &magma->forward_render_albedo_image_memory,
                &magma->forward_render_albedo_image_view
            )) {
            PRINT_ERROR("Failed to create voxel render target image.");
            return false;
        }

        if (!magma_create_image(
                magma->device,
                magma->phys_device,
                magma->target_resolution_width,
                magma->target_resolution_height,
                magma->forward_render_depth_image_format,
                VK_IMAGE_TILING_OPTIMAL,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                VK_SAMPLE_COUNT_1_BIT,
                VK_IMAGE_ASPECT_DEPTH_BIT,
                &magma->forward_render_depth_image,
                &magma->forward_render_depth_image_memory,
                &magma->forward_render_depth_image_view
            )) {
            PRINT_ERROR("Failed to create voxel render target image.");
            return false;
        }
    }

    /*
        Create the forward render pass
    */
    {
        VkAttachmentDescription attachments[] = {
            (VkAttachmentDescription){
                .format = magma->forward_render_albedo_image_format,
                .samples = VK_SAMPLE_COUNT_1_BIT,
                .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
                .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                .finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            },
            (VkAttachmentDescription){
                .format = magma->forward_render_depth_image_format,
                .samples = VK_SAMPLE_COUNT_1_BIT,
                .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
                .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                .finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            }
        };

        VkAttachmentReference color_ref = {};
        color_ref.attachment = 0;
        color_ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        VkAttachmentReference depth_ref = {};
        depth_ref.attachment = 1;
        depth_ref.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

        VkSubpassDescription subpass = {};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &color_ref;
        subpass.pDepthStencilAttachment = &depth_ref;

        VkSubpassDependency dependencies[] = {
            (VkSubpassDependency){
                .srcSubpass = VK_SUBPASS_EXTERNAL,
                .dstSubpass = 0,
                .srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                .dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
                .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                .dstAccessMask = VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            },
            (VkSubpassDependency){
                .srcSubpass = 0,
                .dstSubpass = VK_SUBPASS_EXTERNAL,
                .srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                .dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                .dstAccessMask = VK_ACCESS_SHADER_READ_BIT,
            }
        };

        if (vkCreateRenderPass(
                magma->device, 
                &(VkRenderPassCreateInfo){
                    .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
                    .attachmentCount = ARRAY_COUNT(attachments),
                    .pAttachments = attachments,
                    .subpassCount = 1,
                    .pSubpasses = &subpass,
                    .dependencyCount = ARRAY_COUNT(dependencies),
                    .pDependencies = dependencies,
                }, 0, &magma->forward_render_pass
            ) != VK_SUCCESS) {
            PRINT_ERROR("Failed to create voxel render pass.");
            return false;
        }

        VkImageView framebuffer_views[] = { magma->forward_render_albedo_image_view, magma->forward_render_depth_image_view };

        if (vkCreateFramebuffer(
                magma->device, 
                &(VkFramebufferCreateInfo){
                    .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,
                    .renderPass = magma->forward_render_pass,
                    .attachmentCount = ARRAY_COUNT(framebuffer_views),
                    .pAttachments = framebuffer_views,
                    .width  = magma->target_resolution_width,
                    .height = magma->target_resolution_height,
                    .layers = 1,
                }, 
                0, &magma->forward_render_framebuffer
            ) != VK_SUCCESS) {
            PRINT_ERROR("vkCreateFramebuffer failed (voxel).");
            return false;
        }
    }

    /*
        Create the voxel descriptor sets and resources
    */
    {
        if (!magma_create_buffer(
                magma->device, 
                magma->phys_device, 
                sizeof(Magma_Voxel_Vertex_UBO), 
                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                &magma->voxel_vertex_ubo,
                &magma->voxel_vertex_ubo_memory
            )) {
            PRINT_ERROR("Failed to create voxel vertex uniform buffer.");
            return false;
        }
        vkMapMemory(magma->device, magma->voxel_vertex_ubo_memory, 0, sizeof(Magma_Voxel_Vertex_UBO), 0, &magma->voxel_vertex_ubo_data);

        if (!magma_create_buffer(
                magma->device, 
                magma->phys_device, 
                sizeof(Magma_Voxel_Fragment_UBO), 
                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                &magma->voxel_fragment_ubo,
                &magma->voxel_fragment_ubo_memory
            )) {
            PRINT_ERROR("Failed to create voxel fragment uniform buffer.");
            return false;
        }
        vkMapMemory(magma->device, magma->voxel_fragment_ubo_memory, 0, sizeof(Magma_Voxel_Fragment_UBO), 0, &magma->voxel_fragment_ubo_data);

        VkDescriptorSetLayoutBinding bindings[] = {
            (VkDescriptorSetLayoutBinding){
                .binding = 0,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                .stageFlags = VK_SHADER_STAGE_VERTEX_BIT,
                .pImmutableSamplers = 0,
            },
            (VkDescriptorSetLayoutBinding){
                .binding = 1,
                .descriptorCount = 1,
                .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
                .pImmutableSamplers = 0,
            }
        };
        
        if (vkCreateDescriptorSetLayout(
                magma->device,
                &(VkDescriptorSetLayoutCreateInfo){
                    .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                    .bindingCount = ARRAY_COUNT(bindings),
                    .pBindings = bindings,
                }, 0, &magma->forward_descriptor_set_layout
            ) != VK_SUCCESS) {
            PRINT_ERROR("Failed to create voxel descriptor set layout.");
            return false;
        }

        VkDescriptorPoolSize pool_sizes[] = {
            (VkDescriptorPoolSize){
                .type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                .descriptorCount = magma->frames_in_flight_count,
            },
            (VkDescriptorPoolSize){
                .type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                .descriptorCount = magma->frames_in_flight_count,
            },
        };

        if (vkCreateDescriptorPool(
                magma->device, 
                &(VkDescriptorPoolCreateInfo){
                    .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
                    .poolSizeCount = ARRAY_COUNT(pool_sizes),
                    .pPoolSizes = pool_sizes,
                    .maxSets = magma->frames_in_flight_count,
                }, 0, &magma->forward_descriptor_pool
            ) != VK_SUCCESS) {
            PRINT_ERROR("Failed to create voxel descriptor pool.");
            return false;
        }

        magma->forward_descriptor_sets = PUSH_ARRAY(&magma_persistent_arena, VkDescriptorSet, magma->frames_in_flight_count);
        VkDescriptorSetLayout *layouts = PUSH_ARRAY(&magma_transient_arena, VkDescriptorSetLayout, magma->frames_in_flight_count);
        for (uint32_t i = 0; i < magma->frames_in_flight_count; ++i) {
            layouts[i] = magma->forward_descriptor_set_layout;
        }

        if (vkAllocateDescriptorSets(
            magma->device, 
            &(VkDescriptorSetAllocateInfo){
                .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
                .descriptorPool = magma->forward_descriptor_pool,
                .descriptorSetCount = magma->frames_in_flight_count,
                .pSetLayouts = layouts,
            }, magma->forward_descriptor_sets) != VK_SUCCESS) {
            PRINT_ERROR("Failed to allocate voxel descriptor sets.");
            return false;
        }

        bool descriptor_update_failed = false;
        Scratch_Memory scratch = begin_scratch(&magma_transient_arena);

        VkDescriptorBufferInfo buffer_infos[] = {
            (VkDescriptorBufferInfo){
                .buffer = magma->voxel_vertex_ubo,
                .offset = 0,
                .range = sizeof(Magma_Voxel_Vertex_UBO),
            },
            (VkDescriptorBufferInfo){
                .buffer = magma->voxel_fragment_ubo,
                .offset = 0,
                .range = sizeof(Magma_Voxel_Fragment_UBO),
            },
        };

        for (uint32_t i = 0; i < magma->frames_in_flight_count; ++i) {
            VkWriteDescriptorSet *writes = PUSH_ARRAY(scratch.arena, VkWriteDescriptorSet, ARRAY_COUNT(buffer_infos));

            writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[0].dstSet = magma->forward_descriptor_sets[i];
            writes[0].dstBinding = 0;
            writes[0].dstArrayElement = 0;
            writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            writes[0].descriptorCount = 1;
            writes[0].pBufferInfo = &buffer_infos[0];

            writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[1].dstSet = magma->forward_descriptor_sets[i];
            writes[1].dstBinding = 1;
            writes[1].dstArrayElement = 0;
            writes[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
            writes[1].descriptorCount = 1;
            writes[1].pBufferInfo = &buffer_infos[1];

            vkUpdateDescriptorSets(magma->device, ARRAY_COUNT(pool_sizes), writes, 0, 0);
        }

        end_scratch(&scratch);
        if (descriptor_update_failed) return false;
    }
 
#if 0
    /*
        Create a set of cube vertices
    */
    {
        //       4 ------ 5         y       
        //      /|       /|         ^       
        //     3 ------ 2 |         |       
        //     | |      | |         o --> x 
        //     | 7 ---- | 6        /        
        //     |/       |/        z         
        //     0 ------ 1

        float side_length = 1.0f;
        Magma_Voxel_Vertex vertices[] = {
            { .position = (Vec3f){ -side_length, -side_length,  side_length }, .normal = (Vec3f){  0.0f,  0.0f,  1.0f}, .texcoord = (Vec2f){ 0.0f, 1.0f } },
            { .position = (Vec3f){  side_length, -side_length,  side_length }, .normal = (Vec3f){  0.0f, -1.0f,  0.0f}, .texcoord = (Vec2f){ 1.0f, 1.0f } },
            { .position = (Vec3f){  side_length,  side_length,  side_length }, .normal = (Vec3f){  0.0f,  0.0f,  0.0f}, .texcoord = (Vec2f){ 1.0f, 0.0f } },
            { .position = (Vec3f){ -side_length,  side_length,  side_length }, .normal = (Vec3f){  0.0f,  1.0f,  0.0f}, .texcoord = (Vec2f){ 0.0f, 0.0f } },
            { .position = (Vec3f){ -side_length,  side_length, -side_length }, .normal = (Vec3f){  0.0f,  0.0f, -1.0f}, .texcoord = (Vec2f){ 0.0f, 1.0f } },
            { .position = (Vec3f){  side_length,  side_length, -side_length }, .normal = (Vec3f){  1.0f,  0.0f,  0.0f}, .texcoord = (Vec2f){ 1.0f, 1.0f } },
            { .position = (Vec3f){  side_length, -side_length, -side_length }, .normal = (Vec3f){  0.0f,  0.0f,  0.0f}, .texcoord = (Vec2f){ 1.0f, 0.0f } },
            { .position = (Vec3f){ -side_length, -side_length, -side_length }, .normal = (Vec3f){ -1.0f,  0.0f,  0.0f}, .texcoord = (Vec2f){ 0.0f, 0.0f } },
        };
    }
#endif

    /*
        Generate the voxel mesh
    */
    {
        //       4 ------ 5         y       
        //      /|       /|         ^       
        //     7 ------ 6 |         |       
        //     | |      | |         o --> x 
        //     | 0 ---- | 1        /        
        //     |/       |/        z         
        //     3 ------ 2

        float total_side_length = 10.0f;

        int grid_size = 20;

        int grid_width = grid_size;
        int grid_height = grid_size;
        int grid_depth = grid_size;

        // marching cube side length
        float s = total_side_length/grid_size;
        float hs = 0.5f*s; 


        int half_grid_width = grid_width/2;
        int half_grid_height = grid_height/2;
        int half_grid_depth = grid_depth/2;

        // 12 vertices per cube (one for each edge)
        uint32_t voxel_vertex_capacity = grid_width*grid_height*grid_depth*12;
        uint32_t voxel_vertex_count = 0;
        Magma_Voxel_Vertex *vertices = PUSH_ARRAY(&magma_persistent_arena, Magma_Voxel_Vertex, voxel_vertex_capacity);
        assert(vertices);

        // 5 triangles per cube, 3 indices per triangle
        uint32_t voxel_index_capacity = grid_width*grid_height*grid_depth*5*3;
        uint32_t voxel_index_count = 0;
        uint32_t *indices = PUSH_ARRAY(&magma_transient_arena, uint32_t, voxel_index_capacity);
        assert(indices);

        Vec3f sphere_c = {0};
        float sphere_rho = 4.0f;

        // Threshold value to bias the density in the sdf
        float iso_value = 0.0f;

        for (int k = 0; k < grid_depth; ++k) {
            for (int j = 0; j < grid_height; ++j) {
                for (int i = 0; i < grid_width; ++i) {
                    int cube_index = 0;

                    Vec3f c = (Vec3f){ 
                        .x = s*(i - half_grid_width),
                        .y = s*(j - half_grid_height),
                        .z = s*(k - half_grid_depth)
                    };

                    Vec3f positions[8];
                    positions[0] = add3f(c, (Vec3f){ .x = -hs, .y = -hs, .z = -hs });
                    positions[1] = add3f(c, (Vec3f){ .x =  hs, .y = -hs, .z = -hs });
                    positions[2] = add3f(c, (Vec3f){ .x =  hs, .y = -hs, .z =  hs });
                    positions[3] = add3f(c, (Vec3f){ .x = -hs, .y = -hs, .z =  hs });
                    positions[4] = add3f(c, (Vec3f){ .x = -hs, .y =  hs, .z = -hs });
                    positions[5] = add3f(c, (Vec3f){ .x =  hs, .y =  hs, .z = -hs });
                    positions[6] = add3f(c, (Vec3f){ .x =  hs, .y =  hs, .z =  hs });
                    positions[7] = add3f(c, (Vec3f){ .x = -hs, .y =  hs, .z =  hs });

                    float sdf_values[8];
                    sdf_values[0] = sphere_sdf(sphere_c, sphere_rho, positions[0]);
                    sdf_values[1] = sphere_sdf(sphere_c, sphere_rho, positions[1]);
                    sdf_values[2] = sphere_sdf(sphere_c, sphere_rho, positions[2]);
                    sdf_values[3] = sphere_sdf(sphere_c, sphere_rho, positions[3]);
                    sdf_values[4] = sphere_sdf(sphere_c, sphere_rho, positions[4]);
                    sdf_values[5] = sphere_sdf(sphere_c, sphere_rho, positions[5]);
                    sdf_values[6] = sphere_sdf(sphere_c, sphere_rho, positions[6]);
                    sdf_values[7] = sphere_sdf(sphere_c, sphere_rho, positions[7]);

                    if (sdf_values[0] < 0.0f) cube_index |= 1;
                    if (sdf_values[1] < 0.0f) cube_index |= 2;
                    if (sdf_values[2] < 0.0f) cube_index |= 4;
                    if (sdf_values[3] < 0.0f) cube_index |= 8;
                    if (sdf_values[4] < 0.0f) cube_index |= 16;
                    if (sdf_values[5]< 0.0f) cube_index |= 32;
                    if (sdf_values[6]< 0.0f) cube_index |= 64;
                    if (sdf_values[7]< 0.0f) cube_index |= 128;

                    int edge_flags = global_mc_edge_table[cube_index];

                    Vec3f vertex_positions[12];

                    if (edge_flags & 1) {
                        float v1 = sdf_values[0];
                        float v2 = sdf_values[1];
                        Vec3f p1 = positions[0];
                        Vec3f p2 = positions[1];
                        vertex_positions[0] = add3f(p1, scale3f(scale3f(sub3f(p2, p1), 1.0f/(v2 - v1)), iso_value - v1));
                    }
                    if (edge_flags & 2) {
                        float v1 = sdf_values[1];
                        float v2 = sdf_values[2];
                        Vec3f p1 = positions[1];
                        Vec3f p2 = positions[2];
                        vertex_positions[1] = add3f(p1, scale3f(scale3f(sub3f(p2, p1), 1.0f/(v2 - v1)), iso_value - v1));
                    }
                    if (edge_flags & 4) {
                        float v1 = sdf_values[2];
                        float v2 = sdf_values[3];
                        Vec3f p1 = positions[2];
                        Vec3f p2 = positions[3];
                        vertex_positions[2] = add3f(p1, scale3f(scale3f(sub3f(p2, p1), 1.0f/(v2 - v1)), iso_value - v1));
                    }
                    if (edge_flags & 8) {
                        float v1 = sdf_values[3];
                        float v2 = sdf_values[0];
                        Vec3f p1 = positions[3];
                        Vec3f p2 = positions[0];
                        vertex_positions[3] = add3f(p1, scale3f(scale3f(sub3f(p2, p1), 1.0f/(v2 - v1)), iso_value - v1));
                    }
                    if (edge_flags & 16) {
                        float v1 = sdf_values[4];
                        float v2 = sdf_values[5];
                        Vec3f p1 = positions[4];
                        Vec3f p2 = positions[5];
                        vertex_positions[4] = add3f(p1, scale3f(scale3f(sub3f(p2, p1), 1.0f/(v2 - v1)), iso_value - v1));
                    }
                    if (edge_flags & 32) {
                        float v1 = sdf_values[5];
                        float v2 = sdf_values[6];
                        Vec3f p1 = positions[5];
                        Vec3f p2 = positions[6];
                        vertex_positions[5] = add3f(p1, scale3f(scale3f(sub3f(p2, p1), 1.0f/(v2 - v1)), iso_value - v1));
                    }
                    if (edge_flags & 64) {
                        float v1 = sdf_values[6];
                        float v2 = sdf_values[7];
                        Vec3f p1 = positions[6];
                        Vec3f p2 = positions[7];
                        vertex_positions[6] = add3f(p1, scale3f(scale3f(sub3f(p2, p1), 1.0f/(v2 - v1)), iso_value - v1));
                    }
                    if (edge_flags & 128) {
                        float v1 = sdf_values[7];
                        float v2 = sdf_values[4];
                        Vec3f p1 = positions[7];
                        Vec3f p2 = positions[4];
                        vertex_positions[7] = add3f(p1, scale3f(scale3f(sub3f(p2, p1), 1.0f/(v2 - v1)), iso_value - v1));
                    }
                    if (edge_flags & 256) {
                        float v1 = sdf_values[0];
                        float v2 = sdf_values[4];
                        Vec3f p1 = positions[0];
                        Vec3f p2 = positions[4];
                        vertex_positions[8] = add3f(p1, scale3f(scale3f(sub3f(p2, p1), 1.0f/(v2 - v1)), iso_value - v1));
                    }
                    if (edge_flags & 512) {
                        float v1 = sdf_values[1];
                        float v2 = sdf_values[5];
                        Vec3f p1 = positions[1];
                        Vec3f p2 = positions[5];
                        vertex_positions[9] = add3f(p1, scale3f(scale3f(sub3f(p2, p1), 1.0f/(v2 - v1)), iso_value - v1));
                    }
                    if (edge_flags & 1024) {
                        float v1 = sdf_values[2];
                        float v2 = sdf_values[6];
                        Vec3f p1 = positions[2];
                        Vec3f p2 = positions[6];
                        vertex_positions[10] = add3f(p1, scale3f(scale3f(sub3f(p2, p1), 1.0f/(v2 - v1)), iso_value - v1));
                    }
                    if (edge_flags & 2048) {
                        float v1 = sdf_values[3];
                        float v2 = sdf_values[7];
                        Vec3f p1 = positions[3];
                        Vec3f p2 = positions[7];
                        vertex_positions[11] = add3f(p1, scale3f(scale3f(sub3f(p2, p1), 1.0f/(v2 - v1)), iso_value - v1));
                    }

                    int edge_indices[12] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };

                    // NOTE: There are at most 5 triangles per marching cube
                    for (uint32_t i = 0; i < 5; ++i) {
                        int index0 = global_mc_triangle_table[cube_index][i*3];
                        int index1 = global_mc_triangle_table[cube_index][i*3 + 1];
                        int index2 = global_mc_triangle_table[cube_index][i*3 + 2];

                        if (index0 == -1) break;

                        int *inds = indices + voxel_index_count;
                        voxel_index_count += 3;

                        if (edge_indices[index0] == -1) {
                            // provoking index
                            inds[0] = voxel_vertex_count;
                            edge_indices[index0] = inds[0];

                            Magma_Voxel_Vertex *v = vertices + voxel_vertex_count;
                            v->position = vertex_positions[index0];
                            v->color = MAGMA_COLOR_VOXEL_SURFACE;
                            v->normal = (Vec3f){0}; // TODO

                            ++voxel_vertex_count;
                        } else {
                            inds[0] = edge_indices[index0];
                        }

                        if (edge_indices[index1] == -1) {
                            inds[1] = voxel_vertex_count;
                            edge_indices[index1] = inds[1];

                            Magma_Voxel_Vertex *v = vertices + voxel_vertex_count;
                            v->position = vertex_positions[index1];
                            v->color = MAGMA_COLOR_VOXEL_SURFACE;

                            ++voxel_vertex_count;
                        } else {
                            inds[1] = edge_indices[index1];
                        }

                        if (edge_indices[index2] == -1) {
                            inds[2] = voxel_vertex_count;
                            edge_indices[index2] = inds[2];

                            Magma_Voxel_Vertex *v = vertices + voxel_vertex_count;
                            v->position = vertex_positions[index2];
                            v->color = MAGMA_COLOR_VOXEL_SURFACE;

                            ++voxel_vertex_count;
                        } else {
                            inds[2] = edge_indices[index2];
                        }

                        Vec3f e1 = sub3f(vertices[inds[1]].position, vertices[inds[0]].position);
                        Vec3f e2 = sub3f(vertices[inds[2]].position, vertices[inds[0]].position);
                        vertices[inds[0]].normal = normalize3f(cross(e1, e2));
                    }
                }
            }
        }

        if (!magma_create_device_local_buffer(
                magma->device,
                magma->phys_device,
                magma->transient_command_pool,
                magma->graphics_queue,
                vertices,
                sizeof(Magma_Voxel_Vertex)*voxel_vertex_count, 
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                &magma->voxel_vertex_buffer,
                &magma->voxel_vertex_buffer_memory
            )) {
            PRINT_ERROR("Failed to create voxel vertex buffer.");
            return false;
        }

        if (!magma_create_device_local_buffer(
                magma->device,
                magma->phys_device,
                magma->transient_command_pool,
                magma->graphics_queue,
                indices,
                sizeof(uint32_t)*voxel_index_count, 
                VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                &magma->voxel_index_buffer,
                &magma->voxel_index_buffer_memory
            )) {
            PRINT_ERROR("Failed to create voxel index buffer.");
            return false;
        }

        magma->voxel_indices_count = voxel_index_count;
    }

    /*
        Create voxel index buffer
    */
    {
#if 0
        //       4 ------ 5       
        //      /|       /|       y       
        //     3 ------ 2 |       ^  
        //     | |      | |       | 
        //     | 7 ---- | 6       o --> x
        //     |/       |/       /
        //     0 ------ 1       z         

        // When using the flat keyword in glsl-vulkan, the default provoking index
        // is the FIRST vertex in the triangle. The first index is permutated such that,
        // it contains the normal vector of the entire face.

        uint32_t indices[] = { 
            0, 1, 2, 0, 2, 3, // front face: 0
            4, 5, 6, 4, 6, 7, // back face:  4
            7, 0, 3, 7, 3, 4, // left face:  7
            5, 2, 1, 5, 1, 6, // etc
            3, 2, 5, 3, 5, 4,
            1, 0, 7, 1, 7, 6
        };
        magma->voxel_indices_count = ARRAY_COUNT(indices);

        if (!magma_create_device_local_buffer(
                magma->device,
                magma->phys_device,
                magma->transient_command_pool,
                magma->graphics_queue,
                indices,
                sizeof(indices), 
                VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                &magma->voxel_index_buffer,
                &magma->voxel_index_buffer_memory
            )) {
            PRINT_ERROR("Failed to create voxel index buffer.");
            return false;
        }
#endif
    }

    /*
        Create the voxel pipeline
    */
    {
        #include "shaders/voxel_vert.h"
        #include "shaders/voxel_frag.h"

        VkVertexInputBindingDescription binding_descriptions[] = {
            (VkVertexInputBindingDescription){
                .binding = 0,
                .stride = sizeof(Magma_Voxel_Vertex),
                .inputRate = VK_VERTEX_INPUT_RATE_VERTEX
            },
        };
        
        VkVertexInputAttributeDescription attribs[] = {
            (VkVertexInputAttributeDescription){
                .binding = 0, 
                .location = 0, 
                .format = VK_FORMAT_R32G32B32_SFLOAT, 
                .offset = offsetof(Magma_Voxel_Vertex, position)
            },
            (VkVertexInputAttributeDescription){
                .binding = 0, 
                .location = 1, 
                .format = VK_FORMAT_R32G32B32_SFLOAT, 
                .offset = offsetof(Magma_Voxel_Vertex, color)
            },
            (VkVertexInputAttributeDescription){
                .binding = 0, 
                .location = 2, 
                .format = VK_FORMAT_R32G32B32_SFLOAT, 
                .offset = offsetof(Magma_Voxel_Vertex, normal)
            },
        };

        if (!magma_create_pipeline(
                magma->device,
                &(Magma_Program){
                    .vert_spv = voxel_vert_spv,
                    .vert_spv_len = voxel_vert_spv_len,
                    .frag_spv = voxel_frag_spv,
                    .frag_spv_len = voxel_frag_spv_len,
                },
                &(Magma_Pipeline_Options){
                    .target_width = magma->target_resolution_width,
                    .target_height = magma->target_resolution_height,
                    .cull_mode = VK_CULL_MODE_BACK_BIT,
                    .front_face = VK_FRONT_FACE_CLOCKWISE,
                    .depth_op = VK_COMPARE_OP_LESS,
                    .has_transparency = false,
                    .render_pass = magma->forward_render_pass,
                    .descriptor_set_layout_count = 1, 
                    .descriptor_set_layouts = &magma->forward_descriptor_set_layout,
                    .binding_description_count = ARRAY_COUNT(binding_descriptions),
                    .binding_descriptions = binding_descriptions,
                    .attribute_count = ARRAY_COUNT(attribs),
                    .attributes = attribs,
                },
                &magma->voxel_render_pipeline_layout,
                &magma->voxel_render_pipeline
            )) {
            PRINT_ERROR("Failed to create voxel pipeline.");
            return false;
        }
    }
    
    /*
        Create editor grid render pipeline
    */
    {
        #include "shaders/grid_vert.h"
        #include "shaders/grid_frag.h"

        if (!magma_create_pipeline(
                magma->device,
                &(Magma_Program){
                    .vert_spv = grid_vert_spv,
                    .vert_spv_len = grid_vert_spv_len,
                    .frag_spv = grid_frag_spv,
                    .frag_spv_len = grid_frag_spv_len,
                },
                &(Magma_Pipeline_Options){
                    .target_width = magma->target_resolution_width,
                    .target_height = magma->target_resolution_height,
                    //.cull_mode = VK_CULL_MODE_BACK_BIT,
                    //.front_face = VK_FRONT_FACE_CLOCKWISE,
                    .depth_op = VK_COMPARE_OP_LESS,
                    .has_transparency = true,
                    .render_pass = magma->forward_render_pass,
                    .descriptor_set_layout_count = 1, 
                    .descriptor_set_layouts = &magma->forward_descriptor_set_layout,
                    .binding_description_count = 0,
                    .binding_descriptions = 0,
                    .attribute_count = 0,
                    .attributes = 0,
                },
                &magma->grid_render_pipeline_layout,
                &magma->grid_render_pipeline
            )) {
            PRINT_ERROR("Failed to create voxel pipeline.");
            return false;
        }
    }

    /*
        Create the final descriptor sets and resources
    */
    {
        if (vkCreateSampler(
                magma->device, 
                &(VkSamplerCreateInfo){
                    .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                    .magFilter = VK_FILTER_LINEAR,
                    .minFilter = VK_FILTER_LINEAR,
                    .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                    .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                    .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                    .anisotropyEnable = VK_TRUE,
                    .maxAnisotropy = magma->device_props.limits.maxSamplerAnisotropy,
                    .borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK,
                    .unnormalizedCoordinates = VK_FALSE,
                    .compareEnable = VK_FALSE,
                    .compareOp = VK_COMPARE_OP_ALWAYS,
                    .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
                    .mipLodBias = 0.0f,
                    .minLod = 0.0f,
                    .maxLod = 0.0f,
                }, 0, &magma->final_image_sampler
            ) != VK_SUCCESS) {
            PRINT_ERROR("Failed to create voxel albedo sampler.");
            return false;
        }

        VkDescriptorPoolSize pool_sizes[] = {
            (VkDescriptorPoolSize){
                .type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                .descriptorCount = magma->frames_in_flight_count,
            },
            (VkDescriptorPoolSize){
                .type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                .descriptorCount = magma->frames_in_flight_count,
            },
        };

        if (vkCreateDescriptorPool(
                magma->device, 
                &(VkDescriptorPoolCreateInfo){
                    .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,
                    .poolSizeCount = ARRAY_COUNT(pool_sizes),
                    .pPoolSizes = pool_sizes,
                    .maxSets = 2*magma->frames_in_flight_count,
                }, 0, &magma->final_descriptor_pool
            ) != VK_SUCCESS) {
            PRINT_ERROR("Failed to create final descriptor pool.");
            return false;
        }

        /*
            Create final albedo set layout
        */
        {
            VkDescriptorSetLayoutBinding bindings[] = {
                (VkDescriptorSetLayoutBinding){
                    .binding = 0,
                    .descriptorCount = 1,
                    .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                    .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT,
                    .pImmutableSamplers = 0,
                }
            };
        
            if (vkCreateDescriptorSetLayout(
                    magma->device,
                    &(VkDescriptorSetLayoutCreateInfo){
                        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,
                        .bindingCount = ARRAY_COUNT(bindings),
                        .pBindings = bindings,
                    }, 0, &magma->albedo_descriptor_set_layout
                ) != VK_SUCCESS) {
                PRINT_ERROR("Failed to create final albedo set layout.");
                return false;
            }

            magma->final_descriptor_sets = PUSH_ARRAY(&magma_persistent_arena, VkDescriptorSet, magma->frames_in_flight_count);
            VkDescriptorSetLayout *layouts = PUSH_ARRAY(&magma_transient_arena, VkDescriptorSetLayout, magma->frames_in_flight_count);
            for (uint32_t i = 0; i < magma->frames_in_flight_count; ++i) {
                layouts[i] = magma->albedo_descriptor_set_layout;
            }

            if (vkAllocateDescriptorSets(
                magma->device, 
                &(VkDescriptorSetAllocateInfo){
                    .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
                    .descriptorPool = magma->final_descriptor_pool,
                    .descriptorSetCount = magma->frames_in_flight_count,
                    .pSetLayouts = layouts,
                }, magma->final_descriptor_sets) != VK_SUCCESS) {
                PRINT_ERROR("Failed  to allocate final descriptor sets.");
                return false;
            }
        }

        bool descriptor_update_failed = false;
        Scratch_Memory scratch = begin_scratch(&magma_transient_arena);

        VkDescriptorImageInfo image_infos[] = {
            (VkDescriptorImageInfo) {
                .imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                .imageView = magma->forward_render_albedo_image_view,
                .sampler = magma->final_image_sampler,
            },
        };

        for (uint32_t i = 0; i < magma->frames_in_flight_count; ++i) {
            
            /*
                Write the albedo descriptors
            */
            {
                VkWriteDescriptorSet *writes = PUSH_ARRAY(scratch.arena, VkWriteDescriptorSet, ARRAY_COUNT(image_infos));

                writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
                writes[0].dstSet = magma->final_descriptor_sets[i];
                writes[0].dstBinding = 0;
                writes[0].dstArrayElement = 0;
                writes[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                writes[0].descriptorCount = 1;
                writes[0].pImageInfo = image_infos;

                uint32_t descriptor_write_count = 1;
                vkUpdateDescriptorSets(magma->device, descriptor_write_count, writes, 0, 0);
            }

        }


        end_scratch(&scratch);
        if (descriptor_update_failed) return false;
    }

    /*
        Create the render pass for the swapchain
    */
    {
        VkAttachmentDescription attachments[] = {
            (VkAttachmentDescription){
                .format = magma->swapchain_image_format,
                .samples = VK_SAMPLE_COUNT_1_BIT,
                .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR,
                .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
                .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
                .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
                .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                .finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            }
        };

        VkAttachmentReference color_ref = {};
        color_ref.attachment = 0;
        color_ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        VkSubpassDescription subpass = {};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &color_ref;

        //VkSubpassDependency dependency = {};
        //dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
        //dependency.dstSubpass = 0;
        //dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        //dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        //dependency.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        //dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        if (vkCreateRenderPass(
                magma->device, 
                &(VkRenderPassCreateInfo){
                    .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,
                    .attachmentCount = ARRAY_COUNT(attachments),
                    .pAttachments = attachments,
                    .subpassCount = 1,
                    .pSubpasses = &subpass,
                    .dependencyCount = 0,
                    .pDependencies = 0,
                }, 0, &magma->swapchain_render_pass
            ) != VK_SUCCESS) {
            PRINT_ERROR("Failed to create swapchain render pass.");
            return false;
        }
    }

    /*
        Create the swapchain and swapchain resources
    */
    {
        if (!magma_create_swapchain(magma)) {
            PRINT_ERROR("Failed to create swapchain");
            return false;
        }

        magma->final_render_finished_semaphores = PUSH_ARRAY(&magma_persistent_arena, VkSemaphore, magma->swapchain_image_count);

        for (uint32_t i = 0; i < magma->swapchain_image_count; ++i) {
            if (vkCreateSemaphore(
                    magma->device, 
                    &(VkSemaphoreCreateInfo){
                        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
                    }, 0, &magma->final_render_finished_semaphores[i]
                ) != VK_SUCCESS) {
                PRINT_ERROR("vkCreateSemaphore failed.");
                return false;
            }
        }
    }

    /*
        Create the final render pipeline
    */
    {
        #include "shaders/final_vert.h"
        #include "shaders/final_frag.h"
        
        if (!magma_create_pipeline(
                magma->device,
                &(Magma_Program){
                    .vert_spv = final_vert_spv,
                    .vert_spv_len = final_vert_spv_len,
                    .frag_spv = final_frag_spv,
                    .frag_spv_len = final_frag_spv_len,
                },
                &(Magma_Pipeline_Options){
                    .target_width = magma->target_resolution_width,
                    .target_height = magma->target_resolution_height,
                    .cull_mode = VK_CULL_MODE_BACK_BIT,
                    .front_face = VK_FRONT_FACE_CLOCKWISE,
                    .depth_op = VK_COMPARE_OP_NEVER,
                    .has_transparency = false,
                    .render_pass = magma->swapchain_render_pass,
                    .descriptor_set_layout_count = 1, 
                    .descriptor_set_layouts = &magma->albedo_descriptor_set_layout,
                    .binding_description_count = 0,
                    .binding_descriptions = 0,
                    .attribute_count = 0,
                    .attributes = 0,
                },
                &magma->final_pipeline_layout,
                &magma->final_pipeline
            )) {
            PRINT_ERROR("Failed to create final pipeline.");
            return false;
        }
    }

    /*
        Create the ui vertex and index buffers
    */
    {
        if (!magma_create_buffer(
                magma->device, 
                magma->phys_device, 
                MAGMA_VERTICES_CAPACITY*sizeof(Magma_Gizmo_Vertex), 
                VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                &magma->gizmo_vertex_buffer,
                &magma->gizmo_vertex_buffer_memory
            )) {
            PRINT_ERROR("Failed to create ui vertex buffer.");
            return false;
        }
        vkMapMemory(magma->device, magma->gizmo_vertex_buffer_memory, 0, MAGMA_VERTICES_CAPACITY*sizeof(Magma_Gizmo_Vertex), 0, &magma->gizmo_vertices);

        magma->gizmo_indices_capacity = MAGMA_INDICES_CAPACITY;
        uint32_t *indices = PUSH_ARRAY(&magma_transient_arena, uint32_t, MAGMA_INDICES_CAPACITY);
        uint32_t vert_offset = 0;
        for (uint32_t i = 0; i < MAGMA_INDICES_CAPACITY; i += 6) {
            indices[i + 0] = vert_offset  + 0;
            indices[i + 1] = vert_offset  + 1;
            indices[i + 2] = vert_offset  + 2;
            indices[i + 3] = vert_offset  + 0;
            indices[i + 4] = vert_offset  + 2;
            indices[i + 5] = vert_offset  + 3;

            vert_offset += 4;
        }

        if (!magma_create_device_local_buffer(
                magma->device,
                magma->phys_device,
                magma->transient_command_pool,
                magma->graphics_queue,
                indices,
                sizeof(uint32_t)*MAGMA_INDICES_CAPACITY, 
                VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                &magma->gizmo_index_buffer,
                &magma->gizmo_index_buffer_memory
            )) {
            PRINT_ERROR("Failed to create ui index buffer.");
            return false;
        }
    }

    /*
        Create the ui render pipeline
    */
    {
        #include "shaders/gizmo_vert.h"
        #include "shaders/gizmo_frag.h"
        
        VkVertexInputBindingDescription binding_descriptions[] = {
            (VkVertexInputBindingDescription){
                .binding = 0,
                .stride = sizeof(Magma_Gizmo_Vertex),
                .inputRate = VK_VERTEX_INPUT_RATE_VERTEX
            },
        };
        
        VkVertexInputAttributeDescription attribs[] = {
            (VkVertexInputAttributeDescription){
                .binding = 0, 
                .location = 0, 
                .format = VK_FORMAT_R32G32B32_SFLOAT, 
                .offset = offsetof(Magma_Gizmo_Vertex, position)
            },
            (VkVertexInputAttributeDescription){
                .binding = 0, 
                .location = 1, 
                .format = VK_FORMAT_R32G32B32_SFLOAT, 
                .offset = offsetof(Magma_Gizmo_Vertex, color)
            },
            (VkVertexInputAttributeDescription){
                .binding = 0, 
                .location = 2, 
                .format = VK_FORMAT_R32G32_SFLOAT, 
                .offset = offsetof(Magma_Gizmo_Vertex, texcoord)
            },
            (VkVertexInputAttributeDescription){
                .binding = 0, 
                .location = 3, 
                .format = VK_FORMAT_R32_SFLOAT, 
                .offset = offsetof(Magma_Gizmo_Vertex, shape)
            },
        };

        if (!magma_create_pipeline(
                magma->device,
                &(Magma_Program){
                    .vert_spv = gizmo_vert_spv,
                    .vert_spv_len = gizmo_vert_spv_len,
                    .frag_spv = gizmo_frag_spv,
                    .frag_spv_len = gizmo_frag_spv_len,
                },
                &(Magma_Pipeline_Options){
                    .target_width = magma->target_resolution_width,
                    .target_height = magma->target_resolution_height,
                    .cull_mode = VK_CULL_MODE_BACK_BIT,
                    .front_face = VK_FRONT_FACE_COUNTER_CLOCKWISE,
                    .depth_op = VK_COMPARE_OP_LESS,
                    .has_transparency = true,
                    .render_pass = magma->forward_render_pass,
                    .descriptor_set_layout_count = 1, 
                    .descriptor_set_layouts = &magma->forward_descriptor_set_layout,
                    .binding_description_count = ARRAY_COUNT(binding_descriptions),
                    .binding_descriptions = binding_descriptions,
                    .attribute_count = ARRAY_COUNT(attribs),
                    .attributes = attribs,
                },
                &magma->gizmo_pipeline_layout,
                &magma->gizmo_pipeline
            )) {
            PRINT_ERROR("Failed to create gizmo pipeline.");
            return false;
        }
    }

    /*
        Create frame resources and sync objects
    */
    {
        if (vkCreateCommandPool(
                magma->device, 
                &(VkCommandPoolCreateInfo){
                    .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                    .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
                    .queueFamilyIndex = magma->graphics_index,
                }, 0, &magma->forward_render_command_pool
            ) != VK_SUCCESS) {
            PRINT_ERROR("vkCreateCommandPool failed.");
            return false;
        }

        for (uint32_t i = 0; i < magma->frames_in_flight_count; ++i) {
            if (vkCreateFence(
                    magma->device, 
                    &(VkFenceCreateInfo){
                        .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
                        .flags = VK_FENCE_CREATE_SIGNALED_BIT,
                    }, 0, &magma->frame_in_flight_fences[i]
                ) != VK_SUCCESS) {
                PRINT_ERROR("vkCreateFence failed.");
                return false;
            }

            if (vkCreateSemaphore(
                    magma->device, 
                    &(VkSemaphoreCreateInfo){
                        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
                    }, 0, &magma->image_available_semaphores[i]
                ) != VK_SUCCESS) {
                PRINT_ERROR("vkCreateSemaphore failed.");
                return false;
            }

            if (vkAllocateCommandBuffers(
                    magma->device, 
                    &(VkCommandBufferAllocateInfo){
                        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                        .commandPool = magma->forward_render_command_pool,
                        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                        .commandBufferCount = 1,
                    }, &magma->forward_render_command_buffers[i]) != VK_SUCCESS) {
                PRINT_ERROR("vkAllocateCommandBuffers failed.");
                return false;
            }

            if (vkCreateFence(
                    magma->device, 
                    &(VkFenceCreateInfo){
                        .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
                        .flags = VK_FENCE_CREATE_SIGNALED_BIT,
                    }, 0, &magma->forward_render_ready_fences[i]
                ) != VK_SUCCESS) {
                PRINT_ERROR("vkCreateFence failed.");
                return false;
            }

            if (vkCreateSemaphore(
                    magma->device, 
                    &(VkSemaphoreCreateInfo){
                        .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO,
                    }, 0, &magma->forward_render_finished_semaphores[i]
                ) != VK_SUCCESS) {
                PRINT_ERROR("vkCreateSemaphore failed.");
                return false;
            }

            if (vkAllocateCommandBuffers(
                    magma->device, 
                    &(VkCommandBufferAllocateInfo){
                        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                        .commandPool = magma->forward_render_command_pool,
                        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                        .commandBufferCount = 1,
                    }, &magma->final_render_command_buffers[i]) != VK_SUCCESS) {
                PRINT_ERROR("vkAllocateCommandBuffers failed.");
                return false;
            }
        }
    }

    *instance_out = magma;
    magma->inialized = true;
    return true;
}

bool magma_render(Magma_Context *magma, float dt) {
    VkResult vk_result;
    uint32_t current_image_index;

    if (!magma || !magma->inialized) return true;

    /*
        Acquire the next swapchain image
    */
    {
        vkWaitForFences(magma->device, 1, &magma->frame_in_flight_fences[magma->current_frame_index], VK_TRUE, UINT64_MAX);

        do {

            vk_result = vkAcquireNextImageKHR(
                magma->device,
                magma->swapchain,
                UINT64_MAX,
                magma->image_available_semaphores[magma->current_frame_index],
                VK_NULL_HANDLE,
                &current_image_index
            );

            if (vk_result == VK_ERROR_OUT_OF_DATE_KHR) {
                magma_resize(magma);
            } else if (vk_result == VK_SUBOPTIMAL_KHR) {
                break;
            } else if (vk_result == VK_ERROR_SURFACE_LOST_KHR) {
                // TODO: recreate the surface and resize
                PRINT_ERROR("Surface was lost.");
                return false;
            } else if (vk_result != VK_SUCCESS) {
                PRINT_ERROR("vkAcquireNextImageKHR fatal error.");
                return false;
            }

            if (!magma->swapchain_ready) {
                PRINT_INFO("Swapchain not ready yet.");
                return true;
            }

        } while (vk_result != VK_SUCCESS);

        vkResetFences(magma->device, 1, &magma->frame_in_flight_fences[magma->current_frame_index]);
    }

    /*
        Record and submit the forward render commands
    */ 
    {

    /*
        Update the forward render uniform buffers
    */
        {
            static float t;
            t += dt;
            float speed = 1.0f;
            float s = sinf(t*speed);
            float c = cosf(t*speed);

            float aspect_ratio = (float)magma->target_resolution_width/magma->target_resolution_height;

            Magma_Voxel_Vertex_UBO vert_ubo = {
                .model = (Mat4f){
                       c, 0.0f,     s, 0.0f,
                    0.0f, 1.0f,  0.0f, 0.0f,
                      -s, 0.0f,     c, 0.0f,
                    0.0f, 0.0f,  0.0f, 1.0f,
                },
                //.model = MAT4F_IDENTITY,
                .view = MAT4F_IDENTITY,
                .proj = MAT4F_IDENTITY,
            };
            magma_make_perspective_mat4f(0.1f, 100.0f, aspect_ratio, 70.0f, &vert_ubo.proj);
            magma_make_view_mat4f(&magma->debug_camera, &vert_ubo.view);
            memcpy(magma->voxel_vertex_ubo_data, &vert_ubo, sizeof(vert_ubo));

            Magma_Voxel_Fragment_UBO frag_ubo = {
                .camera_position = magma->debug_camera.position,
            };
            memcpy(magma->voxel_fragment_ubo_data, &frag_ubo, sizeof(frag_ubo));
        }

        vkWaitForFences(magma->device, 1, &magma->forward_render_ready_fences[magma->current_frame_index], VK_TRUE, UINT64_MAX);
        vkResetCommandBuffer(magma->forward_render_command_buffers[magma->current_frame_index], 0);

        if (vkBeginCommandBuffer(
                magma->forward_render_command_buffers[magma->current_frame_index], 
                &(VkCommandBufferBeginInfo){
                    .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                }
            ) != VK_SUCCESS) {
            PRINT_ERROR("vkBeginCommandBuffer Failed.");
            return false;
        }

        VkClearValue clear_values[] = {
            (VkClearValue){ .color = (VkClearColorValue){ 0.0f, 0.0f, 0.0f, 0.0f } },
            (VkClearValue){ .depthStencil = (VkClearDepthStencilValue){ 1.0f, 0 } }
        };

        vkCmdBeginRenderPass(
            magma->forward_render_command_buffers[magma->current_frame_index], 
            &(VkRenderPassBeginInfo){
                .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
                .renderPass = magma->forward_render_pass,
                .framebuffer = magma->forward_render_framebuffer,
                .renderArea.offset = (VkOffset2D){ 0, 0 },
                .renderArea.extent = (VkExtent2D){ magma->target_resolution_width, magma->target_resolution_height },
                .clearValueCount = ARRAY_COUNT(clear_values),
                .pClearValues = clear_values,
            }, 
            VK_SUBPASS_CONTENTS_INLINE
        );

        vkCmdSetViewport(
            magma->forward_render_command_buffers[magma->current_frame_index], 
            0, 1, 
            &(VkViewport){
                .x = 0.0f,
                .y = 0.0f,
                .width  = (float)magma->target_resolution_width,
                .height = (float)magma->target_resolution_height,
                .minDepth = 0.0f,
                .maxDepth = 1.0f,
            }
        );

        vkCmdSetScissor(
            magma->forward_render_command_buffers[magma->current_frame_index], 
            0, 1, 
            &(VkRect2D){
                .offset = (VkOffset2D){ 0, 0 },
                .extent = (VkExtent2D){ magma->target_resolution_width, magma->target_resolution_height }
            }
        );

        vkCmdBindDescriptorSets(
            magma->forward_render_command_buffers[magma->current_frame_index],
            VK_PIPELINE_BIND_POINT_GRAPHICS,
            magma->voxel_render_pipeline_layout,
            0, 1,
            &magma->forward_descriptor_sets[magma->current_frame_index],
            0, 0
        );

        /*
            Draw the voxel mesh
        */
        {
            vkCmdBindPipeline(
                magma->forward_render_command_buffers[magma->current_frame_index], 
                VK_PIPELINE_BIND_POINT_GRAPHICS, 
                magma->voxel_render_pipeline
            );

            VkDeviceSize offsets[] = {0};
            vkCmdBindVertexBuffers(
                magma->forward_render_command_buffers[magma->current_frame_index], 
                0, 1, 
                &magma->voxel_vertex_buffer, 
                offsets
            );
            vkCmdBindIndexBuffer(
                magma->forward_render_command_buffers[magma->current_frame_index], 
                magma->voxel_index_buffer, 
                0, VK_INDEX_TYPE_UINT32
            );
            vkCmdDrawIndexed(magma->forward_render_command_buffers[magma->current_frame_index], magma->voxel_indices_count, 1, 0, 0, 0);
        }

        /*
            Draw the editor grid lines
        */
        if (0) {
            vkCmdBindPipeline(
                magma->forward_render_command_buffers[magma->current_frame_index], 
                VK_PIPELINE_BIND_POINT_GRAPHICS, 
                magma->grid_render_pipeline
            );

            // NOTE: using the voxel descriptor sets

            vkCmdDraw(magma->forward_render_command_buffers[magma->current_frame_index], 3, 1, 0, 0);
        }

        /*
            Draw the gizmos
        */
        {
            vkCmdBindPipeline(
                magma->forward_render_command_buffers[magma->current_frame_index], 
                VK_PIPELINE_BIND_POINT_GRAPHICS, 
                magma->gizmo_pipeline
            );

            // NOTE: uses the forward descriptor sets

            VkDeviceSize offsets[] = {0};
            vkCmdBindVertexBuffers(
                magma->forward_render_command_buffers[magma->current_frame_index], 
                0, 1, 
                &magma->gizmo_vertex_buffer, 
                offsets
            );
            vkCmdBindIndexBuffer(
                magma->forward_render_command_buffers[magma->current_frame_index], 
                magma->gizmo_index_buffer, 
                0, VK_INDEX_TYPE_UINT32
            );

            vkCmdDrawIndexed(magma->forward_render_command_buffers[magma->current_frame_index], magma->gizmo_indices_count, 1, 0, 0, 0);
        }

        vkCmdEndRenderPass(magma->forward_render_command_buffers[magma->current_frame_index]);

        if (vkEndCommandBuffer(magma->forward_render_command_buffers[magma->current_frame_index]) != VK_SUCCESS) {
            PRINT_ERROR("vkEndCommandBuffer Failed.");
            return false;
        }

        VkPipelineStageFlags wait_stages[] = { 
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
        };

        vkResetFences(magma->device, 1, &magma->forward_render_ready_fences[magma->current_frame_index]);

        if (vkQueueSubmit(
                magma->graphics_queue, 
                1, 
                &(VkSubmitInfo){
                    .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                    .waitSemaphoreCount = 1,
                    .pWaitSemaphores = &magma->image_available_semaphores[magma->current_frame_index],
                    .pWaitDstStageMask = wait_stages,
                    .commandBufferCount = 1,
                    .pCommandBuffers = &magma->forward_render_command_buffers[magma->current_frame_index],
                    .signalSemaphoreCount = 1,
                    .pSignalSemaphores = &magma->forward_render_finished_semaphores[magma->current_frame_index],
                }, 
                magma->forward_render_ready_fences[magma->current_frame_index]
            ) != VK_SUCCESS) {
            PRINT_ERROR("Failed to submit graphics queue (0x%x) for forward render.", magma->graphics_queue);
            return false;
        }
    }

    /*
        Record and submit final commands
    */ 
    {
        vkResetCommandBuffer(magma->final_render_command_buffers[magma->current_frame_index], 0);

        if (vkBeginCommandBuffer(
                magma->final_render_command_buffers[magma->current_frame_index], 
                &(VkCommandBufferBeginInfo){
                    .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                }
            ) != VK_SUCCESS) {
            PRINT_ERROR("vkBeginCommandBuffer Failed.");
            return false;
        }

        VkClearValue clear_values[] = {
            (VkClearValue){ .color = (VkClearColorValue){ 0.0f, 0.0f, 0.0f, 0.0f } },
            (VkClearValue){ .depthStencil = (VkClearDepthStencilValue){ 1.0f, 0 } }
        };

        vkCmdBeginRenderPass(
            magma->final_render_command_buffers[magma->current_frame_index], 
            &(VkRenderPassBeginInfo){
                .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
                .renderPass = magma->swapchain_render_pass,
                .framebuffer = magma->swapchain_framebuffers[current_image_index],
                .renderArea.offset = (VkOffset2D){ 0, 0 },
                .renderArea.extent = magma->swapchain_extent,
                .clearValueCount = ARRAY_COUNT(clear_values),
                .pClearValues = clear_values,
            }, 
            VK_SUBPASS_CONTENTS_INLINE
        );

        vkCmdSetViewport(
            magma->final_render_command_buffers[magma->current_frame_index], 
            0, 1, 
            &(VkViewport){
                .x = 0.0f,
                .y = 0.0f,
                .width  = (float)magma->swapchain_extent.width,
                .height = (float)magma->swapchain_extent.height,
                .minDepth = 0.0f,
                .maxDepth = 1.0f,
            }
        );

        vkCmdSetScissor(
            magma->final_render_command_buffers[magma->current_frame_index], 
            0, 1, 
            &(VkRect2D){
                .offset = (VkOffset2D){ 0, 0 },
                .extent = magma->swapchain_extent,
            }
        );

        /*
            Render the scene's texture
        */
        {
            vkCmdBindPipeline(
                magma->final_render_command_buffers[magma->current_frame_index], 
                VK_PIPELINE_BIND_POINT_GRAPHICS, 
                magma->final_pipeline
            );

            vkCmdBindDescriptorSets(
                magma->final_render_command_buffers[magma->current_frame_index],
                VK_PIPELINE_BIND_POINT_GRAPHICS,
                magma->final_pipeline_layout,
                0, 1,
                &magma->final_descriptor_sets[magma->current_frame_index],
                0, 0
            );

            vkCmdDraw(magma->final_render_command_buffers[magma->current_frame_index], 3, 1, 0, 0);
        }

        vkCmdEndRenderPass(magma->final_render_command_buffers[magma->current_frame_index]);

        if (vkEndCommandBuffer(magma->final_render_command_buffers[magma->current_frame_index]) != VK_SUCCESS) {
            PRINT_ERROR("vkEndCommandBuffer Failed.");
            return false;
        }

        VkPipelineStageFlags wait_stages[] = { 
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT
        };

        if (vkQueueSubmit(
                magma->graphics_queue, 
                1, 
                &(VkSubmitInfo){
                    .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
                    .waitSemaphoreCount = 1,
                    .pWaitSemaphores = &magma->forward_render_finished_semaphores[magma->current_frame_index],
                    .pWaitDstStageMask = wait_stages,
                    .commandBufferCount = 1,
                    .pCommandBuffers = &magma->final_render_command_buffers[magma->current_frame_index],
                    .signalSemaphoreCount = 1,
                    .pSignalSemaphores = &magma->final_render_finished_semaphores[current_image_index],
                }, 
                magma->frame_in_flight_fences[magma->current_frame_index]
            ) != VK_SUCCESS) {
            PRINT_ERROR("Failed to submit graphics queue (0x%x) for final render.", magma->graphics_queue);
            return false;
        }
    }

    /*
        Present to screen
    */
    {
        vk_result = vkQueuePresentKHR(
            magma->present_queue, 
            &(VkPresentInfoKHR){
                .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
                .waitSemaphoreCount = 1,
                .pWaitSemaphores = &magma->final_render_finished_semaphores[current_image_index],
                .swapchainCount = 1,
                .pSwapchains = &magma->swapchain,
                .pImageIndices = &current_image_index,
                .pResults = 0,
            }
        );

        magma->current_frame_index = (magma->current_frame_index + 1) % magma->frames_in_flight_count;

        if (vk_result == VK_ERROR_OUT_OF_DATE_KHR) {
            magma_resize(magma);
        } else if (vk_result == VK_SUBOPTIMAL_KHR) {

            VkSurfaceCapabilitiesKHR capabilities;
            if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(magma->phys_device, magma->surface, &capabilities) != VK_SUCCESS) {
                PRINT_ERROR("Failed to check surface capabilities.");
                return false;
            }

            uint32_t width, height;
            platform_get_window_extent(&width, &height);
            if (capabilities.currentExtent.width != width || capabilities.currentExtent.height != height) {
                magma_resize(magma);
            }

        } else if (vk_result == VK_ERROR_SURFACE_LOST_KHR) {
            PRINT_ERROR("Surface was lost. TODO: recreate it now.");
            return false;
        } else if (vk_result != VK_SUCCESS) {
            PRINT_ERROR("Failed to present frame.");
            return false;
        }

    }

    return true;
}
