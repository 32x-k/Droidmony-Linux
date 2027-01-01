"""Droidmony Linux status. Read only this session's monitor and scanout."""
from collections import deque
import contextlib
import os
import re
import stat
import struct
import time
from ui_language import ui


@contextlib.contextmanager
def regular(path):
    fd=os.open(path,os.O_RDONLY|os.O_NONBLOCK|os.O_NOFOLLOW|os.O_CLOEXEC)
    try:
        if not stat.S_ISREG(os.fstat(fd).st_mode):
            raise ValueError('not a regular session file')
        yield fd
    finally:
        os.close(fd)


def read(path,limit=256,offset=0):
    try:
        with regular(path) as fd:
            if offset<0:
                offset=max(0,os.fstat(fd).st_size+offset)
            return os.pread(fd,limit,offset)
    except (OSError,ValueError):
        return b''


def network_mode(d):
    return read(d/'network',16).strip() or b'none'


def network_label(mode):
    return {b'none':ui('Offline', 'オフライン', '离线'), b'local':ui('Local only', 'ローカルのみ', '仅限本地'),
            b'internet':ui('Internet enabled', '外部通信許可', '已启用互联网连接'), b'':ui('Offline', 'オフライン', '离线')}.get(
                mode,ui('Network unknown', '通信設定不明', '网络设置未知'))


class Live:
    """Read live pixels only when changed. Retry a torn frame on the next tick."""
    header=struct.Struct('<QQQQ')
    size=1280*800*3
    def __init__(self):
        self.fd=None
        self.pulse=self.seq=self.lost=0
        self.visible=False

    def close(self):
        if self.fd is not None:
            os.close(self.fd)
        self.__init__()

    def frame(self,d):
        if self.fd is None:
            with regular(d/'frame.live') as fd:
                if os.fstat(fd).st_size!=self.size+self.header.size:
                    raise ValueError('incomplete live display')
                self.fd=os.dup(fd)
        header=os.pread(self.fd,self.header.size,0)
        if len(header)!=self.header.size:
            self.close()
            raise ValueError('invalid display')
        self.pulse,seq,visible,self.lost=self.header.unpack(header)
        if seq&1 or seq==self.seq:
            return None
        data=os.pread(self.fd,self.size,self.header.size)
        if len(data)!=self.size or os.pread(self.fd,8,8)!=header[8:16]:
            return None
        self.seq=seq
        self.visible=bool(visible)
        return data


class Startup:
    """Match the upstream Startup.kt service and bootevent estimate."""
    entry=re.compile(rb'<\d>')
    start=re.compile(rb'ServiceStart started info ([\w.:@+-]{1,128})\(pid')
    wait=re.compile(rb'ServiceLaunch name: bootevent\.([\w.]+)')
    event=re.compile(rb'Handle set param [^\n]*?key: bootevent\.([\w.]+)')
    complete=re.compile(rb'(?m)^guest\$ param get bootevent\.boot\.completed[ \t]*\r?\ntrue[ \t]*\r?$')
    def __init__(self):
        self.started=set()
        self.wanted=set()
        self.reached=set()
        self.program=''
        self.residue=b''
        self.offset=0
        self.up=False
        self.percent=5

    def feed(self,more):
        self.offset+=len(more)
        chunks=self.entry.split(self.residue+more)
        self.residue=b''
        if more:
            self.residue=chunks.pop()[:4096] if len(chunks)>1 else chunks.pop()[-4096:]
            if chunks:
                self.residue=b'<0>'+self.residue
        for entry in chunks[1:]:
            if m:=self.start.search(entry):
                self.program=m[1].decode('ascii')
                self.started.add(self.program)
            elif m:=self.wait.search(entry):
                self.wanted.add(m[1])
            elif b'All boot events are fired' in entry:
                self.up=True
            elif m:=self.event.search(entry):
                self.reached.add(m[1])
                self.up|=m[1] in (b'lockscreen.ready',b'launcher.ready')
        if self.started:
            part=min(len(self.started)/140,1)
            if self.wanted:
                part=(part+self.steps/len(self.wanted))/2
            self.percent=max(self.percent,99 if self.up else min(99,int(5+95*part)))

    @property
    def steps(self):
        return len(self.reached & self.wanted)


