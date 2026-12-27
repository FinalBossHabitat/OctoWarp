import json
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
