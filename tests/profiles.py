"""Launch planning needs no running Steam, GPU or user library."""
from pathlib import Path
import json, shutil, subprocess, tempfile

build = Path(__file__).resolve().parents[1] / 'build'
with tempfile.TemporaryDirectory(dir=build) as folder:
    lab = Path(folder)
    app = lab / 'Vela Lab.app'
    shutil.copytree(build / app.name, app, symlinks=True)
    root = lab / 'Lab/Library/Application Support/Vela'
    root.mkdir(parents=True)
    game = lab / 'Имя с пробелом.exe'
    helper = app / 'Contents/Resources/VelaRun.exe'
    shutil.copyfile(helper, game)
    bottle = dict(id='lab', name='Lab', path=str(root / 'Bottles/Staging'))
    card = dict(id='item', name='Fixture', path=str(game), bottleID='lab', profile='Авто',
                engine='По профилю', meta=dict(bits=32,api=0,unity=False), measure=False)
    rule = dict(exe=game.name,api=9,engine='metal',prefix='Separate',windows='win7',
                processors=3,msync=True,fastX87=False,strictLocks=True,metalHud=True,
                builtin=['xaudio2_3'],windowModes=True,
                sharedFolders=['AppData/Local/Studio/Save'])
    state = dict(games=[card],bottles=[bottle],selected='item',syncStores=False)
    path = root / 'Library-v2.json'
    config = root / 'Compatibility.json'

    def audit(rules=None, version=1, error=False):
        if rules is None: config.unlink(missing_ok=True)
        else: config.write_text(json.dumps(dict(version=version,rules=rules)))
        path.write_text(json.dumps(state))
        original=path.read_bytes()
        text=subprocess.check_output([app/'Contents/MacOS/Vela','--audit'],text=True,timeout=30)
        assert path.read_bytes()==original
        msg=text.splitlines()[-1]
        if error:
            assert not msg.startswith('{'),msg
            return msg
        return json.loads(msg)

    plain=audit()
    card.update(profile='Вручную',cpuLimit=2,engine='Mach9 • Metal')
    limited=audit()
    assert limited['args']==[str(helper),'2','native',game.name] and limited['env']['WINENCPU']=='2'
    card.update(profile='Авто',engine='По профилю')
    assert audit()==plain
    assert plain['args']==[str(game)] and not plain.get('watchChild')
    for rules in ([dict(rule,exe='Other.exe')],[dict(rule,card='other')],
                  [dict(rule,store='Steam',appID='10')], [rule,rule],
                  [dict(rule,prefix='../escape')],[dict(rule,processors=999)],
                  [dict(rule,sharedFolders=['AppData/Local/../escape'])],
                  [dict(rule,builtin=['a;something=n'])],[dict(rule,command='forbidden')],
                  [dict(rule,processors=True)],[dict(rule,msync='true')]):
        assert audit(rules)==plain,rules
    assert audit([rule],version=2)==plain
    spec=audit([rule])
    assert spec['args']==[str(helper),'3','display',game.name]
    assert spec['exe']==str(game) and spec['prefix']==str(root/'Bottles/Separate')
    assert spec['watchChild'] and spec['windows']=='win7' and spec['backend']=='mtld3d'
    env=spec['env']
    assert env['WINENCPU']=='3' and env['FEX_X87REDUCEDPRECISION']=='0'
    assert env['WINEMSYNC']==env['FEX_STRICTINPROCESSSPLITLOCKS']=='1'
    assert env['WINEDLLOVERRIDES'].endswith(';xaudio2_3=b')
    assert spec['sharedFolders']==rule['sharedFolders']
    card.update(engine='Wine Staging',extras='--param "a b"')
    spec=audit([rule])
    assert spec['args'][-2:]==['--param','a b']
    assert not any(k in spec for k in ('windows','sharedFolders','profilePrefix'))
    assert 'FEX_STRICTINPROCESSSPLITLOCKS' not in spec['env']
    card.update(engine='Mach9 • Metal',extras='')
    card['store']=dict(source='Steam',appID='1234',available=True)
    storeRule=dict(exe=game.name,store='Steam',appID='1234',api=9,disable=['mscoree'])
    spec=audit([rule,storeRule])
    assert spec['args'][-2:]==['-applaunch','1234'] and not spec.get('watchChild')
    assert spec['env']['WINEDLLOVERRIDES'].endswith(';mscoree=d')
    card['store']['appID']='4321'
    assert 'mscoree' not in audit([rule,storeRule])['env']['WINEDLLOVERRIDES']
    del card['store']
    variant=dict(exe=game.name,card=card['id'],copy='Example')
    msg=audit([variant],error=True)
    assert 'Копия' in msg
    alt=root/'Trials/Example'
    (alt/'Game').mkdir(parents=True)
    (alt/'Prefix').mkdir()
    shutil.copyfile(helper,alt/'Game'/game.name)
    (alt/'prepared-v1').write_text('v1')
    for file in ('system.reg','user.reg'):(alt/'Prefix'/file).write_text('test')
    copy=audit([variant])
    assert copy['prefix']==str(alt/'Prefix') and copy['exe']==str(alt/'Game'/game.name)
    card['engine']='Wine Staging'
    assert audit([variant])['exe']==str(game)
    print("Passed clean, scoped, invalid, custom, store and alternate-copy profiles")