class Rate:
    """Same 20-bit counter, 4-sample window and 300 ms idle rule as Rate.kt."""
    def __init__(self):
        self.samples=deque(maxlen=4)
        self.fps=0

    def ask(self,pulse,now_us):
        t=pulse>>20
        mask=(1<<44)-1
        if not pulse or ((now_us-t)&mask)>300000:
            self.samples.clear()
            self.fps=0
        elif not self.samples or t!=self.samples[-1][0]:
            if self.samples and ((t-self.samples[-1][0])&mask)>300000:
                self.samples.clear()
                self.fps=0
            self.samples.append((t,pulse&0xfffff))
            first,n=self.samples[0]
            dt=(t-first)&mask
            if dt:
                self.fps=(((pulse-n)&0xfffff)*1000000+dt//2)//dt
        return self.fps


class Status:
    """Keep a confirmed boot distinct from a process name or a black buffer."""
    def __init__(self):
        self.progress=Startup()
        self.rate=Rate()
        self.done=False
        self.elapsed=self.count=self.memory=0
        self.cpu=-1
        self.guide=False
        self.asleep=False
        self.renderer=''
        self.network_mode=b'none'
        self.phase='WAIT'
        self.exit=None
        self.boot_time=None
        self.last_meter=None

    def update(self,d,drawn,visible,now=None):
        now=time.monotonic() if now is None else now
        if self.phase=='OFF':
            return
        if not self.renderer:
            self.network_mode=network_mode(d)
            name=read(d/'renderer',12).strip()
            self.renderer={b'x86_64':'x86_64 CPU',b'ARM64':'ARM64 CPU',b'RADV':'RADV iGPU'}.get(name,'')
        samgr=render=0
        self.asleep=read(d/'panel-power',1)==b'0'
        meter=read(d/'meter').split()
        if len(meter)==7 and all(re.fullmatch(rb'-?\d{1,12}',v) for v in meter):
            elapsed,self.count,self.cpu,kb,samgr,render,self.guide=map(int,meter)
            if self.last_meter is None or self.elapsed!=elapsed:
                self.last_meter=now
                try:
                    self.last_meter-=max(0,time.time()-(d/'meter').stat().st_mtime)
                except FileNotFoundError:
                    pass
            self.elapsed=elapsed
            self.memory=kb*1024
        s=self.progress
        if not self.done:
            more=read(d/'kmsg',1<<20,s.offset)
            if more:
                s.feed(more)
            if s.complete.search(read(d/'inspect.log',65536,-65536)):
                self.done=True
                # If attaching mid-run, don't present the time of opening the
                # viewer as boot time. The supervisor saves the check time.
                if self.phase!='WAIT':
                    self.boot_time=self.elapsed
                s.feed(b'')
        if self.done and self.boot_time is None:
            checked=read(d/'checked-at',16).strip()
            if checked.isdigit() and int(checked)<=self.elapsed+1:
                self.boot_time=int(checked)
        if (d/'finished').exists():
            code=read(d/'finished',16).strip()
            self.exit=int(code) if code.isdigit() else None
            self.phase='OFF'
        elif (d/'poweroff').exists():
            self.phase='STOPPING'
        elif self.last_meter is not None and now-self.last_meter>10:
            self.phase='STALE'
        elif self.done and drawn and visible:
            self.phase='READY'
        elif self.done:
            self.phase='DISPLAY'
        elif drawn:
            self.phase='PICTURE'
        elif render or 'render_service' in s.started:
            self.phase='GRAPHICS'
        elif samgr or 'samgr' in s.started:
            self.phase='SERVICES'
        elif self.elapsed or s.started:
            self.phase='INIT'
        else:
            self.phase='PREPARE'

    @property
    def busy(self):
        return self.phase in ('PREPARE','INIT','SERVICES','GRAPHICS','PICTURE','DISPLAY')

    @property
    def percent(self):
        if self.phase=='PREPARE':
            return 0
        return 100 if self.done else self.progress.percent

    @property
    def network(self):
        return network_label(self.network_mode)

    @property
    def label(self):
        if self.phase=='READY' and self.guide:
            return ui('Setup', '初期設定中', '初始设置中')
        if self.phase=='OFF':
            text={0:ui('Shut down', '正常終了', '已关机'),124:ui('Time limit reached', '時間上限で終了', '已达时间上限'),125:ui('Startup or monitor error', '監視・起動エラー', '启动或监控出错'),130:ui('Interrupted', '手動で中断', '已中断'),
                  143:ui('Received SIGTERM', '終了シグナルを受信', '收到 SIGTERM 信号'),None:ui('Stopped', '終了済み', '已停止')}
            return text.get(self.exit,ui('Exit code {}', '終了コード {}', '退出码 {}').format(self.exit))
        return {'WAIT':ui('Waiting to start', '起動待ち', '等待启动'),'PREPARE':ui('Preparing files', 'ファイルを準備中', '正在准备文件'),'INIT':ui('Starting init', 'init を起動中', '正在启动 init'),
                'SERVICES':ui('Starting services', 'サービスを起動中', '正在启动服务'),'GRAPHICS':ui('Preparing display', '描画を準備中', '正在准备显示设备'),'PICTURE':ui('Waiting for OS', 'OS の起動を待機中', '等待系统启动'),
                'DISPLAY':ui('Waiting for display', 'OS 起動完了・画面待ち', '等待画面显示'),'READY':ui('Running', '動作中', '运行中'),'STOPPING':ui('Shutting down', '終了中', '正在关机'),
                'STALE':ui('Waiting for status', '監視データの更新待ち', '等待状态更新')}[self.phase]
