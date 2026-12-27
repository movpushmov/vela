"""Make sure a bad upload cannot change the last good website."""
from io import BytesIO
from pathlib import Path
import importlib.util
import tempfile

BASE = Path(__file__).resolve().parent.parent


def load(name):
    spec = importlib.util.spec_from_file_location(name, BASE / "site" / (name + ".py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def reject(fn, *args):
    try:
        fn(*args)
    except ValueError:
        return
    raise AssertionError(f"Accepted invalid input in {fn.__name__}")


def main():
    deploy = load("deploy")
    original = load("build").render()
    output = BytesIO()
    deploy.send(original, output)
    raw = output.getvalue()
    assert deploy.receive(BytesIO(raw)) == original
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory).resolve()
        live = root / "current"
        first = deploy.activate(root, original)
        assert first == deploy.activate(root, original)
        for damaged in (b"", raw[:60], raw[:-1], raw + b"!", raw[:64] + b"\xff" * 4,
                        raw[:40] + bytes([raw[40] ^ 1]) + raw[41:]):
            reject(deploy.receive, BytesIO(damaged))
        for invalid in ({**original, "../test": b"x"}, {**original, "assets/main.js": b""},
                        {**original, "index.html": b"404"}):
            reject(deploy.activate, root, invalid)
        assert deploy.read_tree(live.resolve()) == original
        second = {**original, "assets/main.js": original["assets/main.js"] + b"\n"}
        name = deploy.activate(root, second)
        assert first != name and not (root / first).exists()
        assert deploy.read_tree(live.resolve()) == second
        link = live / "unexpected"
        link.symlink_to(root)
        reject(deploy.read_tree, root / name)
        deploy.activate(root, original)
        assert link.parent.resolve() == root / first and (root / name / "unexpected").is_symlink()
        assert deploy.read_tree(live.resolve()) == original
    print(f"Verified {len(original)} exact paths, atomic publication and rejection of incomplete or unexpected content")


if __name__ == "__main__":
    main()
