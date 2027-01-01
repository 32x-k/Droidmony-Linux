"""Limit the opt-in RADV renderer to a single Strix Halo render node."""
import os
from pathlib import Path
import re
import stat

PCI_IDS=('0x1002','0x1586')


def select_node():
    nodes=[]
    for path in Path('/sys/class/drm').glob('renderD*'):
        if not re.fullmatch(r'renderD[0-9]+',path.name):
            continue
        pci=path/'device'
        if not (pci/'vendor').is_file() or not (pci/'device').is_file():
            continue
        if tuple((pci/f).read_text().strip() for f in ('vendor','device'))!=PCI_IDS:
            continue
        if (pci/'driver').resolve(strict=True).name!='amdgpu':
            continue
        node=Path('/dev/dri')/path.name
        if not node.exists():
            continue
        s=node.lstat()
        if not stat.S_ISCHR(s.st_mode) or os.major(s.st_rdev)!=226 or os.minor(s.st_rdev)!=int(path.name[7:]):
            raise RuntimeError('unexpected DRM render device')
        if (path/'dev').read_text().strip()!=f'226:{os.minor(s.st_rdev)}':
            raise RuntimeError('sysfs and render node disagree')
        if not os.access(node,os.R_OK|os.W_OK):
            raise RuntimeError('render node is not accessible to this user')
        nodes.append((node,path.resolve(strict=True),pci.resolve(strict=True)))
    if len(nodes)!=1:
        raise RuntimeError('one accessible AMD Strix Halo render node is required, try native for CPU rendering')
    return nodes[0]


def mounts():
    node,drm,pci=select_node()
    if drm.parent.parent!=pci or not pci.is_relative_to('/sys/devices') or drm.name!=node.name:
        raise RuntimeError('unexpected DRM topology')
    # The ICD uses libdrm to enumerate /dev/dri and match its PCI function.
    # No card node, KFD, other GPU, host home or full sysfs mount.
    minor=node.name[7:]
    result=['--dev-bind',str(node),str(node),'--setenv','DM_DRM_NODE',str(node),
            '--dir',str(drm),'--symlink',str(pci),str(drm/'device'),
            '--symlink',str(drm),'/sys/dev/char/226:'+minor,
            '--symlink',str(drm),'/sys/class/drm/'+node.name,
            '--dir','/sys/bus/pci/drivers/amdgpu',
            '--symlink','/sys/bus/pci',str(pci/'subsystem'),
            '--symlink','/sys/bus/pci/drivers/amdgpu',str(pci/'driver')]
    for f in (drm/'dev',drm/'uevent',*(pci/k for k in
             ('uevent','vendor','device','revision','subsystem_vendor','subsystem_device','class'))):
        result+=['--ro-bind',str(f),str(f)]
    ids=Path('/usr/share/libdrm/amdgpu.ids')
    if ids.is_file():
        result+=['--ro-bind',str(ids),str(ids)]
    return result


def check_rows(output):
    lines=output.splitlines()
    if not any(line.startswith(b'RADV iGPU AMD Radeon ') and
               line.endswith(b'(RADV STRIX_HALO), CPU-visible device-local DMA-BUF')
               for line in lines):
        raise RuntimeError('unsupported RADV device report')
    for marker in (b"OK  1280x800 GPU writes visible through the composer's DMA-BUF mapping",
                   b'OK  7 DMA-BUF imports with device-local, CPU-visible, coherent memory',
                   b'OK  72 linear image layouts, including both YUV planes and allocation size'):
        if lines.count(marker)!=1:
            raise RuntimeError('missing or ambiguous RADV probe result: '+marker.decode())


def preflight(repo,boot):
    """Only the disposable probe may run without first passing both checks."""
    import subprocess
    stamp=repo/'build/linux/stock/extracted'
    if stamp.read_bytes().strip()!=b'HAD-W24 7.0.0.105':
        raise RuntimeError('unsupported PC firmware marker')
    gpu=mounts()
    if boot:
        # The child invokes linux/run for dm-vk-probe only, never init.
        result=subprocess.run([repo/'linux/test-igpu','--guest'],cwd=repo,
                              check=True,timeout=110,stdout=subprocess.PIPE)
        check_rows(result.stdout)
        if b'OK  OHOS Vulkan on Strix Halo, 4096 RGBA8 pixels, disposable guest removed' not in result.stdout.splitlines():
            raise RuntimeError('guest graphics probe incomplete')
        if mounts()!=gpu:
            raise RuntimeError('render device changed during preflight')
    return gpu
