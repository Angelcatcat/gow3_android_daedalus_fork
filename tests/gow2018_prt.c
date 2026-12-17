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
    // Reproduce the R16 host collision. The old temporary probe missed it.
    void *busy=(void*)0x5918800000ULL;
    assert(mmap(busy,180224,PROT_READ|PROT_WRITE,
                MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0)==busy);
    *(int*)busy=163;
    runtime_memory_reserve();
    assert(early_base && early_lo<=0x26aa000000ULL && early_hi>=0x4200000000ULL);
    uintptr_t expected=early_base;
    assert(!reserve_range(&base,GOW_PRT_SIZE,MAP_NO_OVERWRITE,PAGE));
    assert((uintptr_t)base==expected && !early_base);
    assert(!set_prt(0,base,GOW_PRT_SIZE));
    int64_t phys=0;
    assert(!direct_allocate(0,POOL_SIZE,8<<20,PAGE,0,&phys));
    void *fixed=(void*)0x4f80000000ULL;
    assert(!direct_map(&fixed,65536,3,MAP_FIXED_FLAG,phys,PAGE));
    *(int*)fixed=42;
    phys+=65536;
    BatchEntry e={.start=(char*)base+0x3818800000ULL,.length=180224,.offset=phys,.prot=3};
    int done=0;
    assert(e.start!=busy && !batch_map2(&e,1,&done,MAP_FIXED_FLAG) && done==1);
    memset(e.start,42,e.length);
    assert(*(int*)busy==163);
    assert(!direct_unmap(e.start,e.length));
    // A host allocation must not be able to steal a released tile.
    assert(runtime_memory_clamp((uintptr_t)e.start,1)==0);
    void *steal=mmap(e.start,e.length,PROT_READ|PROT_WRITE,
                     MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
    assert(steal==MAP_FAILED && errno==EEXIST);
    assert(!batch_map2(&e,1,&done,MAP_FIXED_FLAG) && done==1);
    assert(*(unsigned char*)e.start==42);
    phys+=e.length;
    assert(runtime_memory_clamp((uintptr_t)fixed,131072)==65536);
    const uintptr_t samples[]={0x26aa000000ULL,0x26fe000000ULL,0x2ff3840000ULL,0x2ffe000000ULL,0x2fff840000ULL,0x420e800000ULL,0x3104800000ULL,0x34d6800000ULL,0x35ce140000ULL,0x368c800000ULL,0x3730140000ULL,0x41dd000000ULL};
    for (size_t i=0;i<sizeof(samples)/sizeof(*samples);++i) {
        void *page=(char*)base+samples[i];
        size_t idx=vma_index((uintptr_t)page);
        assert(idx<vma_count && vmas[idx].phys==GOW_GUARD);
        assert(!direct_map(&page,98304,3,MAP_FIXED_FLAG,phys,PAGE));
        memset(page,99,98304);
        assert(!direct_unmap(page,98304));
    }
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
