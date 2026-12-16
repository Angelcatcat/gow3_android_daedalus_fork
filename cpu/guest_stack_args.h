// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <cstring>
#include <sys/uio.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>

namespace GowGuest {
constexpr unsigned StackSlots = 10;
// A SysV call need not have any arguments on the stack. The last word of
// an active stack may even be the return address. Avoid speculative reads
// from an adjacent unmapped page. 4 KiB is also safe on 16 KiB Android.
inline const uint64_t* StackArgs(uintptr_t rsp, uint64_t (&scratch)[StackSlots]) {
    constexpr uintptr_t mask=4095;
    constexpr size_t bytes=StackSlots*sizeof(uint64_t);
    auto* first=reinterpret_cast<const uint64_t*>(rsp+8);
    if ((rsp & mask) <= 4096-8-bytes) return first;
    const size_t available=4096-(rsp & mask);
    const size_t prefix=available>8 ? available-8 : 0;
    std::memset(scratch,0,bytes);
    if (prefix) std::memcpy(scratch,first,prefix);
    // Preserve real arguments on an accessible next page without ever
    // dereferencing a guard page in the ARM64 call bridge.
    iovec dst{reinterpret_cast<unsigned char*>(scratch)+prefix, bytes-prefix};
    iovec src{reinterpret_cast<void*>(rsp+8+prefix),bytes-prefix};
    const int saved_errno=errno;
    static thread_local bool use_pipe=false;
    if (!use_pipe && process_vm_readv(getpid(),&dst,1,&src,1,0)<0)
        use_pipe=errno==EPERM || errno==ENOSYS || errno==EACCES;
    // Some kernels deny even self process_vm_readv. A short pipe write
    // uses copy_from_user, returning EFAULT on a guard instead of SIGSEGV.
    if (use_pipe) {
        int fds[2];
        if (pipe2(fds,O_CLOEXEC)==0) {
            ssize_t n;
            do { n=write(fds[1],src.iov_base,src.iov_len); } while (n<0 && errno==EINTR);
            if (n>0) {
                ssize_t got;
                do { got=read(fds[0],dst.iov_base,n); } while (got<0 && errno==EINTR);
            }
            close(fds[0]); close(fds[1]);
        }
    }
    errno=saved_errno;
    return scratch;
}
}
