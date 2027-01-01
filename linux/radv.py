"""Produce a separate RADV guest ICD from the pinned adapted source."""
from pathlib import Path
import sys

source=Path(sys.argv[1]).read_text()
for old,new in (
    ('#include "hostmem.hpp"','#include "dmabuf.hpp"'),
    ('#include "linear.hpp"',''),
    # Use the existing direct native-buffer path, not the CPU fallback's
    # intermediate VkImage and per-row copy.
    ('if(nb){auto r=hrCreate(d,ci,nb->handle,o);hrnote("image",r);return r;}',
     'if(nb&&!nb->handle)return VK_ERROR_INVALID_EXTERNAL_HANDLE;'),
    ('hrUnmap(d,i);',''),
    ('"VK_EXT_external_memory_host", "VK_KHR_push_descriptor"',
     '"VK_KHR_external_memory_fd", "VK_EXT_external_memory_dma_buf", "VK_KHR_push_descriptor"'),
    ('if(!r)r=D(vkBindImageMemory)(d,b[i].image,m,0); if(r)return r;',
     'if(r)return r; r=D(vkBindImageMemory)(d,b[i].image,m,0); '
     'if(r){x_vkFreeMemory(d,m,nullptr);return r;}'),
):
    if source.count(old)!=1:
        sys.exit('Unexpected upstream ICD layout near '+old[:40])
    source=source.replace(old,new)
Path(sys.argv[2]).write_text(source)
