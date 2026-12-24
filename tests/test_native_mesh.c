#include <n64psp/native_mesh.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static n64psp_mesh mesh;
static n64psp_mesh_packet packet;
static unsigned char packed[32768] __attribute__((aligned(16)));
static n64psp_mesh_vertex vertices[64];
static int payload_immutable = 1;
static const void* resolve(void* user, uint32_t raw, size_t bytes, int* immutable) {
    (void) user;
    if (raw != 1 || bytes > sizeof(vertices)) return NULL;
    *immutable = payload_immutable;
    return vertices;
}
static int build(const n64psp_mesh_command* words, size_t count) {
    return n64psp_mesh_build(&mesh, words, count, 1, resolve, NULL);
}
static int effect_resolve(void* user, const n64psp_mesh_command* command, n64psp_mesh_vertex_effect* effect) {
    (void) user;
    if (command->w0 >> 24 == 6) {
        *effect = (n64psp_mesh_vertex_effect) { {0,0}, {command->w1 == 1 ? 7u : 1u,0}, 3 };
        return command->w1 == 1 || command->w1 == 2;
    }
    if (command->w0 >> 24 == 4 && command->w1 != 1) return 0;
    return n64psp_mesh_command_effect(command, effect);
}
static void test_continuations(void) {
    const uint32_t slots[2] = {7,0};
    const n64psp_mesh_command overwrite[] = {{0x04000c00,1},{0xbf000000,0x00000204},{0xb8000000,0}};
    const n64psp_mesh_command read[] = {{0xbf000000,0x00000204},{0xb8000000,0}};
    const n64psp_mesh_command end[] = {{0xb8000000,0}};
    const n64psp_mesh_command child[] = {{0x06000000,1},{0xb8000000,0}};
    const n64psp_mesh_command unknown[] = {{0x06000000,3},{0xb8000000,0}};
    const n64psp_mesh_command opaque[] = {{0xbe000000,0},{0xb8000000,0}};
    const n64psp_mesh_command partial[] = {{0x04000400,1},{0xbf000000,0x00000204},{0xb8000000,0}};
    const n64psp_mesh_command nopush[] = {{0x06010000,2},{0x04000c00,1},{0xb8000000,0}};
    const n64psp_mesh_command* continuations[2] = {overwrite,end};
    n64psp_mesh_vertex_effect effect;
    assert(n64psp_mesh_outputs_dead(continuations,0,slots,100,4,32,effect_resolve,NULL));
    continuations[0]=read;
    assert(!n64psp_mesh_outputs_dead(continuations,0,slots,100,4,32,effect_resolve,NULL));
    assert(!n64psp_mesh_outputs_dead(continuations,1,slots,100,4,32,effect_resolve,NULL));
    continuations[0]=end;
    assert(n64psp_mesh_outputs_dead(continuations,1,slots,100,4,32,effect_resolve,NULL));
    continuations[0]=child;
    assert(n64psp_mesh_outputs_dead(continuations,0,slots,4,4,32,effect_resolve,NULL));
    assert(!n64psp_mesh_outputs_dead(continuations,0,slots,3,4,32,effect_resolve,NULL));
    assert(!n64psp_mesh_outputs_dead(continuations,0,slots,4,1,32,effect_resolve,NULL));
    continuations[0]=unknown;
    assert(!n64psp_mesh_outputs_dead(continuations,0,slots,100,4,32,effect_resolve,NULL));
    continuations[0]=opaque;
    assert(!n64psp_mesh_outputs_dead(continuations,0,slots,100,4,32,effect_resolve,NULL));
    continuations[0]=partial;
    assert(!n64psp_mesh_outputs_dead(continuations,0,slots,100,4,32,effect_resolve,NULL));
    continuations[0]=overwrite;
    assert(!n64psp_mesh_outputs_dead(continuations,0,slots,0,4,32,effect_resolve,NULL));
    assert(!n64psp_mesh_outputs_dead(continuations,0,slots,100,4,0,effect_resolve,NULL));
    continuations[0]=read;continuations[1]=nopush;
    assert(!n64psp_mesh_outputs_dead(continuations,1,slots,100,4,32,effect_resolve,NULL));
    assert(n64psp_mesh_command_effect(&overwrite[0],&effect) && effect.writes[0]==7);
    assert(!n64psp_mesh_command_effect(NULL,&effect));
    assert(!n64psp_mesh_outputs_dead(continuations,0,NULL,100,4,32,effect_resolve,NULL));
}
static void test_compiled_materials(void) {
    n64psp_mesh_action actions[] = {
        { .kind=N64PSP_MESH_MATERIAL, .w0=0xfd100000, .w1=123 },
        { .kind=N64PSP_MESH_MATERIAL, .w0=0xf5680000, .w1=0x0028d196 },
        { .kind=N64PSP_MESH_MATERIAL, .w0=0xf200800c, .w1=0x0007c03c },
        { .kind=N64PSP_MESH_SPAN, .w0=3, .w1=4, .first=6, .count=9 },
        { .kind=N64PSP_MESH_MATERIAL, .w0=0xf5680000, .w1=0x00000110 },
        { .kind=N64PSP_MESH_MATERIAL, .w0=0xf5680000, .w1=0 },
        { .kind=N64PSP_MESH_MATERIAL, .w0=0xf5680000, .w1=0x00000110 },
        { .kind=N64PSP_MESH_MATERIAL, .w0=0xfd100000, .w1=456 }
    };
    n64psp_mesh_packet input = { .actions=actions, .action_count=8, .span_count=1, .valid=1 };
    n64psp_mesh_span spans[2];
    assert(sizeof(n64psp_mesh_material)==32 && sizeof(n64psp_mesh_span)==40);
    assert(n64psp_mesh_compile_spans(&input,spans,2)==2);
    assert(spans[0].first==6 && spans[0].count==9 && spans[0].vertex_first==3 && spans[0].vertex_count==4);
    assert(spans[0].material.image==123 && spans[0].material.format==3 && spans[0].material.size==1);
    assert(spans[0].material.width==32 && spans[0].material.height==16);
    assert(spans[0].material.uls==8 && spans[0].material.ult==12);
    assert(spans[0].material.palette==2 && spans[0].material.cms==1 && spans[0].material.cmt==2);
    assert(spans[0].material.mask_s==9 && spans[0].material.mask_t==3);
    assert(spans[0].material.shift_s==6 && spans[0].material.shift_t==4);
    assert(spans[0].material.flags==7 && !spans[1].count);
    assert(spans[1].material.image==456 && spans[1].material.format==0 && spans[1].material.size==2);
    assert(spans[1].material.flags==(N64PSP_MESH_IMAGE|N64PSP_MESH_TILE|N64PSP_MESH_MIRROR_CHANGED));
    assert(!n64psp_mesh_compile_spans(NULL,spans,2));
    assert(!n64psp_mesh_compile_spans(&input,NULL,2));
    assert(!n64psp_mesh_compile_spans(&input,spans,1));
    input.span_count=0;
    assert(!n64psp_mesh_compile_spans(&input,spans,2));
    input.span_count=1; input.action_count=0;
    assert(!n64psp_mesh_compile_spans(&input,spans,2));
}

