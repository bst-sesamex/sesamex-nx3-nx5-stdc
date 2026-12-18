#include "video.h"

#include "linux/videodev2.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

int video_open(unsigned int index){
    char dev[PATH_MAX];
    int fd;
    int rv;

    rv = snprintf(dev, sizeof(dev), "/dev/video%d", index);
    if (rv < 0)
        return -ENOMEM;

    fd = open(dev, O_RDWR);
    if (fd < 0)
        return -errno;

    return fd;
}

// Ensure fixed width integer types are available
#include <cstdint>

int video_req_bufs(int fd, enum v4l2_memory m, uint32_t *num)
{
    int rv;
    struct v4l2_requestbuffers req;

    memset(&req, 0, sizeof(req));
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MVIEW;
    req.count = *num;
    req.memory = m;

    rv = ioctl(fd, VIDIOC_REQBUFS, &req);
    if (rv == 0)
        *num = req.count;

    return rv;
}

int video_query_buf(int fd, enum v4l2_memory *m, uint32_t index, uint8_t *nview,
                    struct v4l2_buffer *views)
{
    int rv;
    struct v4l2_buffer buf;

    memset(&buf, 0, sizeof(buf));
    memset(views, 0, *nview * sizeof(*views));
    buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MVIEW;
    buf.index = index;
    buf.length = *nview;
    buf.m.views = views;

    rv = ioctl(fd, VIDIOC_QUERYBUF, &buf);
    if (rv == 0) {
        *m = (enum v4l2_memory )buf.memory;
        *nview = buf.length;
    }

    return rv;
}

int video_export_buf(int fd, uint32_t index, uint32_t view,
                     struct v4l2_exportbuffer *expbuf)
{
    memset(expbuf, 0, sizeof(*expbuf));
    expbuf->type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MVIEW;
    expbuf->index = index;
    expbuf->view = view;
    expbuf->flags = O_CLOEXEC | O_RDWR;

    return ioctl(fd, VIDIOC_EXPBUF, expbuf);
}

int video_qbuf(int fd, struct v4l2_buffer *buf)
{
    buf->type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MVIEW;
    buf->flags = 0;
    buf->reserved = 0;
    buf->reserved2 = 0;

    return ioctl(fd, VIDIOC_QBUF, buf);
}

int video_dqbuf(int fd, struct v4l2_buffer *buf)
{
    buf->type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MVIEW;
    buf->reserved = 0;

    return ioctl(fd, VIDIOC_DQBUF, buf);
}

void dump_pix_format(struct v4l2_pix_format *format)
{
    size_t i;
    const char *fourcc;

    printf("%-16s: %u\n", "width", format->width);
    printf("%-16s: %u\n", "height", format->height);
    printf("%-16s: ", "pixelformat");
    for (i = 0, fourcc = (const char *)&format->pixelformat;
         i < sizeof(format->pixelformat); i++)
        printf("%c", fourcc[i]);
    printf("\n");
    printf("%-16s: %u\n", "bytesperline", format->bytesperline);
    printf("%-16s: %u\n", "sizeimage", format->sizeimage);
    printf("%-16s: 0x%04X\n", "flags", format->flags);
    printf("%-16s: %s\n", "opened",
           (format->flags & V4L2_PIX_FMT_FLAG_VIEW_OPENED) ? "true" : "false");
    if (format->priv == V4L2_PIX_FMT_PRIV_MAGIC) {
        printf("%-16s: %u\n", "field", format->field);
        printf("%-16s: %u\n", "colorspace", format->colorspace);
        printf("%-16s: %u\n", "ycbcr_enc", format->ycbcr_enc);
        printf("%-16s: %u\n", "quantization", format->quantization);
        printf("%-16s: %u\n", "xfer_func", format->xfer_func);
    }
    printf("\n");
}
