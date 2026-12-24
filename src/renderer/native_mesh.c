#include <n64psp/native_mesh.h>
#include <string.h>

#define F3D_SET_TEXTURE_LUT 0xba000e02U
#define F3D_LOAD_TLUT 0xf0000000U
#define F3D_TEXTURE_ON 0xbb000001U
#define F3D_CLEAR_GEOMETRY 0xb6000000U
#define F3D_SET_GEOMETRY 0xb7000000U
#define F3D_TEXGEN_SHIFT 18

static int mesh_texgen(uint32_t w0, uint32_t w1) {
    return (w0 == F3D_SET_GEOMETRY || w0 == F3D_CLEAR_GEOMETRY) && w1 && !(w1 & ~(3U << F3D_TEXGEN_SHIFT));
}

static n64psp_mesh_action* mesh_action(n64psp_mesh* mesh, unsigned kind) {
    n64psp_mesh_action* action;
    if (mesh->action_count == N64PSP_MESH_ACTION_LIMIT) return NULL;
    action = &mesh->actions[mesh->action_count++];
    memset(action, 0, sizeof(*action));
    action->kind = (uint8_t) kind;
    return action;
}

static int mesh_triangle(n64psp_mesh* mesh, uint32_t word) {
    n64psp_mesh_action* action;
    unsigned i;
    uint16_t indices[3];
    for (i = 0; i < 3; i++) {
        unsigned raw = (word >> (16 - 8 * i)) & 255;
        unsigned slot = raw / 2;
        if ((raw & 1) || slot >= N64PSP_MESH_SLOT_LIMIT || mesh->final_slots[slot] == N64PSP_MESH_EMPTY) return 0;
        indices[i] = mesh->final_slots[slot];
    }
    if (mesh->index_count > N64PSP_MESH_INDEX_LIMIT - 3) return 0;
    if (mesh->action_count && mesh->actions[mesh->action_count - 1].kind == N64PSP_MESH_SPAN) {
        action = &mesh->actions[mesh->action_count - 1];
    } else {
        action = mesh_action(mesh, N64PSP_MESH_SPAN);
        if (!action) return 0;
        action->first = mesh->index_count;
        mesh->span_count++;
    }
    memcpy(&mesh->indices[mesh->index_count], indices, sizeof(indices));
    mesh->index_count = (uint16_t) (mesh->index_count + 3);
    action->count = (uint16_t) (action->count + 3);
    return 1;
}

