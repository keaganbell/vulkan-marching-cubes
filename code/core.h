#if !defined(CORE_H)
#define CORE_H

#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <assert.h>
#include <math.h>

#if !defined(MAX)
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif
#if !defined(MIN)
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif
#if !defined(CLAMP)
#define CLAMP(x, lo, hi) (MAX(lo, MIN(x, hi)))
#endif


/*
    Memory
*/
#if defined(_MSC_VER)
#pragma warning(disable:4201)
#pragma warning(disable:4100)
#define ALIGN(x) __declspec(align(x))
#elif defined(__clang__)
#define ALIGN(x) __attribute__((aligned(x)))
#else
#error compiler not supported
#endif

#define kiB(x) ((x)*1024ull)
#define MiB(x) (kiB(x)*1024ull)
#define GiB(x) (MiB(x)*1024ull)

#define ARRAY_COUNT(x) (sizeof(x)/sizeof(x[0]))

#define ALIGN_UP(value, align) (value + (align - 1) & ~(align - 1))

typedef struct {
    void *base;
    size_t used;
    size_t capacity;
    size_t reserved;
} Arena_State;
bool arena_init(size_t commit, size_t reserve, Arena_State *arena_out);
void *arena_alloc(Arena_State *arena, size_t size, bool clear, int align);
void arena_free(Arena_State *arena);

#define PUSH_STRUCT(a, t) (t *)arena_alloc(a, sizeof(t), true, 1)
#define PUSH_ARRAY(a, t, c) (t *)arena_alloc(a, (c)*sizeof(t), true, 1)
#define PUSH_ARRAY_ALIGN(a, t, c, align) (t *)arena_alloc(a, (c)*sizeof(t), true, align)
#define PUSH_ARRAY_NO_CLEAR(a, t, c) (t *)arena_alloc(a, (c)*sizeof(t), false, 1)
#define PUSH_ARRAY_ALIGN_NO_CLEAR(a, t, c, align) (t *)arena_alloc(a, (c)*sizeof(t), false, align)
#define ARENA_RESET(a) (a)->used = 0;

typedef struct {
    Arena_State *arena;
    size_t saved;
} Scratch_Memory;
Scratch_Memory begin_scratch(Arena_State *arena);
void end_scratch(Scratch_Memory *scratch);

/*
    Logging
*/
typedef enum {
    Log_Level_Info,
    Log_Level_Error,
} Log_Level;

#define PRINT_ERROR(fmt, ...) console_print(Log_Level_Error, fmt, __FILE__, __LINE__, ##__VA_ARGS__)
#define PRINT_INFO(fmt, ...) console_print(Log_Level_Info, fmt, __FILE__, __LINE__, ##__VA_ARGS__)
void console_print(Log_Level level, char *fmt, char *file, int line_number, ...);


/*
    Math
*/
#define PI 3.14159265358979323846264338327950288419716939937510
#define DEG_TO_RAD 0.01745329251994329577
#define RADIANS(x) (float)((x)*DEG_TO_RAD)

typedef union {
    struct {
        float x, y;
    };
    float v[2];
} Vec2f;
static inline float dot2f(Vec2f a, Vec2f b) {
    return a.x*b.x + a.y*b.y;
}

typedef union {
    struct {
        float x, y, z;
    };
    float v[3];
} Vec3f;

static inline Vec3f scale3f(Vec3f v, float a) {
    return (Vec3f){ .x = v.x*a, .y = v.y*a, .z = v.z*a };
}

static inline float dot3f(Vec3f a, Vec3f b) {
    return a.x*b.x + a.y*b.y + a.z*b.z;
}

static inline Vec3f sub3f(Vec3f a, Vec3f b) {
    return (Vec3f){ .x = a.x - b.x, .y = a.y - b.y, .z = a.z - b.z };
}

static inline Vec3f add3f(Vec3f a, Vec3f b) {
    return (Vec3f){ .x = a.x + b.x, .y = a.y + b.y, .z = a.z + b.z };
}

static inline float length3f(Vec3f v) {
    return sqrtf(dot3f(v, v));
}

static inline Vec3f normalize3f(Vec3f v) {
    return scale3f(v, 1.0f/length3f(v));
}

static inline Vec3f cross(Vec3f a, Vec3f b) {
    Vec3f v = {0};
    v.x = a.y*b.z - a.z*b.y;
    v.y = a.z*b.x - a.x*b.z;
    v.z = a.x*b.y - a.y*b.x;
    return v;
}

typedef struct {
    float v[16];
} Mat4f;

#define MAT4F_IDENTITY (Mat4f){ 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f }

// a + ib + jc + kd
typedef union {
    struct {
        float a, b, c, d;
    };
    struct {
        float r;
        Vec3f v;
    };
} Quaternion;

#define QUAT(theta, n) (Quaternion){ \
    .a = cosf((theta)*0.5f),         \
    .b = (n).x*sinf((theta)*0.5f),   \
    .c = (n).y*sinf((theta)*0.5f),   \
    .d = (n).z*sinf((theta)*0.5f),   \
}

Quaternion quaternion_conjugate(Quaternion q);
Quaternion quaternion_inverse(Quaternion q, bool *exists);
Quaternion multiply_qxq(Quaternion q, Quaternion p);
Vec3f rotate(Quaternion q, Vec3f p);

/*
    Input
*/
typedef enum {
    Input_Key_Code_W,
    Input_Key_Code_A,
    Input_Key_Code_S,
    Input_Key_Code_D,

    Input_Key_Code_Arrow_Up,
    Input_Key_Code_Arrow_Left,
    Input_Key_Code_Arrow_Down,
    Input_Key_Code_Arrow_Right,

    Input_Key_Code_Space,
    Input_Key_Code_Escape,
    Input_Key_Code_Return,

    Input_Key_Code_Shift,
    Input_Key_Code_Control,
    Input_Key_Code_Alt,

    Input_Key_Code_F1,
    Input_Key_Code_F2,
    Input_Key_Code_F3,
    Input_Key_Code_F4,
    Input_Key_Code_F5,
    Input_Key_Code_F6,
    Input_Key_Code_F7,
    Input_Key_Code_F8,
    Input_Key_Code_F9,
    Input_Key_Code_F10,
    Input_Key_Code_F11,
    Input_Key_Code_F12,

    Input_Key_Code_Mouse_Left,
    Input_Key_Code_Mouse_Right,
    Input_Key_Code_Mouse_Middle,

    Input_Key_Code_Count,
} Input_Key_Code;

typedef struct {
    bool down;
    bool released;
    bool pressed;
} Input_Key_State;

typedef struct {
    Vec2f right_axis;
    Input_Key_State keys[Input_Key_Code_Count];
} Controller;

static inline bool key_is_down(Controller *controller, Input_Key_Code code) {
    return controller->keys[code].down;
}
static inline bool key_was_pressed(Controller *controller, Input_Key_Code code) {
    return controller->keys[code].pressed;
}
static inline bool key_was_released(Controller *controller, Input_Key_Code code) {
    return controller->keys[code].released;
}

void win32_process_events();
bool platform_vulkan_create_surface(VkInstance instance, VkSurfaceKHR *surface_out);
void platform_hide_mouse(Controller *controller, bool should_hide);
void platform_get_window_extent(uint32_t *width_out, uint32_t *height_out);

#endif