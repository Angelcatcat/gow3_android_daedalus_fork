/* CUSA07408 01.35. The block reader returns NULL on malformed headers.
 * At +6 the caller registers are still intact, and the normal epilogue
 * restores RBX/RBP and consumes the stack slot reserved by push rax. */
#pragma once
#include "guest_cpu.h"
#include "runtime.h"
#include <string.h>
#define GOW_HEADER 0x3e600u
#define GOW_HEADER_EXIT 0x3e7b9u
static int gow_header_matches(const unsigned char *base,size_t size) {
    static const unsigned char prologue[]={0x55,0x48,0x89,0xe5,0x53,0x50,0x48,0x89,0xf3,0x0f,0xb6,0x0b,0x89,0xc8};
    static const unsigned char epilogue[]={0x48,0x83,0xc4,0x08,0x5b,0x5d,0xc3};
    return size>=GOW_HEADER_EXIT+sizeof(epilogue) &&
           !memcmp(base+GOW_HEADER,prologue,sizeof(prologue)) &&
           !memcmp(base+GOW_HEADER_EXIT,epilogue,sizeof(epilogue));
}
static int gow_header_step(GuestRegs *r,uintptr_t base) {
    uintptr_t src=r->gpr[GUEST_RSI];
    r->gpr[GUEST_RBX]=src;
    /* The kernel arena includes PROT_NONE reservations. Check actual
     * backing, not just whether the address lies inside a reservation.
     * Code, TLS and guest worker stacks below this arena remain valid. */
    if (!src || (src>=UINT64_C(0x1000000000) && src<UINT64_C(0xfc00000000) &&
                 !runtime_memory_is_mapped(src,1))) {
        r->gpr[GUEST_RAX]=0;
        r->rip=base+GOW_HEADER_EXIT;
        return 0;
    }
    r->rip=base+GOW_HEADER+9;
    return 1;
}
