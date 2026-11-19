/*
 * This file is part of chiaki-ng.
 *
 * chiaki-ng is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#include "c2_interpolator.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

inline double clampDouble(double v, double lo, double hi)
{
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

// Convert RGBA16F perceptual RGB frame into 1/4 resolution pyramid base:
// R = perceptual luma Y, G = dY/dx, B = dY/dy, A = local range
static const char kPyrL0Header[] = R"glsl(
float c2_luma(vec3 c) {
    return dot(clamp(c, vec3(0.0), vec3(4.0)), vec3(0.2627, 0.6780, 0.0593));
}
)glsl";

static const char kPyrL0Body[] = R"glsl(
ivec2 p = ivec2(gl_GlobalInvocationID.xy);
if (p.x >= u_out_size.x || p.y >= u_out_size.y)
    return;
vec2 inv_in = 1.0 / vec2(u_in_size);
vec2 base = vec2(p) * 4.0;
float y00 = c2_luma(texture(u_src, (base + vec2(1.0, 1.0)) * inv_in).rgb);
float y10 = c2_luma(texture(u_src, (base + vec2(3.0, 1.0)) * inv_in).rgb);
float y01 = c2_luma(texture(u_src, (base + vec2(1.0, 3.0)) * inv_in).rgb);
float y11 = c2_luma(texture(u_src, (base + vec2(3.0, 3.0)) * inv_in).rgb);
float Y = 0.25 * (y00 + y10 + y01 + y11);
float dx = 0.5 * ((y10 + y11) - (y00 + y01));
float dy = 0.5 * ((y01 + y11) - (y00 + y10));
float hi = max(max(y00, y10), max(y01, y11));
float lo = min(min(y00, y10), min(y01, y11));
imageStore(u_dst, p, vec4(Y, dx, dy, hi - lo));
)glsl";

static const char kPyrDownBody[] = R"glsl(
ivec2 p = ivec2(gl_GlobalInvocationID.xy);
if (p.x >= u_out_size.x || p.y >= u_out_size.y)
    return;
ivec2 max_in = u_in_size - ivec2(1);
ivec2 b = p * 2;
vec4 t00 = texelFetch(u_src, clamp(b + ivec2(0, 0), ivec2(0), max_in), 0);
vec4 t10 = texelFetch(u_src, clamp(b + ivec2(1, 0), ivec2(0), max_in), 0);
vec4 t01 = texelFetch(u_src, clamp(b + ivec2(0, 1), ivec2(0), max_in), 0);
vec4 t11 = texelFetch(u_src, clamp(b + ivec2(1, 1), ivec2(0), max_in), 0);
float Y = 0.25 * (t00.r + t10.r + t01.r + t11.r);
float dx = 0.5 * ((t10.r + t11.r) - (t00.r + t01.r)) + 0.15 * (t00.g + t10.g + t01.g + t11.g);
float dy = 0.5 * ((t01.r + t11.r) - (t00.r + t10.r)) + 0.15 * (t00.b + t10.b + t01.b + t11.b);
float spread = max(max(t00.a, t10.a), max(t01.a, t11.a));
imageStore(u_dst, p, vec4(Y, dx, dy, spread));
)glsl";

// Single-workgroup (16x16 = 256 tiles) SAD, max-block-SAD, and global mean-luma delta detector
// for PS5 30fps duplicate deduplication and pan-safe scene-cut gating.
static const char kSadHeader[] = R"glsl(
shared float s_mean[256];
shared float s_blk[256];
shared float s_luma_diff[256];
shared float s_changed[256];
)glsl";

static const char kSadBody[] = R"glsl(
uint tid = gl_LocalInvocationIndex;
int tx = int(tid % 16u);
int ty = int(tid / 16u);
int x0 = (tx * u_size.x) / 16;
int x1 = max(x0 + 1, ((tx + 1) * u_size.x) / 16);
int y0 = (ty * u_size.y) / 16;
int y1 = max(y0 + 1, ((ty + 1) * u_size.y) / 16);
x1 = min(x1, u_size.x);
y1 = min(y1, u_size.y);

float sum_diff = 0.0;
float sum_signed = 0.0;
float count = 0.0;
for (int y = y0; y < y1; ++y) {
    for (int x = x0; x < x1; ++x) {
        float ya = texelFetch(u_stage, ivec2(x, y), 0).r;
        float yb = texelFetch(u_curr, ivec2(x, y), 0).r;
        float d = ya - yb;
        sum_diff += abs(d);
        sum_signed += d;
        count += 1.0;
    }
}
float blk_sad = (count > 0.0) ? (sum_diff / count) : 0.0;
float blk_signed = (count > 0.0) ? (sum_signed / count) : 0.0;
s_mean[tid] = blk_sad;
s_blk[tid] = blk_sad;
s_luma_diff[tid] = blk_signed;
s_changed[tid] = (blk_sad > 0.010) ? 1.0 : 0.0;
barrier();

for (uint stride = 128u; stride > 0u; stride >>= 1u) {
    if (tid < stride) {
        s_mean[tid] += s_mean[tid + stride];
        s_blk[tid] = max(s_blk[tid], s_blk[tid + stride]);
        s_luma_diff[tid] += s_luma_diff[tid + stride];
        s_changed[tid] += s_changed[tid + stride];
    }
    barrier();
}

if (tid == 0u) {
    sad_out = vec4(s_mean[0] / 256.0, s_blk[0], abs(s_luma_diff[0] / 256.0), s_changed[0] / 256.0);
}
)glsl";

// Hierarchical bidirectional ME at level k:
// Outputs vec4(mv_fwd.x, mv_fwd.y, mv_bwd.x, mv_bwd.y) in CURRENT-LEVEL pixels.
// Sign convention (shared for fwd & bwd): object at `prev(p)` is at `curr(p + V)`.
static const char kMeHeader[] = R"glsl(
const vec2 kPatchOffsets[9] = vec2[9](
    vec2( 0.0,  0.0),
    vec2(-1.5, -1.5),
    vec2( 1.5, -1.5),
    vec2(-1.5,  1.5),
    vec2( 1.5,  1.5),
    vec2(-2.0,  0.0),
    vec2( 2.0,  0.0),
    vec2( 0.0, -2.0),
    vec2( 0.0,  2.0)
);

float c2_patch_cost(vec2 p_uv, vec2 cand_mv, vec2 init_mv, vec2 inv_size, int dir_sign) {
    vec2 cand_offset_uv = cand_mv * inv_size;
    float cost = 0.0;
    // dir_sign = +1: fwd (match prev(p) vs curr(p + v))
    // dir_sign = -1: bwd (match curr(p) vs prev(p - v))
    if (dir_sign > 0) {
        for (int i = 0; i < 9; ++i) {
            vec2 o = kPatchOffsets[i] * inv_size;
            vec3 a = texture(u_prev, p_uv + o).rgb;
            vec3 b = texture(u_curr, p_uv + cand_offset_uv + o).rgb;
            vec3 d = abs(a - b);
            cost += d.r + 0.35 * (d.g + d.b);
        }
    } else {
        for (int i = 0; i < 9; ++i) {
            vec2 o = kPatchOffsets[i] * inv_size;
            vec3 a = texture(u_curr, p_uv + o).rgb;
            vec3 b = texture(u_prev, p_uv - cand_offset_uv + o).rgb;
            vec3 d = abs(a - b);
            cost += d.r + 0.35 * (d.g + d.b);
        }
    }
    // Regularize relative to parent flow (preserves fast 30fps camera pans in flat areas)
    // with only a tiny magnitude tiebreaker for perfectly uniform static backgrounds.
    return cost + 0.0006 * length(cand_mv - init_mv) + 0.0002 * length(cand_mv);
}

vec2 c2_refine_dir(vec2 p_uv, vec2 init_mv, vec2 inv_size, int radius, int dir_sign) {
    vec2 best_mv = init_mv;
    float best_cost = c2_patch_cost(p_uv, init_mv, init_mv, inv_size, dir_sign);

    // Zero-MV rescue only when zero motion clearly beats parent flow (e.g. crisp HUD over pan)
    float zero_cost = c2_patch_cost(p_uv, vec2(0.0), vec2(0.0), inv_size, dir_sign);
    if (zero_cost < best_cost * 0.78 - 0.002) {
        best_cost = zero_cost;
        best_mv = vec2(0.0);
    }

    vec2 center_mv = best_mv;
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            if (dx == 0 && dy == 0)
                continue;
            vec2 cand = center_mv + vec2(float(dx), float(dy));
            float c = c2_patch_cost(p_uv, cand, center_mv, inv_size, dir_sign);
            if (c < best_cost) {
                best_cost = c;
                best_mv = cand;
            }
        }
    }

    // Parabolic sub-pixel refinement along x and y independently
    float cl = c2_patch_cost(p_uv, best_mv + vec2(-1.0, 0.0), center_mv, inv_size, dir_sign);
    float cr = c2_patch_cost(p_uv, best_mv + vec2( 1.0, 0.0), center_mv, inv_size, dir_sign);
    float cu = c2_patch_cost(p_uv, best_mv + vec2(0.0, -1.0), center_mv, inv_size, dir_sign);
    float cd = c2_patch_cost(p_uv, best_mv + vec2(0.0,  1.0), center_mv, inv_size, dir_sign);

    vec2 sub = vec2(0.0);
    float denom_x = cl + cr - 2.0 * best_cost;
    if (cl > best_cost && cr > best_cost && denom_x > 1e-4)
        sub.x = clamp(0.5 * (cl - cr) / denom_x, -0.5, 0.5);
    float denom_y = cu + cd - 2.0 * best_cost;
    if (cu > best_cost && cd > best_cost && denom_y > 1e-4)
        sub.y = clamp(0.5 * (cu - cd) / denom_y, -0.5, 0.5);

    return best_mv + sub;
}
)glsl";

static const char kMeBody[] = R"glsl(
ivec2 p = ivec2(gl_GlobalInvocationID.xy);
if (p.x >= u_size.x || p.y >= u_size.y)
    return;
vec2 inv_size = 1.0 / vec2(u_size);
vec2 p_uv = (vec2(p) + 0.5) * inv_size;

vec2 init_fwd = vec2(0.0);
vec2 init_bwd = vec2(0.0);
if (u_has_parent != 0) {
    vec4 pf = texture(u_parent_flow, p_uv);
    init_fwd = pf.xy * u_parent_scale;
    init_bwd = pf.zw * u_parent_scale;
}

vec2 mv_fwd = c2_refine_dir(p_uv, init_fwd, inv_size, u_radius, 1);
vec2 mv_bwd = c2_refine_dir(p_uv, init_bwd, inv_size, u_radius, -1);

imageStore(u_dst, p, vec4(mv_fwd, mv_bwd));
)glsl";

// Bilateral spatial flow filter at 1/4 resolution (outputs smoothed MVs in FULL-RES pixel units!).
static const char kFlowSmoothBody[] = R"glsl(
ivec2 p = ivec2(gl_GlobalInvocationID.xy);
if (p.x >= u_size.x || p.y >= u_size.y)
    return;
ivec2 max_p = u_size - ivec2(1);
vec4 center_f = texelFetch(u_flow, p, 0);
float center_y = texelFetch(u_pyr, p, 0).r;

vec4 sum_f = vec4(0.0);
float sum_w = 0.0;
for (int dy = -1; dy <= 1; ++dy) {
    for (int dx = -1; dx <= 1; ++dx) {
        ivec2 q = clamp(p + ivec2(dx, dy), ivec2(0), max_p);
        vec4 q_f = texelFetch(u_flow, q, 0);
        float q_y = texelFetch(u_pyr, q, 0).r;
        float w_luma = exp(-abs(q_y - center_y) * 28.0);
        float w_vec = exp(-length(q_f.xy - center_f.xy) * 0.55);
        float w_sp = (dx == 0 && dy == 0) ? 1.5 : ((abs(dx) + abs(dy) == 1) ? 1.0 : 0.7);
        float w = w_sp * w_luma * w_vec;
        sum_f += q_f * w;
        sum_w += w;
    }
}
vec4 smoothed = (sum_w > 1e-5) ? (sum_f / sum_w) : center_f;
// Convert from 1/4-res level pixels to full-resolution pixels so synthesis only divides by u_src_size.
imageStore(u_dst, p, smoothed * vec4(u_full_scale, u_full_scale));
)glsl";

// Per-display-vsync occlusion-aware + static-HUD-safe motion-compensated frame synthesis.
static const char kSynthHeader[] = R"glsl(
float c2_rgb_diff(vec3 a, vec3 b) {
    vec3 d = abs(a - b);
    return d.r * 0.28 + d.g * 0.58 + d.b * 0.14;
}
)glsl";

static const char kSynthBody[] = R"glsl(
ivec2 p = ivec2(gl_GlobalInvocationID.xy);
if (p.x >= u_src_size.x || p.y >= u_src_size.y)
    return;

vec2 inv_size = 1.0 / vec2(u_src_size);
vec2 uv = (vec2(p) + 0.5) * inv_size;

vec4 f = texture(u_flow, uv);
vec2 v_fwd = f.xy * inv_size;
vec2 v_bwd = f.zw * inv_size;

// Forward-flow candidate
vec4 p_fwd = texture(u_prev, uv - u_alpha * v_fwd);
vec4 c_fwd = texture(u_curr, uv + (1.0 - u_alpha) * v_fwd);
float d_fwd = c2_rgb_diff(p_fwd.rgb, c_fwd.rgb);

vec4 best_p = p_fwd;
vec4 best_c = c_fwd;
float best_d = d_fwd;

// Backward-flow candidate if distinct (> 0.75 px) for sharp motion boundaries & reveal zones
vec2 mv_diff_px = f.xy - f.zw;
if (dot(mv_diff_px, mv_diff_px) > 0.5625) {
    vec4 p_bwd = texture(u_prev, uv - u_alpha * v_bwd);
    vec4 c_bwd = texture(u_curr, uv + (1.0 - u_alpha) * v_bwd);
    float d_bwd = c2_rgb_diff(p_bwd.rgb, c_bwd.rgb);
    if (d_bwd < best_d) {
        best_d = d_bwd;
        best_p = p_bwd;
        best_c = c_bwd;
    }
}

// Static (zero-MV) lookup: ONLY lock genuinely static HUD/UI pixels when optical flow
// noticeably disagrees (never override smooth low-contrast moving surfaces!).
vec4 p_zero = texture(u_prev, uv);
vec4 c_zero = texture(u_curr, uv);
float d_zero = c2_rgb_diff(p_zero.rgb, c_zero.rgb);
if (d_zero < 0.012 && d_zero < best_d * 0.72) {
    best_p = p_zero;
    best_c = c_zero;
    best_d = d_zero;
}

// Occlusion handling: when warped prev & curr strongly disagree (newly revealed / covered edge),
// smoothly bias blending weight toward the closer-in-time frame to suppress double-exposure ghosting.
float occ = clamp((best_d - 0.045) * 6.0, 0.0, 1.0);
float sharp_alpha = smoothstep(0.15, 0.85, u_alpha);
float w = mix(u_alpha, sharp_alpha, occ * 0.85);
vec4 result = mix(best_p, best_c, w);
result.a = 1.0;

imageStore(u_dst, p, result);
)glsl";

bool dispatchComputeShader(pl_dispatch dp,
                           const char *description,
                           const char *header,
                           const char *body,
                           int group_x,
                           int group_y,
                           size_t shmem,
                           int dispatch_x,
                           int dispatch_y,
                           const struct pl_shader_desc *descs,
                           int num_descs,
                           const struct pl_shader_var *vars,
                           int num_vars)
{
    pl_shader sh = pl_dispatch_begin(dp);
    if (!sh)
        return false;

    struct pl_custom_shader custom = {};
    custom.description = description;
    custom.header = header;
    custom.body = body;
    custom.input = PL_SHADER_SIG_NONE;
    custom.output = PL_SHADER_SIG_NONE;
    custom.descriptors = descs;
    custom.num_descriptors = num_descs;
    custom.variables = vars;
    custom.num_variables = num_vars;
    custom.compute = true;
    custom.compute_shmem = shmem;
    custom.compute_group_size[0] = group_x;
    custom.compute_group_size[1] = group_y;

    if (!pl_shader_custom(sh, &custom)) {
        pl_dispatch_abort(dp, &sh);
        return false;
    }

    struct pl_dispatch_compute_params cparams = {};
    cparams.shader = &sh;
    cparams.dispatch_size[0] = dispatch_x;
    cparams.dispatch_size[1] = dispatch_y;
    cparams.dispatch_size[2] = 1;
    return pl_dispatch_compute(dp, &cparams);
}

} // namespace

C2Interpolator::C2Interpolator(pl_log log, pl_gpu gpu)
    : log_(log)
    , gpu_(gpu)
{
    supported_ = initGpuResources();
    stats_.supported = supported_;
    stats_.host_mapped_sad = (sad_host_buf_ && sad_host_buf_->data != nullptr);
}

C2Interpolator::~C2Interpolator()
{
    destroyDimensions();
    if (gpu_) {
        pl_buf_destroy(gpu_, &sad_host_buf_);
        pl_buf_destroy(gpu_, &sad_dev_buf_);
    }
    pl_renderer_destroy(&prep_renderer_);
    pl_dispatch_destroy(&dp_);
}

bool C2Interpolator::initGpuResources()
{
    if (!gpu_ || !gpu_->glsl.compute)
        return false;

    fmt_frame_ = pl_find_fmt(
        gpu_, PL_FMT_FLOAT, 4, 16, 0,
        static_cast<enum pl_fmt_caps>(
            PL_FMT_CAP_SAMPLEABLE | PL_FMT_CAP_STORABLE | PL_FMT_CAP_LINEAR |
            PL_FMT_CAP_RENDERABLE | PL_FMT_CAP_BLITTABLE));
    if (!fmt_frame_) {
        fmt_frame_ = pl_find_fmt(
            gpu_, PL_FMT_FLOAT, 4, 16, 0,
            static_cast<enum pl_fmt_caps>(
                PL_FMT_CAP_SAMPLEABLE | PL_FMT_CAP_STORABLE | PL_FMT_CAP_LINEAR |
                PL_FMT_CAP_RENDERABLE));
    }
    if (!fmt_frame_) {
        fmt_frame_ = pl_find_fmt(
            gpu_, PL_FMT_UNORM, 4, 8, 0,
            static_cast<enum pl_fmt_caps>(
                PL_FMT_CAP_SAMPLEABLE | PL_FMT_CAP_STORABLE | PL_FMT_CAP_LINEAR |
                PL_FMT_CAP_RENDERABLE));
    }

    fmt_flow_ = pl_find_fmt(
        gpu_, PL_FMT_FLOAT, 4, 16, 0,
        static_cast<enum pl_fmt_caps>(
            PL_FMT_CAP_SAMPLEABLE | PL_FMT_CAP_STORABLE | PL_FMT_CAP_LINEAR));
    if (!fmt_flow_) {
        fmt_flow_ = pl_find_fmt(
            gpu_, PL_FMT_FLOAT, 4, 32, 0,
            static_cast<enum pl_fmt_caps>(
                PL_FMT_CAP_SAMPLEABLE | PL_FMT_CAP_STORABLE | PL_FMT_CAP_LINEAR));
    }

    if (!fmt_frame_ || !fmt_flow_)
        return false;

    dp_ = pl_dispatch_create(log_, gpu_);
    if (!dp_)
        return false;

    prep_renderer_ = pl_renderer_create(log_, gpu_);
    if (!prep_renderer_)
        return false;

    // Device-local SSBO written by `c2_sad` compute shader
    struct pl_buf_params dev_params = {};
    dev_params.size = 16; // vec4(mean_sad, max_blk_sad, abs_luma_delta, changed_frac)
    dev_params.storable = true;
    dev_params.memory_type = PL_BUF_MEM_DEVICE;
    dev_params.debug_tag = PL_DEBUG_TAG;
    sad_dev_buf_ = pl_buf_create(gpu_, &dev_params);
    if (!sad_dev_buf_) {
        dev_params.memory_type = PL_BUF_MEM_AUTO;
        sad_dev_buf_ = pl_buf_create(gpu_, &dev_params);
    }
    if (!sad_dev_buf_)
        return false;

    // Persistently host-mapped readback buffer (zero-stall memcpy once pl_buf_poll == false)
    struct pl_buf_params host_params = {};
    host_params.size = 16;
    host_params.host_mapped = true;
    host_params.host_readable = true;
    host_params.memory_type = PL_BUF_MEM_HOST;
    host_params.debug_tag = PL_DEBUG_TAG;
    sad_host_buf_ = pl_buf_create(gpu_, &host_params);
    if (!sad_host_buf_) {
        host_params.memory_type = PL_BUF_MEM_AUTO;
        sad_host_buf_ = pl_buf_create(gpu_, &host_params);
    }
    if (!sad_host_buf_) {
        host_params.host_mapped = false;
        sad_host_buf_ = pl_buf_create(gpu_, &host_params);
    }
    if (!sad_host_buf_)
        return false;

    return true;
}

void C2Interpolator::destroyDimensions()
{
    if (!gpu_)
        return;

    for (auto &slot : slots_) {
        pl_tex_destroy(gpu_, &slot.full);
        pl_tex_destroy(gpu_, &slot.pyr0);
        pl_tex_destroy(gpu_, &slot.pyr1);
        pl_tex_destroy(gpu_, &slot.pyr2);
    }
    pl_tex_destroy(gpu_, &flow_l2_);
    pl_tex_destroy(gpu_, &flow_l1_);
    pl_tex_destroy(gpu_, &flow_l0_);
    pl_tex_destroy(gpu_, &flow_smooth_);
    pl_tex_destroy(gpu_, &out_tex_);

    src_w_ = src_h_ = 0;
    w0_ = h0_ = w1_ = h1_ = w2_ = h2_ = 0;
}

bool C2Interpolator::ensureDimensions(int w, int h)
{
    if (!supported_ || w <= 0 || h <= 0)
        return false;

    if (w == src_w_ && h == src_h_ && slots_[0].full && out_tex_)
        return true;

    destroyDimensions();
    reset();

    src_w_ = w;
    src_h_ = h;
    w0_ = std::max(1, (w + 3) / 4);
    h0_ = std::max(1, (h + 3) / 4);
    w1_ = std::max(1, (w0_ + 1) / 2);
    h1_ = std::max(1, (h0_ + 1) / 2);
    w2_ = std::max(1, (w1_ + 1) / 2);
    h2_ = std::max(1, (h1_ + 1) / 2);

    auto makeTex = [this](int tw, int th, pl_fmt fmt, bool renderable) -> pl_tex {
        struct pl_tex_params tp = {};
        tp.w = tw;
        tp.h = th;
        tp.format = fmt;
        tp.sampleable = true;
        tp.storable = true;
        tp.renderable = renderable;
        tp.blit_src = (fmt == fmt_frame_) && ((fmt->caps & PL_FMT_CAP_BLITTABLE) != 0);
        tp.blit_dst = tp.blit_src;
        tp.debug_tag = PL_DEBUG_TAG;
        return pl_tex_create(gpu_, &tp);
    };

    for (auto &slot : slots_) {
        slot.full = makeTex(src_w_, src_h_, fmt_frame_, true);
        slot.pyr0 = makeTex(w0_, h0_, fmt_flow_, false);
        slot.pyr1 = makeTex(w1_, h1_, fmt_flow_, false);
        slot.pyr2 = makeTex(w2_, h2_, fmt_flow_, false);
        if (!slot.full || !slot.pyr0 || !slot.pyr1 || !slot.pyr2) {
            destroyDimensions();
            return false;
        }
    }

    flow_l2_ = makeTex(w2_, h2_, fmt_flow_, false);
    flow_l1_ = makeTex(w1_, h1_, fmt_flow_, false);
    flow_l0_ = makeTex(w0_, h0_, fmt_flow_, false);
    flow_smooth_ = makeTex(w0_, h0_, fmt_flow_, false);
    out_tex_ = makeTex(src_w_, src_h_, fmt_frame_, false);

    if (!flow_l2_ || !flow_l1_ || !flow_l0_ || !flow_smooth_ || !out_tex_) {
        destroyDimensions();
        return false;
    }

    return true;
}

void C2Interpolator::reset()
{
    has_curr_ = false;
    has_prev_ = false;
    has_next_ = false;
    scene_cut_ = false;
    has_valid_flow_ = false;
    force_next_keyframe_ = false;
    pair_timer_valid_ = false;
    cadence_initialized_ = false;
    pending_stage_ = false;
    pending_sig_ = 0;
    pending_force_keyframe_ = false;
    last_ingested_sig_ = 0;
    prev_meta_ = {};
    curr_meta_ = {};
    next_meta_ = {};
    pending_meta_ = {};
    pair_start_us_ = 0;
    ema_interval_us_ = 16666.7;
    stats_.active_pair = false;
    stats_.scene_cut = false;
    stats_.last_alpha = 0.0f;
}

bool C2Interpolator::normalizeSourceFrame(const struct pl_frame *src, int slot_idx)
{
    if (!src || src->num_planes <= 0 || !prep_renderer_ || !slots_[slot_idx].full)
        return false;

    struct pl_frame clean_src = *src;
    clean_src.prev = nullptr;
    clean_src.next = nullptr;
    clean_src.overlays = nullptr;
    clean_src.num_overlays = 0;

    struct pl_frame target = {};
    target.num_planes = 1;
    target.planes[0].texture = slots_[slot_idx].full;
    target.planes[0].components = 4;
    target.planes[0].component_mapping[0] = 0;
    target.planes[0].component_mapping[1] = 1;
    target.planes[0].component_mapping[2] = 2;
    target.planes[0].component_mapping[3] = 3;
    target.repr = pl_color_repr_rgb;
    target.color = src->color;
    pl_color_space_infer(&target.color);
    target.crop = { 0.0f, 0.0f, static_cast<float>(src_w_), static_cast<float>(src_h_) };

    return pl_render_image(prep_renderer_, &clean_src, &target, &pl_render_fast_params);
}

bool C2Interpolator::buildPyramid(int slot_idx)
{
    FrameSlot &slot = slots_[slot_idx];
    // Stage 0: full -> pyr0 (1/4)
    {
        int32_t in_size[2] = { src_w_, src_h_ };
        int32_t out_size[2] = { w0_, h0_ };

        struct pl_shader_desc descs[2] = {};
        descs[0].desc.name = "u_src";
        descs[0].desc.type = PL_DESC_SAMPLED_TEX;
        descs[0].binding.object = slot.full;
        descs[0].binding.address_mode = PL_TEX_ADDRESS_CLAMP;
        descs[0].binding.sample_mode = PL_TEX_SAMPLE_LINEAR;

        descs[1].desc.name = "u_dst";
        descs[1].desc.type = PL_DESC_STORAGE_IMG;
        descs[1].desc.access = PL_DESC_ACCESS_WRITEONLY;
        descs[1].binding.object = slot.pyr0;

        struct pl_shader_var vars[2] = {};
        vars[0].var = pl_var_ivec2("u_in_size");
        vars[0].data = in_size;
        vars[0].dynamic = true;
        vars[1].var = pl_var_ivec2("u_out_size");
        vars[1].data = out_size;
        vars[1].dynamic = true;

        if (!dispatchComputeShader(dp_, "c2_pyr_l0", kPyrL0Header, kPyrL0Body,
                                   16, 16, 0,
                                   (w0_ + 15) / 16, (h0_ + 15) / 16,
                                   descs, 2, vars, 2))
            return false;
    }

    auto down = [this](const char *name, pl_tex src_tex, int iw, int ih, pl_tex dst_tex, int ow, int oh) -> bool {
        int32_t in_size[2] = { iw, ih };
        int32_t out_size[2] = { ow, oh };

        struct pl_shader_desc descs[2] = {};
        descs[0].desc.name = "u_src";
        descs[0].desc.type = PL_DESC_SAMPLED_TEX;
        descs[0].binding.object = src_tex;
        descs[0].binding.address_mode = PL_TEX_ADDRESS_CLAMP;
        descs[0].binding.sample_mode = PL_TEX_SAMPLE_NEAREST;

        descs[1].desc.name = "u_dst";
        descs[1].desc.type = PL_DESC_STORAGE_IMG;
        descs[1].desc.access = PL_DESC_ACCESS_WRITEONLY;
        descs[1].binding.object = dst_tex;

        struct pl_shader_var vars[2] = {};
        vars[0].var = pl_var_ivec2("u_in_size");
        vars[0].data = in_size;
        vars[0].dynamic = true;
        vars[1].var = pl_var_ivec2("u_out_size");
        vars[1].data = out_size;
        vars[1].dynamic = true;

        return dispatchComputeShader(dp_, name, nullptr, kPyrDownBody,
                                     16, 16, 0,
                                     (ow + 15) / 16, (oh + 15) / 16,
                                     descs, 2, vars, 2);
    };

    if (!down("c2_pyr_l1", slot.pyr0, w0_, h0_, slot.pyr1, w1_, h1_))
        return false;
    if (!down("c2_pyr_l2", slot.pyr1, w1_, h1_, slot.pyr2, w2_, h2_))
        return false;

    return true;
}

bool C2Interpolator::dispatchSadCheck(int stage_slot, int ref_slot)
{
    int32_t size[2] = { w2_, h2_ };

    struct pl_var v_sad = pl_var_vec4("sad_out");
    struct pl_buffer_var bvar = {};
    bvar.var = v_sad;
    bvar.layout = pl_buf_storage_layout(0, &v_sad);

    struct pl_shader_desc descs[3] = {};
    descs[0].desc.name = "u_stage";
    descs[0].desc.type = PL_DESC_SAMPLED_TEX;
    descs[0].binding.object = slots_[stage_slot].pyr2;
    descs[0].binding.address_mode = PL_TEX_ADDRESS_CLAMP;
    descs[0].binding.sample_mode = PL_TEX_SAMPLE_NEAREST;

    descs[1].desc.name = "u_curr";
    descs[1].desc.type = PL_DESC_SAMPLED_TEX;
    descs[1].binding.object = slots_[ref_slot].pyr2;
    descs[1].binding.address_mode = PL_TEX_ADDRESS_CLAMP;
    descs[1].binding.sample_mode = PL_TEX_SAMPLE_NEAREST;

    descs[2].desc.name = "sad_buf";
    descs[2].desc.type = PL_DESC_BUF_STORAGE;
    descs[2].desc.access = PL_DESC_ACCESS_WRITEONLY;
    descs[2].binding.object = sad_dev_buf_;
    descs[2].buffer_vars = &bvar;
    descs[2].num_buffer_vars = 1;

    struct pl_shader_var vars[1] = {};
    vars[0].var = pl_var_ivec2("u_size");
    vars[0].data = size;
    vars[0].dynamic = true;

    if (!dispatchComputeShader(dp_, "c2_sad", kSadHeader, kSadBody,
                               16, 16, 256 * sizeof(float) * 4,
                               1, 1,
                               descs, 3, vars, 1))
        return false;

    // Async GPU-side 16-byte copy to persistently host-mapped buffer (zero CPU stall!)
    pl_buf_copy(gpu_, sad_host_buf_, 0, sad_dev_buf_, 0, 16);
    pl_gpu_flush(gpu_);
    return true;
}

void C2Interpolator::updateCadenceInterval(double dt_us)
{
    // Ignore static-pause or packet-drop gaps (>42ms) so cadence EMA never bloats into slow-mo.
    if (dt_us < 11000.0 || dt_us > 42000.0)
        return;

    if (!cadence_initialized_) {
        ema_interval_us_ = dt_us;
        cadence_initialized_ = true;
    } else {
        const double rel_diff = std::fabs(dt_us - ema_interval_us_) / std::max(ema_interval_us_, 1000.0);
        // Adapt swiftly when switching between 30fps (33.3ms) and 60fps (16.7ms) gameplay/menus
        const double weight = (rel_diff > 0.35) ? 0.60 : 0.25;
        ema_interval_us_ = ema_interval_us_ * (1.0 - weight) + dt_us * weight;
    }
    stats_.content_fps = static_cast<float>(1000000.0 / ema_interval_us_);
}

bool C2Interpolator::advanceToQueuedNext(uint64_t now_us, bool force_catchup)
{
    if (!has_next_)
        return false;

    const int old_prev = prev_idx_;
    prev_idx_ = curr_idx_;
    curr_idx_ = next_idx_;
    next_idx_ = old_prev;

    prev_meta_ = curr_meta_;
    curr_meta_ = next_meta_;
    has_prev_ = true;
    has_next_ = false;
    stats_.keyframes_promoted++;

    scene_cut_ = curr_meta_.scene_cut;
    stats_.scene_cut = scene_cut_;
    has_valid_flow_ = false;

    if (scene_cut_) {
        stats_.scene_cuts++;
    } else {
        has_valid_flow_ = runMotionEstimation();
    }

    if (!pair_timer_valid_ || !has_valid_flow_) {
        // Initial cold-start pair: add small jitter-absorbing lead (~6ms, 1 vsync at 165Hz)
        // only on the very first pair so the next keyframe finishes async SAD before alpha reaches 1.0.
        const uint64_t cold_lead_us = has_valid_flow_
            ? static_cast<uint64_t>(std::min(6000.0, ema_interval_us_ * 0.30))
            : 0;
        pair_start_us_ = now_us + cold_lead_us;
        pair_timer_valid_ = has_valid_flow_;
    } else if (force_catchup) {
        pair_start_us_ = now_us;
        pair_timer_valid_ = true;
    } else {
        // Exact phase-preserving wrap (e.g. alpha = 1.09 -> 0.09) with zero freeze or jump!
        const double exact_wrap = static_cast<double>(pair_start_us_) + ema_interval_us_;
        const double min_start = static_cast<double>(now_us) - ema_interval_us_ * 0.45;
        const double max_start = static_cast<double>(now_us);
        const double next_start = clampDouble(exact_wrap, min_start, max_start);
        pair_start_us_ = next_start > 0.0 ? static_cast<uint64_t>(next_start) : now_us;
        pair_timer_valid_ = true;
    }

    stats_.active_pair = has_prev_ && has_valid_flow_ && !scene_cut_;
    return true;
}

bool C2Interpolator::resolvePendingStage(uint64_t now_us, bool blocking)
{
    if (!pending_stage_)
        return true;

    if (!blocking) {
        if (pl_buf_poll(gpu_, sad_host_buf_, 0))
            return false; // GPU copy still in flight; retry next refresh with zero stall
    } else {
        while (pl_buf_poll(gpu_, sad_host_buf_, UINT64_MAX)) {
        }
    }

    float sad_data[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (sad_host_buf_->data) {
        std::memcpy(sad_data, sad_host_buf_->data, sizeof(sad_data));
    } else if (!pl_buf_read(gpu_, sad_host_buf_, 0, sad_data, sizeof(sad_data))) {
        pending_stage_ = false;
        return false;
    }

    pending_stage_ = false;
    const float mean_sad = sad_data[0];
    const float max_blk_sad = sad_data[1];
    const float abs_luma_delta = sad_data[2];
    stats_.last_mean_sad = mean_sad;
    stats_.last_max_block_sad = max_blk_sad;
    stats_.last_luma_delta = abs_luma_delta;

    const bool duplicate = !pending_force_keyframe_ &&
                           mean_sad < kDuplicateMeanSadThresh &&
                           max_blk_sad < kDuplicateMaxBlockSadThresh;
    if (duplicate) {
        stats_.duplicates_skipped++;
        return true;
    }

    // Measure interval against the most recent unique keyframe (`next_meta_` if queued, else `curr_meta_`)
    const KeyMeta &ref_meta = has_next_ ? next_meta_ : curr_meta_;
    double dt_us = 0.0;
    if (pending_meta_.pts_s > ref_meta.pts_s)
        dt_us = (pending_meta_.pts_s - ref_meta.pts_s) * 1000000.0;
    else if (pending_meta_.arrival_us > ref_meta.arrival_us)
        dt_us = static_cast<double>(pending_meta_.arrival_us - ref_meta.arrival_us);

    updateCadenceInterval(dt_us);

    // Pan-safe scene cut detection: fast 3D camera pans shift pixels (moderate mean_sad)
    // but keep global frame luma nearly constant; real cuts jump mean_sad sharply OR jump both sad & global luma.
    const bool luma_cut = (mean_sad > kSceneCutLumaSadThresh && abs_luma_delta > kSceneCutLumaDeltaThresh);
    pending_meta_.scene_cut = pending_force_keyframe_ ||
                              mean_sad > kSceneCutMeanSadThresh ||
                              luma_cut ||
                              dt_us > 150000.0;
    pending_meta_.pair_dt_us = dt_us;

    if (!has_prev_) {
        // Cold start: move 2nd unique keyframe into `next` and immediately promote `(curr -> next)`
        std::swap(next_idx_, stage_idx_);
        next_meta_ = pending_meta_;
        has_next_ = true;
        advanceToQueuedNext(now_us, /*force_catchup=*/true);
    } else if (!has_next_) {
        // Steady state: queue ready keyframe in `next_idx_` so active `(prev -> curr)` finishes cleanly to 1.0
        std::swap(next_idx_, stage_idx_);
        next_meta_ = pending_meta_;
        has_next_ = true;
    } else {
        // Backlog (>1 unique keyframe ready): promote existing `next` now to bound latency, then queue new frame
        advanceToQueuedNext(now_us, /*force_catchup=*/true);
        std::swap(next_idx_, stage_idx_);
        next_meta_ = pending_meta_;
        has_next_ = true;
    }

    return true;
}

