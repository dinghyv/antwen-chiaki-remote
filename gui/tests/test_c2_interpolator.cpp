/*
 * Headless GPU verification & microbenchmark for C2Interpolator (4-slot zero-stall C2)
 */

#include "c2_interpolator.h"

#include <libplacebo/vulkan.h>
#include <libplacebo/colorspace.h>
#include <libplacebo/renderer.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

void drawTestScene(std::vector<uint8_t> &rgba, int w, int h, int box_x, int box_y, int box_size, bool invert_bg)
{
    rgba.resize(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t idx = (static_cast<size_t>(y) * w + x) * 4;
            uint8_t bg_r = invert_bg ? 210 : static_cast<uint8_t>(24 + (x % 32));
            uint8_t bg_g = invert_bg ? 180 : static_cast<uint8_t>(30 + (y % 32));
            uint8_t bg_b = invert_bg ? 40 : 42;

            // Static HUD box in top-left corner (must NOT shift during motion)
            if (x >= 40 && x < 140 && y >= 40 && y < 80) {
                rgba[idx + 0] = 240;
                rgba[idx + 1] = 240;
                rgba[idx + 2] = 60;
                rgba[idx + 3] = 255;
                continue;
            }

            // Moving bright target box with inner texture for crisp flow locking
            if (x >= box_x && x < box_x + box_size && y >= box_y && y < box_y + box_size) {
                const bool edge = (x - box_x < 6) || (box_x + box_size - x <= 6) ||
                                  (y - box_y < 6) || (box_y + box_size - y <= 6);
                rgba[idx + 0] = edge ? 255 : 220;
                rgba[idx + 1] = edge ? 255 : static_cast<uint8_t>(160 + (((x ^ y) & 8) ? 60 : 0));
                rgba[idx + 2] = edge ? 255 : 240;
                rgba[idx + 3] = 255;
            } else {
                rgba[idx + 0] = bg_r;
                rgba[idx + 1] = bg_g;
                rgba[idx + 2] = bg_b;
                rgba[idx + 3] = 255;
            }
        }
    }
}

// Textured full-screen 3D-like scene that pans horizontally by `pan_x` pixels, plus a static top-left HUD.
void drawPanScene(std::vector<uint8_t> &rgba, int w, int h, int pan_x)
{
    rgba.resize(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t idx = (static_cast<size_t>(y) * w + x) * 4;
            // Static HUD banner
            if (x >= 40 && x < 180 && y >= 40 && y < 90) {
                rgba[idx + 0] = 245;
                rgba[idx + 1] = 235;
                rgba[idx + 2] = 50;
                rgba[idx + 3] = 255;
                continue;
            }
            const int wx = x - pan_x;
            // Rich multi-frequency pillars/buildings texture so pan creates high per-pixel SAD (~0.10-0.14)
            // while preserving global mean luma (like a real 3D camera pan!)
            const int tile_x = ((wx % 160) + 160) % 160;
            const int tile_y = ((y % 120) + 120) % 120;
            const bool pillar = (tile_x < 64);
            const bool window = pillar && (tile_x >= 16 && tile_x < 48 && tile_y >= 20 && tile_y < 60);
            uint8_t r = window ? 210 : (pillar ? 120 : 38);
            uint8_t g = window ? 205 : (pillar ? 125 : 46);
            uint8_t b = window ? 180 : (pillar ? 135 : 58);

            // Distinct landmark marker centered around wx = 900
            if (wx >= 840 && wx < 960 && y >= 460 && y < 580) {
                r = 255;
                g = 190;
                b = 90;
            }
            rgba[idx + 0] = r;
            rgba[idx + 1] = g;
            rgba[idx + 2] = b;
            rgba[idx + 3] = 255;
        }
    }
}

