#include <n64psp/clip.h>

#include <math.h>
#include <float.h>
#include <stdio.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "clip check failed at line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

static int check_polygon(const n64psp_vec4f input[3], const n64psp_clip_vertex* output, size_t count) {
    size_t i;

    CHECK(count <= N64PSP_CLIP_MAX_VERTICES);
    for (i = 0; i < count; i++) {
        const float* weight = output[i].weight;
        float margin = 0.0001f * (1.0f + fabsf(output[i].clip.w));
        n64psp_vec4f reconstructed;

        CHECK(fabsf(weight[0] + weight[1] + weight[2] - 1.0f) < 0.0001f);
        CHECK(weight[0] >= -0.0001f && weight[1] >= -0.0001f && weight[2] >= -0.0001f);
        reconstructed.x = input[0].x * weight[0] + input[1].x * weight[1] + input[2].x * weight[2];
        reconstructed.y = input[0].y * weight[0] + input[1].y * weight[1] + input[2].y * weight[2];
        reconstructed.z = input[0].z * weight[0] + input[1].z * weight[1] + input[2].z * weight[2];
        reconstructed.w = input[0].w * weight[0] + input[1].w * weight[1] + input[2].w * weight[2];
        CHECK(fabsf(reconstructed.x - output[i].clip.x) < margin);
        CHECK(fabsf(reconstructed.y - output[i].clip.y) < margin);
        CHECK(fabsf(reconstructed.z - output[i].clip.z) < margin);
        CHECK(fabsf(reconstructed.w - output[i].clip.w) < margin);
        CHECK(fabsf(output[i].clip.x) <= output[i].clip.w + margin);
        CHECK(fabsf(output[i].clip.y) <= output[i].clip.w + margin);
        CHECK(fabsf(output[i].clip.z) <= output[i].clip.w + margin);
    }
    return 0;
}

int main(void) {
    n64psp_vec4f input[3] = { { -0.5f, -0.5f, 0, 1 }, { 0.5f, -0.5f, 0, 1 }, { 0, 0.5f, 0, 1 } };
    struct {
        unsigned before;
        n64psp_clip_vertex vertex[N64PSP_CLIP_MAX_VERTICES];
        unsigned after;
    } output;
    size_t count;
    unsigned plane;
    unsigned seed = 12345;
    unsigned sample;

    output.before = output.after = 0xCAFE1234u;
    CHECK(n64psp_clip_triangle(NULL, input) == 0);
    CHECK(n64psp_clip_triangle(output.vertex, NULL) == 0);
    count = n64psp_clip_triangle(output.vertex, input);
    CHECK(count == 3);
    CHECK(check_polygon(input, output.vertex, count) == 0);
    CHECK(output.vertex[0].weight[0] == 1 && output.vertex[1].weight[1] == 1 && output.vertex[2].weight[2] == 1);

    for (plane = 0; plane < 6; plane++) {
        unsigned i;
        for (i = 0; i < 3; i++) {
            input[i] = (n64psp_vec4f) { (float) i * 0.25f - 0.25f, 0.25f, 0, 1 };
        }
        if (plane < 2) input[0].x = plane == 0 ? -2.0f : 2.0f;
        else if (plane < 4) input[0].y = plane == 2 ? -2.0f : 2.0f;
        else input[0].z = plane == 4 ? -2.0f : 2.0f;
        count = n64psp_clip_triangle(output.vertex, input);
        CHECK(count == 4);
        CHECK(check_polygon(input, output.vertex, count) == 0);
        for (i = 1; i < 3; i++) input[i] = input[0];
        CHECK(n64psp_clip_triangle(output.vertex, input) == 0);
    }

    input[0] = (n64psp_vec4f) { -20, -20, 0, 1 };
    input[1] = (n64psp_vec4f) { 20, -20, 0, 1 };
    input[2] = (n64psp_vec4f) { 0, 20, 0, 1 };
    count = n64psp_clip_triangle(output.vertex, input);
    CHECK(count == 4);
    CHECK(check_polygon(input, output.vertex, count) == 0);
    {
        size_t i;
        float area = 0;
        for (i = 0; i < count; i++) {
            const n64psp_vec4f* a = &output.vertex[i].clip;
            const n64psp_vec4f* b = &output.vertex[(i + 1) % count].clip;
            area += a->x * b->y - a->y * b->x;
        }
        CHECK(fabsf(area - 8.0f) < 0.0001f);
    }

    input[0] = (n64psp_vec4f) { 0, 0, -3, -1 };
    input[1] = (n64psp_vec4f) { -0.5f, -0.5f, 0, 1 };
    input[2] = (n64psp_vec4f) { 0.5f, 0.5f, 0, 1 };
    count = n64psp_clip_triangle(output.vertex, input);
    CHECK(count >= 3);
    CHECK(check_polygon(input, output.vertex, count) == 0);
    input[0].x = NAN;
    CHECK(n64psp_clip_triangle(output.vertex, input) == 0);
    input[0].x = INFINITY;
    CHECK(n64psp_clip_triangle(output.vertex, input) == 0);
    input[0] = (n64psp_vec4f) { FLT_MAX * 0.75f, 0, 0, 1 };
    input[1] = (n64psp_vec4f) { -FLT_MAX * 0.75f, 0, 0, 1 };
    CHECK(n64psp_clip_triangle(output.vertex, input) == 0);

    input[0] = (n64psp_vec4f) { -1, -0.5f, 0, 1 };
    input[1] = (n64psp_vec4f) { -2, 0, 0, 1 };
    input[2] = (n64psp_vec4f) { 0.5f, 0.5f, 0, 1 };
    count = n64psp_clip_triangle(output.vertex, input);
    CHECK(count == 3);
    CHECK(check_polygon(input, output.vertex, count) == 0);

    for (sample = 0; sample < 2000; sample++) {
        unsigned i;
        for (i = 0; i < 3; i++) {
            float components[4];
            unsigned j;
            for (j = 0; j < 4; j++) {
                seed = seed * 1664525u + 1013904223u;
                components[j] = (float) ((seed >> 16) & 255u) / 16.0f - 8.0f;
            }
            input[i] = (n64psp_vec4f) { components[0], components[1], components[2], components[3] };
        }
        count = n64psp_clip_triangle(output.vertex, input);
        CHECK(check_polygon(input, output.vertex, count) == 0);
        CHECK(output.before == 0xCAFE1234u && output.after == 0xCAFE1234u);
    }
    puts("homogeneous triangle clipping tests passed");
    return 0;
}
