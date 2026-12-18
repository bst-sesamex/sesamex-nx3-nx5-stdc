#include "image_process.h"
#include <iostream>
#include "coco_info.h"
#include <sys/stat.h>
#include <sys/mman.h>
#include "linux/videodev2.h"
#include "video.h"
#include <string>
#include <sstream>
#include <algorithm>
#include <cstdio>
#include <vector>
#include <cstring>

using namespace std;
#include <linux/videodev2.h>

int buf_index = 0;
static int camera_dma_fds[BUFFER_COUNT] = {0};
struct memory_map *data_map;
// No fallback dimensions: main populates these from validated BSNN attributes.
int  STDC_OUTPUT_CHANNELS = 0;
int  STDC_OUTPUT_WIDTH = 0;
int  STDC_OUTPUT_HEIGHT = 0;
int IMG_WIDTH = 0;
int IMG_HEIGHT = 0;

// Cityscapes visualization palette
static std::vector<cv::Vec3b> runtime_palette;

void preprocess_stdc(const cv::Mat& src, cv::Mat& dst)
{
    // STDC预处理：按比例缩放+中心裁剪，类似stdc_infer.py的preprocess_image_keep_ratio
    double orig_w = src.cols;
    double orig_h = src.rows;
    double target_w = IMG_WIDTH;
    double target_h = IMG_HEIGHT;
    
    // 计算缩放比例(fit smaller side)
    double scale = std::max(target_w / orig_w, target_h / orig_h);
    int new_w = (int)(orig_w * scale);
    int new_h = (int)(orig_h * scale);
    
    // 先缩放
    cv::Mat img_resized;
    cv::resize(src, img_resized, cv::Size(new_w, new_h), 0.0, 0.0, cv::INTER_LINEAR);
    
    // 中心裁剪到目标大小
    int left = (new_w - target_w) / 2;
    int top = (new_h - target_h) / 2;
    int right = left + target_w;
    int bottom = top + target_h;
    
    // 确保裁剪区域有效
    left = std::max(0, left);
    top = std::max(0, top);
    right = std::min(new_w, right);
    bottom = std::min(new_h, bottom);
    
    cv::Rect crop_rect(left, top, right - left, bottom - top);
    cv::Mat img_cropped = img_resized(crop_rect);
    
    // 如果裁剪后尺寸不够，用padding补齐
    if (img_cropped.cols != target_w || img_cropped.rows != target_h) {
        int pad_left = (target_w - img_cropped.cols) / 2;
        int pad_right = target_w - img_cropped.cols - pad_left;
        int pad_top = (target_h - img_cropped.rows) / 2;
        int pad_bottom = target_h - img_cropped.rows - pad_top;
        
        cv::copyMakeBorder(img_cropped, dst, pad_top, pad_bottom, pad_left, pad_right, 
                          cv::BORDER_CONSTANT, cv::Scalar(0, 0, 0));
    } else {
        dst = img_cropped.clone();
    }
    
    // 确保输出尺寸正确
    if (dst.cols != target_w || dst.rows != target_h) {
        cv::resize(dst, dst, cv::Size(target_w, target_h), 0.0, 0.0, cv::INTER_LINEAR);
    }
}


void preprocess(const cv::Mat& src, cv::Mat& dst)
{
    // Resize and pad image while meeting stride-multiple constraints
    double width = src.cols;
    double height = src.rows;
    // Scale ratio (new / old)
    double r = MIN(IMG_WIDTH / width, IMG_HEIGHT / height);
    
    int scale_width = (int)(std::round(width * r));
    int scale_height = (int)(std::round(height * r));
    int dw = (IMG_WIDTH - scale_width) / 2;
    int dh = (IMG_HEIGHT - scale_height) / 2;

    cv::resize(src, dst, cv::Size(scale_width, scale_height), 0.0, 0.0, cv::INTER_LINEAR);
    int top = (int)(std::round(dh - 0.1));
    int bottom = (int)(std::round(dh + 0.1));
    int left = (int)(std::round(dw - 0.1));
    int right = (int)(std::round(dw + 0.1));

    cv::copyMakeBorder(dst, dst, top, bottom, left, right, cv::BORDER_CONSTANT, cv::Scalar(114, 114, 114));
}

