#ifndef STDC_TENSOR_LAYOUT_H
#define STDC_TENSOR_LAYOUT_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <vector>
#if defined(__ARM_NEON) || defined(__aarch64__)
#include <arm_neon.h>
#endif

namespace stdc {

// BSNN WHD metadata describes planar storage: pitches are padded extents,
// not byte strides. This demo only accepts one-byte planar tensors, batch 1.
struct TensorLayout {
    size_t width = 0;
    size_t height = 0;
    size_t channels = 0;
    size_t row_stride = 0;
    size_t plane_stride = 0;
    size_t storage_size = 0;
    size_t logical_size = 0;
};

struct OutputView {
    const int8_t* data = nullptr;
    TensorLayout layout;
    float scale = 0.0f;
    int zero_point = 0;
};

inline bool checked_product(size_t a, size_t b, size_t& result) {
    if (b != 0 && a > std::numeric_limits<size_t>::max() / b) return false;
    result = a * b;
    return true;
}

inline bool make_planar_layout(size_t width, size_t height, size_t channels,
                               size_t padded_width, size_t padded_height,
                               size_t padded_channels, size_t capacity,
                               TensorLayout& layout, std::string& error) {
    layout = {};
    if (width == 0 || height == 0 || channels == 0 ||
        padded_width < width || padded_height < height || padded_channels < channels) {
        error = "Invalid tensor dimensions or padded extents";
        return false;
    }
    size_t plane_stride = 0, storage_size = 0, pixels = 0, logical_size = 0;
    if (!checked_product(padded_width, padded_height, plane_stride) ||
        !checked_product(plane_stride, padded_channels, storage_size) ||
        !checked_product(width, height, pixels) ||
        !checked_product(pixels, channels, logical_size) || storage_size > capacity) {
        error = "Tensor pitch overflows or exceeds the runtime buffer capacity";
        return false;
    }
    layout = {width, height, channels, padded_width, plane_stride, capacity, logical_size};
    return true;
}

inline bool valid_layout(const TensorLayout& layout) {
    size_t min_plane = 0, required = 0, pixels = 0, logical = 0;
    return layout.width != 0 && layout.height != 0 && layout.channels != 0 &&
           layout.row_stride >= layout.width &&
           checked_product(layout.row_stride, layout.height, min_plane) &&
           layout.plane_stride >= min_plane &&
           checked_product(layout.plane_stride, layout.channels, required) &&
           required <= layout.storage_size &&
           checked_product(layout.width, layout.height, pixels) &&
           checked_product(pixels, layout.channels, logical) && logical == layout.logical_size;
}

inline bool pack_input(const uint8_t* source, size_t source_size,
                       uint8_t* destination, size_t destination_size,
                       const TensorLayout& layout, std::string& error) {
    if (!valid_layout(layout) || source == nullptr || destination == nullptr ||
        source_size != layout.logical_size || destination_size < layout.storage_size) {
        error = "Invalid input layout, pointer or buffer size";
        return false;
    }
    std::memset(destination, 0, layout.storage_size);
    for (size_t c = 0; c < layout.channels; ++c) {
        for (size_t y = 0; y < layout.height; ++y) {
            std::memcpy(destination + c * layout.plane_stride + y * layout.row_stride,
                        source + (c * layout.height + y) * layout.width, layout.width);
        }
    }
    return true;
}

inline bool segmentation_argmax(const OutputView& output, std::vector<uint8_t>& mask,
                                std::vector<int>& counts, double& mean_score,
                                std::string& error) {
    const TensorLayout& layout = output.layout;
    if (output.data == nullptr || !valid_layout(layout) || layout.channels != 19 ||
        !std::isfinite(output.scale) || output.scale <= 0.0f ||
        output.zero_point < -128 || output.zero_point > 127 ||
        layout.width * layout.height > static_cast<size_t>(std::numeric_limits<int>::max())) {
        error = "Expected a valid planar INT8 19-class output with per-tensor quantization";
        return false;
    }
    const size_t pixels = layout.width * layout.height;
    mask.assign(pixels, 0);
    counts.assign(layout.channels, 0);
    int64_t sum = 0;
    for (size_t y = 0; y < layout.height; ++y) {
        size_t x = 0;
        const size_t row_off = y * layout.row_stride;
        uint8_t* m_row = mask.data() + y * layout.width;
#if defined(__ARM_NEON) || defined(__aarch64__)
        int32x4_t v_sum32 = vdupq_n_s32(0);
        for (; x + 16 <= layout.width; x += 16) {
            const size_t off = row_off + x;
            int8x16_t best_v = vld1q_s8(output.data + off);
            uint8x16_t best_c = vdupq_n_u8(0);
            for (size_t c = 1; c < layout.channels; ++c) {
                int8x16_t val = vld1q_s8(output.data + c * layout.plane_stride + off);
                uint8x16_t gt = vcgtq_s8(val, best_v);
                best_v = vbslq_s8(gt, val, best_v);
                best_c = vbslq_u8(gt, vdupq_n_u8(static_cast<uint8_t>(c)), best_c);
            }
            vst1q_u8(m_row + x, best_c);
            v_sum32 = vpadalq_s16(v_sum32, vpaddlq_s8(best_v));
            uint8_t lbls[16];
            vst1q_u8(lbls, best_c);
            for (int k = 0; k < 16; ++k) ++counts[lbls[k]];
        }
        sum += vaddvq_s32(v_sum32);
#endif
        for (; x < layout.width; ++x) {
            const size_t offset = row_off + x;
            int best = output.data[offset];
            uint8_t label = 0;
            for (size_t c = 1; c < layout.channels; ++c) {
                const int value = output.data[c * layout.plane_stride + offset];
                if (value > best) {
                    best = value;
                    label = static_cast<uint8_t>(c);
                }
            }
            m_row[x] = label;
            ++counts[label];
            sum += best;
        }
    }
    // This is a mean winning logit, not a softmax confidence probability.
    mean_score = (static_cast<double>(sum) / pixels - output.zero_point) * output.scale;
    return true;
}

} // namespace stdc
#endif
