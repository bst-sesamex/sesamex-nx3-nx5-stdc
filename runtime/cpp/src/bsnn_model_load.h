#ifndef __BSNN_MODEL_LOAD__
#define __BSNN_MODEL_LOAD__

#include <bsnn.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <iostream>
#include <limits>
#include <string>
#include <sys/stat.h>
#include <utility>
#include "tensor_layout.h"

class BSNN_MODEL {
public:
    explicit BSNN_MODEL(const std::string& model_path, uint32_t batch_size = 1) {
        InitModel(model_path, batch_size);
    }

    ~BSNN_MODEL() { ReleaseModel(); }
    BSNN_MODEL(const BSNN_MODEL&) = delete;
    BSNN_MODEL& operator=(const BSNN_MODEL&) = delete;

    bool InitModel(const std::string& model_path, uint32_t batch_size = 1) {
        ReleaseModel();
        error_.clear();
        if (batch_size != 1) return fail("This STDC demo only supports batch 1");
        std::string meta_path;
        auto has_meta_ext = [](const std::string& name) {
            return name.size() > 5 && name.compare(name.size() - 5, 5, ".meta") == 0;
        };
        struct stat st{};
        if (stat(model_path.c_str(), &st) == 0) {
            if (S_ISREG(st.st_mode) && has_meta_ext(model_path)) {
                meta_path = model_path;
            } else if (S_ISDIR(st.st_mode)) {
                DIR* dir = opendir(model_path.c_str());
                if (dir == nullptr) {
                    return fail(std::string("Cannot open directory ") + model_path + ": " + std::strerror(errno));
                }
                std::string prefix = model_path;
                if (!prefix.empty() && prefix.back() != '/') prefix.push_back('/');
                struct dirent* entry = nullptr;
                while ((entry = readdir(dir)) != nullptr) {
                    const std::string name(entry->d_name);
                    if (name == "." || name == ".." || !has_meta_ext(name)) continue;
                    const std::string full = prefix + name;
                    struct stat est{};
                    if (stat(full.c_str(), &est) != 0 || !S_ISREG(est.st_mode)) continue;
                    if (!meta_path.empty()) {
                        closedir(dir);
                        return fail("Multiple .meta files; specify one explicitly: " + model_path);
                    }
                    meta_path = full;
                }
                closedir(dir);
            }
        }
        if (meta_path.empty()) return fail("No .meta model found: " + model_path);

        BSNN_RET status = bsnn_init(&context_, meta_path.c_str(), 0, 0, BSNN_CORE_MASK_AUTO);
        if (status != BSNN_SUCCESS || context_ == nullptr) return fail("bsnn_init", status);
        uint32_t batch = 0, input_count = 0, output_count = 0;
        status = bsnn_query(context_, BSNN_QUERY_MODEL_BATCH_SIZE, &batch, sizeof(batch));
        if (status != BSNN_SUCCESS || batch != 1) return fail("Expected model batch 1", status);
        status = bsnn_query(context_, BSNN_QUERY_MODEL_INPUTS_NUMS, &input_count, sizeof(input_count));
        if (status == BSNN_SUCCESS)
            status = bsnn_query(context_, BSNN_QUERY_MODEL_OUTPUTS_NUMS, &output_count, sizeof(output_count));
        if (status != BSNN_SUCCESS || input_count != 1 || output_count != 1)
            return fail("Expected one input and one output tensor", status);
        status = bsnn_query(context_, BSNN_QUERY_MODEL_INPUTS_ATTR, &input_attr_, sizeof(input_attr_));
        if (status == BSNN_SUCCESS)
            status = bsnn_query(context_, BSNN_QUERY_MODEL_OUTPUTS_ATTR, &output_attr_, sizeof(output_attr_));
        if (status != BSNN_SUCCESS) return fail("Query tensor attributes", status);
        print_attr("input", input_attr_);
        print_attr("output", output_attr_);
        if (input_attr_.dtype != BSNN_TENSOR_UINT8 || input_attr_.ctype != BSNN_TENSOR_RGB888P ||
            output_attr_.dtype != BSNN_TENSOR_INT8 || output_attr_.ctype != BSNN_TENSOR_DEFAULT)
            return fail("Expected RGB888P UINT8 input and DEFAULT INT8 output");
        if (!make_layout(input_attr_, 3, input_layout_, "input") ||
            !make_layout(output_attr_, 19, output_layout_, "output")) return fail(error_);
        if (input_attr_.quant != nullptr && input_attr_.quant->quantized &&
            (input_attr_.quant->channel_count != 1 ||
             input_attr_.quant->quant_infos[0].scale != 1.0f ||
             input_attr_.quant->quant_infos[0].zero_point != 0))
            return fail("Input must accept raw RGB UINT8 bytes; normalization belongs in the compiled model");
        const bsnn_quant_attr* quant = output_attr_.quant;
        if (quant == nullptr || !quant->quantized || quant->channel_count != 1)
            return fail("Output requires per-tensor INT8 quantization");
        output_scale_ = quant->quant_infos[0].scale;
        output_zero_point_ = quant->quant_infos[0].zero_point;
        if (!std::isfinite(output_scale_) || output_scale_ <= 0.0f ||
            output_zero_point_ < -128 || output_zero_point_ > 127)
            return fail("Invalid INT8 output scale/zero point");
        status = bsnn_query(context_, BSNN_QUERY_TASK_COUNT, &task_count_, sizeof(task_count_));
        if (status != BSNN_SUCCESS || task_count_ < 1) return fail("Query model task count", status);

        input_memory_ = bsnn_mem_create(context_, input_attr_.size);
        output_memory_ = bsnn_mem_create(context_, output_attr_.size);
        if (input_memory_ == nullptr || output_memory_ == nullptr ||
            input_memory_->va == nullptr || output_memory_->va == nullptr ||
            input_memory_->size < input_attr_.size || output_memory_->size < output_attr_.size)
            return fail("Failed to allocate sufficient input/output memory");
        status = bsnn_set_input_mem(context_, input_attr_.id, 0, input_memory_);
        if (status == BSNN_SUCCESS)
            status = bsnn_set_output_mem(context_, output_attr_.id, 0, output_memory_);
        if (status != BSNN_SUCCESS) return fail("Bind input/output memory", status);
        // Acquire only after binding. These buffers stay bound for this context.
        dataunit_ = bsnn_get_dataunit(context_);
        if (dataunit_ == nullptr) return fail("bsnn_get_dataunit failed");
        initialized_ = true;
        bsnn_sdk_version version{};
        if (bsnn_query(context_, BSNN_QUERY_SDK_VERSION, &version, sizeof(version)) == BSNN_SUCCESS) {
            std::cout << "BSNN so: " << std::string(version.so_version, strnlen(version.so_version, sizeof(version.so_version)))
                      << "\nBSNN ko: " << std::string(version.ko_version, strnlen(version.ko_version, sizeof(version.ko_version)))
                      << "\nBSNN fw: " << std::string(version.fw_version, strnlen(version.fw_version, sizeof(version.fw_version))) << '\n';
        }
        std::cout << "Loaded " << meta_path << ", tasks=" << task_count_
                  << ", output scale=" << output_scale_ << ", zero_point=" << output_zero_point_ << '\n';
        return true;
    }

