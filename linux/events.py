"""Send Linux input reports only to the active guest's disposable FIFOs."""
import os
from pathlib import Path
import re
import stat
import struct
import time

sessions=Path(__file__).resolve().parents[1]/'build/linux/sessions'


def current(profile=None):
    marker=sessions/'latest'
    if profile is not None:
        if not re.fullmatch(r'[a-zA-Z0-9][a-zA-Z0-9_-]{0,47}',profile):
            raise ValueError('invalid profile')
        marker=sessions.parent/'profiles'/profile/'session'
    if marker.is_symlink() or marker.stat().st_size>128:
        raise ValueError('invalid session marker')
    key=marker.read_text().strip()
    if not re.fullmatch('tmp[a-zA-Z0-9_]+',key):
        raise ValueError('invalid session identifier')
    return sessions/key


def report(session, device, events):
    if (session.parent!=sessions or session.is_symlink() or
            (session/'finished').exists() or device not in range(4)):
        raise ValueError('no active guest')
    directory=os.open(session/'input',os.O_RDONLY|os.O_DIRECTORY|os.O_NOFOLLOW)
    try:
        name=f'event{device}'
        if not stat.S_ISFIFO(os.stat(name,dir_fd=directory,follow_symlinks=False).st_mode):
            raise ValueError('not an input pipe')
        fd=os.open(name,os.O_WRONLY|os.O_NONBLOCK|os.O_NOFOLLOW,dir_fd=directory)
    finally:
        os.close(directory)
    try:
        if not stat.S_ISFIFO(os.fstat(fd).st_mode):
            raise ValueError('input pipe replaced')
        stamp=time.monotonic_ns()//1000
        payload=b''.join(struct.pack('<qqHHi',stamp//1000000,stamp%1000000,kind,code,value)
                         for kind,code,value in [*events,(0,0,0)])
        if len(payload)>4096 or os.write(fd,payload)!=len(payload):
            raise OSError('incomplete input report')
    finally:
        os.close(fd)


def touch(session,action,x=0,y=0):
    if action not in ('down','move','up') or not (0<=x<1280 and 0<=y<800):
        raise ValueError('invalid touch')
    events=[(3,0x2f,0)]
    if action=='up':
        events.extend([(3,0x39,-1),(1,0x14a,0)])
    else:
        if action=='down':
            events.append((3,0x39,(time.monotonic_ns()//1000)%65535+1))
        events.extend([(3,0x35,x),(3,0x36,y),(3,0,x),(3,1,y)])
        if action=='down':
            events.append((1,0x14a,1))
    report(session,0,events)


def key(session,code,down):
    if not 1<=code<=248:
        raise ValueError('unsupported key')
    report(session,1 if code in (113,114,115,116,158) else 2,[(1,code,int(down))])


def mouse_move(session,previous,x,y):
    """As in Mouse.step, overshoot a boundary to synchronize at the edge."""
    if not (0<=x<1280 and 0<=y<800):
        raise ValueError('invalid pointer position')
    if previous is None:
        report(session,3,[(2,0,-30000),(2,1,-30000)])
        previous=(0,0)
    def step(old,new,limit):
        if new==old:
            return 0
        return new-old+(-limit if new==0 else limit if new==limit else 0)
    if previous!=(x,y):
        report(session,3,[(2,0,step(previous[0],x,1279)),(2,1,step(previous[1],y,799))])


def mouse_button(session,button,down):
    if button not in range(5):
        raise ValueError('invalid mouse button')
    report(session,3,[(1,0x110+button,int(down))])


def mouse_wheel(session,dx,dy):
    events=[]
    for axis,hires,value in ((8,11,dy),(6,12,dx)):
        if value:
            events.extend([(2,axis,int(value/120)),(2,hires,value)])
    if events:
        report(session,3,events)
