#ifndef TEST_MIXER_ARM_MATH_H
#define TEST_MIXER_ARM_MATH_H

typedef float float32_t;

static inline void arm_fill_f32(float32_t value, float32_t *dst, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) dst[i] = value;
}
static inline void arm_scale_f32(const float32_t *src, float32_t scale,
                                 float32_t *dst, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) dst[i] = src[i] * scale;
}
static inline void arm_add_f32(const float32_t *a, const float32_t *b,
                               float32_t *dst, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) dst[i] = a[i] + b[i];
}
static inline void arm_copy_f32(const float32_t *src, float32_t *dst, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) dst[i] = src[i];
}

#endif
