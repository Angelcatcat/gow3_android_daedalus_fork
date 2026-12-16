/* Regression for the R7 audio handle and concurrent Android mappings. */
#include "../src/runtime_memory.c"
#include <assert.h>
int main(void) {
    const size_t size=50038060;
    const uintptr_t offset=0x26cdeb8;
    assert(!runtime_image_map(0) && !runtime_image_map(SIZE_MAX));
    unsigned char *first=runtime_image_map(size);
    assert(first);
    first[0]=42;
    unsigned char *image=runtime_image_map(size);
    assert(image && first[0]==42 && image!=first);
    assert((uintptr_t)image+size<=UINT64_C(0x80000000));
    for (unsigned i=0;i<32;++i) {
        uintptr_t slot=(uintptr_t)image+offset+i*0x558;
        int32_t handle=(int32_t)slot;
        assert((uintptr_t)(intptr_t)handle==slot);
        *(int32_t*)(slot+0x100)=-1;
        assert(*(int32_t*)((intptr_t)handle+0x100)==-1);
    }
    puts("PASS: 32 signed audio slot handles, no image overlap");
    void *occupied=mmap((void*)0x5f86000000ULL,PAGE,PROT_READ|PROT_WRITE,
                         MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
    assert(occupied==(void*)0x5f86000000ULL);
    *(int*)occupied=88;
    void *base=(void*)USER_MIN;
    assert(!reserve_range(&base,GOW_PRT_SIZE,MAP_NO_OVERWRITE,PAGE));
    assert((uintptr_t)base!=GOW_PRT_BASE);
    void *target=(char*)base+0x3e86000000ULL;
    int64_t phys=0;
    assert(!direct_allocate(0,POOL_SIZE,180224,PAGE,0,&phys));
    assert(!direct_map(&target,180224,3,MAP_FIXED_FLAG,phys,PAGE));
    *(int*)target=15;
    assert(*(int*)occupied==88);
    puts("PASS: R7 sparse collision relocated without clobbering host page");
}
