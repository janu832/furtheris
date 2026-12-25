// Compiles a shader once, and keeps the result in a file for later starts.
#pragma once
#include "../core/base.h"

inline HRESULT CachedShader(const char* source, size_t length, const char* entry, const char* target, ComPtr<ID3DBlob>& blob) {
    if (blob) {
        return S_OK;
    }
    size_t mix = 14695981039346656037ull;
    for (const char* part : {source, entry}) {
        for (const char* c = part; *c; c++) {
            mix = (mix ^ (unsigned char)*c) * 1099511628211ull;
        }
    }
    const std::wstring folder = DataFolder() + L"\\shaders";
    CreateDirectoryW(folder.c_str(), nullptr);
    const std::wstring file = folder + Format(L"\\%016llx.bin", (unsigned long long)mix);
    const std::string kept = ReadFileText(file);
    if (kept.size() > 32 && kept.starts_with("DXBC") && *(const UINT32*)(kept.data() + 24) == kept.size() &&
        SUCCEEDED(D3DCreateBlob(kept.size(), &blob))) {
        memcpy(blob->GetBufferPointer(), kept.data(), kept.size());
        return S_OK;
    }
    ComPtr<ID3DBlob> errors;
    const HRESULT hr = D3DCompile(source, length, nullptr, nullptr, nullptr, entry, target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                                  &blob, &errors);
    if (FAILED(hr)) {
        Log(Format(L"%S: 0x%08X %S", entry, hr, errors ? (const char*)errors->GetBufferPointer() : ""));
        blob = nullptr;
        return hr;
    }
    WriteFileText(file, std::string((const char*)blob->GetBufferPointer(), blob->GetBufferSize()), false);
    return hr;
}
