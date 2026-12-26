"""Private Wine prefix and throwaway files. No UI automation outside our test."""
import os,subprocess,sys
from pathlib import Path
project=Path(__file__).resolve().parents[1]
lab=project/'build/InstallerLab'
prefix=lab/'Library/Application Support/Vela/Bottles/Metal'
wine=project/'build/Vela.app/Contents/Resources/wine/bin/wine'
if '--staging' in sys.argv:
    prefix=project/'build/DeviceLab/Library/Application Support/Vela/Bottles/Staging'
real='--live' in sys.argv
assert prefix.is_dir()
arch='i686' if '--win32' in sys.argv else 'x86_64'
helper=lab/'PickerLab.exe'
fixture=lab/f'Vela Dialog {arch}.exe'
def build(source,output,compiler='x86_64',*flags):
    subprocess.run([compiler+'-w64-mingw32-gcc',str(project/source),'-municode','-mwindows','-Os','-s','-Wall','-Wextra','-Wl,--no-insert-timestamp','-o',output,*flags],check=True)
if not real:build('native/setup.c',helper,'x86_64','-DVELA_PANEL_LAB')
else:helper=project/'build/Vela.app/Contents/Resources/VelaSetup.exe'
build('tests/dialogs.c',fixture,arch,'-lole32','-luuid','-lcomdlg32','-lcomctl32')
folder=lab/'Тест диалогов'
folder.mkdir(exist_ok=True)
opened=folder/'Входной файл.txt'
opened.write_text('Fixture')
saved=folder/'Новый файл.txt'
def win(p):return 'Z:'+str(p).replace('/','\\')
cmd=[wine,helper,'panels','plain',win(fixture),'live' if real else 'hidden',win(opened),win(saved),win(folder),'quotes " ok','ends with \\']
env=dict(os.environ, WINEPREFIX=str(prefix),WINEDEBUG='-all',WINEDLLOVERRIDES='winemenubuilder.exe,mscoree,mshtml=d',MVK_CONFIG_LOG_LEVEL='1')
plan='OSDSBOD' if real else 'OSDDDOO'
with open(lab/'panels.log','wb') as log:
    scoped='--follow' in sys.argv
    if scoped:
        target=subprocess.Popen([wine,fixture,*cmd[5:]],cwd=lab,env=env,stdin=subprocess.DEVNULL,stdout=log,stderr=log)
        cmd=[wine,helper,'panels','follow',win(fixture)]
    p=subprocess.Popen(cmd,cwd=lab,env=env,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=log)
    lines=[]
    while line:=p.stdout.readline():
        if not line.startswith(b'VLP1:'):
            print('unexpected stdout',line[:45]);continue
        i=len(lines);key=line[5:6].decode()
        print(arch,i,line.decode().strip(),flush=True)
        lines.append(line.decode().strip())
        answer='C' if i==5 else 'W' if i==6 and not real else 'P'+win(dict(D=folder,S=saved,O=opened,B=opened)[key])
        p.stdin.write(b'A\n');p.stdin.flush()
        if real:
            import time
            time.sleep(.2)
        p.stdin.write((answer+'\n').encode());p.stdin.flush()
    rc=p.wait(timeout=35)
    print('status',rc)
    if scoped:assert target.wait(timeout=32)==0
assert rc==0 and lines==['VLP1:'+kind+('Мой файл.txt' if kind=='S' else '') for kind in plan],lines
assert not saved.exists() and opened.read_text()=='Fixture'
