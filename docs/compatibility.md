# Compatibility

`n64psp/clip.h` provides scalar homogeneous triangle clipping against all six
planes of `-W <= X,Y,Z <= W`. `n64psp_clip_triangle` writes a convex polygon in
the input winding order, with at most `N64PSP_CLIP_MAX_VERTICES` vertices.
Each result carries weights for interpolating original positions and attributes
before perspective division. Input and output may overlap because clipping uses
local storage. Null pointers, nonfinite inputs or clipping arithmetic, and fully clipped
triangles return zero. Plane boundaries are inclusive; callers must handle any
degenerate zero-W results before division. The routine allocates no heap storage.
Host tests cover all planes, camera crossings, a viewport-enclosing triangle,
attribute reconstruction and bounded output. PSP smoke coverage is compiled;
no PSP execution or timing result is claimed.

`n64psp_aabb_inside_clip` proves all eight inflated box corners inside one clip
volume with an affine modelview. It uses separate modelview/projection transforms
in the existing scalar arithmetic order, requires finite W greater than
`minimum_w`, and applies `relative_margin * W` to all six clip planes. Pass
valid bounds/matrices, nonnegative inflation, positive minimum W and a relative
margin in [0, 1). Non-affine matrices and failed containment return zero. It
does not cache state or perform allocation. The caller establishes whether one
projection is sufficient for its rendering semantics.

`n64psp_aabb_inside_clip_affine` is an experimental equivalent for finite
inflated points. It specializes the accepted affine modelview and the known
view-space point `w = 1`, while retaining the complete projection W calculation
and the same containment comparisons. It conservatively rejects nonfinite
inflated coordinates. It is not promoted until same-binary PSP timing confirms
a gain.

`n64psp_mesh_compile_spans` folds a qualified packet into ordered geometry spans
and decoded material deltas with a final zero-count exit record. Allocate
`span_count + 1` records. Image, tile and size flags identify written fields;
format and size follow the last image or tile writer. A mirror-change flag
preserves invalidation when intermediate tile changes return to the initial
mirror state. Fast3D RGBA16 LUT enable and disable produce a LUT delta.
A TLUT load takes its palette address from a local RGBA16 image in the same
material run, independently of the final image for the draw. The exit record
can restore LUT mode while retaining the palette address. The caller owns
palette extent and texel index validation, live texture resolution, backend qualification,
state invalidation and output-slot contracts. Geometry storage is unchanged.

`n64psp/display.h` provides backend-neutral framebuffer, viewport, display-aspect, pixel-aspect and logical-canvas policy. It describes 320x240, near-4:3 362x272 and full 480x272 PSP LCD modes plus 720x480 4:3 and anamorphic 16:9 TV layouts. TV scanout is not implemented.

The display API also provides semantic left, right and centered UI placement, logical-to-framebuffer mapping and explicit nearest or outward edge snapping.

## Runtime APIs

| API | Status | Notes |
| --- | ------ | ----- |
| Runtime registration/init/shutdown | Implemented | Host tested and PSP cross-compiled. Shutdown returns `N64PSP_ERROR_BUSY` without tearing down the runtime if queue users or waiters remain active. |
| `osCreateMesgQueue` | Implemented | Caller storage, libultra/SF64-compatible public field names, side metadata, host tests, PSP smoke coverage. Reinitialisation requires a quiescent queue. |
| `osSendMesg` | Implemented | Blocking and nonblocking tested on host and in PSP smoke. Preserves libultra-visible `0`/`-1` returns. |
| `osJamMesg` | Implemented | Host tested, including front insertion after wraparound. Preserves libultra-visible `0`/`-1` returns. |
| `osRecvMesg` | Implemented | Blocking and nonblocking tested on host and in PSP smoke. Preserves libultra-visible `0`/`-1` returns. |
| Time conversion | Implemented | Host tested; PSP smoke prints monotonic/tick sanity. |
| `n64psp_memcpy` | Implemented | Scalar host fallback and PSP VFPU path with a 128-byte threshold; host tested and PSP smoke covered. PSP callers require a VFPU-enabled thread. |

## Bridge APIs

