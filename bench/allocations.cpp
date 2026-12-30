// Copyright (C) 2026 fyrlin
// SPDX-License-Identifier: GPL-3.0-or-later
#include <cstdlib>
#include <limits>
#include <new>
#ifdef _MSC_VER
#include <malloc.h>
#endif

namespace {
thread_local std::size_t calls = 0;
void* record(void* ptr) {
    if (!ptr) throw std::bad_alloc{};
    ++calls;
    return ptr;
}
}  // namespace

std::size_t allocations() { return calls; }

// Replacement functions belong only to the benchmark executable.
void* operator new(std::size_t n) { return record(std::malloc(n ? n : 1)); }
void* operator new[](std::size_t n) { return ::operator new(n); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

void* operator new(std::size_t n, std::align_val_t align) {
    const auto a = static_cast<std::size_t>(align);
    if (!n) n = 1;
#ifdef _MSC_VER
    return record(_aligned_malloc(n, a));
#else
    if (n > std::numeric_limits<std::size_t>::max() - (a - 1)) throw std::bad_alloc{};
    return record(std::aligned_alloc(a, (n + a - 1) / a * a));
#endif
}
void* operator new[](std::size_t n, std::align_val_t a) { return ::operator new(n, a); }
void operator delete(void* p, std::align_val_t) noexcept {
#ifdef _MSC_VER
    _aligned_free(p);
#else
    std::free(p);
#endif
}
void operator delete[](void* p, std::align_val_t a) noexcept { ::operator delete(p, a); }
void operator delete(void* p, std::size_t, std::align_val_t a) noexcept { ::operator delete(p, a); }
void operator delete[](void* p, std::size_t, std::align_val_t a) noexcept { ::operator delete(p, a); }