static void test_ordered_palette(void) {
    n64psp_mesh_command words[] = {
        { 0xfd100000, 32 }, { 0xf0000000, 0x073fc000 }, { 0xba000e02, 0x8000 },
        { 0xfd480000, 64 }, { 0x04000c00, 1 }, { 0xbf000000, 0x00000204 },
        { 0xba000e02, 0 }, { 0xb8000000, 0 }
    };
    n64psp_mesh_span spans[2];
    assert(build(words, 8));
    assert(n64psp_mesh_packet_pack(&packet, packed, sizeof(packed), &mesh));
    assert(n64psp_mesh_compile_spans(&packet, spans, 2) == 2);
    assert(spans[0].material.flags == (N64PSP_MESH_IMAGE | N64PSP_MESH_LOAD_PALETTE | N64PSP_MESH_TEXTURE_LUT));
    assert(spans[0].material.palette_image == 32 && spans[0].material.image == 64);
    assert(spans[0].material.format == 2 && spans[0].material.size == 1 && spans[0].material.texture_lut == 2);
    assert(spans[1].material.flags == N64PSP_MESH_TEXTURE_LUT && spans[1].material.texture_lut == 0 && !spans[1].count);

    words[0].w0 = 0xfd480000;
    assert(build(words, 8));
    assert(n64psp_mesh_packet_pack(&packet, packed, sizeof(packed), &mesh));
    assert(!n64psp_mesh_compile_spans(&packet, spans, 2));
    words[2].w1 = 0xc000;
    assert(!build(words, 8));
}

