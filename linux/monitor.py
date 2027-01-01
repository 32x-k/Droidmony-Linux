#!/usr/bin/env python3
"""Read-only progress window. No command channel into the guest or the host."""
import argparse
import sys
import re
import time
from pathlib import Path
sys.dont_write_bytecode=True
from ui_language import add_option, select, ui
from status import Live, Status, read as field
from PySide6.QtCore import QTimer, Qt
from PySide6.QtWidgets import QApplication, QWidget, QVBoxLayout, QLabel, QGridLayout, QHBoxLayout

base=Path(__file__).resolve().parents[1]/'build/linux/sessions'
parser=argparse.ArgumentParser(description=__doc__)
add_option(parser)
select(parser.parse_args().lang)
app=QApplication(sys.argv)
w=QWidget()
w.setWindowTitle('Droidmony Linux  •  HarmonyOS 7')
w.setStyleSheet('QWidget {background: #101820; color: #e1ebf5; font: 14px "Noto Sans CJK JP";} QLabel {padding: 2px;}')
v=QVBoxLayout(w)
v.setContentsMargins(22,18,22,18)
def label(t,style=''):
    obj=QLabel(t)
    obj.setTextFormat(Qt.PlainText)
    obj.setStyleSheet(style)
    return obj
accent='font-weight: bold; color:#67e5c0;'
minor='color:#9baec1;font-size:13px;'
v.addWidget(label('Droidmony  /  Linux x86_64',accent))
v.addWidget(label('HarmonyOS 7   ·   MateBook Pro', 'font-size:25px; font-weight:bold;'))
platform='HAD-W24     7.0.0.105 SP10     ARM64 → QEMU TCG     '
info=label(platform,minor)
v.addWidget(info)
status=label(ui('Reading the startup log…', '起動記録を確認中…', '正在读取启动日志…'))
v.addWidget(status)
grid=QGridLayout()
v.addLayout(grid)
services=['init','hilogd','samgr','appspawn','huks_service','useriam','composer_host','render_service','sceneboard','startupguide']
rows={}
for i,s in enumerate(services):
    cell=label('')
    grid.addWidget(cell,i//2,i%2)
    rows[s]=cell
screen=label(ui('Waiting for startup', '起動を待っています', '等待启动'))
screen.setStyleSheet('background:#080e14;color:#899db0; padding:9px;')
screen.setAlignment(Qt.AlignCenter)
screen.setMinimumHeight(92)
v.addWidget(screen)
v.addWidget(label(ui('Guest shell output   /   Current session', '純正シェルの出力   /   このセッション', '虚拟机终端输出   /   当前会话'),minor))
console=label(ui('Waiting for output', '取得待ち', '等待输出'),'font: 13px monospace; background:#080e14; color:#c3e5f0; padding:10px;')
console.setTextInteractionFlags(Qt.TextSelectableByMouse)
v.addWidget(console)
note=label(ui('This monitoring window is read-only. Use the main window to control HarmonyOS.', 'このウィンドウは監視専用です。HarmonyOS は操作画面から使えます。', '此窗口仅用于监控。请在操作窗口中使用 HarmonyOS。'),minor)
v.addWidget(note)
last_session=None
state=None

def read(path,limit=1000000):
    if path.is_symlink() or not path.is_file(): return ''
    with path.open('rb') as f:
        f.seek(max(0,path.stat().st_size-limit))
        return f.read(limit).decode(errors='replace')

def refresh():
    global last_session,state
    try:
        key=read(base/'latest',100).strip()
        if not re.fullmatch('tmp[a-zA-Z0-9_]+',key):return
        d=base/key
        if d.is_symlink(): return
        if d!=last_session:
            last_session=d
            state=Status()
        # Read only the 32-byte scanout header, never the PC's pixels.
        header=field(d/'frame.live',Live.header.size)
        pulse,seq,visible,lost=Live.header.unpack(header) if len(header)==Live.header.size else (0,0,0,0)
        state.update(d,bool(seq),bool(visible))
        text=f'{state.label}    {state.percent}%    '+ui('Boot events', '起動通知', '启动事件')+f' {state.progress.steps} / {len(state.progress.wanted)}'
        if state.phase not in ('OFF','STALE','WAIT') and state.renderer:
            cpu=ui('Measuring', '計測中', '测量中') if state.cpu<0 else str(state.cpu)+'%'
            text+=ui('\nCPU {}    Memory {:.1f} GiB    Renderer {}    Frames {:,}    Dropped {:,}',
                     '\nCPU {}    メモリ {:.1f} GiB    描画 {}    フレーム数 {:,}    破棄 {:,}', '\nCPU {}    内存 {:.1f} GiB    渲染器 {}    帧数 {:,}    丢帧 {:,}').format(
                         cpu,state.memory/2**30,state.renderer,pulse & 0xfffff,lost)
        screen.setText(text)
        info.setText(platform+state.network)
        tasks=d/'tasks.log'
        parts=re.split(r'--- t=(\d+) ---\n',read(tasks))
        if len(parts)<3: return
        age=time.time()-tasks.stat().st_mtime
        procs=[s.split(maxsplit=4) for s in parts[-1].splitlines() if len(s.split())>=5]
        guest=[p for p in procs if p[4] not in ('bwrap','supervise','qemu-aarch64','scanout') and int(p[3])>0]
        active=age<9 and not (d/'finished').exists()
        session_label=ui('Running','実行中', '运行中') if active else ui('Last session','前回の記録', '上次会话')
        status.setText(ui('{}    {} s    Guest: {} processes    {} threads',
                          '{}    {} 秒    ゲスト {} プロセス    {} スレッド', '{}    {} 秒    虚拟机：{} 个进程    {} 个线程').format(
                              session_label,parts[-2],len(guest),sum(int(p[2]) for p in guest)))
        status.setStyleSheet(accent if active else minor)
        for name,cell in rows.items():
            hits=[p for p in guest if p[4]==name or (name in ('sceneboard','startupguide') and name in p[4].lower())]
            cell.setText(('●  ' if hits else '○  ')+name+('   PID '+hits[0][0] if hits else ''))
            cell.setStyleSheet(('color:#72e5bf;' if hits else 'color:#8799ac;')+'font:14px monospace;padding:5px 10px; background:#162532;')
        lines=read(d/'inspect.log',8192).splitlines()
        output=[s[:71] for s in lines if s.startswith(('guest$','aarch64','uid=','2in1','true','false','HAD-W24','msh:','Get parameter','@(#)'))]
        console.setText('\n'.join(output[-9:]) or ui('Waiting for the shell', 'シェル応答待ち', '等待终端响应'))
    except (OSError,ValueError):
        status.setText(ui('Waiting for the next update', '次の記録を待っています', '等待下次更新'))
timer=QTimer()
timer.timeout.connect(refresh)
timer.start(800)
refresh()
w.resize(670,540)
w.show()
sys.exit(app.exec())
