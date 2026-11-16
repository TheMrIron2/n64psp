#ifndef N64PSP_CLIP_H
#define N64PSP_CLIP_H

#include <n64psp/math.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define N64PSP_CLIP_MAX_VERTICES 9

typedef struct n64psp_clip_vertex {
    n64psp_vec4f clip;
    float weight[3];
} n64psp_clip_vertex;

/* Clips a triangle to the six planes bounded by minus W and W */
/* Weights interpolate input attributes before division by W */
size_t n64psp_clip_triangle(n64psp_clip_vertex output[N64PSP_CLIP_MAX_VERTICES],
                          const n64psp_vec4f input[3]);

#ifdef __cplusplus
}
#endif

#endif
