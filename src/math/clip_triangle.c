#include <n64psp/clip.h>

#include <math.h>

static float clip_distance(const n64psp_vec4f* vertex, unsigned plane) {
    float coordinate = plane < 2 ? vertex->x : plane < 4 ? vertex->y : vertex->z;

    return (plane & 1u) ? vertex->w - coordinate : vertex->w + coordinate;
}

static int clip_intersection(n64psp_clip_vertex* output, const n64psp_clip_vertex* inside,
                              const n64psp_clip_vertex* outside, float inside_distance,
                              float outside_distance) {
    float denominator = inside_distance - outside_distance;
    float t;
    unsigned i;

    if (!isfinite(denominator)) {
        return 0;
    }
    t = inside_distance / denominator;
    output->clip.x = inside->clip.x + t * (outside->clip.x - inside->clip.x);
    output->clip.y = inside->clip.y + t * (outside->clip.y - inside->clip.y);
    output->clip.z = inside->clip.z + t * (outside->clip.z - inside->clip.z);
    output->clip.w = inside->clip.w + t * (outside->clip.w - inside->clip.w);
    for (i = 0; i < 3; i++) {
        output->weight[i] = inside->weight[i] + t * (outside->weight[i] - inside->weight[i]);
    }
    return isfinite(output->clip.x) && isfinite(output->clip.y) &&
           isfinite(output->clip.z) && isfinite(output->clip.w);
}

size_t n64psp_clip_triangle(n64psp_clip_vertex output[N64PSP_CLIP_MAX_VERTICES],
                          const n64psp_vec4f input[3]) {
    n64psp_clip_vertex buffers[2][N64PSP_CLIP_MAX_VERTICES];
    n64psp_clip_vertex* source = buffers[0];
    n64psp_clip_vertex* destination = buffers[1];
    size_t count = 3;
    size_t i;
    unsigned plane;

    if (output == NULL || input == NULL) {
        return 0;
    }
    for (i = 0; i < 3; i++) {
        if (!isfinite(input[i].x) || !isfinite(input[i].y) ||
            !isfinite(input[i].z) || !isfinite(input[i].w)) {
            return 0;
        }
        source[i].clip = input[i];
        source[i].weight[0] = i == 0 ? 1.0f : 0.0f;
        source[i].weight[1] = i == 1 ? 1.0f : 0.0f;
        source[i].weight[2] = i == 2 ? 1.0f : 0.0f;
    }
    for (plane = 0; plane < 6; plane++) {
        size_t next_count = 0;
        const n64psp_clip_vertex* previous = &source[count - 1];
        float previous_distance = clip_distance(&previous->clip, plane);

        for (i = 0; i < count; i++) {
            const n64psp_clip_vertex* current = &source[i];
            float distance = clip_distance(&current->clip, plane);

            if (!isfinite(distance) || !isfinite(previous_distance)) {
                return 0;
            }
            if ((distance > 0 && previous_distance < 0) ||
                (distance < 0 && previous_distance > 0)) {
                if (next_count == N64PSP_CLIP_MAX_VERTICES) {
                    return 0;
                }
                if (distance > 0) {
                    if (!clip_intersection(&destination[next_count++], current, previous, distance, previous_distance)) {
                        return 0;
                    }
                } else {
                    if (!clip_intersection(&destination[next_count++], previous, current, previous_distance, distance)) {
                        return 0;
                    }
                }
            }
            if (distance >= 0) {
                if (next_count == N64PSP_CLIP_MAX_VERTICES) {
                    return 0;
                }
                destination[next_count++] = *current;
            }
            previous = current;
            previous_distance = distance;
        }
        if (next_count < 3) {
            return 0;
        }
        count = next_count;
        {
            n64psp_clip_vertex* swap = source;
            source = destination;
            destination = swap;
        }
    }
    for (i = 0; i < count; i++) {
        output[i] = source[i];
    }
    return count;
}
