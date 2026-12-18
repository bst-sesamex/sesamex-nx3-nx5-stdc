#ifndef _BST_HWCV_USER_API_H
#define _BST_HWCV_USER_API_H
#include <stdint.h>
namespace bhwcv {

#ifdef __cplusplus
extern "C" {
#endif
#define EXPORT_API __attribute__((visibility("default")))

typedef enum hwcv_img_format {
    HWCV_FMT_RGB888 = 0,
    HWCV_FMT_RGB888_PLANAR,
    HWCV_FMT_YUV422_YUYV,
    HWCV_FMT_YUV422_UYVY,
    HWCV_FMT_NV12,
    HWCV_FMT_NV21,
    HWCV_FMT_YUV420_PLANAR,
    HWCV_FMT_YUV422_PLANAR,
} hwcv_img_format_e;

typedef enum hwcv_gwarp_interp {
    HWCV_INTERPOLATION_BICUBIC,
    HWCV_INTERPOLATION_BILINEAR,
} hwcv_gwarp_interp_e;

typedef enum hwcv_mem_type { HWCV_MEM_USER, HWCV_MEM_DMA } hwcv_mem_type_e;

typedef struct hwcv_img_attr {
    unsigned int roi_width;
    unsigned int roi_height;
    unsigned int whole_width;
    unsigned int whole_height;
    unsigned int xoffset;
    unsigned int yoffset;
    hwcv_img_format_e format;
} hwcv_img_attr_t;

typedef struct hwcv_buffer {
    void *user_vaddr;
    unsigned int size;
    unsigned int byte_used;
    unsigned int phy_addr;
    int fd;
    hwcv_mem_type_e type;
    bool need_sync_cache;
} hwcv_buffer_t;

typedef unsigned long handle_t;

EXPORT_API int bst_hwcv_open(handle_t *handle);
EXPORT_API int bst_hwcv_close(handle_t handle);
EXPORT_API int bst_hwcv_alloc_buf(handle_t handle, hwcv_mem_type_e buf_type, unsigned int buf_size, hwcv_buffer_t *buf);
EXPORT_API int bst_hwcv_free_buf(handle_t handle, hwcv_buffer_t *buf);
EXPORT_API int bst_hwcv_import_buf(handle_t handle, int buf_fd, unsigned int byte_used, int buf_offset,
                                   hwcv_buffer_t *buf);
EXPORT_API int bst_hwcv_return_buf(handle_t handle, hwcv_buffer_t *buf);
EXPORT_API int bst_hwcv_generate_scaler_table(handle_t handle, unsigned int in_width, unsigned int in_height,
                                              unsigned int out_width, unsigned int out_height,
                                              hwcv_buffer_t *table_buf);
EXPORT_API int bst_hwcv_generate_convert_table(handle_t handle, unsigned int width, unsigned int height,
                                               hwcv_buffer_t *table_buf);
EXPORT_API int bst_hwcv_do_gwarp(handle_t handle, hwcv_gwarp_interp_e interp, hwcv_img_attr_t *in_img,
                                 hwcv_img_attr_t *out_img, hwcv_buffer_t *in_buf, hwcv_buffer_t *out_buf,
                                 hwcv_buffer_t *table_buf, unsigned char engine_id);
EXPORT_API int bst_hwcv_do_sbs_gwarp(handle_t handle, hwcv_gwarp_interp_e interp, hwcv_img_attr_t *in_img,
                                     hwcv_img_attr_t *out_img, hwcv_buffer_t *in_buf, hwcv_buffer_t *out_buf,
                                     hwcv_buffer_t *table_buf, unsigned char engine_id, unsigned char sensor_id);
EXPORT_API int bst_hwcv_do_scaler(handle_t handle, hwcv_img_attr_t *in_img, hwcv_img_attr_t *out_img,
                                  hwcv_buffer_t *in_buf, hwcv_buffer_t *out_buf, hwcv_buffer_t *table_buf);
EXPORT_API int bst_hwcv_do_pyramid(handle_t handle, hwcv_img_attr_t *in_img, hwcv_img_attr_t *out_img,
                                   bool gauss_enable, unsigned char layer_num, hwcv_buffer_t *in_buf,
                                   hwcv_buffer_t *out_buf);

#ifdef __cplusplus
}
#endif

}  // namespace bhwcv
#endif
