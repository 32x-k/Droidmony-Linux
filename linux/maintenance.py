"""Discard only unreferenced, finished Droidmony sessions on Linux."""
import contextlib
import fcntl
import os
from pathlib import Path
import re
import shutil
import stat

from status import regular

KEY=re.compile(r'tmp[a-z0-9_]{8}')
REGULAR=set('arena rt.log batch.log kmsg tasks.log inspect.log services.log waits.log samgr.log '
            'frame.ppm frame.live frame.new power-control poweroff net network renderer '
            'meter panel-power checked-at finished'.split())


def marker(path):
    with regular(path) as fd:
        key=os.read(fd,128).strip().decode('ascii')
        if not KEY.fullmatch(key):
            raise ValueError('invalid session marker: '+str(path))
        return key


def protected(build):
    profiles=build/'profiles'
    markers=[build/'sessions/latest']
    if profiles.is_symlink():
        raise ValueError('invalid profiles directory')
    if profiles.exists():
        for d in profiles.iterdir():
            if d.is_symlink():
                raise ValueError('invalid profile directory')
            if d.is_dir():
                markers.append(d/'session')
    keys=set()
    for path in markers:
        try:
            keys.add(marker(path))
        except FileNotFoundError:
            pass
    return keys


def size_if_finished(path):
    # Older releases wrote an empty "finished". A live launcher holds the
    # directory lock through shutdown, even if the guest makes its own marker.
    entries={p.name:p for p in path.iterdir()}
    if 'finished' not in entries or 'rt.log' not in entries:
        return None
    blocks=0
    for name,p in entries.items():
        s=p.lstat()
        if s.st_uid!=os.getuid():
            return None
        blocks+=s.st_blocks
        if name=='input' and stat.S_ISDIR(s.st_mode) and not p.is_mount():
            for dev in p.iterdir():
                if not re.fullmatch('event[0-3]',dev.name) or not stat.S_ISFIFO(dev.lstat().st_mode):
                    return None
        elif name=='audio.pcm' and stat.S_ISFIFO(s.st_mode):
            continue
        elif name not in REGULAR or not stat.S_ISREG(s.st_mode) or s.st_nlink!=1:
            return None
    with regular(entries['finished']) as fd:
        if not re.fullmatch(rb'(?:[0-9]{1,3}\n?)?',os.read(fd,8)):
            return None
    return blocks*512


def collect(build, *, apply=False, only=None):
    """Return count and allocated bytes. Refuse links, unknown files and live runs."""
    root=build/'sessions'
    count=total=0
    if not root.exists():
        return count,total
    if root.resolve()!=root or not shutil.rmtree.avoids_symlink_attacks:
        raise ValueError('unsafe session directory or platform')
    with contextlib.ExitStack() as stack:
        flags=os.O_RDONLY|os.O_DIRECTORY|os.O_NOFOLLOW|os.O_CLOEXEC
        parent=os.open(root,flags)
        stack.callback(os.close,parent)
        fcntl.flock(parent,fcntl.LOCK_EX)
        active=protected(build)
        for name in os.listdir(parent):
            if not KEY.fullmatch(name) or name in active or (only is not None and name not in only):
                continue
            path=root/name
            if path.is_symlink() or not path.is_dir() or path.is_mount():
                continue
            with contextlib.ExitStack() as item:
                try:
                    fd=os.open(name,flags,dir_fd=parent)
                    item.callback(os.close,fd)
                    fcntl.flock(fd,fcntl.LOCK_EX|fcntl.LOCK_NB)
                except (BlockingIOError,FileNotFoundError):
                    continue
                if os.fstat(fd).st_uid!=os.getuid():
                    continue
                size=size_if_finished(path)
                if size is None:
                    continue
                if apply:
                    if not os.path.samestat(os.fstat(fd),path.lstat()) or name in protected(build):
                        continue
                    shutil.rmtree(name,dir_fd=parent)
                count+=1
                total+=size
    return count,total
