// Pages of a PDF, drawn by Windows. Everything here is for one thread that can wait.
#pragma once
#include <wincodec.h>

#include "../shell/controls.h"

#include <shcore.h>

class Pdf {
   public:
    struct Size {
        float width = 0, height = 0;
    };

    // `password` is only asked for if it's needed.
    bool Open(const std::wstring& path, const std::wstring& password = L"") {
        m_document = nullptr;
        locked = false;
        static const GUID statics{0x433A0B5F, 0xC007, 0x4788, {0x90, 0xF2, 0x08, 0x14, 0x3D, 0x92, 0x25, 0x99}}, stream{0x905A0FE1, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}},
            document{0xAC7EBEDD, 0x80FA, 0x4089, {0x84, 0x6E, 0x81, 0xB7, 0x7F, 0xF5, 0xA8, 0x6C}};
        Modern& modern = Modern::Get();
        ComPtr<IUnknown> factory, file, result;
        if (!modern || FAILED(modern.Factory(L"Windows.Data.Pdf.PdfDocument", statics, &factory)) ||
            FAILED(CreateRandomAccessStreamOnFile(path.c_str(), 0 /*Read*/, stream, (void**)file.GetAddressOf()))) {
            return false;
        }
        if (password.empty()) {
            result = Modern::Wait(factory.Get(), 8, file.Get());
        } else {
            void* text = modern.MakeText(password);
            result = Modern::Wait(factory.Get(), 9, file.Get(), text);
            modern.FreeText(text);
        }
        if (!result || FAILED(result->QueryInterface(document, (void**)m_document.GetAddressOf()))) {
            locked = password.empty() && IsLocked(path);
            m_document = nullptr;
            return false;
        }
        UINT32 count = 0;
        Modern::Call(m_document.Get(), 7, &count);
        sizes.assign(std::min<UINT32>(count, 5000), {});
        // The first ones are enough to start with.
        for (int i = 0; i < (int)sizes.size(); i++) {
            if (i < 60) {
                if (ComPtr<IUnknown> page = Page(i)) {
                    Modern::Call(page.Get(), 10, &sizes[i]);
                }
            }
            if (!(sizes[i].width > 1)) {
                sizes[i] = i ? sizes[i - 1] : Size{595, 842};
            }
        }
        return !sizes.empty();
    }
    // BGRA pixels, `width` wide.
    bool Draw(int index, int width, std::vector<uint32_t>& pixels, int& w, int& h) {
        static const GUID options{0x3C98056F, 0xB7CF, 0x4C29, {0x9A, 0x04, 0x52, 0xD9, 0x02, 0x67, 0xF4, 0x25}}, stream{0x905A0FE1, 0xBC53, 0x11DF, {0x8C, 0x49, 0x00, 0x1E, 0x4F, 0xC6, 0x86, 0xDA}};
        ComPtr<IUnknown> page = Page(index), plain, how, out;
        ComPtr<IStream> memory;
        memory.Attach(SHCreateMemStream(nullptr, 0));
        if (!page || !memory || FAILED(Modern::Get().Activate(L"Windows.Data.Pdf.PdfPageRenderOptions", &plain)) || FAILED(plain->QueryInterface(options, (void**)how.GetAddressOf())) ||
            FAILED(Modern::Call(how.Get(), 9, (UINT32)width)) || FAILED(CreateRandomAccessStreamOverStream(memory.Get(), BSOS_DEFAULT, stream, (void**)out.GetAddressOf()))) {
            return false;
        }
        if (!Modern::Finish(page.Get(), 7, out.Get(), how.Get())) {
            return false;
        }
        LARGE_INTEGER zero{};
        memory->Seek(zero, STREAM_SEEK_SET, nullptr);
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> converter;
        UINT fw = 0, fh = 0;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
            FAILED(wic->CreateDecoderFromStream(memory.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) || FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&fw, &fh)) ||
            FAILED(wic->CreateFormatConverter(&converter)) || FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) {
            return false;
        }
        w = fw, h = fh;
        pixels.resize((size_t)w * h);
        return SUCCEEDED(converter->CopyPixels(nullptr, w * 4, w * h * 4, (BYTE*)pixels.data()));
    }

    std::vector<Size> sizes;  // Of every page.
    bool locked = false;

   private:
    ComPtr<IUnknown> Page(int index) {
        static const GUID page{0x9DB4B0C8, 0x5320, 0x4CFC, {0xAD, 0x76, 0x49, 0x3F, 0xDA, 0xD0, 0xE5, 0x94}};
        ComPtr<IUnknown> any, result;
        if (SUCCEEDED(Modern::Call(m_document.Get(), 6, (UINT32)index, any.GetAddressOf())) && any) {
            any->QueryInterface(page, (void**)result.GetAddressOf());
        }
        return result;
    }
    // Says so in its last part.
    static bool IsLocked(const std::wstring& path) { return ReadFileText(path, 1 << 26).find("/Encrypt") != std::string::npos; }

    ComPtr<IUnknown> m_document;
};
