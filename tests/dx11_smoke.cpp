#include "imgui_overlay.hpp"
#include "config_presets.hpp"

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include <Windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <cassert>
#include <cstdint>
#include <iostream>

extern "C" uint64_t VerifyPosThunkPreservesCanaries(const float vec[3]);

int main() {
    std::cout << "[0] Testing LTCG register-preserving ASM thunk...\n";
    const float sampleVec[3] = {1.0f, 2.0f, 3.0f};
    assert(VerifyPosThunkPreservesCanaries(sampleVec) == 1);
    std::cout << "[PASS] ASM thunk preserved all volatile registers!\n";

    std::cout << "[1] Creating hidden test window...\n";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"CamProDx11Smoke";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Smoke", WS_OVERLAPPEDWINDOW, 0, 0, 1280, 720, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd) return 1;

    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 1280;
    sd.BufferDesc.Height = 720;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    IDXGISwapChain* sc = nullptr;
    ID3D11Device* dev = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    D3D_FEATURE_LEVEL fl{};
    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
        &sd, &sc, &dev, &fl, &ctx);
    if (FAILED(hr)) {
        hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION,
            &sd, &sc, &dev, &fl, &ctx);
    }
    if (FAILED(hr) || !sc) {
        std::cout << "[FAIL] D3D11CreateDeviceAndSwapChain hr=0x" << std::hex << hr << "\n";
        return 2;
    }

    std::cout << "[2] Initializing ImGuiOverlay...\n";
    campro::CameraEngine eng;
    campro::PluginConfig cfg = campro::MakeDefaultPluginConfig();
    campro::ImGuiOverlay overlay;
    overlay.InitializePaths(L".");
    overlay.SetEngineAndConfig(&eng, cfg);

    std::cout << "[3] Running OnFrame #1 (closed)...\n";
    overlay.OnFrame(sc);

    std::cout << "[4] Running OnFrame with menu forced OPEN + toast...\n";
    overlay.DebugSetMenuOpen(true);
    for (int i = 0; i < 4; ++i) overlay.OnFrame(sc);

    std::cout << "[5] Shutting down overlay...\n";
    overlay.Shutdown();
    ctx->Release();
    dev->Release();
    sc->Release();
    DestroyWindow(hwnd);
    std::cout << "DX11 SMOKE TEST PASSED!\n";
    return 0;
}