void generate_bboxes(const int8_t* bsnn_out, const float* anchors, int out_h, int out_w, int stride,
                     float dequant_scale, std::vector<ObjInfo> &objects)
{
    for (int y = 0; y < out_h; y++)
    {
        for (int x = 0; x < out_w; x++)
        {
            auto start_pos = ((y * out_w) + x) * OUT_CHANNELS;
            for (int q = 0; q < 3; q++)
            {
                float anchor_w = anchors[q * 2];
                float anchor_h = anchors[q * 2 + 1];
                auto idx = start_pos + q * PER_ANCHORS_CHN;

                //find class index with max score
                int class_index = 0;
                int8_t class_score_ = std::numeric_limits<int8_t>::lowest();
                for (int k = 0; k < NUM_CLASSES; k++)
                {
                    int8_t score = bsnn_out[idx + 5 + k];
                    if (score > class_score_)
                    {
                        class_score_ = score;
                        class_index = k + 1;
                    }
                }

                float class_score = class_score_ * dequant_scale; //
                float box_score = bsnn_out[idx + 4] * dequant_scale;//
                float confidence = sigmoid(box_score) * sigmoid(class_score);
                float sigb = sigmoid(box_score);
                float sigc = sigmoid(class_score);

                if (confidence >= CONF_THRESHOLD)
                {
                    float dx = sigmoid(bsnn_out[idx]      * dequant_scale);
                    float dy = sigmoid(bsnn_out[idx + 1]  * dequant_scale);
                    float dw = sigmoid(bsnn_out[idx + 2]  * dequant_scale);
                    float dh = sigmoid(bsnn_out[idx + 3]  * dequant_scale);

                    float pb_cx = (dx * 2.f -0.5f + x) * stride;
                    float pb_cy = (dy * 2.f - 0.5f + y) * stride;
                    float pb_w = pow(dw * 2.f, 2) * anchor_w;
                    float pb_h = pow(dh * 2.f, 2) * anchor_h;

                    float x0 = pb_cx - pb_w * 0.5f;
                    float y0 = pb_cy - pb_h * 0.5f;
                    float x1 = pb_cx + pb_w * 0.5f;
                    float y1 = pb_cy + pb_h * 0.5f;
                    ObjInfo obj;
                    obj.classId = class_index;
                    obj.score = confidence;
                    obj.x1 = x0;
                    obj.y1 = y0;
                    obj.x2 = x1;
                    obj.y2 = y1;
                    objects.emplace_back(obj);
                }
            }
        }
    }
}

std::vector<float> grid_cells;
std::vector<float> bbox_dfl;

template <typename Stype, typename Dtype>
inline void convert_hwc2chw(size_t ch, size_t w, size_t h, const Stype* src, Dtype* dst) {
  size_t index = 0UL;
  const size_t hw_stride = w * h;
  for (size_t s = 0UL; s < hw_stride; ++s) {
    size_t stride_index = s;
    for (size_t c = 0UL; c < ch; ++c, stride_index += hw_stride) {
      dst[stride_index] = static_cast<Dtype>(src[index++]);
    }
  }
}

inline float fast_exp(float x)
{
    // return exp(x);
    union
    {
        uint32_t i;
        float f;
    } v;
    v.i = (12102203.1616540672 * x + 1064807160.56887296);
    return v.f;
}

inline float fast_sigmoid(float x)
{
    return 1 / (1 + fast_exp(-x));
}