bool C2Interpolator::runMotionEstimation()
{
    auto mePass = [this](const char *name,
                         pl_tex prev_pyr, pl_tex curr_pyr,
                         pl_tex parent_flow, pl_tex dst_flow,
                         int w, int h, int radius,
                         bool has_parent, float scale_x, float scale_y) -> bool {
        int32_t size[2] = { w, h };
        int32_t has_p = has_parent ? 1 : 0;
        int32_t rad = radius;
        float pscale[2] = { scale_x, scale_y };

        struct pl_shader_desc descs[4] = {};
        descs[0].desc.name = "u_prev";
        descs[0].desc.type = PL_DESC_SAMPLED_TEX;
        descs[0].binding.object = prev_pyr;
        descs[0].binding.address_mode = PL_TEX_ADDRESS_CLAMP;
        descs[0].binding.sample_mode = PL_TEX_SAMPLE_LINEAR;

        descs[1].desc.name = "u_curr";
        descs[1].desc.type = PL_DESC_SAMPLED_TEX;
        descs[1].binding.object = curr_pyr;
        descs[1].binding.address_mode = PL_TEX_ADDRESS_CLAMP;
        descs[1].binding.sample_mode = PL_TEX_SAMPLE_LINEAR;

        descs[2].desc.name = "u_parent_flow";
        descs[2].desc.type = PL_DESC_SAMPLED_TEX;
        descs[2].binding.object = parent_flow ? parent_flow : flow_l1_;
        descs[2].binding.address_mode = PL_TEX_ADDRESS_CLAMP;
        descs[2].binding.sample_mode = PL_TEX_SAMPLE_LINEAR;

        descs[3].desc.name = "u_dst";
        descs[3].desc.type = PL_DESC_STORAGE_IMG;
        descs[3].desc.access = PL_DESC_ACCESS_WRITEONLY;
        descs[3].binding.object = dst_flow;

        struct pl_shader_var vars[4] = {};
        vars[0].var = pl_var_ivec2("u_size");
        vars[0].data = size;
        vars[0].dynamic = true;
        vars[1].var = pl_var_int("u_has_parent");
        vars[1].data = &has_p;
        vars[1].dynamic = true;
        vars[2].var = pl_var_int("u_radius");
        vars[2].data = &rad;
        vars[2].dynamic = true;
        vars[3].var = pl_var_vec2("u_parent_scale");
        vars[3].data = pscale;
        vars[3].dynamic = true;

        return dispatchComputeShader(dp_, name, kMeHeader, kMeBody,
                                     16, 16, 0,
                                     (w + 15) / 16, (h + 15) / 16,
                                     descs, 4, vars, 4);
    };

    const FrameSlot &prev_slot = slots_[prev_idx_];
    const FrameSlot &curr_slot = slots_[curr_idx_];

    // Coarse L2 (1/16): +-5 px -> covers +-80 full-res pixels (total +-104 px with L1+L0 refinement)
    if (!mePass("c2_me_l2", prev_slot.pyr2, curr_slot.pyr2, nullptr, flow_l2_,
                w2_, h2_, 5, false, 1.0f, 1.0f))
        return false;

    // Mid L1 (1/8): refine +-2 px around upsampled L2 flow
    if (!mePass("c2_me_l1", prev_slot.pyr1, curr_slot.pyr1, flow_l2_, flow_l1_,
                w1_, h1_, 2, true,
                static_cast<float>(w1_) / static_cast<float>(w2_),
                static_cast<float>(h1_) / static_cast<float>(h2_)))
        return false;

    // Fine L0 (1/4): refine +-2 px around upsampled L1 flow
    if (!mePass("c2_me_l0", prev_slot.pyr0, curr_slot.pyr0, flow_l1_, flow_l0_,
                w0_, h0_, 2, true,
                static_cast<float>(w0_) / static_cast<float>(w1_),
                static_cast<float>(h0_) / static_cast<float>(h1_)))
        return false;

    // Spatial bilateral smoothing & full-res flow scaling
    {
        int32_t size[2] = { w0_, h0_ };
        float full_scale[2] = {
            static_cast<float>(src_w_) / static_cast<float>(w0_),
            static_cast<float>(src_h_) / static_cast<float>(h0_),
        };

        struct pl_shader_desc descs[3] = {};
        descs[0].desc.name = "u_flow";
        descs[0].desc.type = PL_DESC_SAMPLED_TEX;
        descs[0].binding.object = flow_l0_;
        descs[0].binding.address_mode = PL_TEX_ADDRESS_CLAMP;
        descs[0].binding.sample_mode = PL_TEX_SAMPLE_NEAREST;

        descs[1].desc.name = "u_pyr";
        descs[1].desc.type = PL_DESC_SAMPLED_TEX;
        descs[1].binding.object = prev_slot.pyr0;
        descs[1].binding.address_mode = PL_TEX_ADDRESS_CLAMP;
        descs[1].binding.sample_mode = PL_TEX_SAMPLE_NEAREST;

        descs[2].desc.name = "u_dst";
        descs[2].desc.type = PL_DESC_STORAGE_IMG;
        descs[2].desc.access = PL_DESC_ACCESS_WRITEONLY;
        descs[2].binding.object = flow_smooth_;

        struct pl_shader_var vars[2] = {};
        vars[0].var = pl_var_ivec2("u_size");
        vars[0].data = size;
        vars[0].dynamic = true;
        vars[1].var = pl_var_vec2("u_full_scale");
        vars[1].data = full_scale;
        vars[1].dynamic = true;

        if (!dispatchComputeShader(dp_, "c2_flow_smooth", nullptr, kFlowSmoothBody,
                                   16, 16, 0,
                                   (w0_ + 15) / 16, (h0_ + 15) / 16,
                                   descs, 3, vars, 2))
            return false;
    }

    return true;
}

