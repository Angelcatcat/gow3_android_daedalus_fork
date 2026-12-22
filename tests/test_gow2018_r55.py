"""R55 profile selection and HDR invalidation boundaries."""
import pathlib, re, subprocess, tempfile, unittest
ROOT = pathlib.Path(__file__).resolve().parents[1]
PATCH = (ROOT / "tools/android/bionic/gow2018-r55.patch").read_text()
ADDED = "\n".join(line[1:] for line in PATCH.splitlines() if line.startswith("+"))
class TestR55(unittest.TestCase):
    def test_profile(self):
        pairs = re.findall(r"ps_hash == 0x(\w+) && vs_hash == 0x(\w+)", ADDED)
        self.assertEqual(len(set(pairs)), 18)
        old = set("d4eee789 c34f87d7 3b5bb927 ad7f16ea f50915d7 9775f639 c313f335 aeb06794 e0e41f5d 22304504 4d59bde3 f2da155f".split())
        for ps, vs in pairs:
            self.assertNotIn(ps, old)
            self.assertIn(vs, {"41a05242", "719ac81d", "2928a54d"})
        self.assertIn("dispatch", (ROOT/"gpu/shadps4/video_core/renderer_vulkan/gow55_work.h").read_text())
        self.assertIn("eComputeShaderInvocations", ADDED)
        self.assertIn("eFragmentShaderInvocations", ADDED)
    def test_ranges(self):
        with tempfile.TemporaryDirectory() as d:
            exe=pathlib.Path(d)/"epoch"
            subprocess.run(["g++","-std=c++20","-I",str(ROOT),"-x","c++","-","-o",str(exe)],check=True,text=True,input=r"""
#include "gpu/shadps4/video_core/buffer_cache/gow55_epoch.h"
#include <cassert>
int main(){
    Gow55Epoch e;
    for(int i=0;i<=16;i++){
        auto before=e.token(65536-i);
        e.touch(65536,1);
        assert((before!=e.token(65536-i))==(i<16));
    }
    auto b=e.token(0);
    e.touch(UINT64_MAX-2,4);
    assert(b!=e.token(0));
}""")
            subprocess.run([str(exe)],check=True)
if __name__=="__main__":unittest.main()
