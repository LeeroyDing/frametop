// Pluggable 96x96 crop encoder boundary for UmeTrack / Meta DPE split models.
//
// In split mode, ~95% of UmeTrack's FLOPs live in the 96x96 -> C x H x W image backbone:
//   UmeTrack public: [N, 1, 96, 96] -> [N, 72, 6, 6] (ResNet backbone + 1x1 projection)
//   Meta DPE V32:    [N, 1, 96, 96] -> [N, 60, 4, 4] (EncV32)
//
// Phase 1 runs OrtCropEncoder on CPU via ONNX Runtime.
// Phase 2 adds NpuCropEncoder talking to an ft-npud UmeTrack encoder socket with automatic
// fallback to OrtCropEncoder whenever the NPU daemon is unavailable or fails a request.
#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "backends/ort_session.h"

namespace fht::umetrack {

class CropEncoder {
public:
    virtual ~CropEncoder() = default;
    virtual std::string backend_name() const = 0;
    virtual int feat_channels() const = 0;
    virtual int feat_hw() const = 0;
    // crops: N * 96 * 96 floats in [0, 1] (NCHW: [N, 1, 96, 96]).
    // out_feats: filled with N * C * H * W floats ([N, C, H, W]).
    virtual bool encode(const float* crops, int n_crops, std::vector<float>& out_feats, std::string& error) = 0;
    // Called when the tracker parks so a single-client NPU daemon is released cleanly.
    virtual void release() {}
    virtual std::string status_summary() const { return backend_name(); }
};

// CPU encoder backed by an ONNX Runtime session (e.g. umetrack_enc_int8.onnx or umetrack_enc.onnx).
class OrtCropEncoder : public CropEncoder {
public:
    bool load(const std::string& path, int threads, std::string& error);
    std::string backend_name() const override { return name_; }
    int feat_channels() const override { return channels_; }
    int feat_hw() const override { return hw_; }
    bool encode(const float* crops, int n_crops, std::vector<float>& out_feats, std::string& error) override;

private:
    OrtSession sess_;
    std::string name_ = "ort-cpu";
    int channels_ = 72;
    int hw_ = 6;
};

// Phase 2 Hexagon NPU encoder client over the ft-npud SOCK_SEQPACKET + sealed-memfd protocol
// (protocol: npu/app/npud/ume_serve.py). Automatically falls back to `fallback` (OrtCropEncoder)
// when the daemon is not running, busy, or fails a request, retrying periodically.
class NpuCropEncoder : public CropEncoder {
public:
    static constexpr uint32_t kMagic = 0x554D4531u;   // "UME1"
    static constexpr int kCrop = 96;
    static constexpr int kMaxCrops = 4;
    static constexpr size_t kHeader = 64;
    static constexpr size_t kCropsOff = 4096;
    static constexpr size_t kCropBytes = kCrop * kCrop;   // u8 gray [0..255]
    static constexpr size_t kOutsOff = kCropsOff + kMaxCrops * kCropBytes;

    NpuCropEncoder(std::string dir, std::shared_ptr<CropEncoder> fallback);
    ~NpuCropEncoder() override;

    std::string backend_name() const override { return connected() ? "npu-hmx" : fallback_->backend_name(); }
    int feat_channels() const override { return fallback_->feat_channels(); }
    int feat_hw() const override { return fallback_->feat_hw(); }
    bool encode(const float* crops, int n_crops, std::vector<float>& out_feats, std::string& error) override;
    void release() override;
    std::string status_summary() const override;

    bool connected() const { return sock_ >= 0; }
    int npu_calls() const { return npu_calls_; }
    int cpu_fallbacks() const { return cpu_fallbacks_; }
    const std::string& last_error() const { return last_err_; }

private:
    bool try_connect();
    void close_conn();

    std::string dir_;
    std::shared_ptr<CropEncoder> fallback_;
    int sock_ = -1;
    uint8_t* shm_ = nullptr;
    size_t shm_bytes_ = 0;
    size_t out_floats_per_crop_ = 0;
    std::chrono::steady_clock::time_point last_try_{};
    int npu_calls_ = 0;
    int cpu_fallbacks_ = 0;
    double npu_ms_sum_ = 0.0;
    std::string last_err_;
};

}  // namespace fht::umetrack
