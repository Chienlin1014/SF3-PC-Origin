"""Builds one game:  python build.py sc3jp   (after converter/convert.py wrote build/sc3jp/gen)

Finds Visual Studio's compiler and ninja; only files that changed are compiled again."""
import glob, os, shutil, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
NINJA = glob.glob(r'C:\Program Files*\Microsoft Visual Studio\2022\*\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe')
VARS = glob.glob(r'C:\Program Files*\Microsoft Visual Studio\2022\*\VC\Auxiliary\Build\vcvars64.bat')

SHADERS = [('runtime/gpu/vdp2.hlsl', 'vdp2_main', 'main', 'cs_5_0'), ('runtime/gpu/vdp2.hlsl', 'vdp2_smooth', 'main', 'cs_5_0 /D TEXTURE'),
           ('runtime/gpu/vdp1.hlsl', 'vdp1_main', 'main', 'cs_5_0'), ('runtime/gpu/vdp1.hlsl', 'vdp1_smooth', 'main', 'cs_5_0 /D TEXTURE'),
           ('runtime/gpu/display.hlsl', 'display_vs', 'vs', 'vs_5_0'), ('runtime/gpu/display.hlsl', 'display_ps', 'ps', 'ps_5_0')]


def prefix(env):
    """What this compiler writes before an included file's name, in the user's language, as bytes."""
    f = 'build/prefix.cpp'
    open(f, 'w').write('#include <stddef.h>\n')
    o = subprocess.run('call "%s" >nul 2>nul & cl /nologo /c /showIncludes /Fobuild/prefix.obj %s' % (VARS[0], f), shell=True, env=env, capture_output=True)
    for l in (o.stdout + o.stderr).splitlines():
        i = l.find(b':\\')
        if b'stddef.h' in l and i > 0:
            return l[:i - 1].rstrip(b' ') + b' '
    return b'Note: including file: '


def main(game, *targets):
    os.chdir(HERE)
    out = 'build/' + game
    rt = 'third_party/saturn-recomp/runtime'
    sys.path.insert(0, 'converter')
    import gen_interp
    gen_interp_out = 'build/gen'
    if not os.path.exists(gen_interp_out + '/interp_ops.inc') or os.path.getmtime('converter/isa.py') > os.path.getmtime(gen_interp_out + '/interp_ops.inc'):
        gen_interp.main(gen_interp_out)
    src = rt + '/src/'
    inc = ' '.join('/I' + d for d in ('runtime/include', gen_interp_out, src + 'machine', src + 'video', src + 'sound', src + 'host',
                                      rt + '/third_party/musashi',))
    common = '/nologo /c /utf-8 /MD /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /D_USE_MATH_DEFINES /FIcompat.h ' + inc
    if game == 'native': common = common.replace('/MD', '/MT')      # needs nothing installed
    n = ['ninja_required_version = 1.8', 'builddir = ' + out, 'msvc_deps_prefix = @PREFIX@',
         'rule cc\n  command = cl $flags /showIncludes /Fo$out $in\n  deps = msvc\n  description = $in',
         'rule gen\n  command = cl $flags /Fo$out $in\n  description = $in',
         'rule link\n  command = link /nologo /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup /MANIFEST:EMBED /MANIFESTINPUT:runtime/host/app.manifest /MANIFESTUAC:NO /STACK:16777216 /MAP:$out.map /OUT:$out @$out.rsp\n  rspfile = $out.rsp\n  rspfile_content = $in $libs\n  description = link $out']
    libs = 'ws2_32 comctl32 user32 gdi32 comdlg32 ole32 shell32 winmm d3d11 dxgi d2d1 dwrite xaudio2 xinput hid cfgmgr32 uuid winhttp bcrypt'
    n[0:0] = []
    n.append('rule hlsl\n  command = fxc /nologo /O1 $args /Fh $out $in\n  description = $in')
    shaders = []
    for f, name, entry, profile in SHADERS:
        o = '%s/shaders/%s.h' % (out, name)
        n.append('build %s: hlsl %s | runtime/gpu/smooth.hlsli\n  args = /T %s /E %s /Vn g_%s' % (o, f, profile, entry, name))
        shaders.append(o)
    inc_sh = ' /I%s/shaders' % out
    objs = []

    def add(rule, f, flags, where):
        o = '%s/obj/%s/%s.obj' % (out, where, os.path.splitext(os.path.basename(f))[0])
        n.append('build %s: %s %s%s\n  flags = %s %s' % (o, rule, f, ' | runtime/include/saturn/sh2.h' if rule == 'gen' else ' || ' + ' '.join(shaders), common, flags))
        objs.append(o)
    cpp = '/Iruntime/gpu /Iruntime/core /Iruntime/host /std:c++20 /O2 /EHsc /W1 /wd4244 /wd4267 /wd4305'
    if game == 'native':                         # the player's program: what was converted is read from a file
        cpp += ' /DSF3_NATIVE'
        for f in sorted(glob.glob('runtime/native/*.cpp')): add('cc', f.replace('\\', '/'), cpp + ' /Iruntime/host', 'core')
    for f in sorted(f.replace('\\', '/') for f in glob.glob('runtime/core/*.cpp')):
        add('cc', f, cpp, 'core')
    for d in ('machine', 'video', 'sound'):
        for f in sorted(glob.glob(src + d + '/*.cpp')):
            add('cc', f.replace('\\', '/'), cpp, 'hw')
    add('cc', src + 'app/main.cpp', cpp, 'hw')
    for f in sorted(glob.glob('runtime/host/*.cpp') + glob.glob('runtime/gpu/*.cpp')):
        add('cc', f.replace('\\', '/'), cpp + inc_sh, 'host')
    m = rt + '/third_party/musashi/'
    for f in (m + 'm68kcpu.c', m + 'm68kops.c', m + 'm68kdasm.c', m + 'softfloat/softfloat.c', src + 'sound/m68k_state.c'):
        add('cc', f, '/O2 /w', 'm68k')
    for f in sorted(glob.glob(out + '/gen/*.cpp')):
        add('gen', f.replace('\\', '/'), '/std:c++20 /O1 /GS- /EHs /W0', 'game')
    exe = '%s/%s.exe' % (out, game)
    n.append('build %s: link %s\n  libs = %s' % (exe, ' '.join(objs), ' '.join(l + '.lib' for l in libs.split())))
    os.makedirs(out, exist_ok=True)
    env = {k: v for k, v in os.environ.items() if k.upper() != 'NODEFAULTCURRENTDIRECTORYINEXEPATH'}
    env['VSLANG'] = '1033'
    open(out + '/build.ninja', 'wb').write(('\n'.join(n) + '\n').encode().replace(b'@PREFIX@', prefix(env)))
    cmd = 'call "%s" >nul 2>nul & "%s" -f %s/build.ninja %s' % (VARS[0], NINJA[0], out, ' '.join(targets))
    r = subprocess.call(cmd, shell=True, env=env)
    os.makedirs(out + '/lang', exist_ok=True)
    for f in glob.glob('lang/' + ('sc?jp' if game == 'native' else game) + '.*') + glob.glob('lang/font12*'):         # the translation, beside the program
        if r == 0:
            shutil.copy2(f, out + '/lang')
    return r


if __name__ == '__main__':
    sys.exit(main(*sys.argv[1:]))