int n64psp_mesh_build(n64psp_mesh* mesh, const n64psp_mesh_command* commands, size_t count,
                     int commands_immutable, n64psp_mesh_resolve resolve, void* user) {
    size_t i;
    if (!mesh) return 0;
    mesh->valid = 0;
    mesh->vertex_count = mesh->index_count = mesh->action_count = mesh->span_count = 0;
    mesh->command_count = 0;
    memset(mesh->final_slots, 255, sizeof(mesh->final_slots));
    if (!commands || !resolve || !commands_immutable || !count || count > N64PSP_MESH_COMMAND_LIMIT) return 0;
    for (i = 0; i < count; i++) {
        uint32_t w0 = commands[i].w0, w1 = commands[i].w1;
        unsigned op = w0 >> 24;
        n64psp_mesh_action* action;
        if (op == 4) {
            unsigned n = (w0 >> 10) & 63, slot = (w0 >> 17) & 127, j;
            int immutable = 0;
            const void* source;
            if (!n || slot + n > N64PSP_MESH_SLOT_LIMIT || n > (unsigned) N64PSP_MESH_VERTEX_LIMIT - mesh->vertex_count) return 0;
            source = resolve(user, w1, n * sizeof(n64psp_mesh_vertex), &immutable);
            if (!source || !immutable) return 0;
            action = mesh_action(mesh, N64PSP_MESH_LOAD);
            if (!action) return 0;
            action->first = mesh->vertex_count;
            action->count = (uint16_t) n;
            action->slot = (uint8_t) slot;
            memcpy(&mesh->vertices[mesh->vertex_count], source, n * sizeof(n64psp_mesh_vertex));
            for (j = 0; j < n; j++) {
                unsigned version = mesh->vertex_count + j;
                mesh->vertex_slots[version] = (uint8_t) (slot + j);
                mesh->final_slots[slot + j] = (uint16_t) version;
            }
            mesh->vertex_count = (uint16_t) (mesh->vertex_count + n);
        } else if (op == 0xbf) {
            if (!mesh_triangle(mesh, w1)) return 0;
        } else if (op == 0xb1) {
            if (!mesh_triangle(mesh, w0) || !mesh_triangle(mesh, w1)) return 0;
        } else if (op == 0xfd || op == 0xf5 || op == 0xf2 || w0 == F3D_TEXTURE_ON || mesh_texgen(w0, w1) ||
                   (w0 == F3D_SET_TEXTURE_LUT && (w1 == 0 || w1 == 0x8000)) ||
                   (w0 == F3D_LOAD_TLUT && (w1 & ~0x073fc000U) == 0)) {
            if ((op == 0xf5 || op == 0xf2) && ((w1 >> 24) & 7)) continue;
            action = mesh_action(mesh, N64PSP_MESH_MATERIAL);
            if (!action) return 0;
            action->w0 = w0;
            action->w1 = w1;
        } else if (op == 0xb8) {
            if (i + 1 != count || w0 != 0xb8000000 || w1) return 0;
            mesh->command_count = (uint16_t) count;
            mesh->valid = 1;
            return 1;
        } else if (op != 0xe6 && op != 0xe7 && op != 0xe8 && op != 0xf3) {
            return 0;
        }
    }
    return 0;
}

size_t n64psp_mesh_used_bytes(const n64psp_mesh* mesh) {
    if (!mesh || !mesh->valid) return 0;
    return mesh->vertex_count * (sizeof(n64psp_mesh_vertex) + sizeof(uint8_t)) +
           mesh->index_count * sizeof(uint16_t) + mesh->action_count * sizeof(n64psp_mesh_action) +
           sizeof(mesh->final_slots) + 11;
}

static size_t mesh_align(size_t bytes) {
    return (bytes + 15) & ~(size_t) 15;
}

static int mesh_packet_layout(const n64psp_mesh* mesh, unsigned* vertices, unsigned* actions) {
    // the last span that used each vertex
    uint16_t seen[N64PSP_MESH_VERTEX_LIMIT];
    unsigned i, indices = 0, span = 0, spans = 0;
    *vertices = *actions = 0;
    if (!mesh || !mesh->valid || !mesh->index_count || mesh->vertex_count > N64PSP_MESH_VERTEX_LIMIT ||
        mesh->index_count > N64PSP_MESH_INDEX_LIMIT || mesh->action_count > N64PSP_MESH_ACTION_LIMIT) return 0;
    memset(seen, 0, mesh->vertex_count * sizeof(seen[0]));
    for (i = 0; i < mesh->action_count; i++) {
        const n64psp_mesh_action* action = &mesh->actions[i];
        if (action->kind == N64PSP_MESH_MATERIAL) {
            (*actions)++;
            span = 0;
        } else if (action->kind == N64PSP_MESH_SPAN) {
            unsigned j;
            if (!action->count || action->count % 3 || action->first != indices ||
                action->first + action->count > mesh->index_count) return 0;
            if (!span) {
                (*actions)++;
                span = ++spans;
            }
            for (j = 0; j < action->count; j++) {
                unsigned version = mesh->indices[action->first + j];
                if (version >= mesh->vertex_count) return 0;
                if (seen[version] != span) { (*vertices)++; seen[version] = (uint16_t) span; }
            }
            indices += action->count;
        } else if (action->kind != N64PSP_MESH_LOAD) return 0;
    }
    if (indices != mesh->index_count) return 0;
    for (i = 0; i < N64PSP_MESH_SLOT_LIMIT; i++) {
        unsigned version = mesh->final_slots[i];
        if (version == N64PSP_MESH_EMPTY) continue;
        if (version >= mesh->vertex_count) return 0;
        if (!seen[version]) { (*vertices)++; seen[version] = 1; }
    }
    return 1;
}

