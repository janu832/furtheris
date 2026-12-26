// What's packed away has to come back as it was, also the looks of icons.
#include "../src/shell/icon_styles.h"
#define CHECK(c) do { if (!(c)) { std::printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #c); std::exit(1); } } while (0)

int wmain() {
    CoInitializeEx(nullptr, 0);
    std::vector<uint32_t> data(128 * 128);
    for (size_t i = 0; i < data.size(); i++) {
        data[i] = i % 128 < 40 ? 0 : (uint32_t)(i / 128 * 0x01010101u);
    }
    pack::Packed packed;
    const bool can = packed.Pack(data);
    CHECK(!can || packed.Unpack() == data);
    CHECK(!pack::Packed().Pack({}) && pack::Packed().Unpack().empty());

    const auto icon = PrepareIcon(256, 256, own::DrawIcon(own::kNotes)), kept = PrepareIcon(256, 256, own::DrawIcon(own::kNotes));
    CHECK(icon && kept);
    const int kind = icon_styles::KindOf(icon_styles::Current());
    icon_styles::KeepLook(*kept);
    CHECK(kept->pixels.empty() && !icon_styles::IsLookOld(*kept));
    for (int twice = 0; twice < 2; twice++) {
        const auto a = icon_styles::Made(*icon, kind), b = icon_styles::Made(*kept, kind);
        CHECK(!a->pixels.empty() && a->pixels == b->pixels && a->scale == b->scale && a->size == b->size);
    }
    CHECK(!icon_styles::Made(*kept, (kind + 1) % 3)->pixels.empty());  // The old look has to do.
    std::printf("packed to %zu%%: ok\n", can ? packed.data.size() * 100 / (data.size() * 4) : 100);
}
