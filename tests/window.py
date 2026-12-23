"""Drives the real program and its party window through their messages, for edit_save.py and party.py."""
import ctypes as C, ctypes.wintypes as W, os, subprocess, sys, time
from PIL import Image
u=C.WinDLL('user32'); g=C.WinDLL('gdi32'); u.SetProcessDpiAwarenessContext(C.c_void_p(-4))
R=os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\','/')
D=open(R+'/build/discs.txt',encoding='utf8').read().strip()
for f in (u.FindWindowW,u.GetDlgItem): f.restype=W.HWND
u.GetDlgItem.argtypes=[W.HWND,C.c_int]
u.SendMessageW.argtypes=[W.HWND,C.c_uint,C.c_ssize_t,C.c_ssize_t]; u.SendMessageW.restype=C.c_ssize_t
u.PostMessageW.argtypes=u.SendMessageW.argtypes
u.SendMessageTimeoutW.argtypes=[W.HWND,C.c_uint,C.c_ssize_t,C.c_ssize_t,C.c_uint,C.c_uint,C.c_void_p]
for n in('GetWindowDC','PrintWindow','GetWindowRect','IsWindow','IsWindowEnabled','GetParent','IsWindowVisible'): getattr(u,n).argtypes={'GetWindowDC':[W.HWND],'PrintWindow':[W.HWND,W.HDC,C.c_uint],'GetWindowRect':[W.HWND,C.c_void_p]}.get(n,[W.HWND])
u.GetWindowDC.restype=W.HDC; u.GetParent.restype=W.HWND
g.CreateCompatibleDC.argtypes=[W.HDC]; g.CreateCompatibleDC.restype=W.HDC; g.CreateCompatibleBitmap.argtypes=[W.HDC,C.c_int,C.c_int]; g.CreateCompatibleBitmap.restype=W.HBITMAP
g.SelectObject.argtypes=[W.HDC,W.HGDIOBJ]; g.GetDIBits.argtypes=[W.HDC,W.HBITMAP,C.c_uint,C.c_uint,C.c_void_p,C.c_void_p,C.c_uint]
u.GetWindowThreadProcessId.argtypes=[W.HWND,C.POINTER(W.DWORD)]
def shot(h,path):
    r=W.RECT(); u.GetWindowRect(h,C.byref(r)); w,t=r.right-r.left,r.bottom-r.top
    dc=u.GetWindowDC(h); m=g.CreateCompatibleDC(dc); b=g.CreateCompatibleBitmap(dc,w,t); g.SelectObject(m,b); u.PrintWindow(h,m,2)
    import struct
    bi=C.create_string_buffer(struct.pack('<IiiHHIIiiII',40,w,-t,1,32,0,0,0,0,0,0)+b'\0'*16); px=C.create_string_buffer(w*t*4); g.GetDIBits(m,b,0,t,px,bi,0)
    Image.frombuffer('RGB',(w,t),px,'raw','BGRX',0,1).save(path)
class Game:
    def __init__(s,n,state,*more,save='-',exe=R+'/build/native/native.exe'):
        s.n=n; s.at=int(open(R+'/build/st/%s.txt'%state).read())
        s.p=subprocess.Popen([exe,'--game',R+'/'+GAME%n.lower(),'--cue',D+'/SHINING_FORCE_3_%s.CUE'%n,*(['--save',save] if save else []),'--state-in',R+'/build/st/%s.state'%state,*more],cwd=D,stderr=open(R+'/build/pw-%s.log'%n,'w'))
        import atexit; atexit.register(s.p.kill)
        for _ in range(100):
            time.sleep(.1); h=s.find('SF3-PC-Origin')
            if h: break
        s.h=h
    def find(s,cls):
        h=None
        while True:
            u.FindWindowExW.restype=W.HWND; u.FindWindowExW.argtypes=[W.HWND,W.HWND,W.LPCWSTR,W.LPCWSTR]
            h=u.FindWindowExW(None,h,cls,None)
            if not h: return None
            p=W.DWORD(); u.GetWindowThreadProcessId(h,C.byref(p))
            if p.value==s.p.pid: return h
    def party(s,cmd):
        u.PostMessageW(s.h,0x111,cmd,0)
        for _ in range(60):
            time.sleep(.1); s.w=s.find('SF3-PC-OriginParty')
            if s.w: time.sleep(.3); return s.w
    def item(s,i): return u.GetDlgItem(s.w,i) or u.GetDlgItem(u.GetDlgItem(s.w,111),i)
    def text(s,i):
        h=s.item(i); b=C.create_unicode_buffer(300); u.SendMessageW(h,0xD,300,C.addressof(b)); return b.value     # WM_GETTEXT
    def type(s,i,v):
        h=s.item(i); b=C.create_unicode_buffer(str(v)); u.SendMessageW(h,0xC,0,C.addressof(b)); u.SendMessageW(u.GetParent(h),0x111,i|0x200<<16,h)
    def combo(s,i):
        h=s.item(i); out=[]
        for k in range(u.SendMessageW(h,0x146,0,0)):
            b=C.create_unicode_buffer(300); u.SendMessageW(h,0x148,k,C.addressof(b)); out.append(b.value)
        return out
    def cur(s,i):
        h=s.item(i); k=u.SendMessageW(h,0x147,0,0); b=C.create_unicode_buffer(300)
        if k<0: return None
        u.SendMessageW(h,0x148,k,C.addressof(b)); return b.value
    def pick(s,i,t):
        l=s.combo(i); k=t if isinstance(t,int) else next(j for j,x in enumerate(l) if x.startswith(t)); h=s.item(i)
        u.SendMessageW(h,0x14E,k,0); u.SendMessageW(s.w,0x111,i|1<<16,h)
    def click(s,i,check=None):
        h=s.item(i)
        if check is not None: u.SendMessageW(h,0xF1,check,0)
        u.SendMessageW(s.w,0x111,i,h)
    def tab(s,k): u.SendMessageW(s.item(104),0x1330,k,0)     # TCM_SETCURFOCUS
    def shot(s,name): shot(s.w,R+'/build/play/'+name)
    def close(s): s.p.terminate(); s.p.wait()
GAME='build/native/games/sc%sjp.sf3'
