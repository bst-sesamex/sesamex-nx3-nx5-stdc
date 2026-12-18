/*******************************************************************************
 * Copyright(c) Black Sesame Technologies Inc., All right reserved.
 *
 * No part of this file may be distributed, duplicated or transmitted in any
 *form or by any means, without prior consent of Black Sesame Technologies Inc.
 *
 * This file is  property. It contains BST's trade secret, proprietary
 * and confidential information.
 *Name  :yolov5m
 *Function:instance run and test FPS 
 *Author:seahu.dong
 *Date  : 2022.08.04
 *********************************************************************************/

#include <iostream>
#include <opencv2/opencv.hpp>
#include "bsnn_model_load.h"
//#include "drmshow.h"
#include "image_process.h"
#include <string.h>
#include <string>
#include <fstream>
#include <chrono>
#include <algorithm>
#include <cctype>
#if defined(__ARM_NEON) || defined(__aarch64__)
#include <arm_neon.h>
#endif
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include "video.h"

using namespace std;

// 读取CHW格式的uint8 bin文件并转换为cv::Mat (BGR格式)
cv::Mat loadCHWBinToMat(const std::string& filename, int channels, int height, int width) {
    std::ifstream file(filename, std::ios::binary);
    if (!file.is_open()) {
        std::cerr << "Cannot open bin file: " << filename << std::endl;
        return cv::Mat();
    }

    const size_t expected_size = static_cast<size_t>(channels) * height * width;
    std::vector<uint8_t> chw_data(expected_size);
    file.read(reinterpret_cast<char*>(chw_data.data()), expected_size);
    if (!file) {
        std::cerr << "Error reading bin file (expected " << expected_size << " bytes): " << filename << std::endl;
        return cv::Mat();
    }
    if (file.peek() != std::char_traits<char>::eof()) {
        std::cerr << "Unexpected extra bytes; -bin requires exactly " << expected_size
                  << " raw UINT8 RGB CHW bytes" << std::endl;
        return cv::Mat();
    }
    file.close();

    // 创建BGR格式的Mat
    cv::Mat bgr_mat(height, width, CV_8UC3);

    // 将CHW格式转换为HWC格式(BGR)
    // 假设CHW格式是RGB顺序，需要转换为BGR
    for (int h = 0; h < height; h++) {
        for (int w = 0; w < width; w++) {
            int r_idx = 0 * height * width + h * width + w;  // R通道
            int g_idx = 1 * height * width + h * width + w;  // G通道
            int b_idx = 2 * height * width + h * width + w;  // B通道

            bgr_mat.at<cv::Vec3b>(h, w)[0] = chw_data[b_idx]; // B
            bgr_mat.at<cv::Vec3b>(h, w)[1] = chw_data[g_idx]; // G
            bgr_mat.at<cv::Vec3b>(h, w)[2] = chw_data[r_idx]; // R
        }
    }

    printf("Successfully converted CHW uint8 bin to BGR Mat (%dx%d)\n", width, height);
    return bgr_mat;
}

