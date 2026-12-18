#include <errno.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <linux/dma-buf.h>
#include <unistd.h>
#include "dma-heap.h"

#define DEVPATH "/dev/dma_heap"

static int dma_heap_open(const char *name)
{
    int ret, fd;
    char buf[256];

    ret = snprintf(buf, 256, "%s/%s", DEVPATH, name);
    if (ret < 0) {
        printf("snprintf failed!\n");
        return ret;
    }

    fd = open(buf, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        printf("open %s failed: %s\n", buf, strerror(errno));

    return fd;
}

static int dma_heap_close(int fd)
{
    int ret;

    ret = close(fd);
    if (ret < 0) return -errno;

    return ret;
}

static int dma_heap_alloc_fd(int fd, size_t len, unsigned int fd_flags, unsigned int heap_flags, int *dmabuf_fd)
{
    int ret;
    struct dma_heap_allocation_data data = {
        .len = len,
        .fd = 0,
        .fd_flags = fd_flags,
        .heap_flags = heap_flags,
    };

    if (!dmabuf_fd) return -EINVAL;
    
    ret = ioctl(fd, DMA_HEAP_IOCTL_ALLOC, &data);
    if (ret < 0) return ret;
    *dmabuf_fd = (int)data.fd;

    return ret;
}

static int dma_heap_query_phys_cnt(int fd, int dmabuf_fd, int *cnt)
{
    int ret;
    struct dma_heap_phys_query query = {
            .fd = (__u32)dmabuf_fd,
            .cnt = 0,
            .phys_addrs_ptr = 0
    };

    ret = ioctl(fd, DMA_HEAP_GET_PHYS_ADDRS, &query);
    if (ret < 0) return ret;
    *cnt = query.cnt;

    return ret;
}

static int dma_heap_query_phys(int fd, int dmabuf_fd, struct dma_heap_phys_data* dma_heap_phys_data, int count)
{
    int ret;
    struct dma_heap_phys_query query = {
            .fd = (__u32)dmabuf_fd,
            .cnt = (__u32)count,
            .phys_addrs_ptr = (__u64)dma_heap_phys_data
    };

    ret = ioctl(fd, DMA_HEAP_GET_PHYS_ADDRS, &query);
    if (ret < 0)
        return ret;

    return ret;
}

static int ion_init(int *ion_fd, int *heap_id, const char *heap_name)
{
    int ret;
    int ion_fd_;
    
    ion_fd_ = dma_heap_open(heap_name);
    if (ion_fd_ < 0) {
        printf("ion_open failed, errno = %d\n", errno);
        return ion_fd_;
    }
    
    *ion_fd = ion_fd_;

    return 0;
}

static int ion_deinit(int ion_fd)
{
    int ret;

    ret = dma_heap_close(ion_fd);
    if (ret < 0) {
        printf("ion_close failed, errno = %d\n", errno);
        return ret;
    }

    return 0;
}

int ion_allocate(int ion_fd, int size, int heap_id, int flag, struct ion_dma_buf *dma_buf)
{
    int ret;
    int fd;
    void *ptr;
    int cnt;
    struct dma_heap_phys_data *phy_data;

    ret = dma_heap_alloc_fd(ion_fd, size, O_RDWR | O_CLOEXEC, 0, &fd);
    if (ret < 0 || fd <= 0) {
        printf("ion_alloc_fd failed, ret = %d\n", ret);
        return ret;
    }

    ptr = mmap(NULL, size, PROT_WRITE | PROT_READ, MAP_SHARED, fd, 0);
    if (ptr == MAP_FAILED) {
        printf("mmap failed, errno = %d\n", errno);
        return -1;
    }

    printf("cma alloc: size: %d, fd: %d, uaddr: 0x%p\n", size, fd, ptr);
    dma_buf->size = size;
    dma_buf->fd = fd;
    dma_buf->ptr = ptr;

    dma_heap_query_phys_cnt(ion_fd, fd, &cnt);
    phy_data = (struct dma_heap_phys_data *)malloc(cnt * sizeof(struct dma_heap_phys_data));
    dma_heap_query_phys(ion_fd, fd, phy_data, cnt);
    for (int i = 0; i < cnt; i++) {
        printf("paddr: 0x%llx, length: %d\n", phy_data[i].phys_start, phy_data[i].length);
    }

    return 0;
}

int ion_deallocate(struct ion_dma_buf *dma_buf)
{
    int ret;

    ret = munmap(dma_buf->ptr, dma_buf->size);
    if (ret < 0) {
        printf("munmap failed, ret = %d\n", ret);
        return ret;
    }

    ret = close(dma_buf->fd);
    if (ret < 0) {
        printf("close buf fd failed, errno = %d\n", errno);
        return ret;
    }

    printf("cma free: size: %d, fd: %d, uaddr: 0x%p\n", dma_buf->size, dma_buf->fd, dma_buf->ptr);

    return 0;
}

int ion_sync_for_device(struct ion_dma_buf *dma_buf)
{
    int ret;
    struct dma_buf_sync sync;

    sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_WRITE;
    ret = ioctl(dma_buf->fd, DMA_BUF_IOCTL_SYNC, &sync);
    if (ret < 0) {
        printf("Sync device ioctl failed, errno: %s\n", strerror(errno));
        return ret;
    }

    return 0;
}

int ion_sync_for_cpu(struct ion_dma_buf *dma_buf)
{
    int ret;
    struct dma_buf_sync sync;

    sync.flags = DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ;
    ret = ioctl(dma_buf->fd, DMA_BUF_IOCTL_SYNC, &sync);
    if (ret < 0) {
        printf("Sync cpu ioctl failed, errno: %s", strerror(errno));
        return ret;
    }

    return 0;
}