// Inverse-map a model-space segmentation mask back to the original image size.
// This mirrors preprocess_stdc: original -> resized (new_w,new_h) -> center-crop -> model input.
// To reverse it we place the model mask into a canvas of size (new_w,new_h) at the same center-crop
// offset, then scale that canvas back to (orig_w, orig_h) using INTER_NEAREST.
static void inverse_map_segmentation_mask_to_original(const cv::Mat &seg_mask,
                                                     int orig_w, int orig_h,
                                                     int model_w, int model_h,
                                                     cv::Mat &out_mask) {
    // Defensive checks
    if (seg_mask.empty()) { out_mask = seg_mask.clone(); return; }
    if (orig_w <= 0 || orig_h <= 0) { out_mask = seg_mask.clone(); return; }

    // model input (target) size
    int target_w = model_w;
    int target_h = model_h;

    // Recompute preprocessing scale and resized canvas size exactly like preprocess_stdc
    double scale = std::max((double)target_w / (double)orig_w, (double)target_h / (double)orig_h);
    int new_w = (int)(orig_w * scale);
    int new_h = (int)(orig_h * scale);

    // Crop rectangle used by preprocess_stdc
    int left = (new_w - target_w) / 2;
    int top = (new_h - target_h) / 2;
    int right = left + target_w;
    int bottom = top + target_h;

    // clamp to valid resized dimensions (preprocess did similar clamping)
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right > new_w) right = new_w;
    if (bottom > new_h) bottom = new_h;

    int cropped_w = right - left;
    int cropped_h = bottom - top;

    // compute padding that preprocess would have applied to reach target size
    int pad_left = 0, pad_top = 0, pad_right = 0, pad_bottom = 0;
    if (cropped_w != target_w) {
        pad_left = (target_w - cropped_w) / 2;
        pad_right = target_w - cropped_w - pad_left;
    }
    if (cropped_h != target_h) {
        pad_top = (target_h - cropped_h) / 2;
        pad_bottom = target_h - cropped_h - pad_top;
    }

    // Prepare canvas (resized image space)
    cv::Mat canvas = cv::Mat::zeros(new_h, new_w, seg_mask.type());

    // Ensure seg_mask matches model input size; if not, resize it first (nearest)
    cv::Mat seg_for_copy;
    if (seg_mask.cols != target_w || seg_mask.rows != target_h) {
        cv::resize(seg_mask, seg_for_copy, cv::Size(target_w, target_h), 0, 0, cv::INTER_NEAREST);
    } else {
        seg_for_copy = seg_mask;
    }

    // Source ROI inside model input that corresponds to actual image content (after padding)
    int src_x = pad_left;
    int src_y = pad_top;
    int src_w = cropped_w;
    int src_h = cropped_h;
    if (src_w <= 0 || src_h <= 0) {
        // Nothing to map, fallback: nearest resize whole seg
        cv::resize(seg_for_copy, out_mask, cv::Size(orig_w, orig_h), 0, 0, cv::INTER_NEAREST);
        return;
    }

    // Destination ROI in canvas where the cropped content should be placed
    int dst_x = left;
    int dst_y = top;
    // Defensive clamp to ensure ROI fits
    src_w = std::min(src_w, seg_for_copy.cols - src_x);
    src_h = std::min(src_h, seg_for_copy.rows - src_y);
    if (dst_x + src_w > canvas.cols) src_w = canvas.cols - dst_x;
    if (dst_y + src_h > canvas.rows) src_h = canvas.rows - dst_y;
    if (src_w <= 0 || src_h <= 0) {
        cv::resize(seg_for_copy, out_mask, cv::Size(orig_w, orig_h), 0, 0, cv::INTER_NEAREST);
        return;
    }

    cv::Rect src_roi(src_x, src_y, src_w, src_h);
    cv::Rect dst_roi(dst_x, dst_y, src_w, src_h);
    seg_for_copy(src_roi).copyTo(canvas(dst_roi));

    // Finally resize canvas back to original image size with nearest neighbor
    cv::resize(canvas, out_mask, cv::Size(orig_w, orig_h), 0, 0, cv::INTER_NEAREST);
}

