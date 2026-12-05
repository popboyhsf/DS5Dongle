#include "battery.h"
#include <cstdint>
#include <cstring>

namespace {
constexpr char owner[] = "DS5Dongle.Battery";
struct Header {
    DWORD signature, version;
    DWORD app_stride, app_offset, app_count;
    DWORD stride, offset, count;
    LONG frame;
};
static_assert(sizeof(Header) == 36);
Overlay write_slot(BYTE* view, size_t size, const char* text) {
    if (size < sizeof(Header)) return Overlay::incompatible;
    auto& h = *reinterpret_cast<Header*>(view);
    if (h.signature != 0x52545353 || (h.version >> 16) != 2) return Overlay::incompatible;
    const bool extended = h.version >= 0x20007;
    const bool guarded = h.version >= 0x2000e;
    const size_t minimum_header = sizeof(Header) + (guarded ? sizeof(LONG) : 0);
    if (h.stride < (extended ? 4608u : 512u) || h.offset < minimum_header ||
        uint64_t(h.offset) + uint64_t(h.count) * h.stride > size) return Overlay::incompatible;
    auto busy = reinterpret_cast<LONG*>(view + sizeof(Header));
    if (guarded && (InterlockedOr(busy, 1) & 1)) return Overlay::busy;

    char* owned = nullptr;
    char* vacant = nullptr;
    for (DWORD i = 1; i < h.count; ++i) { // Slot zero belongs to RTSS.
        auto entry = reinterpret_cast<char*>(view + h.offset + size_t(i) * h.stride);
        if (memcmp(entry + 256, owner, sizeof(owner)) == 0) { owned = entry; break; }
        if (!vacant && entry[256] == 0) vacant = entry;
    }
    Overlay result = Overlay::ready;
    if (!text) {
        if (owned) {
            memset(owned, 0, h.stride);
            InterlockedIncrement(&h.frame);
        }
    } else if (owned || vacant) {
        auto slot = owned ? owned : vacant;
        auto dest = slot + (extended ? 512 : 0);
        size_t capacity = extended ? 4096u : 256u;
        if (!owned || strncmp(dest, text, capacity) != 0) {
            if (!owned) {
                memset(slot, 0, h.stride);
                memcpy(slot + 256, owner, sizeof(owner));
            }
            strncpy_s(dest, capacity, text, _TRUNCATE);
            InterlockedIncrement(&h.frame);
        }
    } else result = Overlay::full;
    if (guarded) InterlockedAnd(busy, ~1L);
    return result;
}
}

Overlay update_overlay(const char* text, const wchar_t* mapping) {
    HANDLE file = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, mapping);
    if (!file) return GetLastError() == ERROR_FILE_NOT_FOUND ? Overlay::offline : Overlay::denied;
    auto view = static_cast<BYTE*>(MapViewOfFile(file, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, 0));
    Overlay result = Overlay::denied;
    if (view) {
        MEMORY_BASIC_INFORMATION region{};
        if (VirtualQuery(view, &region, sizeof(region))) result = write_slot(view, region.RegionSize, text);
        UnmapViewOfFile(view);
    }
    CloseHandle(file);
    return result;
}
