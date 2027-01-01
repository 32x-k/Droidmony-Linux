// Allocate CPU-visible device-local storage in the display server, not in the guest.
// Both the Vulkan importer and the OHOS clients use the exported DMA-BUF.
// The server receives only the single render node selected by the launcher.
#pragma once
#include <amdgpu.h>
#include <amdgpu_drm.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/dma-buf.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static amdgpu_device_handle dm_bo_device;

static int dm_bo_open(void)
{
    const char *node=getenv("DM_DRM_NODE");
    const char base[]="/dev/dri/renderD";
    if (!node || strncmp(node,base,sizeof base-1) || !node[sizeof base-1] ||
        node[sizeof base-1+strspn(node+sizeof base-1,"0123456789")]) return -1;
    int fd=open(node,O_CLOEXEC|O_NOFOLLOW|O_RDWR);
    if (fd<0) return -1;
    uint32_t major_version,minor_version;
    int r=amdgpu_device_initialize(fd,&major_version,&minor_version,&dm_bo_device);
    close(fd);
    if (r) return -1;
    struct amdgpu_gpu_info info;
    if (amdgpu_query_gpu_info(dm_bo_device,&info) || info.asic_id!=0x1586) {
        amdgpu_device_deinitialize(dm_bo_device);
        dm_bo_device=NULL;
        return -1;
    }
    return 0;
}

static int dm_bo_alloc(uint64_t bytes)
{
    if (!dm_bo_device || !bytes || (bytes&4095) || bytes>(257ull<<20)) return -1;
    struct amdgpu_bo_alloc_request q;
    memset(&q,0,sizeof q);
    q.alloc_size=bytes;
    q.phys_alignment=4096;
    q.preferred_heap=AMDGPU_GEM_DOMAIN_VRAM;
    q.flags=AMDGPU_GEM_CREATE_CPU_ACCESS_REQUIRED;
    amdgpu_bo_handle bo;
    if (amdgpu_bo_alloc(dm_bo_device,&q,&bo)) return -1;
    uint32_t fd;
    int r=amdgpu_bo_export(bo,amdgpu_bo_handle_type_dma_buf_fd,&fd);
    amdgpu_bo_free(bo);
    if (r) return -1;
    if (fcntl((int)fd,F_SETFD,FD_CLOEXEC) ||
        lseek((int)fd,0,SEEK_END)!=(off_t)bytes || lseek((int)fd,0,SEEK_SET)!=0) {
        close((int)fd);
        return -1;
    }
    return (int)fd;
}

static int dm_bo_sync(int fd,uint64_t flags)
{
    struct dma_buf_sync sync={flags};
    int r;
    do r=ioctl(fd,DMA_BUF_IOCTL_SYNC,&sync); while (r<0 && (errno==EAGAIN || errno==EINTR));
    return r;
}