    bool Run(const uint8_t* input, size_t size) {
        output_ready_ = false;
        error_.clear();
        if (!initialized_) { error_ = "BSNN model is not initialized; reload after a runtime failure"; return false; }
        run_log("input pack begin");
        if (!stdc::pack_input(input, size, static_cast<uint8_t*>(input_memory_->va),
                              input_attr_.size, input_layout_, error_)) return false;
        run_log("input pack done");
        run_log("input sync to device begin");
        BSNN_RET status = bsnn_mem_sync(context_, input_memory_, BSNN_MEM_SYNC_TO_DEVICE);
        run_log_status("input sync to device done", status);
        if (status != BSNN_SUCCESS) return run_failure("Sync input", status);
        for (int task = 0; task < task_count_; ++task) {
            bsnn_infer infer{};
            infer.non_block = 1;
            infer.timeout_ms = 5000;
            infer.dataunit = dataunit_;
            infer.task_id = task;
            run_log_task("bsnn_run begin", task);
            status = bsnn_run(context_, &infer);
            run_log_task_status("bsnn_run returned", task, status);
            if (status == BSNN_SUCCESS) {
                run_log_task("bsnn_wait begin", task);
                status = bsnn_wait(context_, &infer);
                run_log_task_status("bsnn_wait returned", task, status);
            }
            if (status != BSNN_SUCCESS) return run_failure("Run/wait task " + std::to_string(task), status);
        }
        run_log("output sync from device begin");
        status = bsnn_mem_sync(context_, output_memory_, BSNN_MEM_SYNC_FROM_DEVICE);
        run_log_status("output sync from device done", status);
        if (status != BSNN_SUCCESS) return run_failure("Sync output", status);
        output_ready_ = true;
        run_log("run complete");
        return true;
    }