int n64psp_mesh_packet_plan_make(n64psp_mesh_packet_plan* plan, const n64psp_mesh* mesh) {
    if (!plan) return 0;
    plan->bytes = 0;
    if (!mesh_packet_layout(mesh, &plan->vertices, &plan->actions)) return 0;
    plan->bytes = mesh_align(plan->vertices * sizeof(n64psp_mesh_vertex)) +
                  mesh_align(mesh->index_count * sizeof(uint16_t)) + plan->actions * sizeof(n64psp_mesh_action);
    return 1;
}

size_t n64psp_mesh_packet_bytes(const n64psp_mesh* mesh) {
    n64psp_mesh_packet_plan plan;
    return n64psp_mesh_packet_plan_make(&plan, mesh) ? plan.bytes : 0;
}

int n64psp_mesh_packet_pack(n64psp_mesh_packet* packet, void* storage, size_t bytes, const n64psp_mesh* mesh) {
    n64psp_mesh_packet_plan plan;
    if (!packet) return 0;
    packet->valid = 0;
    return n64psp_mesh_packet_plan_make(&plan, mesh) &&
           n64psp_mesh_packet_pack_planned(packet, storage, bytes, mesh, &plan);
}

int n64psp_mesh_packet_pack_planned(n64psp_mesh_packet* packet, void* storage, size_t bytes,
                                    const n64psp_mesh* mesh, const n64psp_mesh_packet_plan* plan) {
    // the newest packed copy of each vertex
    uint16_t copies[N64PSP_MESH_VERTEX_LIMIT];
    unsigned i;
    uint8_t* cursor = storage;
    if (!packet) return 0;
    packet->valid = 0;
    if (!mesh || !plan || !plan->bytes || !storage || ((uintptr_t) storage & 15) || bytes < plan->bytes) return 0;
    memset(copies, 255, mesh->vertex_count * sizeof(copies[0]));
    packet->vertex_count = packet->stream_count = packet->action_count = packet->span_count = 0;
    packet->loaded_count = mesh->vertex_count;
    packet->index_count = mesh->index_count;
    packet->command_count = mesh->command_count;
    packet->vertices = (n64psp_mesh_vertex*) cursor;
    cursor += mesh_align(plan->vertices * sizeof(n64psp_mesh_vertex));
    packet->indices = (uint16_t*) cursor;
    cursor += mesh_align(mesh->index_count * sizeof(uint16_t));
    packet->actions = (n64psp_mesh_action*) cursor;
    for (i = 0; i < mesh->action_count; i++) {
        const n64psp_mesh_action* input = &mesh->actions[i];
        n64psp_mesh_action* action;
        unsigned j;
        if (input->kind == N64PSP_MESH_LOAD) continue;
        if (input->kind == N64PSP_MESH_MATERIAL) {
            packet->actions[packet->action_count++] = *input;
            continue;
        }
        if (packet->action_count && packet->actions[packet->action_count - 1].kind == N64PSP_MESH_SPAN) {
            action = &packet->actions[packet->action_count - 1];
        } else {
            action = &packet->actions[packet->action_count++];
            *action = *input;
            action->count = 0;
            action->w0 = packet->stream_count;
            action->w1 = 0;
            action->reserved = packet->stream_count;
            packet->span_count++;
        }
        for (j = 0; j < input->count; j++) {
            unsigned version = mesh->indices[input->first + j];
            // copies made before this span started belong to another one
            if (copies[version] == N64PSP_MESH_EMPTY || copies[version] < action->w0) {
                action->w1++;
                copies[version] = packet->vertex_count;
                packet->vertices[packet->vertex_count++] = mesh->vertices[version];
                packet->stream_count++;
            }
            packet->indices[input->first + j] = (uint16_t) (copies[version] - action->w0);
        }
        action->count = (uint16_t) (action->count + input->count);
    }
    for (i = 0; i < N64PSP_MESH_SLOT_LIMIT; i++) {
        unsigned version = mesh->final_slots[i];
        packet->final_slots[i] = N64PSP_MESH_EMPTY;
        if (version == N64PSP_MESH_EMPTY) continue;
        if (copies[version] == N64PSP_MESH_EMPTY) {
            copies[version] = packet->vertex_count;
            packet->vertices[packet->vertex_count++] = mesh->vertices[version];
        }
        packet->final_slots[i] = copies[version];
    }
    if (packet->vertex_count != plan->vertices || packet->action_count != plan->actions) return 0;
    packet->valid = 1;
    return 1;
}

