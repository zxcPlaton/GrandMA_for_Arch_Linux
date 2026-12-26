"""Optional authenticated Xvfb/XTest driver for synthetic live UI acceptance.

Ordinary use disables TCP. --tcp-loopback is for a trusted isolated executor that
blocks AF_UNIX; a fresh Xauthority cookie gates the disposable TCP display.
No actual lighting output arguments are ever passed.
"""
import ctypes as C, ctypes.util, os, re, struct, subprocess, time, tempfile, pathlib, signal
from PIL import ImageGrab

class _ClientMessageData(C.Union):
    _fields_=[("b",C.c_char*20),("s",C.c_short*10),("l",C.c_long*5)]
class _ClientMessage(C.Structure):
    _fields_=[("type",C.c_int),("serial",C.c_ulong),("send_event",C.c_int),
              ("display",C.c_void_p),("window",C.c_ulong),("message_type",C.c_ulong),
              ("format",C.c_int),("data",_ClientMessageData)]
class _XEvent(C.Union):
    _fields_=[("xclient",_ClientMessage),("pad",C.c_long*24)]

class Desk:
    def __init__(self, binary, xvfb, root, number=159, show=None, tcp_loopback=False,
                 launch_argv=None, launch_cwd=None, env_overrides=None,
                 xvfb_argv=None, xvfb_auth=None, screen_size=(1280,800)):
        try:
            self.start(binary, xvfb, root, number, show, tcp_loopback,
                       launch_argv, launch_cwd, env_overrides, xvfb_argv, xvfb_auth, screen_size)
        except BaseException:
            self.close()
            raise
    def start(self, binary, xvfb, root, number, show, tcp_loopback,
              launch_argv=None, launch_cwd=None, env_overrides=None,
              xvfb_argv=None, xvfb_auth=None, screen_size=(1280,800)):
        sw,sh=screen_size
        if not (isinstance(sw,int) and isinstance(sh,int) and 1<=sw<=16384 and 1<=sh<=16384):
            raise ValueError(f'Unsupported Xvfb screen size: {screen_size!r}')
        self.screen_size=(sw,sh)
        self.root=pathlib.Path(root).resolve()
        self.root.mkdir(parents=True,exist_ok=False)
        self.bin=pathlib.Path(binary).resolve();self.xvfb=pathlib.Path(xvfb).resolve()
        self.display=f'127.0.0.1:{number}' if tcp_loopback else f':{number}'
        self.number=number
        auth=self.root/'auth'
        self.auth=auth
        with auth.open('wb') as f:
            f.write(struct.pack('>H',65535))
            for v in [b'',str(number).encode(),b'MIT-MAGIC-COOKIE-1',os.urandom(16)]:
                f.write(struct.pack('>H',len(v)));f.write(v)
        auth.chmod(0o600)
        self.env=os.environ.copy();self.env.update(env_overrides or {});self.env.update(DISPLAY=self.display,XAUTHORITY=str(auth),XDG_CONFIG_HOME=str(self.root/'config'))
        os.environ.update(DISPLAY=self.display,XAUTHORITY=str(auth))
        self.xlog=(self.root/'xvfb.log').open('wb')
        transports=['-nolisten','unix','-nolisten','local','-listen','tcp'] if tcp_loopback else ['-nolisten','tcp']
        server=[str(self.xvfb)] if xvfb_argv is None else list(xvfb_argv)
        self.xproc=subprocess.Popen([*server,f':{number}','-screen','0',f'{sw}x{sh}x24',*transports,'-auth',xvfb_auth or str(auth)],env=self.env,stdout=self.xlog,stderr=subprocess.STDOUT)
        for _ in range(50):
            r=subprocess.run(['xwininfo','-root'],env=self.env,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
            if r.returncode==0:break
            if self.xproc.poll() is not None: raise RuntimeError('Xvfb failed')
            time.sleep(.15)
        else: raise RuntimeError('Xvfb startup timeout')
        self.launch_argv=([str(self.bin),str(show) if show else '--new']
                          if launch_argv is None else list(launch_argv))
        self.launch_cwd=pathlib.Path(launch_cwd).resolve() if launch_cwd else self.root
        self.x=C.CDLL('libX11.so.6'); self.xt=C.CDLL('libXtst.so.6')
        self.x.XOpenDisplay.argtypes=[C.c_char_p];self.x.XOpenDisplay.restype=C.c_void_p
        self.x.XStringToKeysym.argtypes=[C.c_char_p];self.x.XStringToKeysym.restype=C.c_ulong
        self.x.XKeysymToKeycode.argtypes=[C.c_void_p,C.c_ulong];self.x.XKeysymToKeycode.restype=C.c_uint
        self.x.XSetInputFocus.argtypes=[C.c_void_p,C.c_ulong,C.c_int,C.c_ulong]
        self.x.XDefaultRootWindow.argtypes=[C.c_void_p];self.x.XDefaultRootWindow.restype=C.c_ulong
        self.x.XTranslateCoordinates.argtypes=[C.c_void_p,C.c_ulong,C.c_ulong,C.c_int,C.c_int,
                                               C.POINTER(C.c_int),C.POINTER(C.c_int),C.POINTER(C.c_ulong)]
        self.x.XRaiseWindow.argtypes=[C.c_void_p,C.c_ulong]
        self.x.XMoveResizeWindow.argtypes=[C.c_void_p,C.c_ulong,C.c_int,C.c_int,C.c_uint,C.c_uint]
        self.x.XGetInputFocus.argtypes=[C.c_void_p,C.POINTER(C.c_ulong),C.POINTER(C.c_int)]
        self.x.XInternAtom.argtypes=[C.c_void_p,C.c_char_p,C.c_int];self.x.XInternAtom.restype=C.c_ulong
        self.x.XSendEvent.argtypes=[C.c_void_p,C.c_ulong,C.c_int,C.c_long,C.POINTER(_XEvent)]
        self.x.XQueryPointer.argtypes=[C.c_void_p,C.c_ulong,C.POINTER(C.c_ulong),C.POINTER(C.c_ulong),
                                       C.POINTER(C.c_int),C.POINTER(C.c_int),C.POINTER(C.c_int),C.POINTER(C.c_int),C.POINTER(C.c_uint)]
        self.x.XFlush.argtypes=[C.c_void_p];self.x.XSync.argtypes=[C.c_void_p,C.c_int];self.x.XCloseDisplay.argtypes=[C.c_void_p]
        self.xt.XTestFakeKeyEvent.argtypes=[C.c_void_p,C.c_uint,C.c_int,C.c_ulong]
        self.xt.XTestFakeMotionEvent.argtypes=[C.c_void_p,C.c_int,C.c_int,C.c_int,C.c_ulong]
        self.xt.XTestFakeButtonEvent.argtypes=[C.c_void_p,C.c_uint,C.c_int,C.c_ulong]
        self.d=self.x.XOpenDisplay(self.display.encode());assert self.d,'XOpenDisplay'
        self.root_window=self.x.XDefaultRootWindow(self.d)
        self.launch('desk.log')
    def launch(self, logname):
        self.logpath=self.root/logname;self.log=self.logpath.open('wb')
        # The wrapper may fork the binary in a namespace. A private process
        # group lets this harness stop only that launch and its remaining child.
        self.app=subprocess.Popen(self.launch_argv,env=self.env,cwd=self.launch_cwd,
                                  stdout=self.log,stderr=subprocess.STDOUT,start_new_session=True)
        for _ in range(120):
            log=self.logs()
            if self.app.poll() is not None:raise RuntimeError('console exited before map: '+log[-3000:])
            # This fresh per-launch log gives the XID for THIS process, not
            # any older window returned first by xwininfo -root -tree.
            match=re.search(r'^window-id: (0x[0-9a-f]+)$',log,re.I|re.M)
            if match and re.search(r'^state:',log,re.M):
                probe=subprocess.run(['xwininfo','-id',match[1]],env=self.env,capture_output=True,text=True)
                if probe.returncode==0 and 'Map State: IsViewable' in probe.stdout:
                    self.win=int(match[1],16);break
            time.sleep(.10)
        else: raise RuntimeError('current console window did not become viewable: '+self.logs()[-3000:])
        self.command=self.win
        self.active_screen=1
        self.x.XRaiseWindow(self.d,self.win)
        self.x.XSetInputFocus(self.d,self.win,2,0);self.x.XSync(self.d,0);time.sleep(.4)
    def xwininfo(self,xid):
        return subprocess.run(['xwininfo','-id',hex(xid)],env=self.env,capture_output=True,text=True)
    def windows(self,mapped_only=True):
        """Map physical screen numbers to independent, named X11 client windows."""
        tree=subprocess.check_output(['xwininfo','-root','-tree'],env=self.env,text=True)
        result={}
        for match in re.finditer(r'(0x[0-9a-f]+)\s+"grandMA2 native port - (Command|Screen [2-6])"',tree,re.I):
            n=1 if match[2].lower()=='command' else int(match[2][-1])
            xid=int(match[1],16)
            info=self.xwininfo(xid)
            if info.returncode!=0 or (mapped_only and 'Map State: IsViewable' not in info.stdout):continue
            if n in result:raise AssertionError(f'Duplicate physical screen {n}: {tree}')
            result[n]=xid
        return result
    def wait_window(self,n,visible=True,timeout=10):
        until=time.monotonic()+timeout
        current={}
        while time.monotonic()<until:
            current=self.windows()
            if (n in current)==visible:return current.get(n)
            if self.app.poll() is not None:raise RuntimeError('desk exited while waiting for window')
            time.sleep(.10)
        raise AssertionError(f'Screen {n} mapped={visible} not observed; windows={current}')
    def geometry(self,n=None):
        xid=self.win if n is None else self.windows()[n]
        info=self.xwininfo(xid)
        assert info.returncode==0,info.stderr
        def value(name):return int(re.search(r'^\s*'+name+r':\s*(-?\d+)',info.stdout,re.M)[1])
        return (value('Absolute upper-left X'),value('Absolute upper-left Y'),value('Width'),value('Height'))
    def select_window(self,n,raise_window=True,focus=True):
        """Ordinary X11 window selection, without invoking a screen toggle."""
        self.win=self.wait_window(n);self.active_screen=n
        if raise_window:self.x.XRaiseWindow(self.d,self.win)
        if focus:self.x.XSetInputFocus(self.d,self.win,2,0)
        self.x.XSync(self.d,0)
        return self.win
    def focus(self):
        xid,revert=C.c_ulong(),C.c_int()
        self.x.XGetInputFocus(self.d,C.byref(xid),C.byref(revert))
        return xid.value
    def move_resize(self,n,x,y,w,h):
        xid=self.wait_window(n);self.x.XMoveResizeWindow(self.d,xid,x,y,w,h);self.x.XSync(self.d,0)
        until=time.monotonic()+5
        while time.monotonic()<until:
            if self.geometry(n)==(x,y,w,h):
                time.sleep(.35);return
            time.sleep(.05)
        raise AssertionError(f'Screen {n} did not reach geometry {(x,y,w,h)}; got {self.geometry(n)}')
    def close_window(self,n):
        """The window manager's real close protocol, not a KillClient request."""
        xid=self.wait_window(n);event=_XEvent()
        message=event.xclient
        message.type=33;message.send_event=1;message.display=self.d;message.window=xid
        message.message_type=self.x.XInternAtom(self.d,b'WM_PROTOCOLS',0);message.format=32
        message.data.l[0]=self.x.XInternAtom(self.d,b'WM_DELETE_WINDOW',0)
        assert self.x.XSendEvent(self.d,xid,False,0,C.byref(event)),f'Close event refused for Screen {n}'
        self.x.XSync(self.d,0)
        if n!=1:
            self.wait_window(n,False)
            if self.active_screen==n:self.select_window(1)
        return xid
    def stop_app(self):
        app=getattr(self,'app',None)
        if app is None:return
        try:os.killpg(app.pid,signal.SIGTERM)
        except ProcessLookupError:pass
        try:app.wait(timeout=5)
        except subprocess.TimeoutExpired:
            try:os.killpg(app.pid,signal.SIGKILL)
            except ProcessLookupError:pass
            app.wait()
    def restart(self, logname='desk-restart.log'):
        old=set(self.windows(mapped_only=False).values())|{self.command}
        self.stop_app()
        for _ in range(80):
            live=[hex(xid) for xid in old if self.xwininfo(xid).returncode==0]
            if not live:break
            time.sleep(.10)
        else:raise RuntimeError('previous console windows survived their launch group: '+str(live))
        self.log.close()
        self.launch(logname)
    def key(self,name,shift=False,wait=.015):
        code=self.x.XKeysymToKeycode(self.d,self.x.XStringToKeysym(name.encode()));assert code,name
        if shift:
            sh=self.x.XKeysymToKeycode(self.d,self.x.XStringToKeysym(b'Shift_L'));self.xt.XTestFakeKeyEvent(self.d,sh,1,0)
        self.xt.XTestFakeKeyEvent(self.d,code,1,0);self.xt.XTestFakeKeyEvent(self.d,code,0,0)
        if shift:self.xt.XTestFakeKeyEvent(self.d,sh,0,0)
        self.x.XFlush(self.d);time.sleep(wait)
    def type(self,text):
        names={' ':'space','+':'plus','-':'minus','.':'period','/':'slash','_':'underscore','"':'quotedbl',':':'colon','=':'equal',',':'comma','(':'parenleft',')':'parenright'}
        shifts=set('+_":()')
        for c in text:
            self.key(names.get(c,c),shift=(c.isupper() or c in shifts))
    def wait_log(self, needle, start=0, timeout=30):
        until=time.monotonic()+timeout
        while time.monotonic()<until:
            log=self.logs()
            if needle in log[start:]:return log[start:]
            if self.app.poll() is not None:raise RuntimeError('console exited: '+log[-3000:])
            time.sleep(.10)
        # Save diagnostics only in the same local/private directory as the test's own captures.
        if self.app.poll() is None:
            try:self.grab('last-unexpected-state')
            except (AssertionError,OSError):pass
        raise AssertionError(f'not observed {needle!r} in: '+self.logs()[start:][-3000:])
    def cmd(self,text,please=None,ok=True,wait=.30):
        start=len(self.logs())
        self.type(text)
        self.wait_log('cmd="'+text+'"',start)
        if please:self.click(*please,wait=wait)
        else:self.key('Return',wait=wait)
        self.wait_log('cmd: "'+text+'" -> ok='+str(int(ok)),start)
        return self.logs()[start:]
    # Fixed 1280×800 test surface. These helpers deliberately use the
    # visible compact-screen controls (not CLI or hidden action hooks).
    # The full Command screen keeps its original physical key coordinates.
    def create_command_sheets(self, kinds=("Fixture Sheet", "Channel Sheet", "Cue Sheet")):
        """Arrange specific test fixtures using Create Basic Window, never assume a seed.

        Only legacy feature scenarios that need visible sheets explicitly call this.
        An untouched product start is tested separately and never passes through here.
        The lower gutter is an actual uncovered part of the one-, two-, and three-
        window arrangement at this fixed 1280×800 test size.
        """
        indices={"Channel Sheet":0,"DMX":1,"Fixture Sheet":2,"Cue Sheet":4}
        for cell,kind in enumerate(kinds,1):
            self.click_wait(360,500,"basic-window: opened screen=0")
            self.basic_item(indices[kind],f"basic-window: created cell={cell} type={kind}")
    def basic_rect(self):
        # Measured 699x373 dialog on a 793px-high original client; the
        # whole dialog is proportionate to height and centred over the host,
        # including the numbered-screen View slots.
        _,_,w,h=self.geometry()
        aw=min(w,h*1266//789 if self.active_screen>=5 else h*1877//1111)
        host=(aw*1195//1266 if self.active_screen>=5 else aw*(1114 if self.active_screen==1 else 1778)//1877)
        mw=min(host-8,h*699//793);mh=min(h-8,mw*373//699)
        return (host-mw)//2,(h-mh)//2,mw,mh
    def basic_press(self,x,y,needle):
        a,b,w,h=self.basic_rect()
        return self.click_wait(a+round(x*w/699),b+round(y*h/373),needle)
    def basic_tab(self,index,needle=None):
        return self.basic_press((index+.5)*699/6,56,needle or f"basic-window: tab={index}")
    def basic_item(self,index,needle):
        return self.basic_press(84+(index%5)*133,125+(index//5)*66,needle)
    def basic_clear(self,needle):
        return self.basic_press(573,17,needle)
    def backup_menu(self,action):
        # Measured Command menu; secondary-screen dialogs not yet measured
        # retain their previous centered controls. These are menu buttons,
        # not the Save/Load/overwrite/confirmation sub-dialog controls.
        if self.active_screen==1:
            points={'new':(138,415),'load':(380,415),'save':(138,479),'save-as':(380,479),
                    'close':(724,254),'setup':(583,254)}
        else:
            points={'new':(357,307),'load':(639,307),'save':(921,307),'save-as':(921,307),
                    'close':(1025,184)}
        return self.click(*points[action])
    def toggle_screen(self,n):
        """Click the real navigation key; existing child windows toggle closed."""
        assert 2<=n<=6
        self.select_window(1)
        _,_,w,h=self.geometry()
        # Positions from the measured responsive Command nav strip.
        aw=min(w,h*1877//1111)
        center_x=round(aw*1246/1280)
        center_y=round(h*{2:399,3:472,4:545,5:108,6:180}[n]/800)
        was_mapped=n in self.windows()
        start=len(self.logs())
        self.click(center_x,center_y)
        self.wait_log(f'screen-window: {"hidden" if was_mapped else "shown"} screen={n}',start)
        self.wait_window(n,not was_mapped)
        if not was_mapped:return self.select_window(n)
        self.select_window(1)
        return None
    def screen(self,n):
        if n not in self.windows():self.toggle_screen(n)
        else:self.select_window(n)
        # Legacy fixed-coordinate scenarios use a 1280x800 root. Their
        # child must fill that surface, regardless of its initial native size.
        if self.screen_size==(1280,800) and self.geometry()!=(0,0,1280,800):
            self.move_resize(n,0,0,1280,800)
        return self.win
    def overlay_rect(self,screen=None,offset=(0,0)):
        # Measured 616x649 floating panel in a 789px-high client, initially
        # lower-right of the workspace before the far navigation. Positions
        # are client-relative, never taken from an application debug hook.
        n=self.active_screen if screen is None else screen
        _,_,w,h=self.geometry(screen)
        aw=min(w,h*1266//789 if n>=5 else h*1877//1111)
        right=min(w-1,aw*1195//1266 if n>=5 else aw*1778//1877)
        scale=min(h/789,(right-1)/616)
        pw,ph=round(616*scale),round(649*scale)
        return right-pw+offset[0],h-ph+offset[1],pw,ph
    def overlay_box(self,logical,screen=None,offset=(0,0)):
        x,y,w,h=self.overlay_rect(screen,offset);lx,ly,lw,lh=logical
        return (x+round(lx*w/616),y+round(ly*h/649),
                x+round((lx+lw)*w/616),y+round((ly+lh)*h/649))
    def overlay_point(self,label,offset=(0,0)):
        # Measured logical top-left key rectangles. Use safe interior
        # centres, not the unrelated bare Command keyboard coordinates.
        keys={
            'Blind':(91,91),'Freeze':(145,91),'Prvw':(199,91),
            'Assign':(269,91),'Align':(322,91),'Help':(376,91),'Tools':(447,91),'Setup':(500,91),'Backup':(553,91),
            'Fix':(91,152),'Select':(145,152),'Off':(199,152),'View':(269,152),'Effect':(322,152),'Goto':(376,152),'Delete':(447,152),
            'Temp':(91,206),'Top':(145,206),'On':(199,206),'Page':(269,206),'Macro':(322,206),'Preset':(376,206),'Copy':(447,231),
            '<<<':(91,260),'Learn':(145,260),'>>>':(199,260),'Sequ':(269,260),'Cue':(322,260),'Exec':(376,260),
            'Go -':(91,313),'Pause':(145,313),'Go +':(199,313),'Channel':(269,313),'Fixture':(322,313),'Group':(376,313),'Move':(447,313),
            'Backg':(11,378),'Time':(91,378),'Esc':(145,378),'7':(216,378),'8':(269,378),'9':(322,378),'+':(376,378),
            'Full':(447,378),'Highlt':(500,378),'Solo':(553,378),'4':(216,431),'5':(269,431),'6':(322,431),'Thru':(376,431),
            'User 1':(11,452),'Edit':(91,444),'Oops':(145,444),'1':(216,485),'2':(269,485),'3':(322,485),'-':(376,485),'Up':(500,485),
            'User 2':(11,506),'Update':(91,507),'Clear':(145,507),'0':(216,538),'.':(269,538),'If':(322,538),'At':(376,538),
            'Prev':(447,538),'Set':(500,538),'Next':(553,538),'List':(11,591),'Store':(91,591),'MA':(216,591),'Down':(500,591),
            'U1':(11,152),'U2':(11,206),'U3':(11,260),'U4':(11,313)}
        specials={'Please':(322,591,105,51),'X':(548,0,68,35),'Title':(0,0,546,35),
                  'Field':(92,52,510,31),'Field Plus':(550,53,51,29),'Background':(72,182,6,6)}
        logical=specials[label] if label in specials else (*keys[label],51,51)
        x0,y0,x1,y1=self.overlay_box(logical,offset=offset)
        return (x0+x1)//2,(y0+y1)//2
    def overlay_key(self,label,needle=None,button=1,wait=.15,offset=(0,0)):
        point=self.overlay_point(label,offset)
        if needle is not None:return self.click_wait(*point,needle,button=button)
        return self.click(*point,button=button,wait=wait)
    def wing(self, open):
        _,_,w,h=self.geometry();n=self.active_screen
        aw=min(w,h*1266//789 if n>=5 else h*1877//1111)
        return self.click_wait(round(aw*(1244 if n>=5 else 1246)/1280),round(h*690/800),
                               f'command-overlay: open={int(open)} screen={n}')
    def numbered_menu(self,x,y,needle):
        return self.click_wait(x+235,y-2,needle)
    def numbered_view(self,slot,needle):
        _,_,w,h=self.geometry();aw=min(w,h*1266//789 if self.active_screen>=5 else h*1877//1111)
        if self.active_screen>=5:cx,rows=round(aw*(1083+1195)/(2*1266)),10
        else:cx,rows=round(aw*(1622+1778)/(2*1877)),11
        return self.click_wait(cx,(2*slot-1)*h//(2*rows),needle)
    def numbered_command(self):
        assert self.active_screen in (2,3,4),'external screens have no default CMD Scr key; select Command by its X11 window'
        _,_,w,h=self.geometry();aw=min(w,h*1877//1111)
        start=len(self.logs())
        self.click_wait(round(aw*(1622+1778)/(2*1877)),round(.925*h),"console: CMD\nScr -> view 0")
        self.wait_window(1);self.select_window(1)
        return self.logs()[start:]
    def click_wait(self,x,y,needle,button=1):
        start=len(self.logs());self.click(x,y,button=button);return self.wait_log(needle,start)
    def click(self,x,y,button=1,wait=.15):
        # XSync flushes requests but a test-input request can still be queued
        # on the server's input device. Observe the actual position and button
        # state, so the press cannot land at the previous control, or vanish
        # between a too-fast down/up pair under load. No action gets retried.
        # The verified source can map/raise a new native child as a result
        # of its press, so after the press only the physical state must settle.
        rx,ry=self.motion(x,y)
        self.xt.XTestFakeButtonEvent(self.d,button,1,0);self.x.XFlush(self.d)
        if 1<=button<=3:self.wait_pointer(rx,ry,button,True,require_target=False)
        self.xt.XTestFakeButtonEvent(self.d,button,0,0);self.x.XFlush(self.d)
        if 1<=button<=3:self.wait_pointer(rx,ry,button,False,require_target=False)
        time.sleep(wait)
    def motion(self,x,y):
        """Real pointer motion from client coordinates; never click another window."""
        rx,ry=C.c_int(),C.c_int();child=C.c_ulong()
        assert self.x.XTranslateCoordinates(self.d,self.win,self.root_window,x,y,
                    C.byref(rx),C.byref(ry),C.byref(child)), (self.active_screen,x,y)
        self.xt.XTestFakeMotionEvent(self.d,0,rx.value,ry.value,0);self.x.XFlush(self.d)
        self.wait_pointer(rx.value,ry.value)
        return rx.value,ry.value
    def wait_pointer(self,x,y,button=None,down=False,require_target=True):
        root,child=C.c_ulong(),C.c_ulong()
        rx,ry,wx,wy=(C.c_int() for _ in range(4));mask=C.c_uint()
        until=time.monotonic()+3
        while time.monotonic()<until:
            ok=self.x.XQueryPointer(self.d,self.root_window,C.byref(root),C.byref(child),
                                    C.byref(rx),C.byref(ry),C.byref(wx),C.byref(wy),C.byref(mask))
            if ok and (not require_target or child.value==self.win) and (rx.value,ry.value)==(x,y) and (button is None or
                    bool(mask.value & (1<<(7+button)))==down):return
            time.sleep(.005)
        raise AssertionError(f'XTest input did not settle on {(self.active_screen,hex(self.win),x,y,button,down)}; got {(hex(child.value),rx.value,ry.value,mask.value)}')
    def drag_window(self,cell,x1,y1,x2,y2):
        """Drag a visible title/grip and wait for its real window gesture to end."""
        start=len(self.logs())
        self.motion(x1,y1)
        self.xt.XTestFakeButtonEvent(self.d,1,1,0);self.x.XSync(self.d,0);time.sleep(.12)
        self.motion(x2,y2);time.sleep(.12)
        self.xt.XTestFakeButtonEvent(self.d,1,0,0);self.x.XSync(self.d,0)
        return self.wait_log(f'window-drag: cell={cell} end dx={x2-x1} dy={y2-y1} moved=1',start)
    def grab(self,name,screen=None):
        self.x.XSync(self.d,0);time.sleep(.2)
        x,y,w,h=self.geometry(screen)
        assert x>=0 and y>=0 and x+w<=self.screen_size[0] and y+h<=self.screen_size[1], (screen,(x,y,w,h),self.screen_size)
        # Capture the actual visible client on the physical X screen. Legacy
        # tests raise their target; simultaneous tests tile without overlap.
        img=ImageGrab.grab(bbox=(x,y,x+w,y+h),xdisplay=self.display)
        img.save(self.root/(name+'.png'));return img
    def logs(self):
        return self.logpath.read_text(errors='replace')
    def close(self):
        if getattr(self,'d',None):self.x.XCloseDisplay(self.d)
        self.stop_app()
        p=getattr(self,'xproc',None)
        if p is not None:
            p.terminate()
            try:p.wait(timeout=5)
            except subprocess.TimeoutExpired:p.kill();p.wait()
        for f in (getattr(self,'log',None),getattr(self,'xlog',None)):
            if f:f.close()
        if getattr(self,'auth',None):self.auth.unlink(missing_ok=True)