bool stdc_process_output(const stdc::OutputView& output,
                         SegmentationResult& result, std::string& error) {
    result = {};
    std::vector<uint8_t> labels;
    if (!stdc::segmentation_argmax(output, labels, result.class_counts,
                                   result.confidence_score, error)) return false;
    result.segmentation_mask = cv::Mat(static_cast<int>(output.layout.height),
                                       static_cast<int>(output.layout.width), CV_8UC1);
    std::memcpy(result.segmentation_mask.data, labels.data(), labels.size());
    result.total_pixels = static_cast<int>(labels.size());
    result.model_width = static_cast<int>(output.layout.width);
    result.model_height = static_cast<int>(output.layout.height);
    return true;
}

void apply_segmentation_colormap(const cv::Mat& segmentation_mask, cv::Mat& colored_mask) {
    // Ensure runtime_palette has entries for all classes
    if ((int)runtime_palette.size() < STDC_OUTPUT_CHANNELS) {
        // Standard Cityscapes 19-class palette in BGR order for OpenCV visualization.
        static const cv::Vec3b default_pal[19] = {
            {128, 64, 128},{232, 35, 244},{70, 70, 70},{156, 102, 102},{153, 153, 190},{153, 153, 153},
            {30, 170, 250},{0, 220, 220},{35, 142, 107},{152, 251, 152},{180, 130, 70},{60, 20, 220},
            {0, 0, 255},{142, 0, 0},{70, 0, 0},{100, 60, 0},{100, 80, 0},{230, 0, 0},{32, 11, 119}
        };
        runtime_palette.resize(STDC_OUTPUT_CHANNELS);
        for (int i = 0; i < STDC_OUTPUT_CHANNELS; ++i) {
            if (i < 19) runtime_palette[i] = default_pal[i];
            else runtime_palette[i] = cv::Vec3b(128,128,128);
        }
    }

    // 创建彩色掩码
    colored_mask.create(segmentation_mask.rows, segmentation_mask.cols, CV_8UC3);
    const int n_pal = static_cast<int>(runtime_palette.size());

    // 应用调色板映射 (raw row pointers)
    for (int h = 0; h < segmentation_mask.rows; h++) {
        const uint8_t* src_row = segmentation_mask.ptr<uint8_t>(h);
        uint8_t* dst_row = colored_mask.ptr<uint8_t>(h);
        for (int w = 0; w < segmentation_mask.cols; w++) {
            uint8_t class_id = src_row[w];
            if (class_id < n_pal) {
                const cv::Vec3b& col = runtime_palette[class_id];
                dst_row[3 * w + 0] = col[0];
                dst_row[3 * w + 1] = col[1];
                dst_row[3 * w + 2] = col[2];
            } else {
                dst_row[3 * w + 0] = 0;
                dst_row[3 * w + 1] = 0;
                dst_row[3 * w + 2] = 0;
            }
        }
    }
}

void draw_bboxes(cv::Mat& img, const std::vector<ObjInfo>& result)
{
    float width = img.cols;
    float height = img.rows;
    float gain = MIN(IMG_WIDTH / width, IMG_HEIGHT / height);
    float pad_w = (IMG_WIDTH - width * gain) / 2;
    float pad_h = (IMG_HEIGHT - height * gain) / 2;
    
    stringstream str;
    for (int i = 0; i <  result.size(); i++)
    {
        int cls_id = result[i].classId;
        std::string cls_name = coco_classes[cls_id];
        cv::Scalar color = coco_colors[cls_id];

        float score = result[i].score;
        std::string score_str = std::to_string(score);
        std::string confidence = score_str.substr(0, 4);

        int x1 = (int)((result[i].x1 - pad_w) / gain);
        int y1 = (int)((result[i].y1 - pad_h) / gain);
        int x2 = (int)((result[i].x2 - pad_w) / gain);
        int y2 = (int)((result[i].y2 - pad_h) / gain);

        cv::rectangle(img, cv::Rect(cv::Point2i(x1, y1), cv::Point2i(x2, y2)), color, 1);
        string label = cls_name + " " + confidence;
        cv::putText(img, label, cv::Point2i(x1 + 10, y1 - 10), cv::FONT_HERSHEY_SIMPLEX, 1.2, color, 2, cv::LINE_AA);
    }
}

