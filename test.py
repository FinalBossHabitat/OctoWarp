import json
import os
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

os.environ["QT_QPA_PLATFORM"] = "offscreen"
def run(*args, check=True):
    return subprocess.run([sys.argv[1], *args],check=check)

with tempfile.TemporaryDirectory() as directory:
    base = Path(directory)
    demo, source, saved = [base / (name + ".sb3") for name in ("demo","source","saved")]
    run("--test","demo",demo,base/"demo.png")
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
