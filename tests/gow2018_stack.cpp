#include "../cpu/guest_stack_args.h"
#include <cassert>
#include <cstdio>
#include <sys/mman.h>
int main() {
    auto* p=static_cast<uint64_t*>(mmap(nullptr,8192,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0));
    assert(p!=MAP_FAILED);
    for (unsigned i=0;i<1024;++i) p[i]=i+1;
    uint64_t tmp[GowGuest::StackSlots];
    for (unsigned pass=0;pass<2;++pass) {
        if (pass) assert(!mprotect(p+512,4096,PROT_NONE));
        for (unsigned n=0;n<=12;++n) {
            auto* rsp=p+511-n;
            auto* args=GowGuest::StackArgs(reinterpret_cast<uintptr_t>(rsp),tmp);
            for (unsigned j=0;j<GowGuest::StackSlots;++j)
                assert(args[j]==(pass && j>=n ? 0 : 513-n+j));
        }
    }
    munmap(p,8192);
    puts("PASS: SysV stack arguments with mapped and guarded adjacent pages");
}
