// Makes something smaller while it isn't needed, with what Windows has for that.
#pragma once
#include "base.h"

namespace pack {

inline constexpr DWORD kKind = 3;  // COMPRESS_ALGORITHM_XPRESS, the fast one.
struct Cabinet {
    BOOL(WINAPI* newPacker)(DWORD, void*, void**) = nullptr;
    BOOL(WINAPI* pack)(void*, const void*, SIZE_T, void*, SIZE_T, SIZE_T*) = nullptr;
    BOOL(WINAPI* closePacker)(void*) = nullptr;
    BOOL(WINAPI* newUnpacker)(DWORD, void*, void**) = nullptr;
    BOOL(WINAPI* unpack)(void*, const void*, SIZE_T, void*, SIZE_T, SIZE_T*) = nullptr;
    BOOL(WINAPI* closeUnpacker)(void*) = nullptr;

    Cabinet() {
        if (HMODULE lib = LoadLibraryExW(L"cabinet.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
            auto get = [&](auto& f, PCSTR name) { f = (std::remove_reference_t<decltype(f)>)(void*)GetProcAddress(lib, name); };
            get(newPacker, "CreateCompressor"), get(pack, "Compress"), get(closePacker, "CloseCompressor");
            get(newUnpacker, "CreateDecompressor"), get(unpack, "Decompress"), get(closeUnpacker, "CloseDecompressor");
        }
    }
    explicit operator bool() const { return newPacker && pack && closePacker && newUnpacker && unpack && closeUnpacker; }
    static const Cabinet& Get() {
        static const Cabinet one;
        return one;
    }
};

// Pixels, or whatever is made of numbers.
struct Packed {
    std::vector<BYTE> data;
    size_t count = 0;

    // False if it doesn't get smaller.
    bool Pack(const std::vector<uint32_t>& from) {
        const Cabinet& c = Cabinet::Get();
        void* packer = nullptr;
        data = {}, count = 0;
        if (from.empty() || !c || !c.newPacker(kKind, nullptr, &packer)) {
            return false;
        }
        std::vector<BYTE> room(from.size() * 4);
        SIZE_T size = 0;
        const bool ok = c.pack(packer, from.data(), from.size() * 4, room.data(), room.size() * 9 / 10, &size) && size;
        c.closePacker(packer);
        if (ok) {
            data.assign(room.begin(), room.begin() + size);
            count = from.size();
        }
        return ok;
    }
    std::vector<uint32_t> Unpack() const {
        const Cabinet& c = Cabinet::Get();
        void* unpacker = nullptr;
        std::vector<uint32_t> out(count);
        SIZE_T size = 0;
        if (!count || !c || !c.newUnpacker(kKind, nullptr, &unpacker)) {
            return {};
        }
        const bool ok = c.unpack(unpacker, data.data(), data.size(), out.data(), count * 4, &size) && size == count * 4;
        c.closeUnpacker(unpacker);
        return ok ? out : std::vector<uint32_t>{};
    }
};

}  // namespace pack
