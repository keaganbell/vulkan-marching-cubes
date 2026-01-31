
bool arena_init(size_t commit, size_t reserve, Arena_State *arena_out) {
    void *base = PLATFORM_VIRTUAL_RESERVE(reserve);
    if (base) {
        arena_out->base = base;
        arena_out->used = 0;
        size_t capacity = ALIGN_UP(commit, 4096);
        PLATFORM_VIRTUAL_COMMIT(arena_out->base, capacity);
        arena_out->capacity = capacity;
        arena_out->reserved = reserve;
        return true;
    }
    return false;
}

void *arena_alloc(Arena_State *arena, size_t size, bool clear_to_zero, int align) {
    if (!arena->base || size == 0) return NULL;

    size_t current = (size_t)arena->base + arena->used;
    size_t aligned = ALIGN_UP(current, align);
    size_t new_used = aligned - (size_t)arena->base + size;

    if (new_used > arena->reserved) return NULL;

    if (new_used > arena->capacity) {
        size_t commit_from   = arena->capacity;
        size_t commit_to     = ALIGN_UP(new_used, 4096);
        size_t commit_size   = commit_to - commit_from;

        if (!PLATFORM_VIRTUAL_COMMIT((uint8_t *)arena->base + commit_from, commit_size)) return NULL;

        arena->capacity = commit_to;
    }

    arena->used = new_used;

    if (clear_to_zero) {
        memset((void *)aligned, 0, size);
    }

    return (void *)(aligned);
}

void arena_free(Arena_State *arena) {
    PLATFORM_VIRTUAL_FREE(arena->base);
    *arena = (Arena_State){0};
}

Scratch_Memory begin_scratch(Arena_State *arena) {
    Scratch_Memory result = {0};
    result.arena = arena;
    result.saved = arena->used;
    return result;
}

void end_scratch(Scratch_Memory *scratch) {
    scratch->arena->used = scratch->saved;
    *scratch = (Scratch_Memory){0};
}

void console_print(Log_Level level, char *fmt, char *file, int line_number, ...) {
    char buf[1<<12];
    va_list args;
    va_start(args, line_number);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    switch (level) {
        case Log_Level_Info: {
            fprintf(stdout, "Info (%s:%d): %s\n", file, line_number, buf);
        } break;
        case Log_Level_Error: {
            fprintf(stdout, "ERROR (%s:%d): %s\n", file, line_number, buf);
        } break;
    }
}

inline Quaternion quaternion_conjugate(Quaternion q) {
    Quaternion result = {0};
    result.a =  q.a;
    result.b = -q.b;
    result.c = -q.c;
    result.d = -q.d;
    return result;
}

inline Quaternion quaternion_inverse(Quaternion q, bool *exists) {
    Quaternion result = {0};
    *exists = false;
    float denom = q.a*q.a + q.b*q.b + q.c*q.c + q.d*q.d;
    if (denom > 1e-8f) {
        *exists = true;
        float recip = 1.0f/denom;
        result.a = q.a*recip;
        result.b = -q.b*recip;
        result.c = -q.c*recip;
        result.d = -q.d*recip;
    }
    return result;
}

inline Quaternion multiply_qxq(Quaternion q, Quaternion p) {
    Quaternion result = {0};
    result.a = q.a*p.a - q.b*p.b - q.c*p.c - q.d*p.d;
    result.b = q.a*p.b + q.b*p.a + q.c*p.d - q.d*p.c;
    result.c = q.a*p.c - q.b*p.d + q.c*p.a + q.d*p.b;
    result.d = q.a*p.d + q.b*p.c - q.c*p.b + q.d*p.a;
    return result;
}

inline Vec3f rotate(Quaternion q, Vec3f p) {
    Quaternion v = { .v = p };
    bool exists;
    Quaternion qi = quaternion_inverse(q, &exists);
    if (exists) {
        Quaternion vqi = multiply_qxq(v, qi);
        Quaternion result = multiply_qxq(q, vqi);
        return result.v;
    }
    return p;
}