int main(void) {
    test_compiled_materials();
    test_ordered_palette();
    test_continuations();
    n64psp_mesh_command words[] = {
        { 0x04000c00, 1 }, { 0xbf000000, 0x00000204 },
        { 0x04000c00, 1 }, { 0xbf000000, 0x00000204 }, { 0xb8000000, 0 }
    };
    n64psp_mesh_command oversized[N64PSP_MESH_COMMAND_LIMIT + 1];
    n64psp_mesh_command changed[5];
    unsigned i;
    vertices[0].position[0] = 123;
    assert(build(words, 5) && mesh.valid);
    assert(mesh.vertex_count == 6 && mesh.index_count == 6 && mesh.span_count == 2);
    assert(mesh.indices[0] == 0 && mesh.indices[3] == 3 && mesh.final_slots[0] == 3);
    assert(n64psp_mesh_packet_bytes(&mesh) == 128);
    assert(n64psp_mesh_packet_pack(&packet, packed, sizeof(packed), &mesh));
    assert(packet.valid && packet.span_count == 1 && packet.action_count == 1 && packet.stream_count == 6);
    assert(packet.indices[0] == 0 && packet.indices[3] == 3 && packet.final_slots[0] == 3);
    assert(packet.actions[0].count == 6 && packet.actions[0].w0 == 0 && packet.actions[0].w1 == 6);
    assert(!n64psp_mesh_packet_pack(&packet, packed + 1, sizeof(packed) - 1, &mesh) && !packet.valid);
    assert(!n64psp_mesh_packet_pack(&packet, packed, 127, &mesh));
    assert(!n64psp_mesh_packet_pack(NULL, packed, sizeof(packed), &mesh));
    assert(!n64psp_mesh_packet_bytes(NULL));
    {
        n64psp_mesh_packet_plan plan;
        assert(n64psp_mesh_packet_plan_make(&plan, &mesh) && plan.bytes == 128 && plan.vertices == 6 && plan.actions == 1);
        assert(n64psp_mesh_packet_pack_planned(&packet, packed, 128, &mesh, &plan) && packet.stream_count == 6);
        assert(!n64psp_mesh_packet_pack_planned(&packet, packed, 127, &mesh, &plan) && !packet.valid);
        assert(!n64psp_mesh_packet_plan_make(&plan, NULL) && !plan.bytes);
        assert(!n64psp_mesh_packet_pack_planned(&packet, packed, 128, &mesh, &plan));
    }
    {
        // a vertex used again after a material gets a fresh copy
        n64psp_mesh_command again[] = {
            { 0x04001000, 1 }, { 0xbf000000, 0x00000204 }, { 0xfd100000, 2 },
            { 0xbf000000, 0x00000206 }, { 0xb8000000, 0 }
        };
        assert(build(again, 5));
        assert(n64psp_mesh_packet_pack(&packet, packed, sizeof(packed), &mesh));
        assert(packet.stream_count == 6 && packet.vertex_count == 6 && packet.indices[5] == 2);
        assert(packet.final_slots[0] == 3 && packet.final_slots[2] == 2 && packet.final_slots[3] == 5);
        assert(build(words, 5));
    }
    {
        n64psp_mesh_command sparse[] = {
            { 0x04000c00, 1 }, { 0xbf000000, 0x00000204 },
            { 0x04000c00, 1 }, { 0x04000c00, 1 },
            { 0xbf000000, 0x00000204 }, { 0xb8000000, 0 }
        };
        assert(build(sparse, 6));
        assert(n64psp_mesh_packet_pack(&packet, packed, sizeof(packed), &mesh));
        assert(packet.loaded_count == 9 && packet.stream_count == 6 && packet.vertex_count == 6);
        assert(packet.indices[3] == 3 && packet.final_slots[0] == 3);
        sparse[0].w0 = 0x04001000;
        sparse[2].w0 = 0xb8000000; sparse[2].w1 = 0;
        assert(build(sparse, 3));
        assert(n64psp_mesh_packet_pack(&packet, packed, sizeof(packed), &mesh));
        assert(packet.stream_count == 3 && packet.vertex_count == 4 && packet.final_slots[3] == 3);
    }
    {
        n64psp_mesh_command material[] = {
            { 0x04000c00, 1 }, { 0xbf000000, 0x00000204 },
            { 0xfd100000, 2 }, { 0x04000c00, 1 }, { 0xbf000000, 0x00000204 }, { 0xb8000000, 0 }
        };
        assert(build(material, 6));
        assert(n64psp_mesh_packet_pack(&packet, packed, sizeof(packed), &mesh));
        assert(packet.span_count == 2 && packet.action_count == 3);
        assert(packet.actions[1].kind == N64PSP_MESH_MATERIAL && packet.actions[1].w1 == 2);
        assert(packet.actions[2].w0 == 3 && packet.actions[2].reserved == 3 && packet.indices[3] == 0);
    }
    {
        n64psp_mesh_command shiny[] = {
            { 0xbb000001, 0x27102710 }, { 0xb7000000, 0x000c0000 }, { 0x04000c00, 1 }, { 0xbf000000, 0x00000204 },
            { 0xbb000001, 0xffffffff }, { 0xb6000000, 0x000c0000 }, { 0xbf000000, 0x00000204 }, { 0xb8000000, 0 }
        };
        n64psp_mesh_span spans[3];
        assert(build(shiny, 8));
        assert(n64psp_mesh_packet_pack(&packet, packed, sizeof(packed), &mesh));
        assert(n64psp_mesh_compile_spans(&packet, spans, 3) == 3);
        assert(spans[0].material.flags == (N64PSP_MESH_TEXTURE_SCALE | N64PSP_MESH_TEXGEN));
        assert(spans[0].material.scale_s == 0x2710 && spans[0].material.scale_t == 0x2710);
        assert(spans[0].material.texgen == (N64PSP_MESH_TEXGEN_ON | N64PSP_MESH_TEXGEN_LINEAR));
        assert(spans[1].material.scale_s == 0xffff && !spans[1].material.texgen);
        assert(spans[1].material.flags == (N64PSP_MESH_TEXTURE_SCALE | N64PSP_MESH_TEXGEN));
        shiny[1].w1 = 0x00020000;
        assert(!build(shiny, 8));
        shiny[1].w1 = 0x00040000;
        shiny[0].w0 = 0xbb000000;
        assert(!build(shiny, 8));
    }
    for (i = 0; i < 22; i++) {
        oversized[2*i] = words[0];
        oversized[2*i+1] = words[1];
    }
    oversized[44] = words[4];
    assert(build(oversized, 45));
    assert(n64psp_mesh_packet_pack(&packet, packed, sizeof(packed), &mesh));
    assert(packet.span_count == 1 && packet.stream_count == 66 && packet.actions[0].w1 == 66);
    assert(packet.indices[65] == 65 && packet.final_slots[2] == 65);
    mesh.indices[0] = UINT16_MAX;
    assert(!n64psp_mesh_packet_pack(&packet, packed, sizeof(packed), &mesh) && !packet.valid);
    assert(build(words, 5));
    vertices[0].position[0] = 456;
    assert(mesh.vertices[0].position[0] == 123 && mesh.vertices[3].position[0] == 123);
    payload_immutable = 0;
    assert(!build(words, 5) && !mesh.valid);
    payload_immutable = 1;
    assert(!n64psp_mesh_build(&mesh, words, 5, 0, resolve, NULL) && !mesh.valid);
    assert(!n64psp_mesh_build(&mesh, words, 5, 1, NULL, NULL));
    assert(!n64psp_mesh_build(&mesh, NULL, 5, 1, resolve, NULL));
    assert(!n64psp_mesh_build(NULL, words, 5, 1, resolve, NULL));
    assert(!build(words, 0) && !build(words, 4));
    assert(!build(words, 1) && !build(words + 1, 4));
    for (i = 0; i < 7; i++) {
        memcpy(changed, words, sizeof(words));
        switch (i) {
            case 0: changed[0].w0 = 0x04000000; break;
            case 1: changed[0].w0 |= 63 << 17; break;
            case 2: changed[0].w1 = 2; break;
            case 3: changed[1].w1 = 0x00010204; break;
            case 4: changed[1].w1 = 0x007e0204; break;
            case 5: changed[4].w1 = 1; break;
            case 6: changed[1].w0 = 0x06000000; break;
        }
        assert(!build(changed, 5) && !mesh.valid && !n64psp_mesh_used_bytes(&mesh));
    }
    memset(oversized, 0, sizeof(oversized));
    assert(!build(oversized, N64PSP_MESH_COMMAND_LIMIT + 1));
    for (i = 0; i < 17; i++) {
        oversized[i].w0 = 0x04000000 | (63 << 10);
        oversized[i].w1 = 1;
    }
    oversized[17].w0 = 0xb8000000;
    assert(!build(oversized, 18) && !mesh.valid);
    printf("retained mesh bounds, immutability, copied payload and slot-version checks passed\n");
    return 0;
}
