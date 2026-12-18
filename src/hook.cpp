#include "hook.h"

#include "mhw_hook/ctx_hook.h"
#include "mhw_hook/memory.h"

namespace hook {
namespace {

mhw_hook::CtxArena g_arena;
static_assert(sizeof(Ctx) == sizeof(mhw_hook::Ctx), "Ctx layout mismatch");

} // namespace

bool InitArena(std::uintptr_t lo, std::uintptr_t hi, std::size_t size) {
    return g_arena.Init(lo, hi, size);
}

std::uintptr_t Commit(const Emitter& e) {
    mhw_hook::Emitter out(e.size());
    out.raw(e.bytes().data(), e.size());
    return g_arena.Commit(out);
}

bool WriteMem(std::uintptr_t addr, const void* bytes, std::size_t n) {
    return mhw_hook::WriteCodeBytes(addr, bytes, n);
}

bool PatchJump(std::uintptr_t site, std::size_t len, std::uintptr_t stub) {
    return g_arena.PatchJump(site, len, stub);
}

bool InstallCtxHook(std::uintptr_t site, std::size_t len, Handler h,
                    const std::uint8_t* displaced, std::size_t dlen) {
    return g_arena.InstallCtxHook(
        site, len, reinterpret_cast<mhw_hook::CtxHandler>(h), displaced, dlen);
}

bool RestorePatchedJump(std::uintptr_t site, std::size_t len, const std::uint8_t* orig) {
    if (!site || !orig || len < 5U || len > 16U) return false;
    if (mhw_hook::CheckBytesSEH(site, orig, len)) return true;
    return g_arena.RestorePatchedJump(site, len, orig);
}

} // namespace hook
