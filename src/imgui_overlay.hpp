#pragma once

#include "camera_state.hpp"
#include "hooks.hpp"

#include <Windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <array>
#include <chrono>
#include <string>

namespace campro {

class ImGuiOverlay {
public:
    void InitializePaths(const std::wstring& modDir);
    void SetEngineAndConfig(CameraEngine* engine, const PluginConfig& cfg);
    void Shutdown();

    // Invoked every frame by DML's OnFrame(IDXGISwapChain*).
    void OnFrame(IDXGISwapChain* swapChain);

    void DebugSetMenuOpen(bool open) { menuOpen_ = open; }

private:
    enum class RebindAction {
        None = 0,
        ToggleMenu,
        ToggleFreecam,
        ToggleSprites,
        CycleDof,
        ResetCamera,
    };

    bool EnsureDx11Init(IDXGISwapChain* swapChain);
    void ReleaseDx11();
    void ApplyTheme();

    void ProcessHotkeysAndInput(float dt);
    bool HandleEdgeKey(int vk, bool foreground, bool allowTrigger);
    bool ReadKeyDownEdge(int vk);

    void RenderMainWindow();
    void RenderHeaderBar(const LiveRuntimeSnapshot& snap);
    void RenderTabFreecam(const LiveRuntimeSnapshot& snap);
    void RenderTabCamera(const LiveRuntimeSnapshot& snap);
    void RenderTabDsc(const LiveRuntimeSnapshot& snap);
    void RenderTabPresetsSettings(const LiveRuntimeSnapshot& snap);
    void RenderHudToast(const LiveRuntimeSnapshot& snap);

    void CommitConfigToEngine();
    void SaveConfigNow(const std::string& toastMsg);
    void LoadPresetAt(int index);
    void SavePresetAt(int index, bool fromFreecamSnapshot);
    void ShowToast(const std::string& text);

    static LRESULT CALLBACK WndProcHook(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
    static ImGuiOverlay* s_instance;

    std::wstring modDir_;
    std::wstring configPath_;
    std::wstring legacyIniPath_;

    CameraEngine* engine_ = nullptr;
    PluginConfig cfg_{};
    bool hasPendingConfigSave_ = false;

    // DX11 & Win32 state
    bool dxInitialized_ = false;
    IDXGISwapChain* swapChain_ = nullptr;
    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* ctx_ = nullptr;
    HWND hwnd_ = nullptr;
    WNDPROC origWndProc_ = nullptr;

    // Timing & input
    std::chrono::steady_clock::time_point lastFrameTime_{};
    bool hasLastFrameTime_ = false;
    std::array<bool, 256> prevKeys_{};
    float pendingWheel_ = 0.0f;
    bool mouseLooking_ = false;
    POINT restoreCursorPos_{};

    // UI state
    bool menuOpen_ = false;
    int selectedPresetIdx_ = 0;
    int advObjIdx_ = 0;          // 0=Pos, 1=Int, 2=FOV, 3=Rot
    int mainCamMode_ = 0;        // 0=Pos, 1=Int
    float xyzStep_ = 0.1f;
    int dscPerformer_ = 0;
    int dscWind_ = 1000;
    int dscWet_ = 10000;
    int dscCharaSize_ = 0;
    int dscTone_[6] = {0, 0, 0, 1000, 1000, 1000};
    int dscExprId_ = 65;

    char renameBuf_[128] = {};
    char newPresetNameBuf_[128] = "新建相机预设";
    char fcSaveNameBuf_[128] = "自由相机快照";
    int fcSaveTargetSlot_ = -1; // -1 = append new custom preset, >=0 overwrite slot

    RebindAction rebindAction_ = RebindAction::None;

    std::string toastText_;
    std::chrono::steady_clock::time_point toastUntil_{};
};

} // namespace campro
