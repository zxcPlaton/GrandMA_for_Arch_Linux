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
                 xvfb_argv=None, xvfb_auth=None):
        try:
            self.start(binary, xvfb, root, number, show, tcp_loopback,
                       launch_argv, launch_cwd, env_overrides, xvfb_argv, xvfb_auth)
        except BaseException:
            self.close()
            raise
    def start(self, binary, xvfb, root, number, show, tcp_loopback,
              launch_argv=None, launch_cwd=None, env_overrides=None,
              xvfb_argv=None, xvfb_auth=None):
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
        self.xproc=subprocess.Popen([*server,f':{number}','-screen','0','1280x800x24',*transports,'-auth',xvfb_auth or str(auth)],env=self.env,stdout=self.xlog,stderr=subprocess.STDOUT)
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
        self.x.XFlush.argtypes=[C.c_void_p];self.x.XSync.argtypes=[C.c_void_p,C.c_int];self.x.XCloseDisplay.argtypes=[C.c_void_p]
        self.xt.XTestFakeKeyEvent.argtypes=[C.c_void_p,C.c_uint,C.c_int,C.c_ulong]
        self.xt.XTestFakeMotionEvent.argtypes=[C.c_void_p,C.c_int,C.c_int,C.c_int,C.c_ulong]
        self.xt.XTestFakeButtonEvent.argtypes=[C.c_void_p,C.c_uint,C.c_int,C.c_ulong]
        self.d=self.x.XOpenDisplay(self.display.encode());assert self.d,'XOpenDisplay'
        self.launch('desk.log')
    def launch(self, logname):
        self.logpath=self.root/logname;self.log=self.logpath.open('wb')
        self.app=subprocess.Popen(self.launch_argv,env=self.env,cwd=self.launch_cwd,stdout=self.log,stderr=subprocess.STDOUT)
        for _ in range(60):
            raw=subprocess.check_output(['xwininfo','-root','-tree'],env=self.env,text=True)
            match=re.search(r'(0x[0-9a-f]+)\s+"([^"\n]*(?:grandMA|gma2)[^"\n]*)"',raw,re.I)
            if match:
                self.win=int(match.group(1),16);break
            if self.app.poll() is not None: raise RuntimeError(self.logpath.read_text())
            time.sleep(.15)
        else: raise RuntimeError('window not found: '+raw)
        self.x.XSetInputFocus(self.d,self.win,2,0);self.x.XSync(self.d,0);time.sleep(.4)
    def restart(self, logname='desk-restart.log'):
        self.app.terminate()
        try: self.app.wait(timeout=5)
        except subprocess.TimeoutExpired: self.app.kill(); self.app.wait()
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
    def wing(self, open):
        return self.click_wait(1230,708,'command-wing: open='+str(int(open)))
    def numbered_menu(self,x,y,needle):
        return self.click_wait(x+221,y,needle)
    def numbered_view(self,slot,needle):
        return self.click_wait(1130,54+(slot-1)*55,needle)
    def numbered_command(self):
        return self.click_wait(1230,763,"console: CMD\nScr -> view 0")
    def click_wait(self,x,y,needle,button=1):
        start=len(self.logs());self.click(x,y,button=button);return self.wait_log(needle,start)
    def click(self,x,y,button=1,wait=.15):
        self.xt.XTestFakeMotionEvent(self.d,0,x,y,0);self.xt.XTestFakeButtonEvent(self.d,button,1,0);self.xt.XTestFakeButtonEvent(self.d,button,0,0);self.x.XFlush(self.d);time.sleep(wait)
    def grab(self,name):
        self.x.XSync(self.d,0);time.sleep(.2)
        img=ImageGrab.grab(xdisplay=self.display); img.save(self.root/(name+'.png'));return img
    def logs(self):
        return self.logpath.read_text(errors='replace')
    def close(self):
        if getattr(self,'d',None):self.x.XCloseDisplay(self.d)
        for p in (getattr(self,'app',None),getattr(self,'xproc',None)):
            if p is None:continue
            p.terminate()
            try:p.wait(timeout=5)
            except subprocess.TimeoutExpired:p.kill();p.wait()
        for f in (getattr(self,'log',None),getattr(self,'xlog',None)):
            if f:f.close()
        if getattr(self,'auth',None):self.auth.unlink(missing_ok=True)