size_t n64psp_mesh_compile_spans(const n64psp_mesh_packet* packet,
                               n64psp_mesh_span* spans, size_t capacity) {
    size_t i, count = 0;
    n64psp_mesh_material material = {0};
    unsigned texgen = 0;
    if (!packet || !packet->valid || !spans || capacity < (size_t) packet->span_count + 1) return 0;
    for (i = 0; i < packet->action_count; i++) {
        const n64psp_mesh_action* action = &packet->actions[i];
        uint32_t w0 = action->w0, w1 = action->w1;
        if (action->kind == N64PSP_MESH_SPAN) {
            if (count >= packet->span_count) return 0;
            spans[count++] = (n64psp_mesh_span) { material, action->first, action->count,
                                                (uint16_t) action->w0, (uint16_t) action->w1 };
            memset(&material, 0, sizeof(material));
        } else if (action->kind == N64PSP_MESH_MATERIAL) {
            unsigned op = w0 >> 24;
            if (op == 0xfd) {
                material.image = w1;
                material.flags |= N64PSP_MESH_IMAGE;
            } else if (op == 0xf5) {
                unsigned cms = (w1 >> 8) & 3, cmt = (w1 >> 18) & 3;
                unsigned mask_s = (w1 >> 4) & 15, mask_t = (w1 >> 14) & 15;
                if ((material.flags & N64PSP_MESH_TILE) &&
                    ((((material.cms & 1) && material.mask_s) != ((cms & 1) && mask_s)) ||
                     (((material.cmt & 1) && material.mask_t) != ((cmt & 1) && mask_t)))) {
                    material.flags |= N64PSP_MESH_MIRROR_CHANGED;
                }
                material.cms = (uint8_t) cms;
                material.cmt = (uint8_t) cmt;
                material.mask_s = (uint8_t) mask_s;
                material.mask_t = (uint8_t) mask_t;
                material.palette = (w1 >> 20) & 15;
                material.shift_s = w1 & 15;
                material.shift_t = (w1 >> 10) & 15;
                material.flags |= N64PSP_MESH_TILE;
            } else if (op == 0xf2) {
                material.width = (uint16_t) (((w1 >> 12) & 4095) / 4 + 1);
                material.height = (uint16_t) ((w1 & 4095) / 4 + 1);
                material.uls = (w0 >> 12) & 4095;
                material.ult = w0 & 4095;
                material.flags |= N64PSP_MESH_SIZE;
            } else if (w0 == F3D_SET_TEXTURE_LUT && (w1 == 0 || w1 == 0x8000)) {
                material.texture_lut = (uint8_t)(w1 >> 14);
                material.flags |= N64PSP_MESH_TEXTURE_LUT;
            } else if (w0 == F3D_LOAD_TLUT && (w1 & ~0x073fc000U) == 0) {
                if (!(material.flags & N64PSP_MESH_IMAGE) || material.format != 0 || material.size != 2) return 0;
                material.palette_image = material.image;
                material.flags |= N64PSP_MESH_LOAD_PALETTE;
            } else if (w0 == F3D_TEXTURE_ON) {
                material.scale_s = (uint16_t) (w1 >> 16);
                material.scale_t = (uint16_t) w1;
                material.flags |= N64PSP_MESH_TEXTURE_SCALE;
            } else if (mesh_texgen(w0, w1)) {
                unsigned bits = w1 >> F3D_TEXGEN_SHIFT;
                texgen = w0 == F3D_SET_GEOMETRY ? texgen | bits : texgen & ~bits;
                material.texgen = (uint8_t) texgen;
                material.flags |= N64PSP_MESH_TEXGEN;
            } else return 0;
            if (op == 0xfd || op == 0xf5) {
                material.format = (w0 >> 21) & 7;
                material.size = (w0 >> 19) & 3;
            }
        } else return 0;
    }
    if (count != packet->span_count) return 0;
    spans[count++] = (n64psp_mesh_span) { material, 0, 0, 0, 0 };
    return count;
}

