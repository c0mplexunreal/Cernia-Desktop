#include "render/D3DRenderStub.h"

#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <windows.h>

namespace cernia::render {
namespace {

std::string wideToUtf8(const wchar_t* wstr) {
    if (!wstr || !wstr[0]) {
        return {};
    }
    const int needed = WideCharToMultiByte(CP_UTF8, 0, wstr, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1) {
        return {};
    }
    std::string out(static_cast<size_t>(needed - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr, -1, out.data(), needed, nullptr, nullptr);
    return out;
}

}

std::string D3DRenderStub::backendName() const {
    return "Direct3D 11";
}

bool D3DRenderStub::initialize() {
    if (initialized_) {
        return true;
    }

    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
        for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
            DXGI_ADAPTER_DESC1 desc{};
            if (SUCCEEDED(adapter->GetDesc1(&desc)) && (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0) {
                const std::string name = wideToUtf8(desc.Description);
                if (!name.empty()) {
                    adapterName_ = name;
                    break;
                }
            }
            adapter.Reset();
        }
    }

    initialized_ = true;
    return true;
}

void D3DRenderStub::shutdown() {
    initialized_ = false;
}

bool D3DRenderStub::isInitialized() const {
    return initialized_;
}

std::string D3DRenderStub::adapterName() const {
    return adapterName_;
}

}