bool C2Interpolator::runSynthesis(float alpha)
{
    int32_t src_size[2] = { src_w_, src_h_ };

    struct pl_shader_desc descs[4] = {};
    descs[0].desc.name = "u_prev";
    descs[0].desc.type = PL_DESC_SAMPLED_TEX;
    descs[0].binding.object = slots_[prev_idx_].full;
    descs[0].binding.address_mode = PL_TEX_ADDRESS_CLAMP;
    descs[0].binding.sample_mode = PL_TEX_SAMPLE_LINEAR;

    descs[1].desc.name = "u_curr";
    descs[1].desc.type = PL_DESC_SAMPLED_TEX;
    descs[1].binding.object = slots_[curr_idx_].full;
    descs[1].binding.address_mode = PL_TEX_ADDRESS_CLAMP;
    descs[1].binding.sample_mode = PL_TEX_SAMPLE_LINEAR;

    descs[2].desc.name = "u_flow";
    descs[2].desc.type = PL_DESC_SAMPLED_TEX;
    descs[2].binding.object = flow_smooth_;
    descs[2].binding.address_mode = PL_TEX_ADDRESS_CLAMP;
    descs[2].binding.sample_mode = PL_TEX_SAMPLE_LINEAR;

    descs[3].desc.name = "u_dst";
    descs[3].desc.type = PL_DESC_STORAGE_IMG;
    descs[3].desc.access = PL_DESC_ACCESS_WRITEONLY;
    descs[3].binding.object = out_tex_;

    struct pl_shader_var vars[2] = {};
    vars[0].var = pl_var_ivec2("u_src_size");
    vars[0].data = src_size;
    vars[0].dynamic = true;
    vars[1].var = pl_var_float("u_alpha");
    vars[1].data = &alpha;
    vars[1].dynamic = true;

    return dispatchComputeShader(dp_, "c2_synth", kSynthHeader, kSynthBody,
                                 16, 16, 0,
                                 (src_w_ + 15) / 16, (src_h_ + 15) / 16,
                                 descs, 4, vars, 2);
}

