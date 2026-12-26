import pathlib, plistlib, json, shutil, sys
base=pathlib.Path('build').resolve()
lab=base/'Lab'
lab.mkdir(exist_ok=True)
info=plistlib.loads(pathlib.Path('Info.plist').read_bytes())
info.update(CFBundleName='Vela Lab',CFBundleIdentifier='local.vela.teyra.lab',CFBundleDisplayName='Vela Lab')
for key in ('NSServices','CFBundleDocumentTypes'):info.pop(key,None)
(base/'Vela Lab.app/Contents/Info.plist').write_bytes(plistlib.dumps(info))
root=lab/'Library/Application Support/Vela'
root.mkdir(parents=True,exist_ok=True)
state=root/'Library.json'
if not state.exists():
    b=dict(id='lab',name='Lab',path=str(root/'Bottles/Staging'),wine='bundled')
    g=dict(id='frames',name='Vela Frames',path=str(lab/'Vela Frames.exe'),bottleID='lab',engine='Wine Staging',renderer='По профилю',cap=60,profile='Авто',measure=True,extras='50000 105 0',meta=dict(bits=64,api=11,valid=True,unity=False))
    state.write_text(json.dumps(dict(games=[g],bottles=[b],selected='frames',syncStores=False),ensure_ascii=False))
# Recreate an older card without this preference in the private fixture.
if '--reset-panels' in sys.argv:
    saved=root/'Library-v2.json'
    if saved.exists():
        snapshot=json.loads(saved.read_text())
        for item in snapshot['games']:
            item.pop('nativePanels',None)
        saved.write_text(json.dumps(snapshot,ensure_ascii=False))
lab=base/'DeviceLab'
root=lab/'Library/Application Support/Vela'
root.mkdir(parents=True,exist_ok=True)
b=dict(id='lab',name='DeviceLab',path=str(root/'Bottles/Staging'),wine='bundled')
g=dict(id='devicetest',name='VelaDevice',path=str(lab/'VelaDevice.exe'),bottleID='lab',engine='Wine Staging',renderer='По профилю',cap=60,profile='Авто',measure=True,extras='',meta=dict(bits=64,api=11,valid=True,unity=False))
if '--metal' in sys.argv:
    g['engine']='Mach9 • Metal'
if '--frames' in sys.argv:
    program=lab/'Presentation/VelaDevice.exe'
    program.parent.mkdir(exist_ok=True)
    shutil.copyfile(base/'Lab/Vela Frames.exe',program)
    g.update(path=str(program),extras='10 0 0 --hidden',measure=False,nativePanels=False)
(root/'Library-v2.json').write_text(json.dumps(dict(games=[g],bottles=[b],selected='devicetest',syncStores=False),ensure_ascii=False))