void save_frame(struct user_buffer *buffers,
                       struct v4l2_buffer *v4l2_buf, void *data){
    uint8_t v;
    uint8_t nview;

    nview = buffers->nview;
    for (v = 0; v < nview; ++v) {
        // struct memory_map *map;
        struct v4l2_buffer *view;
        char filename[NAME_MAX];
        FILE *ofp;

        view = &v4l2_buf->m.views[v];

        if (!view->bytesused)
            continue;
        if (snprintf(filename, sizeof(filename), "v%u-%06u-%06lu-%06lu.yuv", v,
                     view->sequence, view->timestamp.tv_sec,
                     view->timestamp.tv_usec) < 0) {
            fprintf(
                stderr,
                "Failed to generate filename for view %u, frame %u, err: %s, %d\n",
                view->index, view->sequence, strerror(errno), errno);
            return;
        }

        ofp = fopen(filename, "wb");
        if (ofp == NULL) {
            fprintf(stderr, "Failed to create file %s, err: %s, %d\n", filename,
                    strerror(errno), errno);
            return;
        }
        data_map = (struct memory_map *)buffers->map + view->index * nview + v;
        fwrite(data_map->start, view->bytesused, 1, ofp);
        fclose(ofp);
    }
}

void show_frame_info(struct user_buffer *buffers,
                            struct v4l2_buffer *v4l2_buf, void *data){
    uint8_t v;
    uint8_t nview;

    nview = buffers->nview;
    for (v = 0; v < nview; ++v) {
        // struct memory_map *map;
        struct v4l2_buffer *view;

        data_map = (struct memory_map *)buffers->map + v4l2_buf->index * nview + v;
        view = &v4l2_buf->m.views[v];
        #if HAOYU_DEBUG
        if (data_map->start)
            printf(
                "index: %d, view: %u, used: %9u, len: %9u, start: 0x%016llX, content: 0x%08X\n",
                view->index, v, view->bytesused, view->length,
                (long long)data_map->start, *(int32_t *)data_map->start);
        #endif
    }
}

// Process frames from camera, call ops() to handle each frame
void process_frames(int camera_fd, struct user_buffer *buffers, frame_ops ops,
                           unsigned int num){
    unsigned int loop;
    struct v4l2_buffer *views;

    views = (struct v4l2_buffer *)calloc(buffers->nview, sizeof(*views));
    if (views == NULL) {
        fprintf(stderr, "Failed to alloc views buffer, err: %s, %d\n",
                strerror(errno), errno);
        return;
    }

    loop = 0;
    while (loop++ < num) {
        int rv;
        fd_set fds;
        struct timeval tv;
        struct v4l2_buffer buf;

        FD_ZERO(&fds);
        FD_SET(camera_fd, &fds);
        tv.tv_sec = 2;
        tv.tv_usec = 0;
        rv = select(camera_fd + 1, &fds, NULL, NULL, &tv);
        if (-1 == rv) {
            if (EINTR == errno) {
                printf("Select interrupted\n");
                continue;
            } else {
                fprintf(stderr, "Failed to do select, err: %s, %d\n",
                        strerror(errno), errno);
                break;
            }
        }
        if (0 == rv) {
            fprintf(stderr, "Select timeout\n");
            continue;
        }

        memset(&buf, 0, sizeof(buf));
        buf.memory = V4L2_MEMORY_MMAP;
        buf.length = buffers->nview;
        buf.m.views = views;
        // Get frame
        rv = video_dqbuf(camera_fd, &buf);
        if (rv < 0) {
            fprintf(stderr, "Failed to dequeue buffer, err: %s, %d\n",
                    strerror(errno), errno);
            break;
        }
        buf_index = buf.index;
        ops(buffers, &buf, NULL);

        // Return buffer to queue
        if (video_qbuf(camera_fd, &buf) < 0) {
            fprintf(stderr, "Failed to queue buffer, err: %s, %d\n",
                    strerror(errno), errno);
            break;
        }
    }
}

