"""Exercise ranking, variant export and retention using the actual native header."""
from pathlib import Path
import subprocess
import tempfile
import unittest
import os
import csv

class Capture(unittest.TestCase):
    def test_dynamic(self):
        patch = (Path(__file__).resolve().parents[1] / "tools/android/bionic/gow2018-parallel.patch").read_text()
        header=patch.split("+++ b/gpu/shadps4/video_core/renderer_vulkan/gow49_capture.h\n")[1].split("diff --git")[0]
        self.assertEqual(patch.count("+    if (detail49) detail49->Close();"),4)
        self.assertEqual(patch.count("Gow49::Remember("),8)
        with tempfile.TemporaryDirectory() as d:
            path=Path(d)
            (path/"capture.h").write_text("".join(l[1:] for l in header.splitlines(True) if l.startswith("+")))
            (path/"test.cpp").write_text(r"""
#include "capture.h"
#include <cassert>
using namespace Vulkan::Gow49;
int main(int argc,char**) {
    Code spv{0x07230203,1,2,3,4};
    Report r;
    for (Id i=1;i<=100;++i) {
        Remember(i,0,spv);
        r.rows[{i,1234,5,Graphics}].Add(i/1000.);
    }
    Remember(100,7,spv);
    Remember(0x1234567890ULL,4,spv);
    r.rows[{0x1234567890ULL,0,0,ComputeIndirect}].Add(.01);
    for (int i=0;i<150;++i) r.rows[{1,1234,5,Indirect}].Add(.001);
    r.frames=2;r.Flush();
    if (!Directory()) {assert(Cache().bytes==0);return 0;}
    if (argc>1) for (int i=0;i<24;i++) {
        r.frames=1;r.rows[{2,0,0,Compute}].Add(.1);r.Flush();
    }
}
""")
            subprocess.run(["g++","-std=c++20","-O2","-Wall","-Werror","test.cpp","-o","test"],cwd=d,check=True)
            env=dict(os.environ)
            env.pop("GOW2018_SPV_DIR",None)
            def run(*args):
                subprocess.run(["./test",*args],cwd=d,env=env,check=True,stderr=subprocess.PIPE)
            run()
            self.assertFalse(list(path.glob("*.spv")))
            env["GOW2018_SPV_DIR"]=d
            run()
            for k,p in [(1,0),(100,0),(100,7),(0x1234567890,4)]:
                self.assertTrue((path/f"{k:016x}-{p}.spv").is_file())
            self.assertFalse((path/"0000000000000002-0.spv").exists())
            with (path/"window-1.csv").open() as f:
                rows=list(csv.DictReader(f))
            self.assertEqual(len(rows),102)
            self.assertEqual(float(next(x for x in rows if x["kind"]=="draw_indirect")["ms_per_frame"]),.075)
            run("expire")
            self.assertEqual(len(list(path.glob("*.csv"))),24)
            self.assertEqual(len(list(path.glob("*.spv"))),1)