struct pl_frame makeInputFrame(pl_tex tex, int w, int h)
{
    struct pl_frame f = {};
    f.num_planes = 1;
    f.planes[0].texture = tex;
    f.planes[0].address_mode = PL_TEX_ADDRESS_CLAMP;
    f.planes[0].components = 4;
    f.planes[0].component_mapping[0] = 0;
    f.planes[0].component_mapping[1] = 1;
    f.planes[0].component_mapping[2] = 2;
    f.planes[0].component_mapping[3] = 3;
    f.repr = pl_color_repr_rgb;
    f.color = pl_color_space_srgb;
    f.crop = { 0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h) };
    return f;
}

bool uploadRgba8(pl_gpu gpu, pl_tex tex, const std::vector<uint8_t> &rgba)
{
    struct pl_tex_transfer_params tp = {};
    tp.tex = tex;
    tp.ptr = const_cast<uint8_t *>(rgba.data());
    return pl_tex_upload(gpu, &tp);
}

bool downloadOutFrame(pl_gpu gpu, pl_renderer rr, const struct pl_frame *out_frame,
                      pl_tex target_tex, int w, int h, std::vector<uint8_t> &out_rgba)
{
    struct pl_frame dst = makeInputFrame(target_tex, w, h);
    if (!pl_render_image(rr, out_frame, &dst, &pl_render_fast_params))
        return false;
    out_rgba.resize(static_cast<size_t>(w) * h * 4);
    struct pl_tex_transfer_params dp = {};
    dp.tex = target_tex;
    dp.ptr = out_rgba.data();
    return pl_tex_download(gpu, &dp);
}

double computeCentroidX(const std::vector<uint8_t> &rgba, int w, int h,
                        int x_min, int x_max, int y_min, int y_max,
                        uint8_t thresh, double &out_peak_val)
{
    double sum_wx = 0.0;
    double sum_w = 0.0;
    out_peak_val = 0.0;
    for (int y = y_min; y < y_max; ++y) {
        for (int x = x_min; x < x_max; ++x) {
            const size_t idx = (static_cast<size_t>(y) * w + x) * 4;
            const double val = static_cast<double>(rgba[idx + 0]);
            if (val > out_peak_val)
                out_peak_val = val;
            if (val > thresh) {
                sum_wx += val * x;
                sum_w += val;
            }
        }
    }
    return sum_w > 0.0 ? (sum_wx / sum_w) : -1.0;
}

} // namespace