bool C2Interpolator::process(const struct pl_frame *newest_src,
                             uint64_t newest_sig,
                             double newest_pts_s,
                             uint64_t now_us,
                             bool queue_reset_seen,
                             struct pl_frame *out_frame,
                             bool *out_interpolated)
{
    if (out_interpolated)
        *out_interpolated = false;
    if (!supported_ || !out_frame || !dp_)
        return false;

    pl_dispatch_reset_frame(dp_);

    if (queue_reset_seen) {
        pending_stage_ = false;
        has_prev_ = false;
        has_curr_ = false;
        has_next_ = false;
        has_valid_flow_ = false;
        scene_cut_ = false;
        pair_timer_valid_ = false;
        cadence_initialized_ = false;
        force_next_keyframe_ = true;
    }

    // 1. Poll any previously submitted SAD pass without blocking the GPU->CPU pipeline
    resolvePendingStage(now_us, /*blocking=*/false);

    // 2. Check if a new frame has arrived in the queue
    if (newest_src && newest_src->num_planes > 0 && newest_sig != 0 && newest_sig != last_ingested_sig_) {
        int fw = 0, fh = 0;
        const float cw = fabsf(pl_rect_w(newest_src->crop));
        const float ch = fabsf(pl_rect_h(newest_src->crop));
        if (cw >= 16.0f && ch >= 16.0f) {
            fw = static_cast<int>(cw + 0.5f);
            fh = static_cast<int>(ch + 0.5f);
        } else {
            for (int i = 0; i < newest_src->num_planes; ++i) {
                const auto &pl = newest_src->planes[i];
                if (!pl.texture)
                    continue;
                if (pl.texture->params.w > fw)
                    fw = pl.texture->params.w;
                if (pl.texture->params.h > fh)
                    fh = pl.texture->params.h;
            }
        }

        if (ensureDimensions(fw, fh)) {
            // If an earlier async SAD is still pending when the NEXT frame arrives, resolve it first
            if (pending_stage_)
                resolvePendingStage(now_us, /*blocking=*/true);

            if (normalizeSourceFrame(newest_src, stage_idx_) && buildPyramid(stage_idx_)) {
                struct pl_color_space norm_color = newest_src->color;
                pl_color_space_infer(&norm_color);
                last_ingested_sig_ = newest_sig;

                KeyMeta meta = {};
                meta.pts_s = newest_pts_s;
                meta.arrival_us = now_us;
                meta.color = norm_color;
                meta.src_crop = newest_src->crop;

                if (!has_curr_) {
                    std::swap(curr_idx_, stage_idx_);
                    curr_meta_ = meta;
                    has_curr_ = true;
                    pair_start_us_ = now_us;
                    force_next_keyframe_ = false;
                    stats_.keyframes_promoted++;
                } else {
                    const int ref_slot = has_next_ ? next_idx_ : curr_idx_;
                    if (dispatchSadCheck(stage_idx_, ref_slot)) {
                        pending_stage_ = true;
                        pending_sig_ = newest_sig;
                        pending_meta_ = meta;
                        pending_force_keyframe_ = force_next_keyframe_;
                        force_next_keyframe_ = false;
                    }
                }
            }
        }
    }

    if (!has_curr_)
        return false;

    // 3. Seamless 4-slot phase wrap: when current (prev -> curr) sweep finishes (raw_alpha >= 1.0)
    // and `next_idx_` is already validated and waiting, promote immediately preserving fractional phase!
    if (has_next_) {
        const double raw_before = (has_prev_ && has_valid_flow_ && !scene_cut_ && ema_interval_us_ > 1000.0)
            ? ((now_us > pair_start_us_) ? static_cast<double>(now_us - pair_start_us_) / ema_interval_us_ : 0.0)
            : 1.0;
        if (raw_before >= 1.0 || scene_cut_ || !has_valid_flow_) {
            advanceToQueuedNext(now_us, /*force_catchup=*/false);
        }
    }

    // 4. Produce intermediate or keyframe output for `now_us`
    pl_tex chosen_tex = slots_[curr_idx_].full;
    bool interpolated = false;
    float alpha = 1.0f;

    if (has_prev_ && has_valid_flow_ && !scene_cut_ && ema_interval_us_ > 1000.0) {
        const double raw_alpha = (now_us > pair_start_us_)
            ? static_cast<double>(now_us - pair_start_us_) / ema_interval_us_
            : 0.0;
        alpha = static_cast<float>(clampDouble(raw_alpha, 0.0, 1.0));
        if (alpha > 0.015f && alpha < 0.985f) {
            if (runSynthesis(alpha)) {
                chosen_tex = out_tex_;
                interpolated = true;
                stats_.frames_synthesized++;
            }
        } else if (alpha <= 0.015f) {
            chosen_tex = slots_[prev_idx_].full;
        }
    }
    stats_.last_alpha = alpha;

    *out_frame = {};
    out_frame->num_planes = 1;
    out_frame->planes[0].texture = chosen_tex;
    out_frame->planes[0].address_mode = PL_TEX_ADDRESS_CLAMP;
    out_frame->planes[0].components = 4;
    out_frame->planes[0].component_mapping[0] = 0;
    out_frame->planes[0].component_mapping[1] = 1;
    out_frame->planes[0].component_mapping[2] = 2;
    out_frame->planes[0].component_mapping[3] = 3;
    out_frame->repr = pl_color_repr_rgb;
    out_frame->color = curr_meta_.color;
    out_frame->crop = { 0.0f, 0.0f, static_cast<float>(src_w_), static_cast<float>(src_h_) };

    if (out_interpolated)
        *out_interpolated = interpolated;

    return true;
}