// 核心推理和后处理函数
BSNN_RET run_inference_and_postprocess(cv::Mat& bgr, cv::Mat& input_image, 
                                                 BSNN_MODEL& bsnn_model, Timer& time, SegmentationResult& seg_result) {
    time.reset();
    // step 1 图片预处理 (BGR resize + 直接 BGR->RGB planar CHW 打包, 避免 cvtColor 来回拷贝)
    preprocess_stdc(bgr, input_image);

    const size_t input_img_len = bsnn_model.GetInputLayout().logical_size;
    if (!input_image.isContinuous()) input_image = input_image.clone();

    static std::vector<uchar> input_buf;
    if (input_buf.size() != input_img_len) input_buf.resize(input_img_len);
    const size_t plane = static_cast<size_t>(IMG_HEIGHT) * static_cast<size_t>(IMG_WIDTH);
    uint8_t* p_r = input_buf.data();
    uint8_t* p_g = input_buf.data() + plane;
    uint8_t* p_b = input_buf.data() + 2 * plane;
    for (int i = 0; i < IMG_HEIGHT; i++) {
        const uint8_t* row = input_image.ptr<uint8_t>(i);
        const size_t off = static_cast<size_t>(i) * static_cast<size_t>(IMG_WIDTH);
        int j = 0;
#if defined(__ARM_NEON) || defined(__aarch64__)
        for (; j + 16 <= IMG_WIDTH; j += 16) {
            uint8x16x3_t v = vld3q_u8(row + 3 * j);
            vst1q_u8(p_r + off + j, v.val[2]);
            vst1q_u8(p_g + off + j, v.val[1]);
            vst1q_u8(p_b + off + j, v.val[0]);
        }
#endif
        for (; j < IMG_WIDTH; j++) {
            p_r[off + j] = row[3 * j + 2];
            p_g[off + j] = row[3 * j + 1];
            p_b[off + j] = row[3 * j + 0];
        }
    }
    
    cout << "-> preprocess time : " << time.elapsed() << endl;
    // step 2 模型推理 (单帧模式下首帧包含预热，这里先预热一次再测稳态耗时)
    static bool warmed_up = false;
    if (!warmed_up) {
        if (!bsnn_model.Run(input_buf.data(), input_img_len)) {
            std::cerr << "bsnn: " << bsnn_model.GetError() << std::endl;
            return BSNN_NOK;
        }
        bsnn_model.ReleaseOutputBuffer();
        warmed_up = true;
    }
    time.reset();
    if (!bsnn_model.Run(input_buf.data(), input_img_len)) {
        std::cerr << "bsnn: " << bsnn_model.GetError() << std::endl;
        return BSNN_NOK;
    }
    const stdc::OutputView bsnn_output = bsnn_model.GetOutput();
    // printf("----- bsnn_model.run end -----\n");
    
    // printf("-> lite engine inference FPS: %.2f\n", 1.0 / time.elapsed() * 1000);
    cout << "-> bsnn model inference time : " << time.elapsed() << " ms" << endl;

    // step 3 后处理
    time.reset();
    std::string error;
    if (!stdc_process_output(bsnn_output, seg_result, error)) {
        std::cerr << "STDC postprocess: " << error << std::endl;
        bsnn_model.ReleaseOutputBuffer();
        return BSNN_NOK;
    }
    
    cout << "-> post process time : " << time.elapsed() << endl;
    // 生成彩色可视化
    apply_segmentation_colormap(seg_result.segmentation_mask, seg_result.colored_mask);
    
    bsnn_model.ReleaseOutputBuffer();
    
    return BSNN_SUCCESS;
}

// 仅生成叠加可视化结果，显示/保存由调用方自行处理
cv::Mat make_overlay(const SegmentationResult& seg_result, const cv::Mat& input_image) {
    cv::Mat vis_mask = seg_result.colored_mask;
    // input_image 已保持为 BGR 格式，直接浅拷贝引用（如尺寸不同后续 resize 会写入新矩阵）
    cv::Mat input_vis = input_image;

    // 防御性检查：任一为空则构造合理的占位内容
    if (vis_mask.empty()) {
        if (!input_vis.empty()) {
            vis_mask = cv::Mat::zeros(input_vis.size(), CV_8UC3);
        } else {
            vis_mask = cv::Mat::zeros(cv::Size(IMG_WIDTH, IMG_HEIGHT), CV_8UC3);
        }
    }
    if (input_vis.empty()) {
        if (!vis_mask.empty()) {
            input_vis = cv::Mat::zeros(vis_mask.size(), CV_8UC3);
        } else {
            input_vis = cv::Mat::zeros(cv::Size(IMG_WIDTH, IMG_HEIGHT), CV_8UC3);
        }
    }

    // 按模型分辨率进行混合
    if (input_vis.cols != IMG_WIDTH || input_vis.rows != IMG_HEIGHT) {
        cv::resize(input_vis, input_vis, cv::Size(IMG_WIDTH, IMG_HEIGHT));
    }
    if (vis_mask.cols != IMG_WIDTH || vis_mask.rows != IMG_HEIGHT) {
        cv::resize(vis_mask, vis_mask, cv::Size(IMG_WIDTH, IMG_HEIGHT));
    }

    float alpha = 0.5f; // mask 透明度
    cv::Mat overlay_640;
    try {
        cv::addWeighted(input_vis, 1.0f - alpha, vis_mask, alpha, 0.0, overlay_640);
    } catch (const cv::Exception &e) {
        overlay_640 = cv::Mat::zeros(cv::Size(IMG_WIDTH, IMG_HEIGHT), CV_8UC3);
    }

    // 输出固定到 1280x720（与原逻辑一致）
    cv::Mat overlay_result;
    if (overlay_640.empty()) {
        overlay_result = cv::Mat::zeros(cv::Size(1280, 720), CV_8UC3);
    } else {
        cv::resize(overlay_640, overlay_result, cv::Size(1280, 720));
    }
    return overlay_result;
}

