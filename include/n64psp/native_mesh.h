#ifndef N64PSP_NATIVE_MESH_H
#define N64PSP_NATIVE_MESH_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define N64PSP_MESH_VERTEX_LIMIT 1024
#define N64PSP_MESH_INDEX_LIMIT 3072
#define N64PSP_MESH_ACTION_LIMIT 512
#define N64PSP_MESH_COMMAND_LIMIT 512
#define N64PSP_MESH_SLOT_LIMIT 64
#define N64PSP_MESH_EMPTY UINT16_MAX

typedef struct { uint32_t w0, w1; } n64psp_mesh_command;
typedef struct { int16_t position[3]; uint16_t flag; int16_t uv[2]; uint8_t color[4]; } n64psp_mesh_vertex;
enum { N64PSP_MESH_LOAD = 1, N64PSP_MESH_MATERIAL, N64PSP_MESH_SPAN };
typedef struct {
    uint32_t w0, w1;
    uint16_t first, count;
    uint8_t kind, slot;
    uint16_t reserved;
} n64psp_mesh_action;
typedef struct {
    n64psp_mesh_vertex vertices[N64PSP_MESH_VERTEX_LIMIT];
    uint16_t indices[N64PSP_MESH_INDEX_LIMIT];
    n64psp_mesh_action actions[N64PSP_MESH_ACTION_LIMIT];
    uint16_t final_slots[N64PSP_MESH_SLOT_LIMIT];
    uint8_t vertex_slots[N64PSP_MESH_VERTEX_LIMIT];
    uint16_t vertex_count, index_count, action_count, command_count, span_count;
    uint8_t valid;
} n64psp_mesh;
typedef struct {
    n64psp_mesh_vertex* vertices;
    uint16_t* indices;
    n64psp_mesh_action* actions;
    uint16_t final_slots[N64PSP_MESH_SLOT_LIMIT];
    uint16_t vertex_count, index_count, action_count, command_count, span_count, stream_count, loaded_count;
    uint8_t valid;
} n64psp_mesh_packet;
typedef const void* (*n64psp_mesh_resolve)(void* user, uint32_t address, size_t bytes, int* immutable);

// Inputs use native byte order and the caller owns all output storage
// The resolver must qualify each vertex range independently of command storage
int n64psp_mesh_build(n64psp_mesh* mesh, const n64psp_mesh_command* commands, size_t count,
                     int commands_immutable, n64psp_mesh_resolve resolve, void* user);
size_t n64psp_mesh_used_bytes(const n64psp_mesh* mesh);
size_t n64psp_mesh_packet_bytes(const n64psp_mesh* mesh);
// A plan holds the size of a packet so that it is only worked out once
typedef struct { size_t bytes; unsigned vertices, actions; } n64psp_mesh_packet_plan;
int n64psp_mesh_packet_plan_make(n64psp_mesh_packet_plan* plan, const n64psp_mesh* mesh);
// Storage must be aligned to 16 bytes and remain live while the packet is used
int n64psp_mesh_packet_pack(n64psp_mesh_packet* packet, void* storage, size_t bytes, const n64psp_mesh* mesh);
// The plan must come from the same mesh
int n64psp_mesh_packet_pack_planned(n64psp_mesh_packet* packet, void* storage, size_t bytes,
                                    const n64psp_mesh* mesh, const n64psp_mesh_packet_plan* plan);

enum {
    N64PSP_MESH_IMAGE = 1, N64PSP_MESH_TILE = 2, N64PSP_MESH_SIZE = 4,
    N64PSP_MESH_MIRROR_CHANGED = 8, N64PSP_MESH_LOAD_PALETTE = 16, N64PSP_MESH_TEXTURE_LUT = 32,
    N64PSP_MESH_TEXTURE_SCALE = 64, N64PSP_MESH_TEXGEN = 128
};
// Generated coordinates are off when a mesh starts
enum { N64PSP_MESH_TEXGEN_ON = 1, N64PSP_MESH_TEXGEN_LINEAR = 2 };
typedef struct {
    uint32_t image, palette_image;
    uint16_t width, height, uls, ult, scale_s, scale_t;
    uint8_t format, size, palette, cms, cmt, mask_s, mask_t, shift_s, shift_t, flags, texture_lut, texgen;
} n64psp_mesh_material;
typedef struct {
    n64psp_mesh_material material;
    uint16_t first, count, vertex_first, vertex_count;
} n64psp_mesh_span;
// Each span carries a material delta and the final zero count record carries exit state
// Compile into span_count plus one records and retain the packet geometry unchanged
size_t n64psp_mesh_compile_spans(const n64psp_mesh_packet* packet,
                               n64psp_mesh_span* spans, size_t capacity);

typedef struct {
    uint32_t reads[2], writes[2];
    unsigned commands;
} n64psp_mesh_vertex_effect;
typedef int (*n64psp_mesh_effect_resolve)(void* user, const n64psp_mesh_command* command,
                                        n64psp_mesh_vertex_effect* effect);
int n64psp_mesh_command_effect(const n64psp_mesh_command* command, n64psp_mesh_vertex_effect* effect);
// Continuations run from the task root to the current caller and NULL means return
int n64psp_mesh_outputs_dead(const n64psp_mesh_command* const* continuations, unsigned depth,
    const uint32_t slots[2], unsigned budget, unsigned max_depth, unsigned probe_limit,
    n64psp_mesh_effect_resolve resolve, void* user);

#ifdef __cplusplus
}
#endif

#endif
