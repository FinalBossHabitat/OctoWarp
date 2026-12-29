import array
import json
import math
import os
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
def run(*args, check=True):
    return subprocess.run([sys.argv[1], *args],check=check)

with tempfile.TemporaryDirectory() as directory:
    base = Path(directory)
    demo, source, saved = [base / (name + ".sb3") for name in ("demo","source","saved")]
    run("--test","demo",demo,base/"demo.png")
    # The video that the test records: a WebM file whose parts are where it says.
    video = (base / "demo.png.webm").read_bytes()
    assert video.startswith(b"\x1a\x45\xdf\xa3") and all(part in video for part in (b"webm", b"V_VP8", b"A_OPUS", b"OpusHead"))
    segment = video.index(b"\x18\x53\x80\x67")
    assert segment + 12 + (int.from_bytes(video[segment + 4:segment + 12], "big") & (1 << 56) - 1) == len(video)
    for name in (b"\x15\x49\xa9\x66", b"\x16\x54\xae\x6b", b"\x1c\x53\xbb\x6b"):
        entry = video.index(b"\x53\xab", segment)
        entry = video.index(name, entry)
        at = segment + 12 + int.from_bytes(video[entry + 14:entry + 22], "big")
        assert video[at:at + 4] == name
    # A crash, and the start after it.
    crashed = base / "crashed"
    crashed.mkdir()
    (crashed / "original.sb3").write_bytes(b"")
    assert run("--test-recovery", crashed, check=False).returncode == 3
    run("--test-recovery", crashed)
    # Record from a file with a tone in it, where SDL can do that.
    tone = array.array("f", (0.5 * math.sin(i / 20) for i in range(44100 * 20)))
    (base / "microphone.raw").write_bytes(tone.tobytes())
    subprocess.run([sys.argv[1], "--test", "demo", base/"recorded.sb3", base/"recorded.png"], check=True,
                   env={**os.environ, "SDL_AUDIO_DRIVER": "disk", "SDL_AUDIO_DISK_INPUT_FILE": str(base/"microphone.raw"),
                        "SDL_AUDIO_DISK_OUTPUT_FILE": str(base/"speaker.raw")})
    with zipfile.ZipFile(demo) as z:
        entries = {k:z.read(k) for k in z.namelist()}
    data = json.loads(entries.pop("project.json"))
    assert len(data["targets"][1]["blocks"]) == 5
    data["extra"] = {"test":True}
    entries["unused.wav"] = bytes(16*1024*1024)
    with zipfile.ZipFile(source,"w",zipfile.ZIP_DEFLATED) as z:
        z.writestr("project.json",json.dumps(data))
        for key,value in entries.items():
            z.writestr(key,value)
    run("--test",source,saved,base/"saved.png")
    with zipfile.ZipFile(saved) as z:
        assert json.loads(z.read("project.json")) == data
        assert all(z.read(key)==value for key,value in entries.items())
    run("--bench",saved)
    with zipfile.ZipFile(source,"w") as z:
        z.writestr("project.json","{")
    assert run("--bench",source,check=False).returncode == 1

    # Run a small project and compare the values it leaves behind.
    def block(op, following=None, inputs=None, fields=None, parent=None, top=False):
        return {"opcode": op, "next": following, "parent": parent, "inputs": inputs or {},
                "fields": fields or {}, "shadow": False, "topLevel": top, "x": 0, "y": 0}
    var, items = ["v", "V"], ["l", "L"]
    data["targets"][0]["variables"] = {"V": ["v", 0]}
    data["targets"][0]["lists"] = {"L": ["l", []]}
    data["targets"][1]["blocks"] = {
        "a": block("event_whenflagclicked", "b", top=True),
        "b": block("control_repeat", "d", {"TIMES": [1, [6, "10"]], "SUBSTACK": [2, "c"]}, parent="a"),
        "c": block("data_changevariableby", None, {"VALUE": [1, [4, "0.1"]]}, {"VARIABLE": var}, "b"),
        "d": block("data_addtolist", "f", {"ITEM": [3, "e", [10, ""]]}, {"LIST": items}, "b"),
        "e": block("operator_mod", None, {"NUM1": [1, [4, "-7"]], "NUM2": [1, [4, "3"]]}, parent="d"),
        "f": block("data_addtolist", None, {"ITEM": [3, "g", [10, ""]]}, {"LIST": items}, "d"),
        "g": block("operator_equals", None, {"OPERAND1": [1, [10, "ABC"]], "OPERAND2": [1, [10, "abc"]]}, parent="f"),
    }
    with zipfile.ZipFile(source,"w") as z:
        z.writestr("project.json",json.dumps(data))
        for key,value in entries.items():
            z.writestr(key,value)
    result = subprocess.run([sys.argv[1],"--run",source,"60"],check=True,capture_output=True)
    stage = json.loads(result.stdout)["Stage"]
    assert abs(stage["v"] - 1) < 1e-9, stage
    assert stage["l"] == [2, True], stage

    # The same project as a folder of text files, and back.
    folder, again = base / "folder", base / "again.sb3"
    def read(path):
        with zipfile.ZipFile(path) as z:
            return json.loads(z.read("project.json"))
    run("--convert", source, folder)
    names = sorted(str(p.relative_to(folder)) for p in folder.rglob("*") if p.is_file())
    assert "project.json" in names and os.path.join("sprites", "Stage.json") in names, names
    before = {n: (folder / n).read_bytes() for n in names}
    run("--convert", folder, again)
    assert read(again) == read(source)
    run("--convert", again, folder)
    assert before == {n: (folder / n).read_bytes() for n in names}
    assert run("--convert", source, base, check=False).returncode == 0
    (base / "taken" / "assets").mkdir(parents=True)
    assert run("--convert", source, base / "taken", check=False).returncode == 1

    # Combine the changes of two people.
    def merge(mine, theirs):
        paths = [base / (n + ".sb3") for n in ("base", "mine", "theirs", "merged")]
        for path, content in zip(paths, (data, mine, theirs)):
            with zipfile.ZipFile(path, "w") as z:
                z.writestr("project.json", json.dumps(content))
                for key, value in entries.items():
                    z.writestr(key, value)
        done = subprocess.run([sys.argv[1], "--merge", *paths], capture_output=True, text=True)
        return done.returncode, done.stdout, read(paths[3])
    copy = lambda: json.loads(json.dumps(data))
    blocks = lambda project: project["targets"][1]["blocks"]
    mine, theirs = copy(), copy()
    blocks(mine)["c"]["inputs"]["VALUE"] = [1, [4, "0.5"]]            # both work on one script,
    blocks(theirs)["b"]["inputs"]["TIMES"] = [1, [6, "20"]]           # but on different blocks
    blocks(mine)["n"] = block("event_whenthisspriteclicked", top=True)
    blocks(theirs)["a"]["x"] = 50
    mine["targets"][0]["variables"]["M"] = ["m", 1]
    theirs["targets"][0]["variables"]["T"] = ["t", 2]
    theirs["targets"].append({**copy()["targets"][1], "name": "New", "blocks": {}})
    code, out, merged = merge(mine, theirs)
    assert code == 0, out
    assert blocks(merged)["c"]["inputs"]["VALUE"][1][1] == "0.5" and blocks(merged)["b"]["inputs"]["TIMES"][1][1] == "20"
    assert "n" in blocks(merged) and blocks(merged)["a"]["x"] == 50
    assert {"V", "M", "T"} <= set(merged["targets"][0]["variables"])
    assert [t["name"] for t in merged["targets"]][-1] == "New" and len(merged["targets"]) == len(data["targets"]) + 1
    # Both put a different block behind the same one: mine stays whole.
    mine, theirs = copy(), copy()
    for project, name in ((mine, "x"), (theirs, "y")):
        blocks(project)["f"]["next"] = name
        blocks(project)[name] = block("motion_ifonedgebounce", parent="f")
    code, out, merged = merge(mine, theirs)
    assert code == 2 and "blocks" in out, out
    assert "x" in blocks(merged) and "y" not in blocks(merged)
    # A block deleted here, and one put behind it there.
    mine, theirs = copy(), copy()
    del blocks(mine)["f"], blocks(mine)["g"]
    blocks(mine)["d"]["next"] = None
    blocks(theirs)["f"]["next"] = "y"
    blocks(theirs)["y"] = block("motion_ifonedgebounce", parent="f")
    code, out, merged = merge(mine, theirs)
    assert code == 2 and "y" not in blocks(merged) and blocks(merged)["d"]["next"] is None, out
    # A sprite renamed here and changed there stays one sprite.
    mine, theirs = copy(), copy()
    mine["targets"][1]["name"] = "Renamed"
    blocks(theirs)["b"]["inputs"]["TIMES"] = [1, [6, "20"]]
    code, out, merged = merge(mine, theirs)
    assert code == 0 and len(merged["targets"]) == len(data["targets"]), out
    assert merged["targets"][1]["name"] == "Renamed" and blocks(merged)["b"]["inputs"]["TIMES"][1][1] == "20"

    # Open a project from an address.
    import functools, http.server, threading
    class Quiet(http.server.SimpleHTTPRequestHandler):
        def log_message(self, *_):
            pass
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=directory))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    address = "http://127.0.0.1:%d/" % server.server_port
    result = subprocess.run([sys.argv[1], "--run", address + "source.sb3", "60"], check=True, capture_output=True)
    assert abs(json.loads(result.stdout)["Stage"]["v"] - 1) < 1e-9
    for wrong in ("missing.sb3", ""):
        assert run("--run", address + wrong, "1", check=False).returncode == 1
    server.shutdown()
