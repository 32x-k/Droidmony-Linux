"""Small, movable status plate for the Qt viewer, following Overlay.kt."""
from collections import deque
from PySide6.QtCore import QPoint, QPointF, QRectF, Qt
from PySide6.QtGui import QColor, QFont, QPainter, QPainterPath, QPen
from PySide6.QtWidgets import QWidget

from status import Status
from ui_language import ui


def size_text(value):
    if not value:
        return '–'
    return f'{value/(1<<30):.1f} GiB' if value>=1<<30 else f'{value/(1<<20):.0f} MiB'


def clock_text(seconds):
    return f'{seconds//60:02d}:{seconds%60:02d}'


class Overlay(QWidget):
    def __init__(self,parent):
        super().__init__(parent)
        self.setAttribute(Qt.WA_NoSystemBackground)
        self.setFocusPolicy(Qt.NoFocus)
        self.setCursor(Qt.OpenHandCursor)
        self.setToolTip(ui('Click to collapse or expand. Drag to move. F9 toggles this panel.\n'
                           'FPS counts guest frames. CPU usage includes all available cores.\n'
                           'Memory totals anonymous resident pages and swap across processes.',
                        'クリックで縮小・展開　ドラッグで移動　F9 で表示切替\n'
                        'FPS はゲストの描画回数。CPU は使用可能な全コアに対する割合。\n'
                        'メモリは各プロセスの匿名常駐メモリとスワップの合計。', '单击可折叠或展开，拖动可移动，按 F9 可显示或隐藏面板。\nFPS 为虚拟机每秒绘制的帧数。CPU 使用率按所有可用核心计算。\n内存为各进程的匿名常驻内存与交换空间用量之和。'))
        self.large=True
        self.anchor=None
        self.moved=False
        self.placed=False
        self.reset()

    def reset(self):
        self.s=Status()
        self.past=deque([0]*48,maxlen=48)
        self.last=None
        self.last_second=None
        self.refresh()

    def refresh(self):
        s=self.s
        second=s.elapsed
        if second!=self.last_second:
            self.past.append(0)
            self.last_second=second
        self.past[-1]=max(self.past[-1],s.rate.fps)
        state=(s.phase,s.exit,s.percent,s.progress.program,len(s.progress.started),s.progress.steps,
               len(s.progress.wanted),s.elapsed,s.count,s.cpu,s.memory,s.renderer,s.network,s.rate.fps,s.asleep,s.guide,self.large)
        if state==self.last:
            return
        self.last=state
        if self.large:
            self.resize(238,139 if s.busy else 128 if s.phase=='READY' else 66)
        else:
            self.resize(96 if s.busy or s.phase=='READY' else 160,42)
        self.constrain()
        if hasattr(self.parentWidget(),'sleep_button'):
            self.parentWidget().update_power()
        self.update()

    def constrain(self):
        parent=self.parentWidget()
        p=self.pos() if self.placed else QPoint(18,18)
        self.move(max(0,min(p.x(),parent.width()-self.width())),
                  max(0,min(p.y(),parent.height()-self.height())))

    def paintEvent(self,event):
        p=QPainter(self)
        p.setRenderHint(QPainter.Antialiasing)
        p.setPen(QPen(QColor(222,213,255,40),1))
        p.setBrush(QColor(20,19,24,218))
        p.drawRoundedRect(QRectF(.5,.5,self.width()-1,self.height()-1),16,16)
        s=self.s
        accent='#d0bcff'
        body='#e2dfea'
        muted='#c2bdcb'
        bright='#ffffff'
        active=s.phase=='READY'
        def text(x,y,label,px=12,color=body,bold=False,right=False,limit=None):
            font=QFont('Noto Sans CJK JP')
            font.setPixelSize(px)
            font.setWeight(QFont.Bold if bold else QFont.Medium)
            p.setFont(font)
            p.setPen(QColor(color))
            fm=p.fontMetrics()
            if limit is not None:
                label=fm.elidedText(label,Qt.ElideRight,limit)
            w=fm.horizontalAdvance(label)
            p.drawText(x-w if right else x,y,label)
            return w

        if not (s.busy or active):
            text(15,26,s.label,14,bright,True,limit=self.width()-26)
            if self.large:
                if s.phase=='OFF':
                    sub=ui('Last session   ·   ', '前回の記録   ·   ', '上次会话   ·   ')+clock_text(s.elapsed)
                elif s.phase=='STOPPING':
                    sub=ui('Waiting for shutdown', 'ゲストの電源オフを待っています', '等待关机')
                elif s.phase=='STALE':
                    sub=ui('Input paused', '入力を一時停止しています', '输入已暂停')
                else:
                    sub='HarmonyOS   ·   Linux x86_64'
                text(15,49,sub,12,muted)
            p.end()
            return
        number=str(s.rate.fps if active else s.percent)
        w=text(14,30,number,24,bright,True)
        text(19+w,29,'FPS' if active else '%',12,accent,True)
        if not self.large:
            p.end()
            return
        cpu='–' if s.cpu<0 else f'{s.cpu}%'
        ram=size_text(s.memory)
        renderer=s.renderer or ui('Renderer unknown', '描画方式未確認', '渲染器未知')
        if active:
            state=s.label
            if s.asleep:
                state=ui('Asleep', '消灯中', '屏幕已关闭')
            text(164,26,state,12,'#99e7c5',True,True,limit=76)
            graph=QPainterPath()
            limit=max(60,max(self.past))
            for i,value in enumerate(self.past):
                point=QPointF(15+i*208/47,60-21*value/limit)
                if i==0:
                    graph.moveTo(point)
                else:
                    graph.lineTo(point)
            p.setPen(QPen(QColor(accent),1.8,Qt.SolidLine,Qt.RoundCap,Qt.RoundJoin))
            p.setBrush(Qt.NoBrush)
            p.drawPath(graph)
            text(15,80,'CPU  '+cpu+'     '+ram,13,bright,True)
            text(222,80,clock_text(s.elapsed),12,body,right=True)
            text(15,99,ui('{} processes', '{} プロセス', '{} 个进程').format(s.count)+'    ·    '+renderer,12,body,limit=207)
            text(15,117,s.network,11,muted if s.network_mode!=b'internet' else '#ffcf83')
            if s.boot_time is not None:
                text(222,117,ui('Boot {} s', '起動  {} 秒', '启动耗时 {} 秒').format(s.boot_time),11,muted,right=True)
        else:
            text(222,26,s.label,12,body,True,True,limit=140)
            p.setPen(Qt.NoPen)
            p.setBrush(QColor(208,188,255,57))
            p.drawRoundedRect(15,43,208,6,3,3)
            if s.percent:
                p.setBrush(QColor(accent))
                p.drawRoundedRect(15,43,max(6,round(208*s.percent/100)),6,3,3)
            b=s.progress
            text(15,72,b.program or ui('Waiting for services', 'サービスの開始を待機中', '等待服务启动'),13,bright,True,limit=207)
            text(15,92,ui('{} programs · Stage {}/{}', 'プログラム {}   ·   段階 {}/{}', '{} 个程序 · 阶段 {}/{}').format(
                len(b.started), b.steps, len(b.wanted) or '–'), limit=207)
            text(15,112,f'CPU  {cpu}     {ram}',12,body)
            text(15,129,s.network+'   ·   '+renderer,11,muted,limit=148)
            text(222,129,clock_text(s.elapsed),11,muted,right=True)
        p.end()

    def mousePressEvent(self,event):
        event.accept()
        if event.button()==Qt.LeftButton:
            self.anchor=event.globalPosition().toPoint()-self.pos()
            self.moved=False
            self.setCursor(Qt.ClosedHandCursor)

    def mouseMoveEvent(self,event):
        event.accept()
        if self.anchor is not None:
            target=event.globalPosition().toPoint()-self.anchor
            if self.moved or (target-self.pos()).manhattanLength()>6:
                self.placed=self.moved=True
                self.move(target)
                self.constrain()

    def mouseReleaseEvent(self,event):
        event.accept()
        if self.anchor is not None and event.button()==Qt.LeftButton:
            self.anchor=None
            self.setCursor(Qt.OpenHandCursor)
            if not self.moved:
                self.large=not self.large
                self.refresh()

    def wheelEvent(self,event):
        event.accept()
