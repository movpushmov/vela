"""Exercise real Wine Explorer windows on a private drive. No host folders opened."""
from pathlib import Path
import sys, subprocess, os
project=Path(__file__).resolve().parents[1]
lab=project/'build/InstallerLab'
stage='--staging' in sys.argv
prefix=(project/'build/DeviceLab/Library/Application Support/Vela/Bottles/Staging') if stage else (lab/'Library/Application Support/Vela/Bottles/Metal')
wine=project/'build/Vela.app/Contents/Resources/wine/bin/wine'
arch='i686' if '--win32' in sys.argv else 'x86_64'
fixture=lab/f'Vela Folder {arch}.exe'
subprocess.run([arch+'-w64-mingw32-gcc','tests/folders.c','-o',fixture,'-municode','-mwindows','-Os','-s','-lole32','-Wall','-Wextra'],cwd=project,check=True)
def win(path):return 'Z:'+str(path).replace('/','\\')
env=dict(os.environ,WINEPREFIX=str(prefix),WINEDEBUG='-all',WINEDLLOVERRIDES='winemenubuilder.exe,mscoree,mshtml=d')
helper=project/'build/Vela.app/Contents/Resources/VelaSetup.exe'
for mode in ('S' if '--one' in sys.argv else 'SEXF'):
    base=lab if mode in 'EX' else prefix/'drive_c'
    folder=base/'Vela Folder Test'/('Путь '+mode)
    folder.mkdir(parents=True,exist_ok=True)
    (folder/'example.txt').write_text('Vela')
    root=win(folder) if mode in 'EX' else r'C:\Vela Folder Test\Путь '+mode
    target=root+(r'\example.txt' if mode=='X' else '')
    param='storefolders' if '--store' in sys.argv else ('folders' if mode in 'SE' else 'panels')
    with open(lab/'folders.log','ab') as log:
        args=[wine,helper,param]
        app=None
        if '--follow' in sys.argv:
            app=subprocess.Popen([wine,fixture,mode,target],cwd=lab,env=env,stdout=log,stderr=log)
            args+=['follow',win(fixture)]
        else:args+=['plain',win(fixture),mode,target]
        p=subprocess.Popen(args,cwd=lab,env=env,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=log)
        expect='VLP1:R'+root
        line=p.stdout.readline().decode().strip()
        if line:
            p.stdin.write(b'Y\n' if line==expect and mode!='F' else b'W\n')
            p.stdin.flush()
        rc=p.wait(timeout=18)
        status=app.wait(timeout=15) if app else rc
        print(mode,arch,rc,status,repr(line),flush=True)
        assert not rc and not status and line==expect
