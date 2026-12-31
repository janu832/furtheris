// AirPods that turn: every one of their shaders can be made, and draws what the processor
// draws. With a folder as an argument it also keeps some pictures there, to look at.
#include "../src/core/base.h"
#include "../src/core/lang.h"
#include <map>
#include <mutex>
#include <thread>

#include "../src/shell/airpods_turn.h"

#define CHECK(x) if (!(x)) { printf("FAILED %s:%d %s\n", __FILE__, __LINE__, #x); return 1; }

int wmain(int argc, WCHAR** argv) {
    using namespace airpods_art;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
    CHECK(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, &level, 1, D3D11_SDK_VERSION, &device, nullptr, &context)));
    PodsTurn turn;
    constexpr int kSize = 96;
    auto read = [&](ID3D11ShaderResourceView* view, int size) {
        std::vector<uint32_t> pixels((size_t)size * size);
        ComPtr<ID3D11Resource> from;
        view->GetResource(&from);
        D3D11_TEXTURE2D_DESC td{(UINT)size, (UINT)size, 1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, {1, 0}, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0};
        ComPtr<ID3D11Texture2D> copy;
        D3D11_MAPPED_SUBRESOURCE map{};
        if (SUCCEEDED(device->CreateTexture2D(&td, nullptr, &copy))) {
            context->CopyResource(copy.Get(), from.Get());
            if (SUCCEEDED(context->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &map))) {
                for (int y = 0; y < size; y++) memcpy(&pixels[(size_t)y * size], (BYTE*)map.pData + y * map.RowPitch, size * 4);
                context->Unmap(copy.Get(), 0);
            }
        }
        return pixels;
    };
    using airpods::Shape;
    const std::pair<Shape, What> all[] = {{Shape::kPro, What::kPods}, {Shape::kPro, What::kCase}, {Shape::kMax, What::kPods}, {Shape::kStem, What::kPods}, {Shape::kStem, What::kCase}, {Shape::kLong, What::kPods}, {Shape::kLong, What::kCase}};
    for (auto [shape, what] : all) {
        const int kind = KindOf(shape, what);
        ID3D11ShaderResourceView* view = nullptr;
        const double since = Seconds();
        while (!(view = turn.Draw(device.Get(), context.Get(), kind, kSize, Pose(kind) + 0.7f)) && Seconds() - since < 40) Sleep(20);
        printf("%d: there after %.2f s\n", kind, Seconds() - since);
        CHECK(view);
        const auto card = read(view, kSize);
        const Image own = Draw(shape, what, kSize, 0.7f);
        double off = 0;
        int solid = 0;
        for (size_t i = 0; i < card.size(); i++) {
            for (int s = 0; s < 32; s += 8) off += std::abs((int)(card[i] >> s & 255) - (int)(own.pixels[i] >> s & 255));
            solid += card[i] >> 24 > 128;
        }
        off /= card.size() * 4.0;
        printf("%d: %d pixels, %.2f off\n", kind, solid, off);
        CHECK(solid > kSize * kSize / 20 && off < 2.5);
        if (argc > 1) {
            const int size = 248;
            const double from = Seconds();
            for (int i = 0; i < 8; i++) {
                const auto big = read(turn.Draw(device.Get(), context.Get(), kind, size, Pose(kind) + i * 0.7854f), size);
                WriteFileText(std::wstring(argv[1]) + Format(L"\\turn-%d-%d.raw", kind, i), std::string((const char*)big.data(), big.size() * 4), false);
            }
            printf("%d: %.0f ms each\n", kind, (Seconds() - from) / 8 * 1000);
        }
    }
    printf("airpods turn: ok\n");
    return 0;
}
