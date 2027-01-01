"""Stage Linux PC board data in a fresh layer, without writing to the source."""
import hashlib
import json
import math
import os
import re


def input_devices(stage_dir, pipes):
    """The runtime recognizes the sticky FIFO and its low three mode bits."""
    nodes = [
        ('msh touch screen', 'PROP=2\nEV=b\nKEY=400 0 0 0 0 0\nABS=260800000000003'),
        ('msh keys', 'PROP=0\nEV=3\nKEY=40000000 1e000000000000 0'),
        ('msh keyboard', 'PROP=0\nEV=100003\nKEY=1ffffffffffffff ffffffffffffffff ffffffffffffffff fffffffffffffffe'),
        ('msh mouse', 'PROP=0\nEV=7\nKEY=1f0000 0 0 0 0\nREL=1943'),
    ]
    classes = stage_dir/'sys/class/input'
    devices = stage_dir/'sys/dev/char'
    classes.mkdir(parents=True)
    devices.mkdir(parents=True)
    pipes.mkdir()
    held = []
    for i, (name, caps) in enumerate(nodes):
        dev = stage_dir/f'sys/devices/virtual/input/input{i}'
        event = dev/f'event{i}'
        event.mkdir(parents=True)
        (dev/'name').write_text(name+'\n')
        (dev/'uevent').write_text(f'PRODUCT=6/1/1/1\nNAME="{name}"\nPHYS="msh/input{i}"\n{caps}\n')
        (event/'uevent').write_text(f'MAJOR=13\nMINOR={64+i}\nDEVNAME=input/event{i}\n')
        (event/'dev').write_text(f'13:{64+i}\n')
        for src, dst in [(dev/'subsystem',classes),(event/'subsystem',classes),
                         (classes/dev.name,dev),(classes/event.name,event),(devices/f'13:{64+i}',event)]:
            src.symlink_to(os.path.relpath(dst,src.parent))
        if i==0:
            (dev/'size').write_text('1280 800\n')
        path = pipes/event.name
        os.mkfifo(path,0o600)
        os.chmod(path,0o1660|i)
        held.append(os.open(path,os.O_RDWR|os.O_NONBLOCK|os.O_CLOEXEC))
    return held


def pointer_ppi(width=1280, height=800, dpi=160):
    # Match Mouse.standard and GetDisplayCapability's integer millimetres.
    mm=math.hypot(width*254//(dpi*10),height*254//(dpi*10))
    inch=mm/25.4
    scale=1.0 if inch<1 else .7 if inch<8 else 1.0 if inch<18 else 1.2 if inch<27 else 1.6 if inch<55 else 2.4
    return round(math.hypot(width,height)*scale/inch,4)


def desktop_setup(repo):
    """Read the upstream virtual board preset as data, without running Java."""
    main=repo/'app/src/main/java/moe/n4tsu/ash/Main.java'
    literal=re.findall(r'"oobe_page\.json"\), ("(?:[^"\\]|\\.)*")\);',main.read_text())
    if len(literal)!=1:
        raise ValueError('unexpected Droidmony desktop preset')
    preset=json.loads(literal[0])
    # Keep the reviewed preset pinned. Do not silently adopt any change
    # to setup, consent or account pages made in a subsequent upstream sync.
    if hashlib.sha256(preset.encode()).hexdigest()!='d0f2171f39e702594696900b5eea6a98b715ae7febe8cd2ff7998e385a024906':
        raise ValueError('upstream virtual board preset changed')
    return preset


def stage(root, stage_dir, repo, *, software=False, virtual_pc=False):
    if stage_dir.resolve().is_relative_to(root.resolve()):
        raise ValueError('the PC board must be separate from the firmware')
    def put(path, value):
        dst = stage_dir / path
        dst.parent.mkdir(parents=True, exist_ok=True)
        dst.write_text(value)

    # Match the combination of partitions actually in the PC package.
    meta = 'sys_prod/etc/xml/compose_package_content.xml'
    if (root/meta).is_file() and not (root/'preload/etc/param/meta.para').exists():
        put(meta, (root/meta).read_text().replace('>yes<', '>no<'))
    # The physical PC ships with 304 dpi. Its 1280x800 virtual panel is
    # 160 dpi (scanout.cc). A mismatched logical DPI clips the setup wizard.
    panel='sys_prod/etc/window/resources/display_manager_config.xml'
    if (root/panel).is_file():
        config,count=re.subn(r'<dpi>\d+</dpi>', '<dpi>160</dpi>', (root/panel).read_text())
        if count!=1:
            raise ValueError('unexpected PC display density declaration')
        put(panel,config)
    pointer='system/etc/multimodalinput/pointer_motion_acceleration_config.json'
    if (root/pointer).is_file():
        config=json.loads((repo/'overlay/multimodalinput'/os.path.basename(pointer)).read_text())
        config['MouseDynamic']['standard_ppi']=pointer_ppi()
        put(pointer,json.dumps(config,separators=(',',':')))
    if software or virtual_pc:
        # Let the firmware create the cache in its offline graphics service's
        # own directory. Do not use the host's Mesa cache or the host home.
        commands=[]
        if software:
            commands.append('mkdir /data/local/dm-shaders 0700 graphics graphics')
        if virtual_pc:
            commands.append('setparam persist.time.timezone ${ohos.boot.msh_zone}')
        put('vendor/etc/init.msh.cfg',json.dumps({
            'jobs':[{'name':'post-fs-data','cmds':commands}],'services':[]}))
    hardware = 'chip_prod/etc/init/hdf_devhost.cfg'
    if (root/hardware).is_file():
        data = json.loads((root/hardware).read_text())
        # The native USB HAL requires the physical controller. No passthrough.
        data['services'] = [service for service in data['services'] if service['name'] != 'usb_host']
        put(hardware, json.dumps(data, separators=(',', ':')))
    # No physical camera is exposed to the guest. Like tools/stage.sh, do
    # not start the PC-only driver that otherwise exits and restarts at 10 Hz.
    camera='chip_prod/etc/init/CameraDaemon.cfg'
    if (root/camera).is_file():
        put(camera, (repo/'overlay/empty.cfg').read_text())
    if virtual_pc:
        # Exclusive to PCs initialized on the new Droidmony software board.
        # No writes to any firmware partition, account or activation state.
        if not (stage_dir/'.fake/proc/cmdline').is_file():
            raise ValueError('missing virtual PC identity')
        put('sys_prod/etc/oobe/oobe_page.json',desktop_setup(repo))
    else:
        # Older test profiles keep the identity with which they were booted.
        cmdline = (repo/'overlay/cmdline').read_text().strip()
        if (root.parent/'extracted').is_file() and (root.parent/'extracted').read_text().startswith('HAD-W24 '):
            cmdline += ' devmodel=HAD-W24 certifiedModel=HAD-W24 vendorcountry=hw/cn'
        put('.fake/proc/cmdline', cmdline+'\n')
        put('.fake/proc/dsmm/dsl', '')
    for kind, values in {'battery': {'type': 'Battery', 'capacity': '90', 'present': '1', 'status': 'Charging'},
                         'usb': {'online': '1'}}.items():
        for name, value in values.items():
            put(f'sys/class/power_supply/{kind}/{name}', value+'\n')
