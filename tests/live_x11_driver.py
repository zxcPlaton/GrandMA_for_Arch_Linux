"""Optional authenticated Xvfb/XTest driver for synthetic live UI acceptance.

Ordinary use disables TCP. --tcp-loopback is for a trusted isolated executor that
blocks AF_UNIX; a fresh Xauthority cookie gates the disposable TCP display.
No actual lighting output arguments are ever passed.
"""
import ctypes as C, ctypes.util, os, re, struct, subprocess, time, tempfile, pathlib, signal
from PIL import ImageGrab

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
        self.x.XQueryPointer.argtypes=[C.c_void_p,C.c_ulong,C.POINTER(C.c_ulong),C.POINTER(C.c_ulong),
                                       C.POINTER(C.c_int),C.POINTER(C.c_int),C.POINTER(C.c_int),C.POINTER(C.c_int),C.POINTER(C.c_uint)]
        self.x.XFlush.argtypes=[C.c_void_p];self.x.XSync.argtypes=[C.c_void_p,C.c_int];self.x.XCloseDisplay.argtypes=[C.c_void_p]
        self.xt.XTestFakeKeyEvent.argtypes=[C.c_void_p,C.c_uint,C.c_int,C.c_ulong]
        self.xt.XTestFakeMotionEvent.argtypes=[C.c_void_p,C.c_int,C.c_int,C.c_int,C.c_ulong]
        self.xt.XTestFakeButtonEvent.argtypes=[C.c_void_p,C.c_uint,C.c_int,C.c_ulong]
        self.d=self.x.XOpenDisplay(self.display.encode());assert self.d,'XOpenDisplay'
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
        self.x.XSetInputFocus(self.d,self.win,2,0);self.x.XSync(self.d,0);time.sleep(.4)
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
        old=hex(self.win)
        self.stop_app()
        for _ in range(80):
            old_window=subprocess.run(['xwininfo','-id',old],env=self.env,
                                      stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
            if old_window.returncode!=0:break
            time.sleep(.10)
        else:raise RuntimeError('previous console window survived its launch group: '+old)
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
        if self.app.poll() is None:self.grab('last-unexpected-state')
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
        centers={"Fixture Sheet":(365,333), "Channel Sheet":(130,333),
                 "Cue Sheet":(603,333), "DMX":(247,333)}
        for cell,kind in enumerate(kinds,1):
            self.click_wait(360,500,"basic-window: opened screen=0")
            self.click_wait(*centers[kind],f"basic-window: created cell={cell} type={kind}")
    def screen(self,n):
        # Fixed 1280×800 client; these are centers of visible native screen keys.
        centers={2:(1246,399),3:(1246,472),4:(1246,545)}
        return self.click_wait(*centers[n],f"console: Screen {n} -> view {n+2}")
    def wing(self, open):
        return self.click_wait(1246,690,'command-wing: open='+str(int(open)))
    def numbered_menu(self,x,y,needle):
        return self.click_wait(x+235,y-2,needle)
    def numbered_view(self,slot,needle):
        return self.click_wait(1159,(2*slot-1)*800//22,needle)
    def numbered_command(self):
        return self.click_wait(1159,740,"console: CMD\nScr -> view 0")
    def click_wait(self,x,y,needle,button=1):
        start=len(self.logs());self.click(x,y,button=button);return self.wait_log(needle,start)
    def click(self,x,y,button=1,wait=.15):
        # XSync flushes requests but a test-input request can still be queued
        # on the server's input device. Observe the actual position and button
        # state, so the press cannot land at the previous control, or vanish
        # between a too-fast down/up pair under load. No action gets retried.
        self.xt.XTestFakeMotionEvent(self.d,0,x,y,0);self.x.XFlush(self.d)
        self.wait_pointer(x,y)
        self.xt.XTestFakeButtonEvent(self.d,button,1,0);self.x.XFlush(self.d)
        if 1<=button<=3:self.wait_pointer(x,y,button,True)
        self.xt.XTestFakeButtonEvent(self.d,button,0,0);self.x.XFlush(self.d)
        if 1<=button<=3:self.wait_pointer(x,y,button,False)
        time.sleep(wait)
    def wait_pointer(self,x,y,button=None,down=False):
        root,child=C.c_ulong(),C.c_ulong()
        rx,ry,wx,wy=(C.c_int() for _ in range(4));mask=C.c_uint()
        until=time.monotonic()+3
        while time.monotonic()<until:
            ok=self.x.XQueryPointer(self.d,self.win,C.byref(root),C.byref(child),
                                    C.byref(rx),C.byref(ry),C.byref(wx),C.byref(wy),C.byref(mask))
            if ok and (rx.value,ry.value)==(x,y) and (button is None or
                    bool(mask.value & (1<<(7+button)))==down):return
            time.sleep(.005)
        raise AssertionError(f'XTest input did not settle on {(x,y,button,down)}; got {(rx.value,ry.value,mask.value)}')
    def drag_window(self,cell,x1,y1,x2,y2):
        """Drag a visible title/grip and wait for its real window gesture to end."""
        start=len(self.logs())
        self.xt.XTestFakeMotionEvent(self.d,0,x1,y1,0);self.x.XSync(self.d,0)
        self.xt.XTestFakeButtonEvent(self.d,1,1,0);self.x.XSync(self.d,0);time.sleep(.12)
        self.xt.XTestFakeMotionEvent(self.d,0,x2,y2,0);self.x.XSync(self.d,0);time.sleep(.12)
        self.xt.XTestFakeButtonEvent(self.d,1,0,0);self.x.XSync(self.d,0)
        return self.wait_log(f'window-drag: cell={cell} end dx={x2-x1} dy={y2-y1} moved=1',start)
    def grab(self,name):
        self.x.XSync(self.d,0);time.sleep(.2)
        img=ImageGrab.grab(xdisplay=self.display); img.save(self.root/(name+'.png'));return img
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
