#if !defined(MAGMA_H)
#define MAGMA_H

typedef Vec3f Magma_Color;
#define MAGMA_COLOR_WHITE           (Magma_Color){ 1.0f, 1.0f, 1.0f }
#define MAGMA_COLOR_RED             (Magma_Color){ 1.0f, 0.0f, 0.0f }
#define MAGMA_COLOR_GREEN           (Magma_Color){ 0.0f, 1.0f, 0.0f }
#define MAGMA_COLOR_BLUE            (Magma_Color){ 0.0f, 0.0f, 1.0f }
#define MAGMA_COLOR_BLACK           (Magma_Color){ 0.0f, 0.0f, 0.0f }
#define MAGMA_COLOR_GRAY            (Magma_Color){ 0.1f, 0.1f, 0.1f }
#define MAGMA_COLOR_YELLOW          (Magma_Color){ 1.0f, 1.0f, 0.0f }
#define MAGMA_COLOR_CYAN            (Magma_Color){ 0.0f, 1.0f, 1.0f }
#define MAGMA_COLOR_MAGENTA         (Magma_Color){ 1.0f, 0.0f, 1.0f }

#define MAGMA_COLOR_VOXEL_SURFACE   (Magma_Color){ 0.1f, 0.1f, 0.1f }

#define MAGMA_GIZMO_SHAPE_SQUARE       0.0f
#define MAGMA_GIZMO_SHAPE_CIRCLE       1.0f
#define MAGMA_GIZMO_SHAPE_CAPSULE      2.0f

typedef struct {
    Vec3f x, y, z;
} Magma_Basis;

typedef struct {
    Vec3f       position;
    float roll, pitch, yaw;
    Magma_Basis local_basis;
} Magma_Camera;

typedef struct {
    ALIGN(16)
    Mat4f model;
    Mat4f view;
    Mat4f proj;
} Magma_Voxel_Vertex_UBO;

typedef struct {
    ALIGN(16)
    Vec3f camera_position;
} Magma_Voxel_Fragment_UBO;

typedef struct {
    Vec3f position;
    Vec3f color;
    Vec3f normal;
} Magma_Voxel_Vertex;

typedef struct {
    Vec3f position;
    Vec3f color;
    Vec2f texcoord;
    float shape;
} Magma_Gizmo_Vertex;

typedef struct {
    void *vert_spv;
    size_t vert_spv_len;
    void *frag_spv;
    size_t frag_spv_len;
} Magma_Program;

typedef struct {
    uint32_t                target_width;
    uint32_t                target_height;
    VkCullModeFlagBits      cull_mode;
    VkFrontFace             front_face;
    VkCompareOp             depth_op;
    bool                    has_transparency;
    VkRenderPass            render_pass;
    uint32_t                descriptor_set_layout_count;
    VkDescriptorSetLayout   *descriptor_set_layouts;

    uint32_t                            binding_description_count;
    VkVertexInputBindingDescription     *binding_descriptions;
    uint32_t                            attribute_count;
    VkVertexInputAttributeDescription   *attributes;
} Magma_Pipeline_Options;

#define MAGMA_QUAD_CAPACITY (1<<18)
#define MAGMA_VERTICES_CAPACITY MAGMA_QUAD_CAPACITY*4
#define MAGMA_INDICES_CAPACITY MAGMA_QUAD_CAPACITY*6