    stdc::OutputView GetOutput() const {
        if (!output_ready_) return {};
        return {static_cast<const int8_t*>(output_memory_->va), output_layout_, output_scale_, output_zero_point_};
    }
    bool ReleaseOutputBuffer() { output_ready_ = false; return true; }
    bool IsInitialized() const { return initialized_; }
    const std::string& GetError() const { return error_; }
    const stdc::TensorLayout& GetInputLayout() const { return input_layout_; }
    const stdc::TensorLayout& GetOutputLayout() const { return output_layout_; }

    void ReleaseModel() {
        output_ready_ = false;
        initialized_ = false;
        if (context_ != nullptr) {
            if (dataunit_ != nullptr) {
                cleanup_status("bsnn_put_dataunit", bsnn_put_dataunit(context_, dataunit_));
                dataunit_ = nullptr;
            }
            if (input_memory_ != nullptr) {
                cleanup_status("bsnn_mem_destroy(input)", bsnn_mem_destroy(context_, input_memory_));
                input_memory_ = nullptr;
            }
            if (output_memory_ != nullptr) {
                cleanup_status("bsnn_mem_destroy(output)", bsnn_mem_destroy(context_, output_memory_));
                output_memory_ = nullptr;
            }
            cleanup_status("bsnn_deinit", bsnn_deinit(context_));
            context_ = nullptr;
        }
        input_attr_ = {};
        output_attr_ = {};
        input_layout_ = {};
        output_layout_ = {};
        task_count_ = 0;
        output_scale_ = 0.0f;
        output_zero_point_ = 0;
    }

private:
    static void run_log(const char* message) {
        (void)message;
    }
    static void run_log_status(const char* message, BSNN_RET status) {
        (void)message;
        (void)status;
    }
    static void run_log_task(const char* message, int task) {
        (void)message;
        (void)task;
    }
    static void run_log_task_status(const char* message, int task, BSNN_RET status) {
        (void)message;
        (void)task;
        (void)status;
    }