int dump_cap(int camera_fd)
{
    struct v4l2_capability cap;

    printf("Query capabilities:\n");
    if (video_query_cap(camera_fd, &cap) < 0) {
        fprintf(stderr, "Failed to query capabilities, err: %s, %d\n",
                strerror(errno), errno);
        return -1;
    }

    printf("%-16s: %s\n", "Driver", cap.driver);
    printf("%-16s: %s\n", "Card", cap.card);
    printf("%-16s: %s\n", "Bus", cap.bus_info);
    printf("%-16s: %d\n", "Version", cap.version);
    printf("%-16s: 0x%08X\n", "Capabilities", cap.capabilities);
    printf("%-16s: 0x%08X\n\n", "Device Caps", cap.device_caps);

    return 0;
}

int dump_curr_format(int camera_fd){
    int i;
    struct v4l2_format fmt;

    printf("Get format:\n");
    if (video_get_format(camera_fd, &fmt)) {
        fprintf(stderr, "Failed to get current format, err: %s, %d\n",
                strerror(errno), errno);
        return -1;
    } else {
        for (i = 0; i < VIDEO_MAX_VIEWS; ++i) {
            if (fmt.fmt.pix_mv[i].pixelformat != 0) {
                printf("View %d format:\n", i);
                dump_pix_format(&fmt.fmt.pix_mv[i]);
            }
        }
    }

    return 0;
}

int set_format(int camera_fd, int viewmap){
    int i;
    struct v4l2_format fmt;

    printf("Set format:\n");
    memset(&fmt, 0, sizeof(fmt));
    for (i = 0; i < VIDEO_MAX_VIEWS; ++i)
        if (viewmap & (1 << i))
            fmt.fmt.pix_mv[i].pixelformat = V4L2_PIX_FMT_SGBRG12;

    if (video_set_format(camera_fd, &fmt)) {
        fprintf(stderr, "Failed to do set format, err: %s, %d\n",
                strerror(errno), errno);
        return 0;
    } else {
        viewmap = 0;
        for (i = 0; i < VIDEO_MAX_VIEWS; ++i) {
            if (fmt.fmt.pix_mv[i].pixelformat != 0) {
                printf("View %d format:\n", i);
                dump_pix_format(&fmt.fmt.pix_mv[i]);
                if (fmt.fmt.pix_mv[i].flags & V4L2_PIX_FMT_FLAG_VIEW_OPENED)
                    viewmap |= (1 << i);
            }
        }
    }

    return viewmap;
}

struct user_buffer *prepare_bufs(int camera_fd, uint8_t viewmap){
    struct user_buffer *buffers;
    size_t buf_size;
    uint32_t buf_count;
    uint8_t nview;
    int i;
    struct v4l2_buffer *views;

    #if HAOYU_DEBUG
    printf("Prepare buffers:\n");
    #endif
    buf_count = req_bufs(camera_fd);
    if (buf_count == 0)
        return NULL;

    nview = 0;
    for (i = 0; i < VIDEO_MAX_VIEWS; ++i)
        if (viewmap & (1 << i))
            ++nview;
    buf_size = sizeof(*buffers) + sizeof(*buffers->map) * buf_count * nview;
    buffers = (struct user_buffer *)malloc(buf_size);
    if (!buffers) {
        fprintf(stderr, "Failed to alloc buffers, err: %s, %d\n",
                strerror(errno), errno);
        return NULL;
    }
    memset(buffers, 0, buf_size);
    buffers->count = buf_count;

