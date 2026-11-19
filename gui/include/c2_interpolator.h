/*
 * This file is part of chiaki-ng.
 *
 * chiaki-ng is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 */

#ifndef CHIAKI_C2_INTERPOLATOR_H
#define CHIAKI_C2_INTERPOLATOR_H

#include <cstdint>
#include <libplacebo/dispatch.h>
#include <libplacebo/gpu.h>
#include <libplacebo/log.h>
#include <libplacebo/renderer.h>

class C2Interpolator
{
public:
    struct Stats {
        bool supported = false;
        bool host_mapped_sad = false;
        bool active_pair = false;
        bool scene_cut = false;
        float content_fps = 0.0f;
        float last_mean_sad = 0.0f;
        float last_max_block_sad = 0.0f;
        float last_luma_delta = 0.0f;
        float last_alpha = 0.0f;
        uint64_t keyframes_promoted = 0;
        uint64_t duplicates_skipped = 0;
        uint64_t scene_cuts = 0;
        uint64_t frames_synthesized = 0;
    };

    // Thresholds for perceptual-space [0..1] RGBA16F luma SAD on 1/16 pyramid
    static constexpr float kDuplicateMeanSadThresh = 0.0032f;
    static constexpr float kDuplicateMaxBlockSadThresh = 0.022f;
    static constexpr float kSceneCutMeanSadThresh = 0.28f;
    static constexpr float kSceneCutLumaSadThresh = 0.15f;
    static constexpr float kSceneCutLumaDeltaThresh = 0.075f;

    C2Interpolator(pl_log log, pl_gpu gpu);
    ~C2Interpolator();

    C2Interpolator(const C2Interpolator &) = delete;
    C2Interpolator &operator=(const C2Interpolator &) = delete;

    bool isSupported() const { return supported_; }

    // Clears frame history and pending async detections (call on disconnect, reset, or seek).
    void reset();

    // Processes an incoming queue frame (if `newest_sig != last_ingested_sig`) and produces the
    // display-timed motion-compensated frame for `now_us` into `*out_frame`.
    // Textures referenced by `*out_frame` stay valid until the next process()/reset()/destruction.
    bool process(const struct pl_frame *newest_src,
                 uint64_t newest_sig,
                 double newest_pts_s,
                 uint64_t now_us,
                 bool queue_reset_seen,
                 struct pl_frame *out_frame,
                 bool *out_interpolated = nullptr);

    Stats stats() const { return stats_; }

private:
    struct FrameSlot {
        pl_tex full = nullptr; // src_w x src_h, RGBA16F perceptual normalized RGB
        pl_tex pyr0 = nullptr; // 1/4: (Y, dY/dx, dY/dy, spread)
        pl_tex pyr1 = nullptr; // 1/8
        pl_tex pyr2 = nullptr; // 1/16
    };

    struct KeyMeta {
        double pts_s = 0.0;
        uint64_t arrival_us = 0;
        struct pl_color_space color = {};
        pl_rect2df src_crop = {};
        bool scene_cut = false;
        double pair_dt_us = 0.0;
    };

    bool initGpuResources();
    bool ensureDimensions(int w, int h);
    void destroyDimensions();

    bool normalizeSourceFrame(const struct pl_frame *src, int slot_idx);
    bool buildPyramid(int slot_idx);
    bool dispatchSadCheck(int stage_slot, int ref_slot);
    bool resolvePendingStage(uint64_t now_us, bool blocking);
    void updateCadenceInterval(double dt_us);
    bool advanceToQueuedNext(uint64_t now_us, bool force_catchup);
    bool runMotionEstimation();
    bool runSynthesis(float alpha);

    pl_log log_ = nullptr;
    pl_gpu gpu_ = nullptr;
    pl_dispatch dp_ = nullptr;
    pl_renderer prep_renderer_ = nullptr;
    pl_fmt fmt_frame_ = nullptr;
    pl_fmt fmt_flow_ = nullptr;
    pl_buf sad_dev_buf_ = nullptr;
    pl_buf sad_host_buf_ = nullptr;

    bool supported_ = false;
    int src_w_ = 0;
    int src_h_ = 0;
    int w0_ = 0, h0_ = 0;
    int w1_ = 0, h1_ = 0;
    int w2_ = 0, h2_ = 0;

    // 4-slot zero-copy ring:
    // prev_idx_  -> curr_idx_ : active display interpolation pair
    // next_idx_               : pre-validated next unique keyframe ready for seamless wrap
    // stage_idx_              : incoming stream frame undergoing async SAD deduplication
    FrameSlot slots_[4] = {};
    int prev_idx_ = 0;
    int curr_idx_ = 1;
    int next_idx_ = 2;
    int stage_idx_ = 3;

    pl_tex flow_l2_ = nullptr;
    pl_tex flow_l1_ = nullptr;
    pl_tex flow_l0_ = nullptr;
    pl_tex flow_smooth_ = nullptr;
    pl_tex out_tex_ = nullptr;

    KeyMeta prev_meta_ = {};
    KeyMeta curr_meta_ = {};
    KeyMeta next_meta_ = {};
    KeyMeta pending_meta_ = {};

    bool has_curr_ = false;
    bool has_prev_ = false;
    bool has_next_ = false;
    bool scene_cut_ = false;
    bool has_valid_flow_ = false;
    bool force_next_keyframe_ = false;
    bool pair_timer_valid_ = false;
    bool cadence_initialized_ = false;

    bool pending_stage_ = false;
    uint64_t pending_sig_ = 0;
    bool pending_force_keyframe_ = false;

    uint64_t last_ingested_sig_ = 0;
    uint64_t pair_start_us_ = 0;
    double ema_interval_us_ = 16666.7;

    Stats stats_ = {};
};

#endif // CHIAKI_C2_INTERPOLATOR_H
