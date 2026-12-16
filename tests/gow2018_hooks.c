/* R6 stopped on notification 65 before BatchMap2 could drop the VMA lock. */
#include "../src/runtime_memory.c"
#include <assert.h>
enum { N=1025 };
static const uintptr_t base=0x4f80000000ULL;
static size_t seen;
static void check_range(uintptr_t addr, uint64_t size) {
    assert(!exclusive_depth && addr==base+seen*PAGE && size==PAGE);
    ++seen;
}
static void check_whole(uintptr_t addr, uint64_t size) {
    assert(!exclusive_depth && addr==base && size==N*PAGE);
    ++seen;
}
int main(void) {
    static BatchEntry batch[N];
    int64_t phys=0;
    int done=0;
    assert(!direct_allocate(0,POOL_SIZE,N*PAGE,PAGE,0,&phys));
    hook_map=check_range;
    hook_unmap=check_range;
    for (int i=0;i<N;++i)
        batch[i]=(BatchEntry){.start=(void*)(base+i*PAGE),.offset=phys+i*PAGE,.length=PAGE,.prot=3};
    /* Offset the head to exercise growth while the queue wraps. */
    assert(!batch_map2(batch,17,&done,MAP_FIXED_FLAG) && done==17 && seen==17);
    assert(!batch_map2(batch+17,N-17,&done,MAP_FIXED_FLAG) && done==N-17 && seen==N);
    seen=0;
    for (int i=0;i<N;++i) batch[i].operation=1;
    assert(!batch_map2(batch,N,&done,0) && done==N && seen==N);
    seen=0;
    for (int i=0;i<N;++i) batch[i].operation=0;
    assert(!batch_map2(batch,N,&done,MAP_FIXED_FLAG) && done==N && seen==N);
    hook_unmap=check_whole;
    seen=0;
    assert(!direct_unmap((void*)base,N*PAGE) && seen==1 && !pending_count);
    puts("PASS: GPU notification order, wrapped growth and single direct unmap");
}
