"""Exercise the exact R54 image policy with a deferred host copy queue."""
import pathlib, re, subprocess, tempfile, unittest
ROOT = pathlib.Path(__file__).resolve().parents[1]
PATCH = (ROOT / "tools/android/bionic/gow2018-r54.patch").read_text()
ADDED = "\n".join(line[1:] for line in PATCH.splitlines() if line.startswith("+"))
POLICY = ADDED[ADDED.index("namespace {"):ADDED.index('unsigned(fmt));') + len('unsigned(fmt));')]+ '\n}\n'
MOCK = r"""
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <functional>
#include <iterator>
#include <string_view>
#include <vector>
using u32=unsigned;
constexpr int VK_API_VERSION_1_2=12;
namespace vk {
enum class Format { FORMATS };
struct ImageFormatListCreateInfo { unsigned viewFormatCount; const Format *pViewFormats; };
enum class SampleCountFlagBits { e1,e2 };
enum class ImageType { e2D,e3D };
enum class ImageTiling { eOptimal,eLinear };
enum ImageUsageFlagBits { eColorAttachment=1 };
enum ImageCreateFlagBits { eMutableFormat=1 };
enum class ImageLayout { eUndefined,eGeneral,eTransferSrcOptimal,eTransferDstOptimal };
enum class PipelineStageFlagBits2 { eCopy };
enum class AccessFlagBits2 { eTransferRead,eTransferWrite };
enum class ImageAspectFlagBits { eColor };
struct Extent { int width=1280,height=720,depth=1; };
struct ImageCreateInfo {
 Extent extent{}; int arrayLayers=1,mipLevels=1;
 SampleCountFlagBits samples{}; ImageType imageType{}; ImageTiling tiling{};
 int usage=1,flags=1; Format format; const void* pNext{};
};
struct ImageSubresourceLayers { ImageAspectFlagBits aspectMask; unsigned layerCount; };
struct ImageCopy { ImageSubresourceLayers srcSubresource,dstSubresource; Extent extent; };
using Pixels=std::vector<unsigned char>;
struct CommandBuffer {
 void copyImage(Pixels *a, ImageLayout src, Pixels *b, ImageLayout dst, ImageCopy r) {
  assert(src==ImageLayout::eTransferSrcOptimal && dst==ImageLayout::eTransferDstOptimal);
  assert(r.srcSubresource.layerCount==1 && r.dstSubresource.layerCount==1);
  assert(r.extent.width==1280 && r.extent.height==720);
  *b=*a;
 }
};
}
namespace Vulkan {
struct Instance {
 int api=12; std::string_view model="Turnip Adreno (TM) 840";
 int ApiVersion() const {return api;}
 std::string_view GetModelName() const {return model;}
};
}
struct UniqueImage {
 int device=1,allocator=1;
 vk::ImageCreateInfo image_ci{}; vk::Pixels data{}; vk::Pixels* image{};
 void Create(vk::ImageCreateInfo ci) {image_ci=ci;image=&data;}
};
struct State {
 vk::ImageLayout layout{}; vk::PipelineStageFlagBits2 pl_stage{}; vk::AccessFlagBits2 access_mask{};
};
struct Backing { UniqueImage image; State state; unsigned num_samples=1; };
struct Runtime {
 std::function<void(vk::CommandBuffer)> record;
 void BeforeImageAccess() {}
 Runtime& GetScheduler(){return *this;}
 void EndRendering(){}
 void FlushBarriers(){}
 template<class T> void Transit(T* im, vk::ImageLayout l, vk::PipelineStageFlagBits2 s, vk::AccessFlagBits2 a){
  im->backing->state={l,s,a};
 }
 template<class T> void Record(T fn){assert(!record);record=fn;}
};
struct Image {
 std::deque<Backing> backing_images; Backing* backing{};
 Runtime* runtime{};
 struct { int is_bound=1,needs_rebind=0; } binding;
 vk::Pixels* GetImage(){return backing->image.image;}
 void EnsureView54(vk::Format);
};
"""
TEST = r"""
int main(int argc, char**) {
 unsetenv("GOW2018_UBWC54");
 if(argc>1) setenv("GOW2018_UBWC54","1",1);
 Vulkan::Instance instance;
 for(auto fmt:{F54::eR8G8B8A8Unorm,F54::eA2B10G10R10UnormPack32,F54::eR16G16Sfloat,F54::eR16G16B16A16Sfloat}) {
  vk::ImageCreateInfo ci{};ci.format=fmt;
  ci.pNext=List54(instance,ci);
  if(argc==1){assert(!ci.pNext);continue;}
  assert(ci.pNext);
  for(int i=0;i<12;i++){
   auto bad=ci;auto inst=instance;
   switch(i) {
    case 0:bad.extent.width--;break; case 1:bad.extent.height++;break;
    case 2:bad.arrayLayers++;break; case 3:bad.mipLevels++;break;
    case 4:bad.samples=vk::SampleCountFlagBits::e2;break;
    case 5:bad.usage=0;break; case 6:bad.flags=0;break;
    case 7:bad.tiling=vk::ImageTiling::eLinear;break;
    case 8:bad.format=F54::eR64Uint;break;case 9:inst.api=11;break;
    case 10:inst.model="Turnip Adreno 740";break;case 11:inst.model="Adreno 840";break;
   }
   assert(!List54(inst,bad));
  }
  for(bool defined:{true,false}){
   Image im;Runtime rt;im.runtime=&rt;
   auto *old=im.backing=&im.backing_images.emplace_back();
   old->image.Create(ci);
   if(defined)old->state.layout=vk::ImageLayout::eGeneral;
   auto &data=old->image.data;
   data.resize(1280*720*(ci.pNext==&list64?8:4));
   for(unsigned j=0;j<data.size();j++)data[j]=j*79u+(j>>12);
   im.EnsureView54(fmt);assert(old==im.backing);
   im.EnsureView54(ci.pNext==&list64?F54::eR64Uint:F54::eE5B9G9R9UfloatPack32);
   assert(old!=im.backing && old->num_samples==0 && !im.backing->image.image_ci.pNext);
   assert(im.binding.needs_rebind && bool(rt.record)==defined);
   if(defined){rt.record({});assert(*im.GetImage()==data && im.backing->state.layout==vk::ImageLayout::eGeneral);}
   im.EnsureView54(fmt);assert(im.backing_images.size()==2);
  }
 }
}
"""
class R54(unittest.TestCase):
    def test_backings(self):
        formats = sorted(set(re.findall(r'F54::(e\w+)', POLICY+TEST)))
        with tempfile.TemporaryDirectory() as tmp:
            exe = pathlib.Path(tmp)/"r54"
            subprocess.run(["c++","-std=c++20","-O2","-fsanitize=undefined","-x","c++","-","-o",exe],
                           input=MOCK.replace("FORMATS",",".join(formats))+POLICY+TEST, text=True,check=True)
            subprocess.run([exe],check=True)
            subprocess.run([exe,"active"],check=True)
    def test_fault_words(self):
        header = (ROOT/"gpu/shadps4/common/bit_array.h").read_text()
        method = ADDED[ADDED.index("    inline constexpr void IncludeUnmarkedWord"):]
        method = method.split("\n    }",1)[0]+"\n    }\n"
        header = header.replace('#include "common/types.h"', '#include <bit>\n#include <cstdint>\n#include <algorithm>\nusing u64=uint64_t;using u32=uint32_t;')
        header = header.replace('    inline constexpr void Set(size_t idx)',method+'    inline constexpr void Set(size_t idx)')
        with tempfile.TemporaryDirectory() as tmp:
            exe = pathlib.Path(tmp)/"r54"
            subprocess.run(["c++","-std=c++20","-O2","-fsanitize=undefined","-x","c++","-","-o",exe],
                           input=header.replace("#pragma once","")+"\n"+r"""
#include <random>
#include <chrono>
#include <cassert>
#include <cstdio>
using B=Common::BitArray<1024>;
__attribute__((noinline)) void prior(B& c, const B& g, const B& w, size_t i) {
 auto first=i/64*64;
 B other(~(g|w),first,first+64);
 c |= other;
}
__attribute__((noinline)) void next54(B& c,const B& g,const B& w,size_t i){c.IncludeUnmarkedWord(i,g,w);}
int main(){
 std::mt19937 rng(54);
 B g,w,c;
 for(unsigned n=0;n<128;n++){
  for(int i=0;i<1024;i++){
   if(rng()&1)g.Set(i);else g.Unset(i);
   if(rng()&1)w.Set(i);else w.Unset(i);
   if(rng()&1)c.Set(i);else c.Unset(i);
  }
  for(unsigned i=0;i<1024;i++){
    auto x=c,y=c;
    prior(x,g,w,i);next54(y,g,w,i);
    assert(x==y);
  }
 }
}
""",text=True,check=True)
            subprocess.run([exe],check=True)
if __name__=="__main__":
    unittest.main()
