"""Where a running program is:  python tests/where.py sc1jp [SAMPLES]   (needs the .map beside the .exe; only looks at the busiest thread)"""
import ctypes, ctypes.wintypes as w, collections, subprocess, sys, time, bisect, re, os
name = sys.argv[1]; N = int(sys.argv[2]) if len(sys.argv) > 2 else 200
k = ctypes.WinDLL('kernel32', use_last_error=True)
o = subprocess.run(['powershell', '-NoProfile', '-c', "$p=Get-Process %s | select -first 1; $p.Id; $p.MainModule.BaseAddress.ToInt64(); ($p.Threads | sort TotalProcessorTime -desc | select -first 1).Id" % name], capture_output=True, text=True).stdout.split()
pid, base, tid = map(int, o)
sym = []
for l in open('build/%s/%s.exe.map' % (name, name), errors='replace'):
    m = re.match(r' 0001:[0-9a-f]+\s+(\S+)\s+([0-9a-f]{16})', l)
    if m: sym.append((int(m[2], 16) - 0x140000000, m[1]))
sym.sort(); keys = [a for a, _ in sym]
k.OpenThread.restype = w.HANDLE; h = k.OpenThread(0x5A, False, tid)
buf = ctypes.create_string_buffer(1232 + 16); p = (ctypes.addressof(buf) + 15) & ~15
c = collections.Counter()
for _ in range(N):
    k.SuspendThread(w.HANDLE(h)); ctypes.c_uint32.from_address(p + 0x30).value = 0x100003
    if k.GetThreadContext(w.HANDLE(h), ctypes.c_void_p(p)):
        rip = ctypes.c_uint64.from_address(p + 0xF8).value - base
        i = bisect.bisect_right(keys, rip) - 1
        c[(sym[i][1], hex(rip - sym[i][0])) if 0 <= i and rip < 1 << 31 else ('outside', hex(rip))] += 1
    k.ResumeThread(w.HANDLE(h)); time.sleep(.003)
f = collections.Counter()
for (s, _), n in c.items(): f[s] += n
for s, n in f.most_common(12): print(n, s)
