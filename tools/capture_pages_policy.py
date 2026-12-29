"""Native ATS2 preview capture on fixed fictional counters, with independent literal verification."""
import importlib.util
import json
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("preview_oracle", ROOT / "tests/test_policy_preview.py")
oracle = importlib.util.module_from_spec(spec)
spec.loader.exec_module(oracle)
FIXTURES = [
    ("ranking", 2, 3, 1, [("program",0),("invalidate",0),("program",1),("program",1),("program",1),("invalidate",1),("invalidate",1)]),
    ("wear", 3, 2, 2, [("program",0),("invalidate",0),("erase",0),("program",0),("invalidate",0),("erase",0),("program",1),("invalidate",1),("erase",1)]),
    ("live-retained", 2, 3, 1, [("program",0),("program",0),("invalidate",0),("program",1),("invalidate",0)]),
]

def main():
    source, output = sys.argv[1:]
    cli = ROOT / "bin/talweg"
    results = []
    with tempfile.TemporaryDirectory() as tmp:
        marker = Path(tmp)/"sentinel"
        marker.write_bytes(b"unchanged")
        for name, blocks, pages, threshold, events in FIXTURES:
            states = []
            for step in range(len(events)+1):
                prefix = events[:step]
                args = [str(cli),"policy-preview",str(blocks),str(pages),str(threshold),*[f"{op}:{block}" for op,block in prefix]]
                run = subprocess.run(args,cwd=tmp,check=True,capture_output=True,text=True,timeout=10)
                value = json.loads(run.stdout)
                if run.stderr or value != oracle.reference(blocks,pages,threshold,prefix):
                    raise AssertionError((name,step,value))
                states.append(value)
            results.append({"id":name,"events":[f"{op}:{b}" for op,b in events],"states":states})
        if marker.read_bytes()!=b"unchanged" or list(Path(tmp).iterdir())!=[marker]:
            raise AssertionError("Unexpected local I/O")
    Path(output).write_text(json.dumps({"schema":"talweg-pages-v1","source":source,"fixtures":results},sort_keys=True,indent=2)+"\n")
if __name__=="__main__": main()
