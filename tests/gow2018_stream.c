#include "../src/runtime_memory.c"
#include "../src/gow2018_stream.h"
#include <assert.h>

int main(int argc,char **argv) {
    const uintptr_t base=0x800000000ULL;
    GuestRegs r={0};
    void *arena=(void*)0x1040000000ULL;
    assert(!reserve_range(&arena,1ULL<<36,MAP_FIXED_FLAG,PAGE));
    r.gpr[GUEST_RSI]=0x11293dbd36ULL;
    r.gpr[GUEST_RAX]=42;
    assert(!gow_header_step(&r,base));
    assert(r.gpr[GUEST_RAX]==0 && r.rip==base+GOW_HEADER_EXIT);
    void *page=(void*)0x11293d8000ULL;
    int64_t phy=0;
    assert(!direct_allocate(0,POOL_SIZE,PAGE,PAGE,0,&phy));
    assert(!direct_map(&page,PAGE,3,MAP_FIXED_FLAG,phy,PAGE));
    assert(gow_header_step(&r,base));
    assert(r.gpr[GUEST_RBX]==r.gpr[GUEST_RSI] && r.rip==base+GOW_HEADER+9);
    if (argc==2) {
        FILE *f=fopen(argv[1],"rb");
        size_t n=GOW_HEADER_EXIT+7;
        unsigned char *data=malloc(n);
        assert(f && fread(data,1,n,f)==n && gow_header_matches(data,n));
        data[GOW_HEADER+6]^=1;
        assert(!gow_header_matches(data,n));
        free(data);
        fclose(f);
    }
    puts("PASS: unmapped header rejected, mapped header resumes normal decoder");
}