static int mesh_triangle_reads(uint32_t word, uint32_t slots[2]) {
    unsigned shift;
    for (shift = 0; shift < 24; shift += 8) {
        unsigned raw = (word >> shift) & 255, slot = raw / 2;
        if ((raw & 1) || slot >= 64) return 0;
        slots[slot / 32] |= 1u << (slot % 32);
    }
    return 1;
}

int n64psp_mesh_command_effect(const n64psp_mesh_command* command, n64psp_mesh_vertex_effect* effect) {
    unsigned op;
    if (!command || !effect) return 0;
    op = command->w0 >> 24;
    memset(effect, 0, sizeof(*effect));
    if (op == 4) {
        unsigned count = (command->w0 >> 10) & 63, slot = (command->w0 >> 17) & 127, i;
        if (!count || slot + count > 64) return 0;
        for (i = slot; i < slot + count; i++) effect->writes[i / 32] |= 1u << (i % 32);
        return 1;
    }
    if (op == 0xbf) return mesh_triangle_reads(command->w1, effect->reads);
    if (op == 0xb1) return mesh_triangle_reads(command->w0, effect->reads) && mesh_triangle_reads(command->w1, effect->reads);
    if (op == 0xbc && ((command->w0 >> 16) & 255) == 0x0c) return 0;
    return op == 0 || op == 1 || op == 3 || op == 0xb3 || op == 0xb4 ||
           (op >= 0xb6 && op <= 0xbd && op != 0xb8) || op == 0xe4 || op == 0xe5 ||
           (op >= 0xe6 && op != 0xf1);
}

int n64psp_mesh_outputs_dead(const n64psp_mesh_command* const* continuations, unsigned depth,
    const uint32_t slots[2], unsigned budget, unsigned max_depth, unsigned probe_limit,
    n64psp_mesh_effect_resolve resolve, void* user) {
    uint32_t remaining[2];
    const n64psp_mesh_command* cursor;
    unsigned probes = 0;
    if (!slots) return 0;
    remaining[0] = slots[0]; remaining[1] = slots[1];
    if (!remaining[0] && !remaining[1]) return 1;
    if (!continuations || !resolve || depth >= max_depth) return 0;
    cursor = continuations[depth];
    for (;;) {
        n64psp_mesh_vertex_effect effect;
        unsigned op;
        if (!cursor) {
            if (!depth) return 1;
            cursor = continuations[--depth];
            continue;
        }
        if (!budget || probes++ >= probe_limit) return 0;
        budget--;
        op = cursor->w0 >> 24;
        if (op == 0xb8) {
            cursor = NULL;
            continue;
        }
        if (op == 6 && depth + 1 >= max_depth) return 0;
        if (!resolve(user, cursor, &effect) || effect.commands > budget) return 0;
        budget -= effect.commands;
        if ((remaining[0] & effect.reads[0]) || (remaining[1] & effect.reads[1])) return 0;
        remaining[0] &= ~effect.writes[0];
        remaining[1] &= ~effect.writes[1];
        if (!remaining[0] && !remaining[1]) return 1;
        if (op == 6 && ((cursor->w0 >> 16) & 255) == 1) cursor = NULL;
        else cursor++;
    }
}