int main()
{
    struct pl_log_params log_params = {};
    log_params.log_cb = pl_log_color;
    log_params.log_level = PL_LOG_ERR;
    pl_log log = pl_log_create(PL_API_VER, &log_params);

    struct pl_vk_inst_params inst_params = {};
    pl_vk_inst vk_inst = pl_vk_inst_create(log, &inst_params);
    if (!vk_inst) {
        std::fprintf(stderr, "FAIL: failed to create pl_vk_inst\n");
        pl_log_destroy(&log);
        return 1;
    }

    struct pl_vulkan_params vk_params = {};
    vk_params.instance = vk_inst->instance;
    vk_params.allow_software = true;
    pl_vulkan vk = pl_vulkan_create(log, &vk_params);
    if (!vk || !vk->gpu) {
        std::fprintf(stderr, "FAIL: failed to create pl_vulkan\n");
        pl_vk_inst_destroy(&vk_inst);
        pl_log_destroy(&log);
        return 1;
    }

    pl_gpu gpu = vk->gpu;
    const int W = 1920;
    const int H = 1080;
    pl_fmt rgba8 = pl_find_fmt(
        gpu, PL_FMT_UNORM, 4, 8, 0,
        static_cast<enum pl_fmt_caps>(
            PL_FMT_CAP_SAMPLEABLE | PL_FMT_CAP_LINEAR |
            PL_FMT_CAP_RENDERABLE | PL_FMT_CAP_HOST_READABLE));
    if (!rgba8) {
        std::fprintf(stderr, "FAIL: missing suitable RGBA8 format\n");
        pl_vulkan_destroy(&vk);
        pl_vk_inst_destroy(&vk_inst);
        pl_log_destroy(&log);
        return 1;
    }

    auto makeTex = [&](bool host_w, bool host_r, bool renderable) -> pl_tex {
        struct pl_tex_params tp = {};
        tp.w = W;
        tp.h = H;
        tp.format = rgba8;
        tp.sampleable = true;
        tp.host_writable = host_w;
        tp.host_readable = host_r;
        tp.renderable = renderable;
        return pl_tex_create(gpu, &tp);
    };

    int rc = 1;
    {
        pl_tex src_tex_a = makeTex(true, false, false);
        pl_tex src_tex_b = makeTex(true, false, false);
        pl_tex dst_tex = makeTex(false, true, true);
        pl_renderer rr = pl_renderer_create(log, gpu);
        if (!src_tex_a || !src_tex_b || !dst_tex || !rr) {
            std::fprintf(stderr, "FAIL: failed to allocate test textures/renderer\n");
            pl_renderer_destroy(&rr);
            pl_tex_destroy(gpu, &src_tex_a);
            pl_tex_destroy(gpu, &src_tex_b);
            pl_tex_destroy(gpu, &dst_tex);
            pl_vulkan_destroy(&vk);
            pl_vk_inst_destroy(&vk_inst);
            pl_log_destroy(&log);
            return 1;
        }

        C2Interpolator c2(log, gpu);
        auto init_stats = c2.stats();
        std::printf("GPU compute=%d supported=%d host_mapped_sad=%d\n",
                    gpu->glsl.compute ? 1 : 0,
                    init_stats.supported ? 1 : 0,
                    init_stats.host_mapped_sad ? 1 : 0);
        if (!c2.isSupported() || !init_stats.host_mapped_sad) {
            std::fprintf(stderr, "FAIL: expected C2 supported with host_mapped_sad=1\n");
            return 1;
        }

        std::vector<uint8_t> buf_a, buf_b, buf_c_cut, out_rgba;
        const int box_y = 480;
        const int box_size = 120;
        const int x_a = 400;
        const int x_b = 424;

        drawTestScene(buf_a, W, H, x_a, box_y, box_size, false);
        drawTestScene(buf_b, W, H, x_b, box_y, box_size, false);
        drawTestScene(buf_c_cut, W, H, 1200, 200, 140, true);

        uploadRgba8(gpu, src_tex_a, buf_a);
        uploadRgba8(gpu, src_tex_b, buf_b);
        struct pl_frame fa = makeInputFrame(src_tex_a, W, H);
        struct pl_frame fb = makeInputFrame(src_tex_b, W, H);
        struct pl_frame out_frame = {};
        bool interp = false;

        // --- Test 1: Object motion compensation at alpha = 0.50 ---
        c2.process(&fa, 1, 0.000, 0, true, &out_frame, &interp);
        c2.process(&fb, 2, 0.016667, 16667, false, &out_frame, &interp);
        pl_gpu_finish(gpu);
        // Resolve B at t=22727 (cold lead ~5000 us -> pair_start ~= 27727)
        c2.process(nullptr, 0, 0.0, 22727, false, &out_frame, &interp);
        // Synthesize midpoint at t = 27727 + 8333 = 36060
        c2.process(nullptr, 0, 0.0, 36060, false, &out_frame, &interp);
        pl_gpu_finish(gpu);

        auto s1 = c2.stats();
        std::printf("[Test 1] ME A->B: keys=%llu mean_sad=%.5f max_blk=%.5f alpha=%.3f active=%d interp=%d\n",
                    static_cast<unsigned long long>(s1.keyframes_promoted),
                    s1.last_mean_sad, s1.last_max_block_sad, s1.last_alpha,
                    s1.active_pair ? 1 : 0, interp ? 1 : 0);
        if (s1.keyframes_promoted != 2 || !s1.active_pair || !interp) {
            std::fprintf(stderr, "FAIL [Test 1]: expected keys=2 active=1 interp=1\n");
            return 1;
        }
        downloadOutFrame(gpu, rr, &out_frame, dst_tex, W, H, out_rgba);
        const double expected_x = (x_a + box_size * 0.5) + s1.last_alpha * (x_b - x_a);
        double peak_val = 0.0;
        const double measured_x = computeCentroidX(out_rgba, W, H, 200, W - 100, box_y + 10, box_y + box_size - 10, 150, peak_val);
        const double hud_r = out_rgba[(static_cast<size_t>(60) * W + 90) * 4 + 0];
        std::printf("[Test 1] Centroid at alpha=%.3f: expected=%.2f measured=%.2f peak_r=%.1f hud_r=%.1f\n",
                    s1.last_alpha, expected_x, measured_x, peak_val, hud_r);
        if (std::fabs(measured_x - expected_x) > 3.5 || peak_val < 200.0 || hud_r < 200.0) {
            std::fprintf(stderr, "FAIL [Test 1]: centroid or HUD accuracy check failed\n");
            return 1;
        }

        // --- Test 2: Full-screen fast 3D camera pan (+48 px) MUST NOT trigger scene cut ---
        c2.reset();
        std::vector<uint8_t> pan0, pan1;
        drawPanScene(pan0, W, H, 0);
        drawPanScene(pan1, W, H, 48); // +48 px pan (typical fast 30fps camera rotation)
        uploadRgba8(gpu, src_tex_a, pan0);
        uploadRgba8(gpu, src_tex_b, pan1);

        c2.process(&fa, 100, 0.000, 100000, true, &out_frame, &interp);
        c2.process(&fb, 101, 0.033333, 133333, false, &out_frame, &interp);
        pl_gpu_finish(gpu);
        c2.process(nullptr, 0, 0.0, 139393, false, &out_frame, &interp);
        // Cold lead for 33.33ms is 6000 us -> pair_start = 145393, midpoint at +16667 = 162060
        c2.process(nullptr, 0, 0.0, 162060, false, &out_frame, &interp);
        pl_gpu_finish(gpu);

        auto s_pan = c2.stats();
        downloadOutFrame(gpu, rr, &out_frame, dst_tex, W, H, out_rgba);
        double pan_peak = 0.0;
        const double pan_expected_x = 900.0 + s_pan.last_alpha * 48.0;
        const double pan_measured_x = computeCentroidX(out_rgba, W, H, 800, 1060, 475, 565, 225, pan_peak);
        const double pan_hud_r = out_rgba[(static_cast<size_t>(65) * W + 110) * 4 + 0];
        std::printf("[Test 2] Fast +48px Pan: mean_sad=%.5f luma_delta=%.5f scene_cut=%d interp=%d expected_x=%.2f measured_x=%.2f hud_r=%.1f\n",
                    s_pan.last_mean_sad, s_pan.last_luma_delta, s_pan.scene_cut ? 1 : 0, interp ? 1 : 0,
                    pan_expected_x, pan_measured_x, pan_hud_r);
        if (s_pan.scene_cut || !interp || std::fabs(pan_measured_x - pan_expected_x) > 4.0 || pan_hud_r < 210.0) {
            std::fprintf(stderr, "FAIL [Test 2]: fast 3D pan falsely triggered scene cut or missed motion\n");
            return 1;
        }

        // --- Test 3: 60fps -> 165Hz continuous 4-slot phase smoothness (ZERO freezes at 1.0!) ---
        c2.reset();
        uploadRgba8(gpu, src_tex_a, buf_a);
        uploadRgba8(gpu, src_tex_b, buf_b);
        const uint64_t vsync_us = 6061; // 165 Hz
        uint64_t sim_now = 1000000;
        uint64_t next_src_us = sim_now;
        uint64_t sig_id = 200;
        double pts_s = 0.0;
        int src_idx = 0;
        int steady_ticks = 0;
        int frozen_at_one = 0;
        int synthesized_count = 0;

        for (int tick = 0; tick < 45; ++tick) {
            const struct pl_frame *incoming = nullptr;
            uint64_t in_sig = 0;
            double in_pts = 0.0;
            if (sim_now >= next_src_us) {
                incoming = (src_idx % 2 == 0) ? &fa : &fb;
                in_sig = sig_id++;
                in_pts = pts_s;
                src_idx++;
                pts_s += 1.0 / 60.0;
                next_src_us += 16667;
            }
            c2.process(incoming, in_sig, in_pts, sim_now, tick == 0, &out_frame, &interp);
            pl_gpu_finish(gpu);
            auto st = c2.stats();
            if (tick >= 8) { // Steady state after cold start
                steady_ticks++;
                if (st.last_alpha >= 0.995f)
                    frozen_at_one++;
                if (interp)
                    synthesized_count++;
            }
            sim_now += vsync_us;
        }
        std::printf("[Test 3] 60->165Hz Smoothness (%d steady ticks): frozen_at_1.0=%d synthesized=%d (%.1f%%)\n",
                    steady_ticks, frozen_at_one, synthesized_count,
                    100.0 * synthesized_count / std::max(1, steady_ticks));
        if (frozen_at_one > 0 || synthesized_count < (steady_ticks * 85 / 100)) {
            std::fprintf(stderr, "FAIL [Test 3]: detected freeze-at-1.0 judder or low interpolation ratio!\n");
            return 1;
        }

        // --- Test 4: 30fps (A1, A2_dup, B1, B2_dup...) + 250ms static pause cadence stability ---
        c2.reset();
        std::vector<uint8_t> buf_a_noisy = buf_a;
        for (size_t i = 0; i < buf_a_noisy.size(); i += 17) {
            if (buf_a_noisy[i] > 2)
                buf_a_noisy[i] -= 1;
        }
        std::vector<uint8_t> buf_b_noisy = buf_b;
        for (size_t i = 0; i < buf_b_noisy.size(); i += 19) {
            if (buf_b_noisy[i] > 2)
                buf_b_noisy[i] -= 1;
        }
        sim_now = 2000000;
        next_src_us = sim_now;
        sig_id = 400;
        pts_s = 0.0;
        src_idx = 0;
        int steady_30_ticks = 0;
        int frozen_30 = 0;
        int synth_30 = 0;

        for (int tick = 0; tick < 60; ++tick) {
            const struct pl_frame *incoming = nullptr;
            uint64_t in_sig = 0;
            double in_pts = 0.0;
            if (sim_now >= next_src_us) {
                const int phase = src_idx % 4;
                if (phase == 0) {
                    uploadRgba8(gpu, src_tex_a, buf_a);
                    incoming = &fa;
                } else if (phase == 1) {
                    uploadRgba8(gpu, src_tex_a, buf_a_noisy);
                    incoming = &fa;
                } else if (phase == 2) {
                    uploadRgba8(gpu, src_tex_b, buf_b);
                    incoming = &fb;
                } else {
                    uploadRgba8(gpu, src_tex_b, buf_b_noisy);
                    incoming = &fb;
                }
                in_sig = sig_id++;
                in_pts = pts_s;
                src_idx++;
                pts_s += 1.0 / 60.0;
                next_src_us += 16667;
            }
            c2.process(incoming, in_sig, in_pts, sim_now, tick == 0, &out_frame, &interp);
            pl_gpu_finish(gpu);
            auto st = c2.stats();
            if (tick >= 12) {
                steady_30_ticks++;
                if (st.last_alpha >= 0.995f)
                    frozen_30++;
                if (interp)
                    synth_30++;
            }
            sim_now += vsync_us;
        }
        auto s30 = c2.stats();
        // Now simulate a 250 ms static pause followed by resumed motion: content_fps must stay ~30fps (no slow-mo bloat!)
        sim_now += 250000;
        pts_s += 0.250;
        uploadRgba8(gpu, src_tex_a, buf_a);
        c2.process(&fa, sig_id++, pts_s, sim_now, false, &out_frame, &interp);
        pl_gpu_finish(gpu);
        c2.process(nullptr, 0, 0.0, sim_now + vsync_us, false, &out_frame, &interp);
        pl_gpu_finish(gpu);
        auto s30_after_pause = c2.stats();

        std::printf("[Test 4] 30->165Hz Dedup (%d ticks): content_fps=%.2f (post_pause=%.2f) dups=%llu frozen_at_1.0=%d synth=%d (%.1f%%)\n",
                    steady_30_ticks, s30.content_fps, s30_after_pause.content_fps,
                    static_cast<unsigned long long>(s30.duplicates_skipped),
                    frozen_30, synth_30, 100.0 * synth_30 / std::max(1, steady_30_ticks));
        if (s30.duplicates_skipped < 6 || s30.content_fps < 28.0f || s30.content_fps > 32.0f ||
            s30_after_pause.content_fps < 28.0f || frozen_30 > 0) {
            std::fprintf(stderr, "FAIL [Test 4]: 30fps deduplication or cadence lock failed\n");
            return 1;
        }

        // --- Test 5: Hard Scene Cut Protection ---
        uploadRgba8(gpu, src_tex_a, buf_c_cut);
        sim_now += 33333;
        pts_s += 0.033333;
        c2.process(&fa, sig_id++, pts_s, sim_now, false, &out_frame, &interp);
        pl_gpu_finish(gpu);
        // Resolve cut & step across wrap
        c2.process(nullptr, 0, 0.0, sim_now + vsync_us, false, &out_frame, &interp);
        c2.process(nullptr, 0, 0.0, sim_now + 40000, false, &out_frame, &interp);
        pl_gpu_finish(gpu);
        auto s_cut = c2.stats();
        std::printf("[Test 5] Hard Scene Cut: scene_cuts=%llu mean_sad=%.5f luma_delta=%.5f active_cut=%d interp=%d\n",
                    static_cast<unsigned long long>(s_cut.scene_cuts),
                    s_cut.last_mean_sad, s_cut.last_luma_delta, s_cut.scene_cut ? 1 : 0, interp ? 1 : 0);
        if (s_cut.scene_cuts < 1 || !s_cut.scene_cut || interp) {
            std::fprintf(stderr, "FAIL [Test 5]: hard scene cut protection did not trigger\n");
            return 1;
        }

        // --- Benchmark: 30 ME pairs + 120 synth frames at 1080p ---
        c2.reset();
        uploadRgba8(gpu, src_tex_a, buf_a);
        uploadRgba8(gpu, src_tex_b, buf_b);
        c2.process(&fa, 900, 0.0, 5000000, true, &out_frame, &interp);
        pl_gpu_finish(gpu);

        const auto t0 = std::chrono::steady_clock::now();
        uint64_t bench_sig = 901;
        uint64_t bench_us = 5016667;
        double bench_pts = 0.016667;
        const int kPairs = 30;
        for (int i = 0; i < kPairs; ++i) {
            const struct pl_frame *src = (i % 2 == 0) ? &fb : &fa;
            c2.process(src, bench_sig++, bench_pts, bench_us, false, &out_frame, &interp);
            for (int k = 1; k <= 4; ++k) {
                c2.process(nullptr, 0, 0.0, bench_us + static_cast<uint64_t>(k * 3500), false, &out_frame, &interp);
            }
            bench_us += 16667;
            bench_pts += 0.016667;
        }
        pl_gpu_finish(gpu);
        const auto t1 = std::chrono::steady_clock::now();
        const double total_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        std::printf("[Bench] 1080p (%d pairs + %d synths = %d outputs): %.2f ms total (%.3f ms avg/output)\n",
                    kPairs, kPairs * 4, kPairs * 5, total_ms, total_ms / (kPairs * 5));

        pl_renderer_destroy(&rr);
        pl_tex_destroy(gpu, &src_tex_a);
        pl_tex_destroy(gpu, &src_tex_b);
        pl_tex_destroy(gpu, &dst_tex);
        rc = 0;
    }

    pl_vulkan_destroy(&vk);
    pl_vk_inst_destroy(&vk_inst);
    pl_log_destroy(&log);
    if (rc == 0)
        std::printf("ALL C2 INTERPOLATOR TESTS PASSED!\n");
    return rc;
}