    views = (struct v4l2_buffer *)calloc(nview, sizeof(*views));
    if (views == NULL) {
        fprintf(stderr, "Failed to alloc views buffer, err: %s, %d\n",
                strerror(errno), errno);
        release_buffers(buffers);
        return NULL;
    }
    buffers->nview = nview;

    for (i = 0; i < buf_count; i++) {
        int j;
        struct v4l2_buffer buf;
        struct memory_map *map;
        enum v4l2_memory mem;

        mem = V4L2_MEMORY_MMAP;
        // Query buffer to get physical address and size
        if (video_query_buf(camera_fd, &mem, i, &nview, views)) {
            fprintf(stderr, "Failed to query buf %u, err: %s, %d\n", i,
                    strerror(errno), errno);

            free(views);
            release_buffers(buffers);
            return NULL;
        }

        for (j = 0; j < buffers->nview; ++j) {
            map = (struct memory_map *)buffers->map + i * nview + j;
            map->length = views[j].length;
            map->start = mmap(NULL, views[j].length, PROT_READ | PROT_WRITE,
                              MAP_SHARED, camera_fd, views[j].m.offset);
            if (MAP_FAILED == map->start) {
                fprintf(stderr, "Failed to do mmap, err: %s, %d\n",
                        strerror(errno), errno);

                free(views);
                release_buffers(buffers);
                return NULL;
            }
            #if HAOYU_DEBUG
            printf(
                "map: index: %u, view: %u, start: 0x%016llX, length: %9lu, offset: 0x%08X\n",
                i, j, (long long)map->start, map->length, views[j].m.offset);
            #endif
        }

        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        buf.length = nview;
        buf.m.views = views;
        // Queue buffer
        if (video_qbuf(camera_fd, &buf)) {
            fprintf(stderr, "Failed to queue buf %u, err: %s, %d\n", i,
                    strerror(errno), errno);

            free(views);
            release_buffers(buffers);
            return NULL;
        }
    }

    free(views);
    printf("\n");
    return buffers;
}

int export_bufs(int camera_fd, struct user_buffer *buffers, uint8_t viewmap){
    uint32_t buf_count;
    uint32_t i;

    buf_count = buffers->count;
    for (i = 0; i < buf_count; i++) {
        int j;

        for (j = 0; j < buffers->nview; ++j) {
            struct v4l2_exportbuffer expbuf;

            if (video_export_buf(camera_fd, i, j, &expbuf) < 0) {
                fprintf(stderr,
                        "Failed to do export buffer %u-%u, err: %s, %d\n", i, j,
                        strerror(errno), errno);
                continue;
            }
            #if HAOYU_DEBUG
            printf("exp: index: %u, view: %u, fd: %d\n", i, j, expbuf.fd);
            #endif
            camera_dma_fds[i] =  expbuf.fd;
        }
    }

    return 0;
}

int req_bufs(int camera_fd){
    uint32_t buf_num;

    #if HAOYU_DEBUG
    printf("Request buffers:\n");
    #endif
    buf_num = BUFFER_COUNT;

    if (video_req_bufs(camera_fd, V4L2_MEMORY_MMAP, &buf_num)) {
        fprintf(stderr, "Failed to request buffers, err: %s, %d\n",
                strerror(errno), errno);
        return 0;
    }

    return buf_num;
}

void release_buffers(struct user_buffer *buffers){
    uint32_t i;
    uint8_t nview;

    nview = buffers->nview;
    for (i = 0; i < buffers->count; ++i) {
        int j;
        struct memory_map *map;

        for (j = 0; j < nview; ++j) {
            map = (struct memory_map *)buffers->map + i * nview + j;
            if (map->start != NULL) {
                #if HAOYU_DEBUG
                printf(
                    "munmap: index: %u, view: %u, start: 0x%016llX, length: %9lu\n",
                    i, j, (long long)map->start, map->length);
                #endif
                munmap(map->start, map->length);
            }
        }
    }

    free(buffers);
}