typedef struct {

    bool                inialized;
    bool                is_minimized;
    uint32_t            target_resolution_width;
    uint32_t            target_resolution_height;
    Magma_Camera        debug_camera;

    VkInstance          instance;
    VkSurfaceKHR        surface;

    VkPhysicalDevice                phys_device;
    VkPhysicalDeviceProperties      device_props;
    VkPhysicalDeviceFeatures        device_features;

    VkDevice            device;
    uint32_t            graphics_index;
    uint32_t            present_index;
    VkQueue             graphics_queue;
    VkQueue             present_queue;

    VkSwapchainKHR      swapchain;
    VkExtent2D          swapchain_extent;
    VkFormat            swapchain_image_format;
    VkColorSpaceKHR     swapchain_image_color_space;
    VkPresentModeKHR    swapchain_present_mode;
    VkRenderPass        swapchain_render_pass;
    uint32_t            swapchain_image_count;
    VkImage             *swapchain_images;
    VkImageView         *swapchain_image_views;
    VkFramebuffer       *swapchain_framebuffers;
    VkSemaphore         *final_render_finished_semaphores;
    bool                swapchain_ready;

    VkCommandPool       transient_command_pool;

    /*
        Forward rendering resources
    */
    VkRenderPass        forward_render_pass;
    VkFramebuffer       forward_render_framebuffer;

    VkFormat            forward_render_albedo_image_format;
    VkImage             forward_render_albedo_image;
    VkImageView         forward_render_albedo_image_view;
    VkDeviceMemory      forward_render_albedo_image_memory;

    VkFormat            forward_render_depth_image_format;
    VkImage             forward_render_depth_image;
    VkImageView         forward_render_depth_image_view;
    VkDeviceMemory      forward_render_depth_image_memory;

    VkCommandPool       forward_render_command_pool;

    VkDescriptorSetLayout   forward_descriptor_set_layout;
    VkDescriptorPool        forward_descriptor_pool;

    /*
        Voxel (Forward) rendering resources
    */
    VkPipeline          voxel_render_pipeline;
    VkPipelineLayout    voxel_render_pipeline_layout;
    VkPipeline          grid_render_pipeline;
    VkPipelineLayout    grid_render_pipeline_layout;

    VkBuffer            voxel_vertex_buffer;
    VkDeviceMemory      voxel_vertex_buffer_memory;
    VkBuffer            voxel_index_buffer;
    VkDeviceMemory      voxel_index_buffer_memory;
    uint32_t            voxel_indices_count;

    VkBuffer            voxel_vertex_ubo;
    VkDeviceMemory      voxel_vertex_ubo_memory;
    void                *voxel_vertex_ubo_data;
    VkBuffer            voxel_fragment_ubo;
    VkDeviceMemory      voxel_fragment_ubo_memory;
    void                *voxel_fragment_ubo_data;

    /*
        Gizmo (Forward) rendering resources
    */
    VkPipeline          gizmo_pipeline;
    VkPipelineLayout    gizmo_pipeline_layout;

    VkBuffer            gizmo_vertex_buffer;
    VkDeviceMemory      gizmo_vertex_buffer_memory;
    Magma_Gizmo_Vertex  *gizmo_vertices;
    uint32_t            gizmo_vertices_count;
    uint32_t            gizmo_vertices_capacity;

    VkBuffer            gizmo_index_buffer;
    VkDeviceMemory      gizmo_index_buffer_memory;
    uint32_t            gizmo_indices_count;
    uint32_t            gizmo_indices_capacity;

    /*
        Final rendering resources
    */
    VkPipeline          final_pipeline;
    VkPipelineLayout    final_pipeline_layout;

    VkSampler               final_image_sampler;
    VkDescriptorSetLayout   albedo_descriptor_set_layout;
    VkDescriptorPool        final_descriptor_pool;

    /*
        Frame resources
    */
    uint32_t            frames_in_flight_count;
    VkSemaphore         *image_available_semaphores;
    VkFence             *forward_render_ready_fences;
    VkCommandBuffer     *forward_render_command_buffers;
    VkDescriptorSet     *forward_descriptor_sets;
    VkSemaphore         *forward_render_finished_semaphores;
    VkCommandBuffer     *final_render_command_buffers;
    VkDescriptorSet     *final_descriptor_sets;
    VkFence             *frame_in_flight_fences;
    uint32_t            current_frame_index;

} Magma_Context;

bool magma_init(Magma_Context **magma_out);
bool magma_update(Magma_Context *magma, Controller *controller, float dt);
bool magma_render(Magma_Context *magma, float dt);

#endif