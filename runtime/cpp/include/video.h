#ifndef __VIDEO_H__
#define __VIDEO_H__

#include "linux/videodev2.h"

#include <string.h>
#include <sys/ioctl.h>

/* 打开video设备
 * @index:  设备编号，引用到/dev/videoX
 *
 * 成功返回文件描述符，失败返回负的errno
 */
int video_open(unsigned int index);

/* 查询video设备能力
 * @fd:     video设备文件描述符
 * @cap:    存放输出结果
 *
 * 成功返回0，失败返回-1
 */
static inline int video_query_cap(int fd, struct v4l2_capability *cap)
{
    return ioctl(fd, VIDIOC_QUERYCAP, cap);
}

/* 获得video设备的当前格式
 * @fd:     video设备文件描述符
 * @fmt:    存放输出结果，fmt->pix_mv字段描述了各个view的情况
 *          pixelformat: 为0时，表明不支持这个view
 *          sizeimage: 当不从ISP驱动申请内存时，应使用此大小申请内存
 *          flags: V4L2_PIX_FMT_FLAG_VIEW_OPENED表明此view当前配置为打开的
 *          其它同V4L2框架定义
 *
 * 成功返回0，失败返回-1
 */
static inline int video_get_format(int fd, struct v4l2_format *fmt)
{
    memset(fmt, 0, sizeof(*fmt));
    fmt->type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MVIEW;

    return ioctl(fd, VIDIOC_G_FMT, fmt);
}

/* 设置video设备的当前格式
 * @fd:     video设备文件描述符
 * @fmt:    想要使用的格式，需为各个view填充好
 *          fmt->pix_mv字段的pixelformat，其它字段应清0
 *          成功返回后，各字段的含义同@video_get_format
 *
 * 成功返回0，失败返回-1
 */
static inline int video_set_format(int fd, struct v4l2_format *fmt)
{
    fmt->type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MVIEW;

    return ioctl(fd, VIDIOC_S_FMT, fmt);
}

/* 申请buffer
 * @fd:     video设备文件描述符
 * @m:      要使用的内存类型，参考enum v4l2_memory
 * @num:    要使用的buffer个数，成功时返回实际申请到的buffer个数
 *
 * 成功返回0，失败返回-1
 */
int video_req_bufs(int fd, enum v4l2_memory m, __u32 *num);

/* 查询buffer信息
 * @fd:     video设备文件描述符
 * @m:      要查询和将返回的内存类型，参考enum v4l2_memory
 * @index:  buffer index，范围从0到申请到的buffer个数-1
 * @nview:  views数组的大小，返回实际填充的大小，应这样设置：
 *          只打开了view 0或1，此值和数组大小为1
 *          打开了view 0和2，此值和数组大小为2，views信息按顺序存放
 * @views:  用来存放各个view buffer信息的数组
 *
 * 成功返回0，失败返回-1
 */
int video_query_buf(int fd, enum v4l2_memory *m, __u32 index, __u8 *nview,
                    struct v4l2_buffer *views);

/* 导出buffer fd，用于扩展V4L2_MEMORY_MMAP时的能力，仅适合于MMAP的buffer
 * @fd:     video设备文件描述符
 * @index:  buffer index，范围从0到申请到的buffer个数-1
 * @view:   view index，指向要导出的已打开的第几个view，如打开了view 0和view
 *          2，顺序是0,1
 * @expbuf: 存放输出结果，其fd可以导入给其它驱动
 *
 * 成功返回0，失败返回-1
 */
int video_export_buf(int fd, __u32 index, __u32 view,
                     struct v4l2_exportbuffer *expbuf);

/* 将buffer加入驱动的传入队列
 * @fd:     video设备文件描述符
 * @buf:    已填充好memory, index, length, views字段的buffer指针
 *          memory为DMABUF时，每次dqbuf后，重新qbuf，都要填充其fd
 *
 * 成功返回0，失败返回-1
 */
int video_qbuf(int fd, struct v4l2_buffer *buf);

/* 从驱动的传出队列获取一个buffer
 * @fd:     video设备文件描述符
 * @buf:    已填充好memory, length, views字段的buffer指针，成功调用存储返回结果
 *
 * 成功返回0，失败返回-1
 */
int video_dqbuf(int fd, struct v4l2_buffer *buf);

/* 打开video设备的流
 * @fd:     video设备文件描述符
 *
 * 成功返回0，失败返回-1
 */
static inline int video_stream_on(int fd)
{
    enum v4l2_buf_type type;

    type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MVIEW;

    return ioctl(fd, VIDIOC_STREAMON, &type);
}

/* 关闭video设备的流
 * @fd:     video设备文件描述符
 *
 * 成功返回0，失败返回-1
 */
static inline int video_stream_off(int fd)
{
    enum v4l2_buf_type type;

    type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MVIEW;

    return ioctl(fd, VIDIOC_STREAMOFF, &type);
}

void dump_pix_format(struct v4l2_pix_format *format);

#endif /* __VIDEO_H__ */
