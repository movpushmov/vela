"""Test a first launch without an existing Vela prefix. Runs only our own probes."""
import json, pathlib, re, subprocess
base=pathlib.Path('build').resolve()
lab=base/'AutoLab'
root=lab/'Library/Application Support/Vela'
program=base/'Vela Lab.app/Contents/MacOS/Vela'
state=root/'Library-v2.json'
root.mkdir(exist_ok=True,parents=True)
assert state.parent.resolve()==root and lab.resolve().parent==base
staging=base/'DeviceLab/Library/Application Support/Vela/Bottles/Staging'
first=dict(id='registered',path=str(staging),name='Another Wine prefix')
state.write_text(json.dumps(dict(games=[],bottles=[first],selected='',syncStores=False)))
def run(flag):
    args=[str(program),'--check-runtime','--auto-lab',flag]
    result=subprocess.run(args,capture_output=True,timeout=55,text=True)
    assert result.returncode==0,(flag,result.stderr[-800:])
    data=json.loads(state.read_text())
    g=next(g for g in data['games'] if g['id']==data['selected'])
    b=next(b for b in data['bottles'] if b['id']==g['bottleID'])
    prefix=staging if flag=='--existing' else root/'Bottles/Metal'
    assert b['path']==str(prefix) and (prefix/'system.reg').exists(),b
    assert g['profile']=='Авто' and g['fpsLimit']==0 and g['engine']=='По профилю'
    log=(lab/'Library/Logs/Vela'/g['id']/'Wine.log').read_text(errors='ignore')
    return g,log
def build(name,source,options):
    exe=lab/(name+'.exe')
    subprocess.run(['x86_64-w64-mingw32-gcc',source,'-o',str(exe),'-O2',*options],check=True)
    return exe
build('Utility','tests/auto.c',[])
build('ScreenProbe','tests/auto.c',[])
folder=lab/'ScreenProbe_Data'
folder.mkdir(exist_ok=True)
(folder/'globalgamemanagers').write_bytes(b'Unity metadata fixture')
build('DeviceProbe','tests/device.c',['-ld3d11'])
g,log=run('--utility')
assert not g['measure'] and not g['meta']['unity'] and 'AutoProbe argc=1' in log,(g,log[-300:])
print("Utility started without game settings, managed prefix ready",flush=True)
g,log=run('--display')
assert g['measure'] and not g['firstDisplay'] and g['meta']['unity']
m=re.search(r'AutoProbe argc=6 -screen-width (\d+) -screen-height (\d+) -force-d3d11',log)
assert m,log[-500:]
print('Initial window size',m.groups(),flush=True)
again,log=run('--display')
assert again['id']==g['id'] and 'AutoProbe argc=2 -force-d3d11' in log and '-screen-width' not in log,log[-500:]
print('No second display override',flush=True)
game,log=run('--device')
assert game['meta']['api']==11 and 'VelaDevice HRESULT=00000000' in log and 'dxgi = dxmt' in log,log[-650:]
assert len(json.loads(state.read_text())['games'])==3
print('Real D3D11 device created via automatic DXMT',flush=True)

if (staging/'system.reg').exists():
    local=staging/'drive_c/Vela Auto Fixture'
    local.mkdir(exist_ok=True)
    build(str(local/'TestLocal'),'tests/auto.c',['-DLOCAL_D3D11=1'])
    dll=local/'d3d11.dll'
    dll.write_bytes(b'private test fixture')
    game,log=run('--existing')
    assert game['meta']['api']==11 and game['inheritDrive']
    assert 'Local d3d11.dll kept with builtin renderer' in log,log[-300:]
    assert dll.read_bytes()==b'private test fixture' and not (local/'d3d10core.dll').exists()
    print('Registered prefix preserved, local DLL unchanged, built-in fallback selected')