    bool make_layout(const bsnn_tensor_attr& attr, size_t channels,
                     stdc::TensorLayout& layout, const char* label) {
        const bool bad_order = attr.dorder != BSNN_TENSOR_NCHW;
        const bool bad_dims = attr.dims_size < 3 || attr.dims_size > BSNN_TENSOR_MAX_DIMENSIONS;
        // Some BSNN 1.0.9 A1000 runtimes leave the convenience batch_size
        // field at zero even though the fourth dimension is one.  Use the
        // explicit dimension as the fallback, but still reject real batches.
        const int effective_batch = attr.batch_size != 0
                                        ? attr.batch_size
                                        : (attr.dims_size > 3 ? static_cast<int>(attr.dims[3]) : 0);
        const bool bad_batch = effective_batch != 1;
        const bool bad_channels = attr.dims_size < 3 || attr.dims[2] != channels;
        const bool bad_transform = attr.transform != nullptr;
        const bool bad_tile = attr.tile != nullptr &&
                              (attr.tile->sharding_count != 0 || attr.tile->interleave_mode != 0);
        if (bad_order || bad_dims || bad_batch || bad_channels || bad_transform || bad_tile) {
            std::cerr << "[DIAG] rejected " << label << " layout:"
                      << " order=" << attr.dorder << " (expected " << BSNN_TENSOR_NCHW << ")"
                      << " dims_size=" << attr.dims_size
                      << " batch_size=" << attr.batch_size
                      << " effective_batch=" << effective_batch
                      << " channels=" << (attr.dims_size >= 3 ? attr.dims[2] : 0)
                      << " expected_channels=" << channels
                      << " transform=" << (attr.transform ? "present" : "null")
                      << " tile=" << (attr.tile ? "present" : "null");
            if (attr.tile) {
                std::cerr << "{sharding_count=" << attr.tile->sharding_count
                          << ", interleave_mode=" << attr.tile->interleave_mode << "}";
            }
            std::cerr << "\n";
            error_ = "Unsupported tensor order, channels, batch or tiled/transformed layout";
            return false;
        }
        for (int i = 3; i < attr.dims_size; ++i) {
            if (attr.dims[i] != 1 || attr.pitches[i] > 1) {
                error_ = "Only single-batch WHD tensors are supported";
                return false;
            }
        }
        for (int i = 0; i < 3; ++i) {
            if (attr.dims[i] > static_cast<uint32_t>(std::numeric_limits<int>::max())) {
                error_ = "Tensor dimensions exceed OpenCV limits";
                return false;
            }
        }
        return stdc::make_planar_layout(attr.dims[0], attr.dims[1], attr.dims[2],
                                        attr.pitches[0], attr.pitches[1], attr.pitches[2],
                                        attr.size, layout, error_);
    }
    bool fail(std::string message) {
        error_ = std::move(message);
        ReleaseModel();
        return false;
    }
    bool fail(const std::string& operation, BSNN_RET status) {
        return fail(operation + " (status " + std::to_string(status) + ")");
    }
    bool run_failure(const std::string& operation, BSNN_RET status) {
        error_ = operation + " (status " + std::to_string(status) + ")";
        // A failed submit/wait may leave runtime state uncertain; do not reuse it.
        initialized_ = false;
        return false;
    }
    static void cleanup_status(const char* operation, BSNN_RET status) {
        if (status != BSNN_SUCCESS) std::cerr << operation << " failed: " << status << '\n';
    }
    static void print_attr(const char* label, const bsnn_tensor_attr& attr) {
        std::cout << label << " dtype=" << attr.dtype << " ctype=" << attr.ctype
                  << " dorder=" << attr.dorder << " bytes=" << attr.size
                  << " batch_size=" << attr.batch_size
                  << " transform=" << (attr.transform ? "present" : "null")
                  << " tile=" << (attr.tile ? "present" : "null") << " dims=[";
        for (int i = 0; i < attr.dims_size && i < BSNN_TENSOR_MAX_DIMENSIONS; ++i)
            std::cout << (i ? "," : "") << attr.dims[i];
        std::cout << "] pitches=[";
        for (int i = 0; i < attr.dims_size && i < BSNN_TENSOR_MAX_PITCHES; ++i)
            std::cout << (i ? "," : "") << attr.pitches[i];
        std::cout << "]";
        if (attr.tile) {
            std::cout << " tile_info={sharding_count=" << attr.tile->sharding_count
                      << ",interleave_mode=" << attr.tile->interleave_mode << "}";
        }
        std::cout << "\n";
    }

    BSNN_CTX context_ = nullptr;
    BSNN_DATAUNIT dataunit_ = nullptr;
    BSNN_MEM input_memory_ = nullptr;
    BSNN_MEM output_memory_ = nullptr;
    bsnn_tensor_attr input_attr_{};
    bsnn_tensor_attr output_attr_{};
    stdc::TensorLayout input_layout_;
    stdc::TensorLayout output_layout_;
    bool initialized_ = false;
    bool output_ready_ = false;
    int task_count_ = 0;
    float output_scale_ = 0.0f;
    int output_zero_point_ = 0;
    std::string error_;
};

#endif
