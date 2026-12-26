"""Offline integration exercise with our own 32/64-bit fixtures and two tools."""
from pathlib import Path
import json, subprocess, tempfile

base = Path("build").resolve()
lab = base / "DeviceLab"
state = lab / "Library/Application Support/Vela/Library-v2.json"
app = base / "Vela Lab.app/Contents/MacOS/Vela"
subprocess.run(["python3","tests/lab.py"],check=True)
before = state.read_bytes()
catalog = state.with_name("Compatibility.json")
previous = catalog.read_bytes() if catalog.exists() else None
try:
    with tempfile.TemporaryDirectory(prefix="Companion-",dir=lab) as tmp:
        root=Path(tmp)
        tools=root/"Дополнения & Tools"
        tools.mkdir()
        game=root/"Vela Companion Fixture.exe"
        auto=tools/"Auto 32.exe"
        manual=tools/"Manual 64.exe"
        for which,exe in enumerate([game,auto,manual]):
            cc="i686" if which==1 else "x86_64"
            subprocess.run([cc+"-w64-mingw32-gcc","tests/companion.c","-O2","-o",str(exe)]+(["-DTOOL="+str(which)] if which else []),check=True)
        def tool(exe,on):
            st=exe.stat()
            stamp=f"{st.st_dev}.{st.st_ino}.{st.st_size}.{st.st_mtime_ns//1000000000}.{st.st_mtime_ns%1000000000}"
            return dict(id="auto" if on else "manual",auto=on,path=str(exe),stamp=stamp)
        child=root/"Vela CPU Target.exe"
        catalog.write_text(json.dumps(dict(version=1,rules=[
            dict(exe=child.name, processors=4, engine="metal", prefix="ProcessorLab",
                 msync=True, fastX87=True, strictLocks=True, windows="win7")
        ])))
        subprocess.run(["i686-w64-mingw32-gcc","tests/companion.c","-O2","-DCHILD","-o",str(child)],check=True)
        for route,wrapped in (("Wine Staging",False),("Mach9 • Metal",False),("Mach9 • Metal",True)):
            if wrapped:
                names=subprocess.check_output(["/bin/ps","-axo","comm="],text=True)
                if child.name.lower() in names.lower():
                    print("Skipping child fixture while another CPU test is running")
                    continue
            for f in ("manual.ok","auto.ok"):
                (tools/f).unlink(missing_ok=True)
            data=json.loads(before)
            g=data["games"][0]
            g.update(path=str(game),engine=route,measure=False,extras="game-only",profile="Вручную",fpsLimit=120,companions=[tool(auto,True),tool(manual,False)])
            if wrapped:
                g.update(path=str(child),extras='game-only "two words"',meta=dict(api=9,bits=32))
                prefix=state.parent/'Bottles/ProcessorLab'
                assert not prefix.is_symlink()
            addon=g["companions"][0]
            addon.update(arguments='--test "two words"',delay=1)
            if wrapped:
                addon.update(mode="Demo",auto=False)
            state.write_text(json.dumps(data,ensure_ascii=False))
            run=subprocess.run([str(app),"--check-runtime","--check-companions"]+(["--check-mode"] if wrapped else []),capture_output=True,text=True,timeout=55)
            print(route,wrapped,run.stderr[-850:],flush=True)
            assert run.returncode==0 and (tools/"manual.ok").is_file() and (tools/"auto.ok").is_file()
            if wrapped:
                log=(lab/"Library/Logs/Vela/devicetest/Wine.log").read_text(errors='replace')
                assert "Child process with strict FEX locks" in log and "VelaRun exit code: 0x00000000" in log,log[-1000:]
            assert run.stderr.count("attached: devicetest")==1 and run.stderr.count("ended:")==1
            assert "завершилась с кодом" not in run.stderr
            assert not (root/"d3d11.dll").exists() and not (tools/"d3d11.dll").exists()
            print("OK: auto + manual, same server, isolated args, cwd, game PID and DLL cleanup")
finally:
    state.write_bytes(before)
    if previous is None: catalog.unlink(missing_ok=True)
    else: catalog.write_bytes(previous)
