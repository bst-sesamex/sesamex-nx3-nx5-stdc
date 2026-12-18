#include <cstring>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>
#include "bst_hwcv_user_api.h"

using namespace bhwcv;

#define MAX_PLANAR_NUM 3
#define ALIGN(x, a) (((x) + ((a)-1)) & ~((a)-1))
#define KERNEL_VERSION_MAJOR 6
#define KERNEL_VERSION_MINOR 1
#define MIN(a, b) ((a < b) ? a : b)


typedef struct planar {
    int cnt;
    int size[3];
    int total_size;
} planar_t;

struct ion_dma_buf {
    int size;
    int fd;
    void *ptr;
};

int get_planar_attr(hwcv_img_format_e format, int width, int height, planar_t *planar)
{
    int size = 0;
    memset(planar, 0, sizeof(*planar));

    switch (format) {
        case HWCV_FMT_RGB888:
            planar->cnt = 1;
            planar->size[0] = ALIGN(3 * width, 16) * height;
            break;

        case HWCV_FMT_RGB888_PLANAR:
            size = ALIGN(width, 16) * height;
            planar->cnt = 3;
            planar->size[0] = size;
            planar->size[1] = size;
            planar->size[2] = size;
            break;

        case HWCV_FMT_YUV422_YUYV:
        case HWCV_FMT_YUV422_UYVY:
            size = ALIGN(2 * width, 16) * height;
            planar->cnt = 1;
            planar->size[0] = size;
            break;

        case HWCV_FMT_NV12:
        case HWCV_FMT_NV21:
            size = ALIGN(width, 16) * height;
            planar->cnt = 2;
            planar->size[0] = size;
            planar->size[1] = size / 2;
            break;

        case HWCV_FMT_YUV420_PLANAR:
            size = ALIGN(width, 16) * height;
            planar->cnt = 3;
            planar->size[0] = size;
            planar->size[1] = size / 2;
            planar->size[2] = size / 2;
            break;

        case HWCV_FMT_YUV422_PLANAR:
            size = ALIGN(width, 16) * height;
            planar->cnt = 2;
            planar->size[0] = size;
            planar->size[1] = size;
            break;
        default:
            printf("Unsupport this format, format = %d\n", format);
            return -1;
    }

    planar->total_size = planar->size[0] + planar->size[1] + planar->size[2];
    return 0;
}

void print_hwcv_buf(hwcv_buffer_t *buf)
{
    printf("Buf: uaddr[%p], size[%d], byte_used[%d], paddr[0x%08x], fd[0x%d], type[%d], sync[%d]\n",
    buf->user_vaddr, buf->size, buf->byte_used, buf->phy_addr, buf->fd, buf->type, buf->need_sync_cache);
}

int get_file_size(const char *file_name, int *size)
{
    int fd = 0;
    int ret = 0;
    int _size = 0;

    fd = open(file_name, O_RDONLY);
    if (fd < 0) {
        printf("Open file %s failed: %s\n", file_name, strerror(errno));
        return fd;
    }

    _size = lseek(fd, 0, SEEK_END);
    lseek(fd, 0, SEEK_SET);

    ret = close(fd);
    if (ret < 0) {
        printf("Close file %s failed: %s\n", file_name, strerror(errno));
        return ret;
    }

    *size = _size;

    return ret;
}

int read_file(const char *file_name, void *dst_buf, int size)
{
    int fd = 0;
    int ret = 0;

    fd = open(file_name, O_RDONLY);
    if (fd < 0) {
        printf("Open file %s failed: %s\n", file_name, strerror(errno));
        return fd;
    }

    ret = read(fd, dst_buf, size);
    if (ret < 0) {
        printf("Read file %s failed: %s\n", file_name, strerror(errno));
        return ret;
    }

    ret = close(fd);
    if (ret < 0) {
        printf("Close file %s failed: %s\n", file_name, strerror(errno));
        return ret;
    }

    return ret;
}

int write_file(const char *file_name, void *src_buf, int size)
{
    int fd = 0;
    int ret = 0;

    fd = open(file_name, O_CREAT | O_RDWR, S_IRWXU);
    if (fd < 0) {
        printf("Open file %s failed: %s\n", file_name, strerror(errno));
        return fd;
    }

    ret = write(fd, src_buf, size);
    if (ret < 0) {
        printf("Write file %s failed: %s\n", file_name, strerror(errno));
        return ret;
    }

    ret = close(fd);
    if (ret < 0) {
        printf("Close file %s failed: %s\n", file_name, strerror(errno));
        return ret;
    }

    return ret;
}

static uint64_t tick_ms()
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (ts.tv_sec * 1000 + ts.tv_nsec / 1000000);
}

float print_fps_per_interval(int32_t cameraId, uint64_t timeInterval)
{
    static uint64_t lastTime = tick_ms();
    static int frameCount = 0;
    float fps = 0;

    ++frameCount;
    uint64_t curTime = tick_ms();
    if (curTime - lastTime > timeInterval * 1000) {
        fps = (float)(frameCount * 1000) / (curTime - lastTime);
        frameCount = 0;
        lastTime = curTime;
        if (cameraId >= 0) {
            printf("HWCV Camera[%d]:: fps = %0.1f\n", cameraId, fps);
        } else {
            printf("Performance:: fps = %0.1f\n", fps);
        }

        return fps;
    }
    return 0;
}
