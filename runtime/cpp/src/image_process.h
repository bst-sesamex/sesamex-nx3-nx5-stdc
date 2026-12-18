#ifndef __IMAGE_PROCESS_H__
#define __IMAGE_PROCESS_H__

#include <opencv2/opencv.hpp>
#include "zutils.h"
#include <thread>
#include "tensor_layout.h"
// Standard fixed-width integer types
#include <cstdint>

// Populated from validated runtime tensor attributes before inference.
extern int  STDC_OUTPUT_CHANNELS;   // number of semantic classes
extern int  STDC_OUTPUT_WIDTH;      // output width
extern int  STDC_OUTPUT_HEIGHT;     // output height

// Input image size queried from BSNN.
extern int IMG_WIDTH;
extern int IMG_HEIGHT;

#define  REG_PITCH          64  //FOR Yolov8
#define  REG_CHANNELS       64  //FOR Yolov8
#define  CLS_PITCH          80  //FOR Yolov8
#define  CLS_CHANNELS       80 //FOR Yolov8

#define  OUT_CHANNELS     255 //FOR Yolov5
#define  PER_ANCHORS_CHN    85
#define  NUM_CLASSES        80

#define CONF_THRESHOLD      0.25f
#define NMS_THRESHOLD       0.5f

#define HEAD_NUM  3 
#define BUFFER_COUNT    8

struct memory_map {
    void *start;
    size_t length;
};

struct user_buffer {
    uint32_t count; // From v4l2_requestbuffers.count
    uint8_t nview;
    /*
     * Layout:
     * buffer 0: [view 0][view 1]...
     * buffer 1: [view 0][view 1]...
     * ...
     */
    struct memory_map map[0];
};



// STDC semantic segmentation result structure
struct SegmentationResult {
    mutable cv::Mat segmentation_mask;      // H×W segmentation mask (CV_8UC1) - 模型输出尺寸
    mutable cv::Mat colored_mask;           // H×W colored visualization (CV_8UC3) - 模型输出尺寸
    mutable cv::Mat original_size_mask;     // 还原到原始尺寸的分割掩码 (CV_8UC1)
    mutable cv::Mat original_size_colored;  // 还原到原始尺寸的彩色掩码 (CV_8UC3)
    mutable std::vector<int> class_counts;  // Pixel count for each class
    mutable int total_pixels;               // Total number of pixels
    mutable double confidence_score;        // Mean winning dequantized logit, not a probability
    
    // 原始图像尺寸信息（用于还原）
    mutable int original_width;
    mutable int original_height;
    mutable int model_width;
    mutable int model_height;
};


typedef void frame_ops(struct user_buffer *buffers, struct v4l2_buffer *v4l2_buf, void *data);

extern int buf_index;
extern struct memory_map *data_map;

void preprocess_stdc(const cv::Mat& src, cv::Mat& dst);  // STDC专用预处理函数
void preprocess(const cv::Mat& src, cv::Mat& dst);

// STDC postprocessing uses a runtime-neutral, padded planar output view.
bool stdc_process_output(const stdc::OutputView& output,
                         SegmentationResult& result, std::string& error);

void draw_bboxes(cv::Mat& img, const std::vector<ObjInfo>& result);

// Visualization functions for STDC
void apply_segmentation_colormap(const cv::Mat& segmentation_mask, cv::Mat& colored_mask);

// Optional refinement utilities
void refine_segmentation_mask(cv::Mat &mask,
                              int closing_kernel = 3,
                              int opening_kernel = 0,
                              int min_component_area = 150,
                              bool majority_filter = true);

void show_frame_info(struct user_buffer *buffers, struct v4l2_buffer *v4l2_buf, void *data);
void save_frame(struct user_buffer *buffers, struct v4l2_buffer *v4l2_buf, void *data);
void process_frames(int camera_fd, struct user_buffer *buffers, frame_ops ops, unsigned int num);
int dump_cap(int camera_fd);
int dump_curr_format(int camera_fd);
int set_format(int camera_fd, int viewmap);
struct user_buffer *prepare_bufs(int camera_fd, uint8_t viewmap);
int export_bufs(int camera_fd, struct user_buffer *buffers, uint8_t viewmap);
int req_bufs(int camera_fd);
void release_buffers(struct user_buffer *buffers);

#endif