#include <sys/mman.h>
#include <sys/ioctl.h>
#include <ion/ion.h>
#include <linux/ion_4.19.h>
#include <linux/dma-buf.h>

static int ion_init(int *ion_fd, int *heap_id, const char *heap_name)
{
    int ret;
    int ion_fd_;
    int heap_id_;
    int heap_count;
    struct ion_heap_data *ion_heap_data;
    bool is_find_heap = false;

    ion_fd_ = ion_open();
    if (ion_fd_ < 0) {
        printf("ion_open failed, errno = %d\n", errno);
        return ion_fd_;
    }

    ret = ion_query_heap_cnt(ion_fd_, &heap_count);
    if (ret < 0) {
        printf("ion_query_heap_cnt failed, ret = %d\n", ret);
        return ret;
    }

    ion_heap_data = (struct ion_heap_data *)malloc(heap_count * sizeof(*ion_heap_data));
    ret = ion_query_get_heaps(ion_fd_, heap_count, ion_heap_data);
    if (ret < 0) {
        printf("ion_query_get_heaps failed, ret = %d\n", ret);
        return ret;
    }

    for (int i = 0; i < heap_count; i++) {
        printf("heap_id = %d, name = %s, type = %d\n", ion_heap_data[i].heap_id, ion_heap_data[i].name,
               ion_heap_data[i].type);
        if (!strcmp(ion_heap_data[i].name, heap_name)) {
            heap_id_ = ion_heap_data[i].heap_id;
            is_find_heap = true;
        }
    }
    if (!is_find_heap) {
        printf("Not find heap: %s\n", heap_name);
        return ret;
    }
    printf("target heap_id = %d\n", heap_id_);

    *ion_fd = ion_fd_;
    *heap_id = heap_id_;

    return 0;
}

static int ion_deinit(int ion_fd)
{
    int ret;

    ret = ion_close(ion_fd);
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
    struct ion_phys_data *phy_data;

    ret = ion_alloc_fd(ion_fd, size, 4096, (1 << heap_id), flag, &fd);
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

    ion_get_phys_segment_cnt(ion_fd, fd, &cnt);
    phy_data = (struct ion_phys_data *)malloc(cnt * sizeof(struct ion_phys_data));
    ion_get_phys_segments(ion_fd, fd, phy_data, cnt);
    for (int i = 0; i < cnt; i++) {
        printf("paddr: 0x%08x, length: %d\n", phy_data[i].phys_start, phy_data[i].length);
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