// 摄像头处理模式
BSNN_RET process_camera_mode(int camera_fd, struct user_buffer* buffers,
                        BSNN_MODEL& bsnn_model, Timer& time, cv::Mat& input_image) {
    // 处理摄像头帧
    // 摄像头输入时不保存输出，始终仅展示帧信息
    process_frames(camera_fd, buffers, show_frame_info, 1);
    
    // 从摄像头获取NV12数据并转换为BGR
    cv::Mat img(cv::Size(1280, 720 * 3/2), CV_8UC1, data_map->start);
    cv::Mat bgr;
    cv::cvtColor(img, bgr, 91);
    
    // 执行推理
    SegmentationResult seg_result;
    BSNN_RET ret = run_inference_and_postprocess(bgr, input_image, bsnn_model, time, seg_result);
    if (ret != BSNN_SUCCESS) return ret;
    
    // 生成叠加结果，由调用方自行显示/保存
    cv::Mat overlay_result = make_overlay(seg_result, input_image);
    cv::imshow("camera_overlay", overlay_result);
    cv::waitKey(1);
    
    // 摄像头输入模式：仅显示结果，不进行任何保存操作
    return BSNN_SUCCESS;
}

// 单张图片处理模式（支持普通图片和CHW bin文件）
BSNN_RET process_single_image_mode(const cv::Mat& single_image_bgr, BSNN_MODEL& bsnn_model, 
                              Timer& time, cv::Mat& input_image, const std::string& out_path, bool is_bin_mode = false) {
    if (single_image_bgr.empty()) {
        printf("Error: Single image is empty\n");
        return BSNN_ERR_VALUE;
    }
    
    printf("Processing single %s: size %dx%d, channels %d, type %d\n", 
           is_bin_mode ? "bin file" : "image", 
           single_image_bgr.cols, single_image_bgr.rows, 
           single_image_bgr.channels(), single_image_bgr.type());
    
    // // 显示原始图像用于验证
    // cv::Mat display_image = single_image_bgr.clone();
    // cv::imshow("Original Image (from bin file)", display_image);
    
    // 使用图片数据作为BGR输入
    cv::Mat bgr = single_image_bgr.clone();
    
    // 执行推理
    SegmentationResult seg_result;
    BSNN_RET ret = run_inference_and_postprocess(bgr, input_image, bsnn_model, time, seg_result);
    if (ret != BSNN_SUCCESS) return ret;

    // cv::imshow("Colored Mask", seg_result.colored_mask);
    
    // printf("Press any key to continue...\n");
    // cv::waitKey(0); // Wait indefinitely for user to inspect the result

    // 生成叠加结果，由调用方自行显示/保存
    cv::Mat overlay_result = make_overlay(seg_result, input_image);
    // 如果有输出路径则保存结果
    {
        // 先对 out_path 做空白裁剪
        auto trim_copy = [](const std::string& s) {
            const char* ws = " \t\r\n";
            const auto begin = s.find_first_not_of(ws);
            if (begin == std::string::npos) return std::string();
            const auto end = s.find_last_not_of(ws);
            return s.substr(begin, end - begin + 1);
        };

        std::string raw = trim_copy(out_path);
        if (!raw.empty()) {
            // 判断“文件路径”还是“目录路径”
            bool ends_with_sep = (!raw.empty() && (raw.back() == '/' || raw.back() == '\\'));
            bool is_special = (raw == "." || raw == "..");
            size_t slash_pos = raw.find_last_of("/\\");
            size_t dot_pos   = raw.find_last_of('.');
            bool has_ext = (!ends_with_sep && !is_special && dot_pos != std::string::npos && (slash_pos == std::string::npos || dot_pos > slash_pos) && dot_pos < raw.size() - 1);

            std::string overlay_save_path;
            std::string mask_save_path;

            auto create_directories_posix = [](const std::string& dir, std::string& err) -> bool {
                if (dir.empty()) return true;
                std::string cur;
                size_t pos = 0;
                if (dir[0] == '/') {
                    cur = "/";
                    pos = 1;
                }
                while (pos <= dir.size()) {
                    size_t next = dir.find('/', pos);
                    std::string part = (next == std::string::npos)
                                           ? dir.substr(pos)
                                           : dir.substr(pos, next - pos);
                    if (!part.empty()) {
                        if (!cur.empty() && cur.back() != '/') cur.push_back('/');
                        cur += part;
                        if (mkdir(cur.c_str(), 0755) != 0 && errno != EEXIST) {
                            err = strerror(errno);
                            return false;
                        }
                        struct stat st{};
                        if (stat(cur.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
                            err = "path exists and is not a directory";
                            return false;
                        }
                    }
                    if (next == std::string::npos) break;
                    pos = next + 1;
                }
                return true;
            };

            if (has_ext) {
                // 作为文件路径：overlay 保存到 raw；mask 以同名加后缀 _mask 保存
                std::string base = raw.substr(0, dot_pos);
                std::string ext  = raw.substr(dot_pos);
                // 若有父目录，尝试创建
                if (slash_pos != std::string::npos && slash_pos > 0) {
                    std::string err;
                    if (!create_directories_posix(raw.substr(0, slash_pos), err)) {
                        fprintf(stderr, "[警告] 创建父目录失败：%s，原因：%s\n", raw.c_str(), err.c_str());
                    }
                }
                overlay_save_path = raw;
                mask_save_path    = base + "_mask" + ext;
            } else {
                // 作为目录路径：确保目录存在并保存到目录下
                std::string err;
                if (!create_directories_posix(raw, err)) {
                    fprintf(stderr, "[错误] 创建目录失败：%s，原因：%s\n", raw.c_str(), err.c_str());
                }
                overlay_save_path = raw + "/output_overlay.jpg";
                mask_save_path    = raw + "/Colored_Mask.jpg";
            }

            bool ok_mask    = !seg_result.colored_mask.empty() && cv::imwrite(mask_save_path, seg_result.colored_mask);
            bool ok_overlay = !overlay_result.empty() && cv::imwrite(overlay_save_path, overlay_result);

            if (!ok_mask) {
                fprintf(stderr, "[警告] 语义分割彩色掩码保存失败：%s\n", mask_save_path.c_str());
            } else {
                printf("[信息] 已保存彩色掩码：%s\n", mask_save_path.c_str());
            }
            if (!ok_overlay) {
                fprintf(stderr, "[警告] 叠加结果保存失败：%s\n", overlay_save_path.c_str());
            } else {
                printf("[信息] 已保存叠加结果：%s\n", overlay_save_path.c_str());
            }
        } else {
            // 否则直接显示结果
            cv::imshow("Single Image Overlay", overlay_result);
            cv::waitKey(0); // Wait indefinitely for user to inspect the result
        }
    }
    return BSNN_SUCCESS;
}

// 视频处理模式
BSNN_RET process_video_mode(cv::VideoCapture& file_cap, BSNN_MODEL& bsnn_model, Timer& time,
                       cv::Mat& input_image, cv::VideoWriter& writer, const std::string& out_path, bool& is_eof) {
    is_eof = false;
    cv::Mat frame;
    if (!file_cap.read(frame) || frame.empty()) {
        printf("End of video file or read error\n");
        is_eof = true;
        return BSNN_SUCCESS; // 返回SUCC但eof为true
    }
    
    printf("Processing video frame: size %dx%d\n", frame.cols, frame.rows);
    
    // 使用视频帧作为BGR输入
    cv::Mat bgr = frame.clone();
    
    // 执行推理
    SegmentationResult seg_result;
    BSNN_RET ret = run_inference_and_postprocess(bgr, input_image, bsnn_model, time, seg_result);
    if (ret != BSNN_SUCCESS) return ret;
    
    // 生成叠加结果
    cv::Mat overlay_result = make_overlay(seg_result, input_image);

    // 如果指定了输出路径，则只保存结果，不显示
    if (!out_path.empty()) {
        if (!writer.isOpened()) {
            // 匹配输入视频的FPS与尺寸
            double fps_in = file_cap.get(cv::CAP_PROP_FPS);
            if (fps_in <= 0) fps_in = 30.0; // 兜底
            int w = static_cast<int>(file_cap.get(cv::CAP_PROP_FRAME_WIDTH));
            int h = static_cast<int>(file_cap.get(cv::CAP_PROP_FRAME_HEIGHT));

            // 处理输出文件扩展名：如未提供扩展名，则默认 .avi
            std::string out_file = out_path;
            auto dot_pos = out_file.find_last_of('.');
            auto slash_pos = out_file.find_last_of("/\\");
            bool has_ext = (dot_pos != std::string::npos) && (slash_pos == std::string::npos || dot_pos > slash_pos);
            if (!has_ext) {
                out_file += ".avi";
                printf("[提示] 输出路径未包含扩展名，已自动添加 .avi：%s\n", out_file.c_str());
            }

            // 根据扩展名选择 FourCC
            std::string ext;
            if (has_ext) ext = out_file.substr(dot_pos);
            for (auto &c : ext) c = static_cast<char>(::tolower(c));
            int fourcc = 0;
            if (ext == ".mp4" || ext == ".m4v") {
                // 优先尝试 mp4v（兼容度较高）；如失败将回退到 MJPG
                fourcc = cv::VideoWriter::fourcc('m','p','4','v');
            } else if (ext == ".avi") {
                fourcc = cv::VideoWriter::fourcc('M','J','P','G');
            } else {
                // 其他容器默认用 MJPG
                fourcc = cv::VideoWriter::fourcc('M','J','P','G');
            }

            // 尝试打开写入器；失败则回退到 MJPG 并提示
            writer.open(out_file, fourcc, fps_in, cv::Size(w, h));
            if (!writer.isOpened() && fourcc != cv::VideoWriter::fourcc('M','J','P','G')) {
                fprintf(stderr, "[警告] 使用编码器打开失败，回退到 MJPG：%s\n", out_file.c_str());
                writer.open(out_file, cv::VideoWriter::fourcc('M','J','P','G'), fps_in, cv::Size(w, h));
            }

            if (!writer.isOpened()) {
                fprintf(stderr, "Failed to open output file for writing: %s\n", out_file.c_str());
            } else {
                printf("[信息] 已打开输出文件：%s，FPS=%.2f，尺寸=%dx%d\n", out_file.c_str(), fps_in, w, h);
            }
        }
        // 确保叠加结果尺寸与输入视频一致
        if (overlay_result.cols != frame.cols || overlay_result.rows != frame.rows) {
            cv::resize(overlay_result, overlay_result, cv::Size(frame.cols, frame.rows));
        }
        if (writer.isOpened()) {
            writer.write(overlay_result);
        }
    } else {
        // 否则仅显示
        cv::imshow("camera_overlay", overlay_result);
        cv::waitKey(1);
    }
    return BSNN_SUCCESS; // 返回SUCC表示成功处理了一帧
}

int main(int argc, char* argv[])
{
    // 显示使用帮助
    if (argc > 1 && (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0)) {
        printf("Usage: %s [options]\n", argv[0]);
        printf("Options:\n");
        printf("  -cam              Use camera input (default)\n");
        printf("  -i <video_file>   Process video file\n");
        printf("  -img <image_file> Process single image file\n");
        printf("  -bin <bin_file>   Raw UINT8 RGB CHW, dimensions queried from model\n");
        printf("  -o <output_path>  Save image results or output video (without display)\n");
        printf("  -m <model_path>   Specify .meta file or directory containing one .meta\n");
        printf("  -h, --help        Show this help message\n");
        printf("\nExample:\n");
        printf("  %s -bin data.bin         # Process CHW bin file\n", argv[0]);
        printf("  %s -img image.jpg        # Process single image\n", argv[0]);
        printf("  %s -i video.avi -o out.avi  # Process video and save output\n", argv[0]);
        return 0;
    }

    // std::string in_image_path = "./000000000139.jpg";
    std::string in_image_path = "./fad_video.avi";
    std::string bsnn_model_path = "./model";    
    cv::Mat input_image;

    // runtime options
    bool use_camera = true; // default: camera processing as before
    std::string out_path;   // if non-empty, save a short video
    bool save_requested = false;
    bool single_image_mode = false; // -img <path> : process a single image and exit after display
    bool bin_mode = false; // -bin <path> : process a CHW bin file and exit after display
    cv::Mat single_image_bgr;

    int camera_fd = -1, viewmap = 0, view_id = 0, camera_id = 0; // viewmap must start at 0
    struct user_buffer *buffers = NULL;

    if(0==view_id){
        viewmap |= 1;
    }else if(1==view_id){
        viewmap |= 2;
    }else if(2==view_id){
        viewmap |= 4;
    }

    // parse runtime args: -i <input_video>, -cam (force camera), -o <out_video_path>, -img <input_image>, -bin <bin_file>
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "-i") == 0 && i + 1 < argc) {
            in_image_path = argv[++i];
            use_camera = false;
        } else if (strcmp(argv[i], "-img") == 0 && i + 1 < argc) {
            in_image_path = argv[++i];
            use_camera = false;
            single_image_mode = true;
        } else if (strcmp(argv[i], "-bin") == 0 && i + 1 < argc) {
            in_image_path = argv[++i];
            use_camera = false;
            single_image_mode = true;
            bin_mode = true;
        } else if (strcmp(argv[i], "-cam") == 0) {
            use_camera = true;
        } else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            out_path = std::string(argv[++i]);
            save_requested = true;
        } else if (strcmp(argv[i], "-m") == 0 && i + 1 < argc) {
            // optional: model path override using -m
            bsnn_model_path = argv[++i];
        }
    }

    BSNN_MODEL bsnn_model(bsnn_model_path);
    if (!bsnn_model.IsInitialized()) {
        std::cerr << "Model initialization failed: " << bsnn_model.GetError() << std::endl;
        return EXIT_FAILURE;
    }
    const auto& input_layout = bsnn_model.GetInputLayout();
    const auto& output_layout = bsnn_model.GetOutputLayout();
    IMG_WIDTH = static_cast<int>(input_layout.width);
    IMG_HEIGHT = static_cast<int>(input_layout.height);
    STDC_OUTPUT_WIDTH = static_cast<int>(output_layout.width);
    STDC_OUTPUT_HEIGHT = static_cast<int>(output_layout.height);
    STDC_OUTPUT_CHANNELS = static_cast<int>(output_layout.channels);

    // camera resources will be initialized only if use_camera == true
    if (use_camera) {
        char dev_name[32];
        sprintf(dev_name, "/dev/video%d", camera_id);
        camera_fd = open(dev_name, O_RDWR);
        if (camera_fd < 0) {
            fprintf(stderr, "Failed to open %s, err: %s, %d\n", dev_name,
                    strerror(errno), errno);
            return EXIT_FAILURE;
        }
        dump_cap(camera_fd);
        dump_curr_format(camera_fd);
        viewmap = set_format(camera_fd, viewmap);
        printf("[debug][view_id], view_id=%d,viewmap=%d,dev_name=%s\n", view_id, viewmap, dev_name);
        if (viewmap == 0) {
            fprintf(stderr, "Failed to set format\n");
            close(camera_fd);
            return 1;
        }
        buffers = prepare_bufs(camera_fd, viewmap);
        if (buffers == NULL) {
            fprintf(stderr, "Failed to prepare buffers\n");
            close(camera_fd);
            return 1;
        }
        export_bufs(camera_fd, buffers, viewmap);
        // 不再切换工作目录，也不再依赖 switch_dir/chdir

        if (video_stream_on(camera_fd)) {
            fprintf(stderr, "Failed to stream on\n");
            close(camera_fd);
            return 1;
        }
    }


    Timer time, fps;
    bool executed = false;
    // For file input (when not using camera)
    cv::VideoCapture file_cap;
    // VideoWriter for saving a short clip if requested
    cv::VideoWriter writer;
    // static char filename[64] = {0};
    // FILE *ofp;
    // if (snprintf(filename, sizeof(filename), "video_640.nv12") < 0)
    //     return -1;
    // ofp = fopen(filename, "wb");
    // if (ofp == NULL) {
    //     fprintf(stderr, "Failed to create file, err: %s, %d\n", strerror(errno), errno);
    //     return -1;
    // }
    // If using file input, open VideoCapture or load single image
    if (!use_camera) {
        if (single_image_mode) {
            if (bin_mode) {
                // Only raw UINT8 RGB CHW is accepted; no ambiguous float fallback.
                printf("Loading raw RGB CHW UINT8 bin: %s\n", in_image_path.c_str());
                single_image_bgr = loadCHWBinToMat(in_image_path, 3, IMG_HEIGHT, IMG_WIDTH);
            } else {
                // 加载普通图片文件
                single_image_bgr = cv::imread(in_image_path, cv::IMREAD_COLOR);
                printf("Loading image: %s\n", in_image_path.c_str());
            }
            
            if (single_image_bgr.empty()) {
                fprintf(stderr, "Failed to open input %s: %s\n", 
                       bin_mode ? "bin file" : "image", in_image_path.c_str());
                return 1;
            }
            printf("Successfully loaded %s: size %dx%d\n", 
                   bin_mode ? "bin file" : "image", 
                   single_image_bgr.cols, single_image_bgr.rows);
            // Prepare writer if requested (use image size)
            
        } else {
            file_cap.open(in_image_path);
            if (!file_cap.isOpened()) {
                fprintf(stderr, "Failed to open input file: %s\n", in_image_path.c_str());
                return 1;
            }
            // 不在此处预先打开writer，由process_video_mode内部按需打开并写入
        }
    }

    BSNN_RET ret = BSNN_SUCCESS;

    // 根据模式选择不同的处理逻辑
    if (single_image_mode) {
        // 单张图片处理模式
        printf("=== Single %s Processing Mode ===\n", bin_mode ? "Bin File" : "Image");
        ret = process_single_image_mode(single_image_bgr, bsnn_model, time, input_image, 
                 out_path, bin_mode);
    } else if (use_camera) {
        // 摄像头处理模式
        printf("=== Camera Processing Mode ===\n");
        while (true) {
            ret = process_camera_mode(camera_fd, buffers, bsnn_model, time, input_image);
            if (ret != BSNN_SUCCESS) break;
        }
    } else {
        // 视频处理模式
        printf("=== Video Processing Mode ===\n");
        bool is_eof = false;
        while (true) {
            ret = process_video_mode(file_cap, bsnn_model, time, input_image, writer, out_path, is_eof);
            if (ret != BSNN_SUCCESS || is_eof) break;
        }
    }

    if (ret != BSNN_SUCCESS) {
        cerr << "Error: Program execution failed with code " << ret << endl;
        return -1;
    }

    printf("SUCCESS\n");
    return 0;
}
