"""Exercise the shipping header with a synthetic fragment module."""
import pathlib
import shutil
import subprocess
import tempfile
import unittest


class QuadTest(unittest.TestCase):
    def test_quad(self):
        root = pathlib.Path(__file__).resolve().parents[1]
        patch = (root / "tools/android/bionic/gow2018-parallel.patch").read_text()
        header = patch.split("+++ b/gpu/shadps4/video_core/renderer_vulkan/gow47_spv.h\n")[1].split("diff --git")[0]
        with tempfile.TemporaryDirectory() as d:
            path = pathlib.Path(d)
            (path / "gow47_spv.h").write_text("".join(l[1:] for l in header.splitlines(True) if l.startswith("+")))
            (path / "quad.cpp").write_text(r"""
#include "gow47_spv.h"
#include <cassert>
using namespace Vulkan::Gow47;
int main() {
    for (Word mask : {245,160,238,68,255}) {
        std::vector<Word> c={
            0x07230203,0x10300,0,30,0,
            (2<<16)|17,1,(2<<16)|17,61,(2<<16)|17,65,(3<<16)|14,0,1,
            (7<<16)|15,4,16,0x6e69616d,0,7,8,(3<<16)|16,16,7,
            (4<<16)|71,7,11,41,(3<<16)|71,7,14,(4<<16)|71,8,30,0,
            (2<<16)|19,1,(3<<16)|33,2,1,(2<<16)|20,3,(4<<16)|21,4,32,0,
            (4<<16)|32,5,1,4,(4<<16)|32,6,3,4,
            (4<<16)|59,5,7,1,(4<<16)|59,6,8,3,
            (4<<16)|43,4,9,0,(4<<16)|43,4,10,1,(4<<16)|43,4,11,2,
            (4<<16)|43,4,12,3,(4<<16)|43,4,13,~3u,(4<<16)|43,4,14,mask,
            (5<<16)|54,1,16,0,2,(2<<16)|248,17,(4<<16)|61,4,18,7,
            (5<<16)|199,4,19,18,12,(5<<16)|196,4,20,19,10,
            (6<<16)|203,4,21,14,20,11,(5<<16)|199,4,22,18,13,
            (5<<16)|197,4,23,22,21,(6<<16)|345,4,24,12,18,23,
            (3<<16)|62,8,24,(1<<16)|253,(1<<16)|56};
        auto orig=c;
        auto broken=orig;
        broken.back()=0;
        auto bad=broken;
        assert(!Quad(bad) && bad==broken);
        if (mask==255) { assert(!Quad(c) && c==orig); continue; }
        assert(Quad(c)==1 && c[3]==33);
        auto copy=c;
        assert(!Quad(copy) && copy==c);
        size_t i=c.size()-27;
        assert((c[i]&65535)==199 && (c[i+5]&65535)==170 &&
               (c[i+10]&65535)==346 && (c[i+16]&65535)==169);
        Word bit=c[i+4]-9, side=c[i+9]-9;
        assert(c[i+15]==c[i+4] && c[i+20]==18 && c[i+21]==32);
        for (Word lane=0;lane<128;lane++) {
            Word old=(lane&~3u)|((mask>>((lane&3)*2))&3);
            assert(old==(((lane&bit)==side)?lane:lane^bit));
        }
        for (auto* v : {&orig,&c}) {
            auto name=std::to_string(mask)+(v==&orig?"-before.spv":"-after.spv");
            auto* f=fopen(name.c_str(),"wb");
            assert(f && fwrite(v->data(),4,v->size(),f)==v->size());
            fclose(f);
        }
    }
}
""")
            subprocess.run(["g++","-std=c++20","-Wall","-Werror","quad.cpp","-o","quad"],cwd=d,check=True)
            subprocess.run(["./quad"],cwd=d,check=True)
            if shutil.which("spirv-val"):
                for shader in path.glob("*.spv"):
                    subprocess.run(["spirv-val","--target-env","vulkan1.1",shader],check=True)