| API | Status | Notes |
| --- | ------ | ----- |
| RDRAM registration/translation | Implemented | Bounds checked; host tested; PSP smoke compiled/exercised. |
| Big-endian loads/stores | Implemented | 16/32/64-bit helpers. |
| Bounded ROM reads | Implemented | Explicit `n64psp_rom` helper with bounds checks. |
| PI read callback | Partially implemented | Callback plumbing exists; callers must provide a bounded backend. |

## Platform Services

Host backend is implemented with pthread-private internals. PSP backend is implemented with PSPSDK semaphores, threads, RTC ticks, and debug/stdout logging.

The queue subsystem has also completed initial integration validation in
`TheMrIron2/sf64-psp` on real PSP hardware through startup and title-screen
operation. Blocking queue wake-ups worked across SF64's PSP worker threads and
performance was comparable to SF64's previous polling queue implementation.
This is not a complete playthrough or exhaustive edge-case validation.

Additional physical PSP diagnostics showed the standalone optimized queue hot
path around 1.2-1.4 million uncontended operations per second and the
capacity-one two-thread blocking ping-pong around 115,000 queue operations per
second. SF64 title-screen aggregate counters showed matched block/wake/retry
traffic, no spurious wake-ups, and no evidence of stale notification tokens.
PPSSPP currently shows a much larger slowdown with the same queue counters, so
that remains an emulator-specific scheduling/timing discrepancy pending more
evidence.

The PSP memcpy path was tuned on SF64 hardware using title, menu, and map
workloads. Relative to the scalar implementation it held the warm title around
17.3-17.5 ms while improving the menu from 3.2-3.3 ms to 2.9-3.0 ms and the map
from 9.4-10.0 ms to 8.8-9.6 ms. This is targeted validation rather than an
exhaustive workload survey.

Applications must stop and join all queue-using threads before final runtime
shutdown. High-rate event coalescing is an application/platform-adapter policy,
not part of the generic message queue implementation.

## Renderer/Task Services

Trace backend is implemented. It records submitted task metadata and returns `N64PSP_ERROR_UNSUPPORTED`.

## Transform and Lighting

| API | Status | Notes |
| --- | ------ | ----- |
| Packed vertex transform | Experimental | Scalar tested and PSP hardware validated in SF64 with a dependent modelview-projection chain |
| Packed vertex transform with lighting | Experimental | PSP hardware validated in SF64 without position or normal staging |
| Strided packed vertex finalization | Experimental | Scalar tested with PSP VFPU smoke coverage; writes view, clip, projected coordinates, clip code and validity directly |
| Normal-based texture coordinate generation | Experimental | Scalar tested for spherical and linear N64 mappings |

## Retained geometry experiment

`n64psp/native_mesh.h` provides a F3DEX leaf builder. Command and referenced vertex immutability
must be qualified separately by the caller.
The supported subset follows SF64 leaf semantics, so sync/load-block and
non-render tile commands are ignored.
`n64psp_mesh_packet_pack` copies a built leaf into caller-owned aligned storage,
merges spans across vertex loads and preserves material order and final slots.
Packet indices address contiguous span-local vertices; unused loads are omitted.
Final-only vertices are stored separately from the draw stream. `loaded_count`
records original loads, while `vertex_count` counts stored vertex copies.
The packet and its storage must remain live until all consumers finish.
`n64psp_mesh_outputs_dead` checks bounded caller continuations using qualified
command effects. Unknown effects, reads before overwrite and exhausted limits
retain the outputs. The caller must validate referenced data and child contracts.
The portable `scripts/link_layout.py` tool generates reserved PSP text slots
from an application-owned JSON plan and checks linked function addresses and
sizes with `psp-nm`. Slot overflow or changed pinned functions fail the build.
Application profiling and placement policy remain outside n64psp.

`n64psp_aabb_inside_clip_affine_sides` accepts an explicit horizontal and
vertical extent factor while preserving positive W and the near and far planes.
`n64psp_mat4f_lerp` blends the sixteen column-major floats in subtract,
multiply, add order. It permits aliasing either whole input. Aligned PSP
matrices use VFPU on a VFPU-enabled thread, and other matrices use scalar
arithmetic.
