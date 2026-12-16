/* CPU-only regression for the R3 PRT fault. Offsets relative to the
 * original aperture at 0x5000000000. No game files required. */
#include "../src/runtime_memory.c"
#include <assert.h>
static const struct { uintptr_t offset; size_t size; } requests[]={
    {0x3dfa800000ULL,262144},
    {0x3dfa840000ULL,262144},
    {0x3dfa880000ULL,262144},
    {0x3dfa8c0000ULL,262144},
    {0x3dfa900000ULL,262144},
    {0x3dfa940000ULL,262144},
    {0x3dfa980000ULL,262144},
    {0x3dfa9c0000ULL,262144},
    {0x3dfaa00000ULL,262144},
    {0x3dfaa40000ULL,262144},
    {0x3dfaa80000ULL,180224},
    {0x3e06800000ULL,180224},
    {0x3e08000000ULL,180224},
    {0x3e0e000000ULL,98304},
    {0x3e0f800000ULL,98304},
    {0x3e11000000ULL,180224},
    {0x3e12800000ULL,180224},
    {0x3e20000000ULL,98304},
    {0x3e21800000ULL,98304},
    {0x3e23000000ULL,262144},
    {0x3e23040000ULL,98304},
    {0x3e26000000ULL,98304},
    {0x3e27800000ULL,98304},
    {0x3e29000000ULL,98304},
    {0x3e2a800000ULL,180224},
    {0x3e2c000000ULL,262144},
    {0x3e2c040000ULL,98304},
    {0x3e2f000000ULL,98304},
};
int main(void) {
    void *base=(void*)USER_MIN, *arena=(void*)0x1040000000ULL;
    assert(!reserve_range(&arena,1ULL<<36,MAP_FIXED_FLAG,PAGE));
    assert(!reserve_range(&base,GOW_PRT_SIZE,MAP_NO_OVERWRITE,PAGE));
    assert(!set_prt(0,base,GOW_PRT_SIZE));
    int64_t phys=0;
    assert(!direct_allocate(0,POOL_SIZE,8<<20,PAGE,0,&phys));
    void *fixed=(void*)0x4f80000000ULL;
    assert(!direct_map(&fixed,65536,3,MAP_FIXED_FLAG,phys,PAGE));
    *(int*)fixed=42;
    phys+=65536;
    int failed=0;
    for (size_t i=0;i<sizeof(requests)/sizeof(*requests);++i) {
        void *page=(char*)base+requests[i].offset;
        size_t n=requests[i].size;
        if (direct_map(&page,n,3,MAP_FIXED_FLAG,phys,PAGE)) { ++failed; continue; }
        assert((uintptr_t)page+n<=(1ULL<<39));
        memset(page,(int)i,n);
        assert(((unsigned char*)page)[n-1]==i);
        phys+=n;
    }
    printf("PRT failures: %d of 28\n",failed);
    assert(*(int*)fixed==42);
    return failed!=0;
}
