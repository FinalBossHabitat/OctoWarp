"""Compare script-first reads with an eager read of every archive entry."""
import json
import os
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

os.environ["QT_QPA_PLATFORM"] = "offscreen"
os.environ["OCTOWARP_COMPARE_EAGER"] = "1"
with tempfile.TemporaryDirectory() as directory:
    folder = Path(directory)
    demo = folder / "demo.sb3"
    subprocess.run([sys.argv[1], "--test", "demo", demo, folder/"preview.png"], check=True)
    with zipfile.ZipFile(demo) as z:
        entries = {k:z.read(k) for k in z.namelist()}
    data = json.loads(entries.pop("project.json"))
    sprite = data["targets"][1]
    for i in range(99):
        data["targets"].append(dict(sprite, name=f"Sprite {i}"))
    fixture = folder/"large.sb3"
    with zipfile.ZipFile(fixture,"w",zipfile.ZIP_DEFLATED) as z:
        z.writestr("project.json",json.dumps(data))
        for key,value in entries.items():
            z.writestr(key,value)
        for i in range(64):
            z.writestr(f"unused{i}.bin",os.urandom(1024*1024),zipfile.ZIP_STORED)
    for _ in range(5):
        subprocess.run([sys.argv[1],"--bench",fixture],check=True)
