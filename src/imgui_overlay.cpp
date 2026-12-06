#include "imgui_overlay.hpp"
#include "config_presets.hpp"

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace campro {
namespace {

const char* DofModeLabel(DofOverrideMode m) {
    switch (m) {
    case DofOverrideMode::ForceOff: return "强制关闭";
    case DofOverrideMode::ForceP1: return "P1 强制景深";
    case DofOverrideMode::Default:
    default: return "默认(跟随PV)";
    }
}

void CopyNameToBuf(const std::string& src, char* dst, size_t dstSize) {
    if (!dst || dstSize == 0) return;
    std::snprintf(dst, dstSize, "%s", src.c_str());
}

void ClampLegacyAxesRanges(LegacyCameraSettings& s) {
    s.interest.target = std::clamp(s.interest.target, 0, 5);
    s.position.target = std::clamp(s.position.target, 0, 5);
    s.fov.minimum = std::clamp(s.fov.minimum, 1.0f, 120.0f);
    s.vr.pd = std::clamp(s.vr.pd, 0.0f, 1.0f);
    s.vr.fovOut = std::clamp(s.vr.fovOut, 10.0f, 160.0f);
}

bool RenderAxisSliderRow(const char* label, float* val, float minV, float maxV, float step, const char* fmt = "%.3f") {
    bool changed = false;
    ImGui::PushID(label);
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%-10s", label);
    ImGui::SameLine(86.0f);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 122.0f);
    if (ImGui::SliderFloat("##sld", val, minV, maxV, fmt)) changed = true;
    ImGui::SameLine();
    if (ImGui::Button("-##dec", ImVec2(26, 0))) {
        *val -= step;
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("+##inc", ImVec2(26, 0))) {
        *val += step;
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("归零##rst", ImVec2(48, 0))) {
        *val = 0.0f;
        changed = true;
    }
    ImGui::PopID();
    return changed;
}

} // namespace

ImGuiOverlay* ImGuiOverlay::s_instance = nullptr;

void ImGuiOverlay::InitializePaths(const std::wstring& modDir) {
    modDir_ = modDir;
    if (!modDir_.empty() && modDir_.back() != L'\\' && modDir_.back() != L'/') {
        modDir_ += L'\\';
    }
    configPath_ = modDir_ + L"CameraSetterPro.ini";
    legacyIniPath_ = modDir_ + L"..\\CameraSetterMMP\\CameraSetterMMP.ini";
}

void ImGuiOverlay::SetEngineAndConfig(CameraEngine* engine, const PluginConfig& cfg) {
    engine_ = engine;
    cfg_ = cfg;
    if (!cfg_.presets.empty()) {
        CopyNameToBuf(cfg_.presets[0].name, renameBuf_, sizeof(renameBuf_));
    }
}

void ImGuiOverlay::Shutdown() {
    if (mouseLooking_) {
        SetCursorPos(restoreCursorPos_.x, restoreCursorPos_.y);
        mouseLooking_ = false;
    }
    ReleaseDx11();
    if (s_instance == this) s_instance = nullptr;
}

bool ImGuiOverlay::EnsureDx11Init(IDXGISwapChain* sc) {
    if (!sc) return false;
    DXGI_SWAP_CHAIN_DESC sd{};
    if (FAILED(sc->GetDesc(&sd)) || !sd.OutputWindow) return false;

    if (dxInitialized_) {
        if (sc == swapChain_ && sd.OutputWindow == hwnd_) return true;
        ReleaseDx11();
    }

    ID3D11Device* dev = nullptr;
    if (FAILED(sc->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&dev))) || !dev) {
        return false;
    }

    ID3D11DeviceContext* ctx = nullptr;
    dev->GetImmediateContext(&ctx);
    if (!ctx) {
        dev->Release();
        return false;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; // avoid stray imgui.ini in game directory
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    const char* fontPaths[] = {
        "C:\\Windows\\Fonts\\msyh.ttc",
        "C:\\Windows\\Fonts\\msyh.ttf",
        "C:\\Windows\\Fonts\\simhei.ttf",
        "C:\\Windows\\Fonts\\simsun.ttc",
    };
    bool fontLoaded = false;
    for (const char* path : fontPaths) {
        if (GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) {
            ImFont* f = io.Fonts->AddFontFromFileTTF(path, 17.5f, nullptr, io.Fonts->GetGlyphRangesChineseFull());
            if (f) {
                fontLoaded = true;
                break;
            }
        }
    }
    if (!fontLoaded) io.Fonts->AddFontDefault();

    ApplyTheme();

    ImGui_ImplWin32_Init(sd.OutputWindow);
    ImGui_ImplDX11_Init(dev, ctx);

    swapChain_ = sc;
    device_ = dev;
    ctx_ = ctx;
    hwnd_ = sd.OutputWindow;
    s_instance = this;
    origWndProc_ = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(hwnd_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(WndProcHook)));
    dxInitialized_ = true;
    return true;
}

void ImGuiOverlay::ReleaseDx11() {
    if (!dxInitialized_) return;
    if (hwnd_ && origWndProc_) {
        SetWindowLongPtrW(hwnd_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(origWndProc_));
        origWndProc_ = nullptr;
    }
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    if (ctx_) { ctx_->Release(); ctx_ = nullptr; }
    if (device_) { device_->Release(); device_ = nullptr; }
    swapChain_ = nullptr;
    hwnd_ = nullptr;
    dxInitialized_ = false;
}

void ImGuiOverlay::ApplyTheme() {
    ImGui::StyleColorsDark();
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 8.0f;
    st.ChildRounding = 6.0f;
    st.FrameRounding = 5.0f;
    st.GrabRounding = 4.0f;
    st.TabRounding = 5.0f;
    st.WindowPadding = ImVec2(12, 10);
    st.FramePadding = ImVec2(8, 5);
    st.ItemSpacing = ImVec2(8, 6);

    ImVec4* c = st.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.08f, 0.09f, 0.12f, 0.94f);
    c[ImGuiCol_ChildBg] = ImVec4(0.11f, 0.13f, 0.17f, 0.85f);
    c[ImGuiCol_Border] = ImVec4(0.22f, 0.77f, 0.73f, 0.35f);
    c[ImGuiCol_TitleBg] = ImVec4(0.07f, 0.08f, 0.11f, 1.0f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.09f, 0.25f, 0.26f, 1.0f);
    c[ImGuiCol_FrameBg] = ImVec4(0.15f, 0.18f, 0.23f, 1.0f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.20f, 0.25f, 0.32f, 1.0f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.18f, 0.45f, 0.44f, 1.0f);
    c[ImGuiCol_Button] = ImVec4(0.16f, 0.22f, 0.27f, 1.0f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.22f, 0.56f, 0.53f, 1.0f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.22f, 0.77f, 0.73f, 1.0f);
    c[ImGuiCol_CheckMark] = ImVec4(0.22f, 0.82f, 0.77f, 1.0f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.22f, 0.77f, 0.73f, 1.0f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.35f, 0.92f, 0.87f, 1.0f);
    c[ImGuiCol_Tab] = ImVec4(0.13f, 0.16f, 0.21f, 1.0f);
    c[ImGuiCol_TabHovered] = ImVec4(0.20f, 0.56f, 0.53f, 0.90f);
    c[ImGuiCol_TabActive] = ImVec4(0.16f, 0.44f, 0.43f, 1.0f);
    c[ImGuiCol_Header] = ImVec4(0.18f, 0.45f, 0.44f, 0.75f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.22f, 0.58f, 0.55f, 0.85f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.22f, 0.77f, 0.73f, 1.0f);
}

LRESULT CALLBACK ImGuiOverlay::WndProcHook(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    ImGuiOverlay* self = s_instance;
    if (!self) return DefWindowProcW(hWnd, msg, wParam, lParam);

    if (msg == WM_KILLFOCUS || (msg == WM_ACTIVATEAPP && wParam == FALSE)) {
        if (self->mouseLooking_) {
            SetCursorPos(self->restoreCursorPos_.x, self->restoreCursorPos_.y);
            self->mouseLooking_ = false;
        }
    }

    if (msg == WM_MOUSEWHEEL && self->engine_ && self->engine_->GetFreecamState().enabled) {
        const ImGuiIO& io = ImGui::GetIO();
        if (!self->menuOpen_ || !io.WantCaptureMouse) {
            self->pendingWheel_ += static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / 120.0f;
            return 0;
        }
    }

    if (self->menuOpen_) {
        if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) return TRUE;

        const ImGuiIO& io = ImGui::GetIO();
        const bool isMouseMsg = (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST);
        const bool isKeyMsg = (msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP || msg == WM_CHAR);

        if (isMouseMsg && io.WantCaptureMouse) return TRUE;
        if (isKeyMsg && io.WantTextInput) return TRUE;
    }

    return CallWindowProcW(self->origWndProc_, hWnd, msg, wParam, lParam);
}

bool ImGuiOverlay::ReadKeyDownEdge(int vk) {
    if (vk <= 0 || vk >= 256) return false;
    bool down = (GetAsyncKeyState(vk) & 0x8000) != 0;
    bool edge = down && !prevKeys_[vk];
    prevKeys_[vk] = down;
    return edge;
}

bool ImGuiOverlay::HandleEdgeKey(int vk, bool foreground, bool allowTrigger) {
    bool edge = ReadKeyDownEdge(vk);
    return foreground && allowTrigger && edge;
}

void ImGuiOverlay::ProcessHotkeysAndInput(float dt) {
    const bool foreground = (hwnd_ && GetForegroundWindow() == hwnd_);
    ImGuiIO& io = ImGui::GetIO();
    io.MouseDrawCursor = menuOpen_;

    // Handle active key-rebind prompt first
    if (rebindAction_ != RebindAction::None && foreground) {
        if (ReadKeyDownEdge(VK_ESCAPE)) {
            rebindAction_ = RebindAction::None;
            ShowToast("已取消改绑按键");
        } else {
            for (int vk = 8; vk < 255; ++vk) {
                if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON ||
                    vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT ||
                    vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
                    vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU || vk == VK_ESCAPE) {
                    ReadKeyDownEdge(vk);
                    continue;
                }
                if (ReadKeyDownEdge(vk)) {
                    switch (rebindAction_) {
                    case RebindAction::ToggleMenu: cfg_.hotkeys.toggleMenuVk = vk; break;
                    case RebindAction::ToggleFreecam: cfg_.hotkeys.toggleFreecamVk = vk; break;
                    case RebindAction::ToggleSprites: cfg_.hotkeys.toggleSpritesVk = vk; break;
                    case RebindAction::CycleDof: cfg_.hotkeys.cycleDofVk = vk; break;
                    case RebindAction::ResetCamera: cfg_.hotkeys.resetCameraVk = vk; break;
                    default: break;
                    }
                    rebindAction_ = RebindAction::None;
                    CommitConfigToEngine();
                    SaveConfigNow("已更新快捷键: " + VkToDisplayName(vk));
                    break;
                }
            }
        }
        return;
    }

    const bool typingText = menuOpen_ && io.WantTextInput;
    if (HandleEdgeKey(cfg_.hotkeys.toggleMenuVk, foreground, !typingText)) {
        menuOpen_ = !menuOpen_;
        if (!menuOpen_) {
            io.WantTextInput = false;
            io.WantCaptureKeyboard = false;
        }
    }

    if (HandleEdgeKey(cfg_.hotkeys.toggleFreecamVk, foreground, !typingText)) {
        if (engine_) {
            engine_->ToggleFreecam();
            bool on = engine_->GetFreecamState().enabled;
            ShowToast(std::string("自由相机: ") + (on ? "已开启" : "已关闭"));
        }
    }

    if (HandleEdgeKey(cfg_.hotkeys.toggleSpritesVk, foreground, !typingText)) {
        if (engine_) {
            engine_->ToggleSprites();
            ShowToast(std::string("游戏界面 UI: ") + (engine_->GetSpritesVisible() ? "显示" : "隐藏"));
        }
    }

    if (HandleEdgeKey(cfg_.hotkeys.cycleDofVk, foreground, !typingText)) {
        if (engine_) {
            engine_->CycleDofMode();
            ShowToast(std::string("景深模式: ") + DofModeLabel(engine_->GetDofMode()));
        }
    }

    if (HandleEdgeKey(cfg_.hotkeys.resetCameraVk, foreground, !typingText)) {
        if (engine_) {
            engine_->SetFreecamEnabled(false);
            cfg_.activeLegacy = MakeDefaultLegacySettings();
            CommitConfigToEngine();
            ShowToast("已重置为原 PV 镜头");
        }
    }

    // Quick preset hotkeys (S00..S15) matching CameraSetterMMP: Numpad0..9, Numpad., 1..5
    if (cfg_.enablePresetHotkeys && !typingText && engine_) {
        static const int kSlotVks[16] = {
            VK_NUMPAD0, VK_NUMPAD1, VK_NUMPAD2, VK_NUMPAD3, VK_NUMPAD4,
            VK_NUMPAD5, VK_NUMPAD6, VK_NUMPAD7, VK_NUMPAD8, VK_NUMPAD9,
            VK_DECIMAL, '1', '2', '3', '4', '5',
        };
        for (int i = 0; i < 16 && i < static_cast<int>(cfg_.presets.size()); ++i) {
            if (HandleEdgeKey(kSlotVks[i], foreground, true)) {
                LoadPresetAt(i);
            }
        }
    }

    // Compute freecam flight & mouse look inputs cleanly
    float fwd = 0.0f, right = 0.0f, up = 0.0f, rollIn = 0.0f;
    float dx = 0.0f, dy = 0.0f, wheel = 0.0f;
    bool fastHeld = false, slowHeld = false;

    const FreecamState fc = engine_ ? engine_->GetFreecamState() : FreecamState{};
    const bool allowMove = foreground && fc.enabled && !typingText;
    const bool rmbHeld = foreground && ((GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0);
    const bool uiHovered = menuOpen_ && io.WantCaptureMouse;
    const bool wantLook = foreground && fc.enabled && ((fc.directMouseLook && !menuOpen_) || (rmbHeld && !uiHovered));

    if (wantLook) {
        RECT rect{};
        GetClientRect(hwnd_, &rect);
        POINT center{(rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2};
        ClientToScreen(hwnd_, &center);

        if (!mouseLooking_) {
            GetCursorPos(&restoreCursorPos_);
            SetCursorPos(center.x, center.y);
            mouseLooking_ = true;
        } else {
            POINT cur{};
            GetCursorPos(&cur);
            dx = static_cast<float>(cur.x - center.x);
            dy = static_cast<float>(cur.y - center.y);
            SetCursorPos(center.x, center.y);
        }
    } else if (mouseLooking_) {
        SetCursorPos(restoreCursorPos_.x, restoreCursorPos_.y);
        mouseLooking_ = false;
    }

    if (allowMove) {
        auto keyDown = [](int vk) -> bool { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
        if (keyDown('W')) fwd += 1.0f;
        if (keyDown('S')) fwd -= 1.0f;
        if (keyDown('D')) right += 1.0f;
        if (keyDown('A')) right -= 1.0f;
        if (keyDown(VK_SPACE)) up += 1.0f;
        if (keyDown(VK_CONTROL)) up -= 1.0f;
        if (keyDown(VK_OEM_6)) rollIn += 1.0f; // ] key
        if (keyDown(VK_OEM_4)) rollIn -= 1.0f; // [ key
        if (HandleEdgeKey('X', true, true) && engine_) {
            FreecamState cur = engine_->GetFreecamState();
            cur.rollDeg = 0.0f;
            engine_->UpdateFreecamFromUi(cur);
        }
        fastHeld = keyDown(VK_SHIFT);
        slowHeld = keyDown(VK_MENU);
        wheel = pendingWheel_;
    }
    pendingWheel_ = 0.0f;

    if (engine_) {
        engine_->TickOnFrame(dt, fwd, right, up, fastHeld, slowHeld, dx, dy, wheel, rollIn);
    }
}

void ImGuiOverlay::OnFrame(IDXGISwapChain* sc) {
    if (!EnsureDx11Init(sc)) return;

    const auto now = std::chrono::steady_clock::now();
    float dt = 1.0f / 60.0f;
    if (hasLastFrameTime_) {
        dt = std::chrono::duration<float>(now - lastFrameTime_).count();
    }
    lastFrameTime_ = now;
    hasLastFrameTime_ = true;

    ProcessHotkeysAndInput(dt);

    const LiveRuntimeSnapshot snap = engine_ ? engine_->GetSnapshot() : LiveRuntimeSnapshot{};
    const bool uiHiddenClean = cfg_.cleanScreenshotHud && !snap.spritesVisible;
    const bool hasToast = cfg_.showHudToast && !toastText_.empty() && (now < toastUntil_);
    const bool showCornerBadge = cfg_.showHudToast && engine_ && engine_->GetFreecamState().enabled && !menuOpen_;
    const bool needRenderUi = menuOpen_ || ((hasToast || showCornerBadge) && !uiHiddenClean);

    if (!needRenderUi) return;

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    if (menuOpen_) {
        RenderMainWindow();
    }
    if (!uiHiddenClean && (hasToast || showCornerBadge)) {
        RenderHudToast(snap);
    }

    ImGui::Render();

    ID3D11Texture2D* backBuffer = nullptr;
    ID3D11RenderTargetView* rtv = nullptr;
    if (SUCCEEDED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&backBuffer))) && backBuffer) {
        HRESULT hr = device_->CreateRenderTargetView(backBuffer, nullptr, &rtv);
        backBuffer->Release();
        if (SUCCEEDED(hr) && rtv) {
            ID3D11RenderTargetView* prevRtv[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
            ID3D11DepthStencilView* prevDsv = nullptr;
            ctx_->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, prevRtv, &prevDsv);
            ctx_->OMSetRenderTargets(1, &rtv, nullptr);
            ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
            ctx_->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, prevRtv, prevDsv);
            for (auto*& r : prevRtv) {
                if (r) { r->Release(); r = nullptr; }
            }
            if (prevDsv) prevDsv->Release();
            rtv->Release();
        }
    }
}

void ImGuiOverlay::CommitConfigToEngine() {
    if (!engine_) return;
    ClampLegacyAxesRanges(cfg_.activeLegacy);
    engine_->SetConfig(cfg_);
}

void ImGuiOverlay::SaveConfigNow(const std::string& toastMsg) {
    if (engine_) {
        FreecamState fc = engine_->GetFreecamState();
        cfg_.freecamDefaults.directMouseLook = fc.directMouseLook;
        cfg_.freecamDefaults.moveSpeed = fc.moveSpeed;
        cfg_.freecamDefaults.fastMult = fc.fastMult;
        cfg_.freecamDefaults.slowMult = fc.slowMult;
        cfg_.freecamDefaults.mouseSens = fc.mouseSens;
        cfg_.freecamDefaults.fovWheelStep = fc.fovWheelStep;
        cfg_.freecamDefaults.invertMouseX = fc.invertMouseX;
        cfg_.freecamDefaults.invertMouseY = fc.invertMouseY;
    }
    if (SavePluginConfig(configPath_, cfg_)) {
        ShowToast(toastMsg);
    } else {
        ShowToast("保存配置文件失败!");
    }
}

void ImGuiOverlay::LoadPresetAt(int index) {
    if (index < 0 || index >= static_cast<int>(cfg_.presets.size())) return;
    selectedPresetIdx_ = index;
    const PresetEntry& p = cfg_.presets[index];
    CopyNameToBuf(p.name, renameBuf_, sizeof(renameBuf_));
    cfg_.activeLegacy = p.data;
    cfg_.filters.blockDof = p.data.dsc.disableDof != 0;
    cfg_.filters.blockNearClip = p.data.dsc.disableNearClip != 0;
    cfg_.filters.blockCharaSize = p.data.dsc.fixCharaSize != 0;
    cfg_.filters.blockDataCamera = p.data.dsc.disableDataCamera != 0;
    cfg_.enableCameraHook = true;
    CommitConfigToEngine();

    if (p.hasFreecamHint && engine_) {
        FreecamState fc = engine_->GetFreecamState();
        fc.position = p.fcPos;
        fc.yawDeg = p.fcYaw;
        fc.pitchDeg = p.fcPitch;
        fc.rollDeg = p.fcRoll;
        fc.fovDeg = p.fcFov;
        fc.takeoverPending = false;
        engine_->UpdateFreecamFromUi(fc);
    }
    ShowToast("已加载预设: " + p.name);
}

void ImGuiOverlay::SavePresetAt(int index, bool fromFreecamSnapshot) {
    if (index < 0 || index >= static_cast<int>(cfg_.presets.size())) return;
    PresetEntry& p = cfg_.presets[index];
    if (fromFreecamSnapshot && engine_) {
        FreecamState fc = engine_->GetFreecamState();
        p.data = ExportFreecamToLegacy(fc, cfg_.filters);
        p.hasFreecamHint = true;
        p.fcPos = fc.position;
        p.fcYaw = fc.yawDeg;
        p.fcPitch = fc.pitchDeg;
        p.fcRoll = fc.rollDeg;
        p.fcFov = fc.fovDeg;
    } else {
        cfg_.activeLegacy.dsc.disableDof = cfg_.filters.blockDof ? 1 : 0;
        cfg_.activeLegacy.dsc.disableNearClip = cfg_.filters.blockNearClip ? 1 : 0;
        cfg_.activeLegacy.dsc.fixCharaSize = cfg_.filters.blockCharaSize ? 1 : 0;
        cfg_.activeLegacy.dsc.disableDataCamera = cfg_.filters.blockDataCamera ? 1 : 0;
        p.data = cfg_.activeLegacy;
        p.hasFreecamHint = false;
    }
    SaveConfigNow("已保存到预设 [" + p.name + "]");
}

void ImGuiOverlay::ShowToast(const std::string& text) {
    toastText_ = text;
    toastUntil_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(2200);
}

void ImGuiOverlay::RenderHudToast(const LiveRuntimeSnapshot& snap) {
    const auto now = std::chrono::steady_clock::now();
    const bool hasToast = !toastText_.empty() && (now < toastUntil_);
    const bool fcOn = engine_ && engine_->GetFreecamState().enabled;

    ImGui::SetNextWindowPos(ImVec2(16.0f, 16.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.75f);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                             ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs;
    if (ImGui::Begin("##CamProHud", nullptr, flags)) {
        if (fcOn && !menuOpen_) {
            const FreecamState fc = engine_->GetFreecamState();
            ImGui::TextColored(ImVec4(0.25f, 0.90f, 0.85f, 1.0f),
                "自由相机 [%s 开关面板 | %s 退出 | 右键转视角+WASD移动 | FOV %.0f]",
                VkToDisplayName(cfg_.hotkeys.toggleMenuVk).c_str(),
                VkToDisplayName(cfg_.hotkeys.toggleFreecamVk).c_str(),
                fc.fovDeg);
            ImGui::TextDisabled("坐标: (%.2f, %.2f, %.2f)  景深: %s",
                snap.finalPose.position.x, snap.finalPose.position.y, snap.finalPose.position.z,
                DofModeLabel(snap.dofMode));
        }
        if (hasToast) {
            ImGui::TextColored(ImVec4(1.0f, 0.92f, 0.55f, 1.0f), "%s", toastText_.c_str());
        }
    }
    ImGui::End();
}

void ImGuiOverlay::RenderMainWindow() {
    const LiveRuntimeSnapshot snap = engine_ ? engine_->GetSnapshot() : LiveRuntimeSnapshot{};

    ImGui::SetNextWindowSize(ImVec2(760.0f, 640.0f), ImGuiCond_FirstUseEver);
    std::string title = "CameraSetterPro 摄影控制台  [" + VkToDisplayName(cfg_.hotkeys.toggleMenuVk) + " 隐藏]###CamProMain";
    if (!ImGui::Begin(title.c_str(), &menuOpen_)) {
        ImGui::End();
        return;
    }

    RenderHeaderBar(snap);
    ImGui::Separator();

    if (ImGui::BeginTabBar("##MainTabs")) {
        if (ImGui::BeginTabItem("自由飞行 (Freecam)")) {
            RenderTabFreecam(snap);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("追踪与运镜 (Camera)")) {
            RenderTabCamera(snap);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("画面与特效 (DSC)")) {
            RenderTabDsc(snap);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("预设与设置 (Config)")) {
            RenderTabPresetsSettings(snap);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    ImGui::End();
}

void ImGuiOverlay::RenderHeaderBar(const LiveRuntimeSnapshot& snap) {
    const FreecamState fc = engine_ ? engine_->GetFreecamState() : FreecamState{};

    if (fc.enabled) {
        ImGui::TextColored(ImVec4(0.25f, 0.92f, 0.85f, 1.0f), "● 自由相机中");
    } else if (!snap.hooksInstalled) {
        ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "● Hook 未就绪 (游戏版本不匹配)");
    } else if (snap.inPv) {
        ImGui::TextColored(ImVec4(0.35f, 0.90f, 0.45f, 1.0f), "● PV 运行中 %s",
            snap.overrideActive ? "[镜头已接管]" : "[原PV镜头]");
    } else {
        ImGui::TextDisabled("○ 大厅/待机 %s", cfg_.alwaysEnable ? "[全场景强制中]" : "[仅PV生效]");
    }

    ImGui::SameLine();
    if (fc.enabled) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.65f, 0.60f, 1.0f));
    std::string fcLabel = std::string(fc.enabled ? "关闭自由相机" : "开启自由相机") +
                          " [" + VkToDisplayName(cfg_.hotkeys.toggleFreecamVk) + "]##hdrFc";
    if (ImGui::Button(fcLabel.c_str()) && engine_) {
        engine_->ToggleFreecam();
    }
    if (fc.enabled) ImGui::PopStyleColor();

    ImGui::SameLine();
    std::string uiLabel = std::string(snap.spritesVisible ? "隐藏UI" : "显示UI") +
                          " [" + VkToDisplayName(cfg_.hotkeys.toggleSpritesVk) + "]##hdrUi";
    if (ImGui::Button(uiLabel.c_str()) && engine_) {
        engine_->ToggleSprites();
    }

    ImGui::SameLine();
    std::string dofLabel = std::string("景深:") + DofModeLabel(snap.dofMode) +
                           " [" + VkToDisplayName(cfg_.hotkeys.cycleDofVk) + "]##hdrDof";
    if (ImGui::Button(dofLabel.c_str()) && engine_) {
        engine_->CycleDofMode();
    }

    ImGui::SameLine();
    std::string rstLabel = "重置 [" + VkToDisplayName(cfg_.hotkeys.resetCameraVk) + "]##hdrRst";
    if (ImGui::Button(rstLabel.c_str()) && engine_) {
        engine_->SetFreecamEnabled(false);
        cfg_.activeLegacy = MakeDefaultLegacySettings();
        CommitConfigToEngine();
        ShowToast("已重置为默认原 PV 镜头");
    }
}

void ImGuiOverlay::RenderTabFreecam(const LiveRuntimeSnapshot& snap) {
    FreecamState fc = engine_ ? engine_->GetFreecamState() : FreecamState{};
    bool dirty = false;

    ImGui::BeginChild("##FcKeysCard", ImVec2(0, 68.0f), ImGuiChildFlags_Borders);
    ImGui::TextColored(ImVec4(0.28f, 0.88f, 0.84f, 1.0f), "键鼠操作说明:");
    ImGui::TextWrapped("按住鼠标右键拖拽 = 转向 | WASD = 相对视角飞行 | 空格 = 上升 | Ctrl = 下降 | Shift = 加速 | Alt = 慢速微调 | 滚轮 = 缩放 FOV | [ / ] = 左右倾斜 | X = 摆正水平");
    ImGui::EndChild();

    if (ImGui::Button(fc.enabled ? "当前: 自由相机开启中 (点击关闭)" : "一键开启自由相机 (无缝接管当前镜头)", ImVec2(320, 32))) {
        if (engine_) {
            engine_->ToggleFreecam();
            fc = engine_->GetFreecamState();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("从当前画面视角抓取重置", ImVec2(210, 32)) && engine_) {
        engine_->ResyncFreecamFromLive();
        fc = engine_->GetFreecamState();
        ShowToast("已抓取当前屏幕相机坐标");
    }
    ImGui::SameLine();
    if (ImGui::Checkbox("免右键直接转向", &fc.directMouseLook)) dirty = true;
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("勾选后，关闭本面板时直接移动鼠标即可转视角；不勾选需按住鼠标右键拖拽");
    }

    ImGui::Spacing();
    ImGui::BeginChild("##FcPose", ImVec2(365.0f, 248.0f), ImGuiChildFlags_Borders);
    ImGui::Text("实时位置与姿态");
    if (ImGui::DragFloat("位置 X", &fc.position.x, 0.02f, -100.0f, 100.0f, "%.3f")) dirty = true;
    if (ImGui::DragFloat("位置 Y", &fc.position.y, 0.02f, -100.0f, 100.0f, "%.3f")) dirty = true;
    if (ImGui::DragFloat("位置 Z", &fc.position.z, 0.02f, -100.0f, 100.0f, "%.3f")) dirty = true;
    if (ImGui::SliderFloat("水平朝向 (Yaw)", &fc.yawDeg, -180.0f, 180.0f, "%.1f°")) dirty = true;
    if (ImGui::SliderFloat("俯仰角 (Pitch)", &fc.pitchDeg, -89.5f, 89.5f, "%.1f°")) dirty = true;
    if (ImGui::SliderFloat("横滚倾斜 (Roll)", &fc.rollDeg, -180.0f, 180.0f, "%.1f°")) dirty = true;
    if (ImGui::SliderFloat("焦距 (FOV)", &fc.fovDeg, 1.0f, 140.0f, "%.1f°")) dirty = true;
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginChild("##FcParams", ImVec2(0.0f, 248.0f), ImGuiChildFlags_Borders);
    ImGui::Text("操控手感调校");
    if (ImGui::SliderFloat("基础移速 (m/s)", &fc.moveSpeed, 0.2f, 20.0f, "%.2f")) dirty = true;
    if (ImGui::SliderFloat("Shift 加速倍率", &fc.fastMult, 1.2f, 10.0f, "%.1fx")) dirty = true;
    if (ImGui::SliderFloat("Alt 慢速倍率", &fc.slowMult, 0.05f, 0.8f, "%.2fx")) dirty = true;
    if (ImGui::SliderFloat("鼠标灵敏度", &fc.mouseSens, 0.02f, 0.8f, "%.2f")) dirty = true;
    if (ImGui::SliderFloat("滚轮 FOV 步进", &fc.fovWheelStep, 0.5f, 8.0f, "%.1f°")) dirty = true;
    if (ImGui::Checkbox("反转鼠标左右 (X)", &fc.invertMouseX)) dirty = true;
    ImGui::SameLine();
    if (ImGui::Checkbox("反转鼠标上下 (Y)", &fc.invertMouseY)) dirty = true;
    if (ImGui::Button("保存手感参数##saveFc")) {
        if (engine_) engine_->UpdateFreecamFromUi(fc);
        SaveConfigNow("已保存自由相机手感配置");
    }
    ImGui::EndChild();

    if (dirty && engine_) {
        engine_->UpdateFreecamFromUi(fc);
    }

    ImGui::Spacing();
    ImGui::BeginChild("##FcSnapshot", ImVec2(0.0f, 118.0f), ImGuiChildFlags_Borders);
    ImGui::Text("快照导出：将当前自由视角固定保存成预设（可随时一键呼出或切出后固定不偏移）");
    ImGui::SetNextItemWidth(220.0f);
    ImGui::InputText("预设名称##fcSnapName", fcSaveNameBuf_, sizeof(fcSaveNameBuf_));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(180.0f);
    const char* targetPreview = (fcSaveTargetSlot_ < 0) ? "新建为自定义预设" : cfg_.presets[fcSaveTargetSlot_].name.c_str();
    if (ImGui::BeginCombo("目标位置##fcTarget", targetPreview)) {
        if (ImGui::Selectable("新建为自定义预设", fcSaveTargetSlot_ < 0)) fcSaveTargetSlot_ = -1;
        for (int i = 0; i < static_cast<int>(cfg_.presets.size()); ++i) {
            std::string item = "[" + std::to_string(i) + "] " + cfg_.presets[i].name;
            if (ImGui::Selectable(item.c_str(), fcSaveTargetSlot_ == i)) {
                fcSaveTargetSlot_ = i;
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button("立即将当前自由视角写入预设并同步到固定机位", ImVec2(390, 28)) && engine_) {
        if (fcSaveTargetSlot_ < 0) {
            PresetEntry entry{};
            entry.name = fcSaveNameBuf_[0] ? fcSaveNameBuf_ : "自由相机快照";
            entry.isCustom = true;
            cfg_.presets.push_back(entry);
            SavePresetAt(static_cast<int>(cfg_.presets.size()) - 1, true);
            selectedPresetIdx_ = static_cast<int>(cfg_.presets.size()) - 1;
        } else {
            if (fcSaveNameBuf_[0]) cfg_.presets[fcSaveTargetSlot_].name = fcSaveNameBuf_;
            SavePresetAt(fcSaveTargetSlot_, true);
            selectedPresetIdx_ = fcSaveTargetSlot_;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("转为普通固定机位并退出自由模式") && engine_) {
        cfg_.activeLegacy = ExportFreecamToLegacy(fc, cfg_.filters);
        cfg_.enableCameraHook = true;
        engine_->SetFreecamEnabled(false);
        CommitConfigToEngine();
        ShowToast("已固定当前相机视角");
    }
    ImGui::EndChild();

    ImGui::TextDisabled("当前 PV 原相机位置: (%.2f, %.2f, %.2f) | 舞台 P1 位置: (%.2f, %.2f, %.2f)",
        snap.pvPose.position.x, snap.pvPose.position.y, snap.pvPose.position.z,
        snap.performerPos[0].x, snap.performerPos[0].y, snap.performerPos[0].z);
}

void ImGuiOverlay::RenderTabCamera(const LiveRuntimeSnapshot&) {
    bool changed = false;
    LegacyCameraSettings& s = cfg_.activeLegacy;

    if (engine_ && engine_->GetFreecamState().enabled) {
        ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.35f, 1.0f),
            "提示: 当前正处于【自由飞行模式】，画面由自由相机接管；关闭自由相机后将应用下方固定/追踪参数。");
    }

    // Performer & LookCamera bar
    ImGui::AlignTextToFramePadding();
    ImGui::Text("追踪角色:");
    for (int i = 0; i < 6; ++i) {
        ImGui::SameLine();
        bool active = (s.position.target == i);
        if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.65f, 0.60f, 1.0f));
        char lbl[16];
        std::snprintf(lbl, sizeof(lbl), "P%d", i + 1);
        if (ImGui::Button(lbl, ImVec2(36, 0))) {
            s.position.target = i;
            s.interest.target = i;
            dscPerformer_ = i;
            changed = true;
        }
        if (active) ImGui::PopStyleColor();
    }
    ImGui::SameLine();
    if (ImGui::Button("一键追踪P1样板")) {
        s = MakeTrackingSampleSettings(s.position.target);
        cfg_.filters.blockDof = true;
        cfg_.filters.blockNearClip = true;
        cfg_.filters.blockCharaSize = true;
        cfg_.enableCameraHook = true;
        changed = true;
    }

    ImGui::AlignTextToFramePadding();
    ImGui::Text("看镜头 (LookCamera):");
    ImGui::SameLine();
    if (ImGui::Button("关闭")) { if (engine_) engine_->Dsc().EnqueueLookCamera(s.interest.target, 0); }
    ImGui::SameLine();
    if (ImGui::Button("仅看眼")) { if (engine_) engine_->Dsc().EnqueueLookCamera(s.interest.target, 1); }
    ImGui::SameLine();
    if (ImGui::Button("眼+头部跟踪")) { if (engine_) engine_->Dsc().EnqueueLookCamera(s.interest.target, 2); }

    ImGui::Separator();

    // Edit Mode & Base & Step
    if (ImGui::RadioButton("相机位置 (Position)", mainCamMode_ == 0)) mainCamMode_ = 0;
    ImGui::SameLine();
    if (ImGui::RadioButton("注视点 (Interest)", mainCamMode_ == 1)) mainCamMode_ = 1;

    LegacyCameraAxes& axes = (mainCamMode_ == 0) ? s.position : s.interest;
    int baseMode = 2;
    if (axes.base == 1) baseMode = 0;
    else if (axes.x.isBase || axes.y.isBase || axes.z.isBase) baseMode = 1;

    ImGui::SameLine(300.0f);
    ImGui::SetNextItemWidth(130.0f);
    const char* baseItems[] = {"跟随人物", "跟随原 PV", "世界原点"};
    if (ImGui::Combo("基准##mainBase", &baseMode, baseItems, 3)) {
        if (baseMode == 0) {
            axes.base = 1;
            axes.x.isBase = axes.y.isBase = axes.z.isBase = 1;
        } else if (baseMode == 1) {
            axes.base = 0;
            axes.x.isBase = axes.y.isBase = axes.z.isBase = 1;
        } else {
            axes.base = 0;
            axes.x.isBase = axes.y.isBase = axes.z.isBase = 0;
        }
        changed = true;
    }

    ImGui::SameLine();
    if (ImGui::Button("细0.02")) xyzStep_ = 0.02f;
    ImGui::SameLine();
    if (ImGui::Button("中0.1")) xyzStep_ = 0.1f;
    ImGui::SameLine();
    if (ImGui::Button("粗0.5")) xyzStep_ = 0.5f;

    if (RenderAxisSliderRow("左右 (X)", &axes.x.staticVal, -10.0f, 10.0f, xyzStep_)) { axes.x.isStatic = 1; changed = true; }
    if (RenderAxisSliderRow("上下 (Y)", &axes.y.staticVal, -10.0f, 10.0f, xyzStep_)) { axes.y.isStatic = 1; changed = true; }
    if (RenderAxisSliderRow("前后 (Z)", &axes.z.staticVal, -10.0f, 10.0f, xyzStep_)) { axes.z.isStatic = 1; changed = true; }

    ImGui::Separator();
    bool fovOverride = (s.fov.base != 0);
    if (ImGui::Checkbox("手动 FOV##chkFov", &fovOverride)) {
        s.fov.base = fovOverride ? 1 : 0;
        s.fov.isStatic = 1;
        if (fovOverride && s.fov.staticVal < 1.0f) s.fov.staticVal = 30.0f;
        changed = true;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(340.0f);
    if (ImGui::SliderFloat("##sldFov", &s.fov.staticVal, -60.0f, 120.0f, "%.1f°")) { s.fov.isStatic = 1; changed = true; }

    bool rotOverride = (s.rotation.base != 0);
    if (ImGui::Checkbox("手动横滚##chkRot", &rotOverride)) {
        s.rotation.base = rotOverride ? 1 : 0;
        s.rotation.isStatic = 1;
        changed = true;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(340.0f);
    if (ImGui::SliderFloat("##sldRot", &s.rotation.staticVal, -180.0f, 180.0f, "%.1f°")) { s.rotation.isStatic = 1; changed = true; }

    ImGui::Spacing();
    if (ImGui::CollapsingHeader("高级动态正弦运镜 (Dynamic Oscillation)")) {
        const char* objs[] = {"相机位置 (Position)", "注视点 (Interest)", "焦距 (FOV)", "横滚 (Roll)"};
        ImGui::SetNextItemWidth(220.0f);
        ImGui::Combo("精细对象", &advObjIdx_, objs, 4);

        if (advObjIdx_ <= 1) {
            LegacyCameraAxes& targetAxes = (advObjIdx_ == 0) ? s.position : s.interest;
            const char* axLabels[3] = {"X 轴", "Y 轴", "Z 轴"};
            LegacyCameraAxis* axPtrs[3] = {&targetAxes.x, &targetAxes.y, &targetAxes.z};
            for (int i = 0; i < 3; ++i) {
                ImGui::PushID(i + 100);
                bool isBase = axPtrs[i]->isBase != 0;
                bool isStat = axPtrs[i]->isStatic != 0;
                bool isDyn = axPtrs[i]->isDynamic != 0;
                ImGui::Text("%s:", axLabels[i]);
                ImGui::SameLine();
                if (ImGui::Checkbox("叠加原基准", &isBase)) { axPtrs[i]->isBase = isBase ? 1 : 0; changed = true; }
                ImGui::SameLine();
                if (ImGui::Checkbox("静态", &isStat)) { axPtrs[i]->isStatic = isStat ? 1 : 0; changed = true; }
                ImGui::SameLine();
                if (ImGui::Checkbox("正弦动态", &isDyn)) { axPtrs[i]->isDynamic = isDyn ? 1 : 0; changed = true; }
                if (isDyn) {
                    ImGui::SetNextItemWidth(120.0f);
                    if (ImGui::DragFloat("幅度", &axPtrs[i]->dynamicVal, 0.02f, -20.0f, 20.0f, "%.3f")) changed = true;
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(120.0f);
                    if (ImGui::DragFloat("周期帧(60fps)", &axPtrs[i]->frameA, 5.0f, 10.0f, 18000.0f, "%.0f")) changed = true;
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(120.0f);
                    if (ImGui::DragFloat("相位偏移", &axPtrs[i]->frameB, 1.0f, -6000.0f, 6000.0f, "%.0f")) changed = true;
                }
                ImGui::PopID();
            }
        } else if (advObjIdx_ == 2) {
            bool isDyn = s.fov.isDynamic != 0;
            if (ImGui::DragFloat("最小 FOV 下限", &s.fov.minimum, 0.5f, 1.0f, 120.0f, "%.1f")) changed = true;
            if (ImGui::Checkbox("启用 FOV 正弦摆动", &isDyn)) { s.fov.isDynamic = isDyn ? 1 : 0; changed = true; }
            if (isDyn) {
                if (ImGui::DragFloat("FOV 摆动幅度", &s.fov.dynamicVal, 0.2f, -60.0f, 60.0f)) changed = true;
                if (ImGui::DragFloat("周期帧数", &s.fov.frameA, 5.0f, 10.0f, 18000.0f)) changed = true;
                if (ImGui::DragFloat("相位偏移", &s.fov.frameB, 1.0f, -6000.0f, 6000.0f)) changed = true;
            }
        } else {
            bool isDyn = s.rotation.isDynamic != 0;
            if (ImGui::Checkbox("启用 Roll 正弦摆动", &isDyn)) { s.rotation.isDynamic = isDyn ? 1 : 0; changed = true; }
            if (isDyn) {
                if (ImGui::DragFloat("Roll 摆动幅度", &s.rotation.dynamicVal, 0.5f, -180.0f, 180.0f)) changed = true;
                if (ImGui::DragFloat("周期帧数", &s.rotation.frameA, 5.0f, 10.0f, 18000.0f)) changed = true;
                if (ImGui::DragFloat("相位偏移", &s.rotation.frameB, 1.0f, -6000.0f, 6000.0f)) changed = true;
            }
        }
    }

    if (ImGui::CollapsingHeader("伪 VR 多方向双目拍摄模式 (FakeVR)")) {
        bool vrOn = s.vr.enabled != 0;
        if (ImGui::Checkbox("启用伪 VR 模式", &vrOn)) { s.vr.enabled = vrOn ? 1 : 0; changed = true; }
        bool vrPitch = s.vr.pitch != 0;
        ImGui::SameLine();
        if (ImGui::Checkbox("俯仰 +45°", &vrPitch)) { s.vr.pitch = vrPitch ? 1 : 0; changed = true; }

        int eye = s.vr.eyes;
        const char* eyes[] = {"中心 (Center)", "左眼 (Left)", "右眼 (Right)"};
        if (ImGui::Combo("眼位 (Eyes)", &eye, eyes, 3)) { s.vr.eyes = static_cast<uint8_t>(eye); changed = true; }
        int dir = s.vr.direction;
        const char* dirs[] = {"正面 Front", "左 Left", "右 Right", "上 Top", "下 Bottom", "后 Back"};
        if (ImGui::Combo("朝向 (Direction)", &dir, dirs, 6)) { s.vr.direction = static_cast<uint8_t>(dir); changed = true; }
        if (ImGui::DragFloat("瞳距 (PD, 米)", &s.vr.pd, 0.002f, 0.0f, 0.5f, "%.3f")) changed = true;
        if (ImGui::DragFloat("VR 输出 FOV", &s.vr.fovOut, 0.5f, 20.0f, 140.0f, "%.1f°")) changed = true;
    }

    if (changed) CommitConfigToEngine();
}

void ImGuiOverlay::RenderTabDsc(const LiveRuntimeSnapshot& snap) {
    bool filterChanged = false;

    ImGui::BeginChild("##UiDofCard", ImVec2(0.0f, 70.0f), ImGuiChildFlags_Borders);
    ImGui::Text("画面开关与景深控制（即时生效）");
    bool spr = snap.spritesVisible;
    if (ImGui::Checkbox("显示游戏 UI / 水印", &spr) && engine_) engine_->SetSpritesVisible(spr);
    ImGui::SameLine(230.0f);
    int dm = static_cast<int>(snap.dofMode);
    ImGui::SetNextItemWidth(180.0f);
    const char* dmItems[] = {"默认 (跟随PV)", "强制关闭景深", "强制 P1 浅景深"};
    if (ImGui::Combo("景深模式", &dm, dmItems, 3) && engine_) {
        engine_->SetDofMode(static_cast<DofOverrideMode>(dm));
    }
    ImGui::EndChild();

    ImGui::BeginChild("##FilterCard", ImVec2(0.0f, 92.0f), ImGuiChildFlags_Borders);
    ImGui::Text("DSC 脚本指令自动屏蔽（防原曲覆盖镜头或裁切穿模）");
    if (ImGui::Checkbox("禁用曲目景深 (DOF)", &cfg_.filters.blockDof)) filterChanged = true;
    ImGui::SameLine(220.0f);
    if (ImGui::Checkbox("禁用近裁剪 (NearClip)", &cfg_.filters.blockNearClip)) filterChanged = true;
    ImGui::SameLine(440.0f);
    if (ImGui::Checkbox("固定角色身高 (CharaSize)", &cfg_.filters.blockCharaSize)) filterChanged = true;

    if (ImGui::Checkbox("禁用歌词字幕 (LYRIC)", &cfg_.filters.blockLyrics)) filterChanged = true;
    ImGui::SameLine(220.0f);
    if (ImGui::Checkbox("隐藏手持道具 (ITEM)", &cfg_.filters.blockHandItems)) filterChanged = true;
    ImGui::SameLine(440.0f);
    if (ImGui::Checkbox("禁用原 PV 运镜标记", &cfg_.filters.blockDataCamera)) filterChanged = true;
    ImGui::EndChild();

    if (filterChanged) CommitConfigToEngine();

    ImGui::BeginChild("##DscInjectCard", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    ImGui::Text("实时注入 DSC 演出特效（仅 PV 播放中生效）");
    if (!snap.inPv) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.65f, 0.35f, 1.0f), "  [当前不在 PV 中]");
    }
    const char* perfs[] = {"P1", "P2", "P3", "P4", "P5", "P6"};
    ImGui::SetNextItemWidth(100.0f);
    ImGui::Combo("作用角色", &dscPerformer_, perfs, 6);

    // Wind
    ImGui::Separator();
    ImGui::Text("风力 (WIND):"); ImGui::SameLine(130.0f);
    if (ImGui::Button("停风(0)")) { dscWind_ = 0; if (engine_) engine_->Dsc().EnqueueWind(dscPerformer_, 0); } ImGui::SameLine();
    if (ImGui::Button("微风(500)")) { dscWind_ = 500; if (engine_) engine_->Dsc().EnqueueWind(dscPerformer_, 500); } ImGui::SameLine();
    if (ImGui::Button("标准(1000)")) { dscWind_ = 1000; if (engine_) engine_->Dsc().EnqueueWind(dscPerformer_, 1000); } ImGui::SameLine();
    if (ImGui::Button("强风(2000)")) { dscWind_ = 2000; if (engine_) engine_->Dsc().EnqueueWind(dscPerformer_, 2000); } ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f);
    ImGui::InputInt("##windIn", &dscWind_, 0); ImGui::SameLine();
    if (ImGui::Button("发送##wind")) { if (engine_) engine_->Dsc().EnqueueWind(dscPerformer_, dscWind_); }

    // Cloth Wet
    ImGui::Text("服装打湿 (WET):"); ImGui::SameLine(130.0f);
    if (ImGui::Button("干燥(0)")) { dscWet_ = 0; if (engine_) engine_->Dsc().EnqueueClothWet(dscPerformer_, 0); } ImGui::SameLine();
    if (ImGui::Button("轻湿(3000)")) { dscWet_ = 3000; if (engine_) engine_->Dsc().EnqueueClothWet(dscPerformer_, 3000); } ImGui::SameLine();
    if (ImGui::Button("全湿(10000)")) { dscWet_ = 10000; if (engine_) engine_->Dsc().EnqueueClothWet(dscPerformer_, 10000); } ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f);
    ImGui::InputInt("##wetIn", &dscWet_, 0); ImGui::SameLine();
    if (ImGui::Button("发送##wet")) { if (engine_) engine_->Dsc().EnqueueClothWet(dscPerformer_, dscWet_); }

    // Chara Size
    ImGui::Text("角色缩放 (SIZE):"); ImGui::SameLine(130.0f);
    if (ImGui::Button("还原(0)")) { dscCharaSize_ = 0; if (engine_) engine_->Dsc().EnqueueCharaSize(dscPerformer_, 0); } ImGui::SameLine();
    if (ImGui::Button("0.5x")) { dscCharaSize_ = 500; if (engine_) engine_->Dsc().EnqueueCharaSize(dscPerformer_, 500); } ImGui::SameLine();
    if (ImGui::Button("0.8x")) { dscCharaSize_ = 800; if (engine_) engine_->Dsc().EnqueueCharaSize(dscPerformer_, 800); } ImGui::SameLine();
    if (ImGui::Button("1.2x")) { dscCharaSize_ = 1200; if (engine_) engine_->Dsc().EnqueueCharaSize(dscPerformer_, 1200); } ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f);
    ImGui::InputInt("##szIn", &dscCharaSize_, 0); ImGui::SameLine();
    if (ImGui::Button("发送##sz")) { if (engine_) engine_->Dsc().EnqueueCharaSize(dscPerformer_, dscCharaSize_); }

    // Scene Tone
    ImGui::Text("画面色调 (TONE):"); ImGui::SameLine(130.0f);
    auto setTone = [&](int a, int b, int c, int d, int e, int f) {
        dscTone_[0] = a; dscTone_[1] = b; dscTone_[2] = c;
        dscTone_[3] = d; dscTone_[4] = e; dscTone_[5] = f;
        if (engine_) engine_->Dsc().EnqueueToneTrans(a, b, c, d, e, f);
    };
    if (ImGui::Button("默认还原")) setTone(0, 0, 0, 1000, 1000, 1000); ImGui::SameLine();
    if (ImGui::Button("冷色调")) setTone(-100, 100, 100, 900, 900, 800); ImGui::SameLine();
    if (ImGui::Button("暖色调")) setTone(100, 30, 0, 900, 920, 980); ImGui::SameLine();
    if (ImGui::Button("高对比暗")) setTone(150, 150, 150, 850, 850, 850);
    ImGui::SetNextItemWidth(420.0f);
    ImGui::InputInt3("偏移 (R/G/B)##toneOff", &dscTone_[0]);
    ImGui::SetNextItemWidth(420.0f);
    ImGui::InputInt3("倍率 (R/G/B)##toneMul", &dscTone_[3]);
    ImGui::SameLine();
    if (ImGui::Button("应用色调##toneApply")) {
        if (engine_) engine_->Dsc().EnqueueToneTrans(dscTone_[0], dscTone_[1], dscTone_[2], dscTone_[3], dscTone_[4], dscTone_[5]);
    }

    // Expression
    ImGui::Text("表情触发 (EXPR):"); ImGui::SameLine(130.0f);
    if (ImGui::Button(">< (65)")) { dscExprId_ = 65; if (engine_) engine_->Dsc().EnqueueExpression(dscPerformer_, 65); } ImGui::SameLine();
    if (ImGui::Button("== (49)")) { dscExprId_ = 49; if (engine_) engine_->Dsc().EnqueueExpression(dscPerformer_, 49); } ImGui::SameLine();
    if (ImGui::Button("^D^ (47)")) { dscExprId_ = 47; if (engine_) engine_->Dsc().EnqueueExpression(dscPerformer_, 47); } ImGui::SameLine();
    if (ImGui::Button("重置(0)")) { dscExprId_ = 0; if (engine_) engine_->Dsc().EnqueueExpression(dscPerformer_, 0); } ImGui::SameLine();
    ImGui::SetNextItemWidth(90.0f);
    ImGui::InputInt("##exprIn", &dscExprId_, 0); ImGui::SameLine();
    if (ImGui::Button("发送##expr")) { if (engine_) engine_->Dsc().EnqueueExpression(dscPerformer_, dscExprId_); }

    ImGui::EndChild();
}

void ImGuiOverlay::RenderTabPresetsSettings(const LiveRuntimeSnapshot&) {
    ImGui::BeginChild("##PresetCol", ImVec2(375.0f, 0.0f), ImGuiChildFlags_Borders);
    ImGui::Text("相机预设列表 (双击加载)");
    if (ImGui::Button("导入旧版 CameraSetterMMP.ini 16槽预设")) {
        int n = MigrateLegacyPresets(legacyIniPath_, cfg_);
        if (n >= 0) {
            SaveConfigNow("已导入旧版预设: " + std::to_string(n) + " 个槽位");
            if (selectedPresetIdx_ >= 0 && selectedPresetIdx_ < static_cast<int>(cfg_.presets.size())) {
                CopyNameToBuf(cfg_.presets[selectedPresetIdx_].name, renameBuf_, sizeof(renameBuf_));
            }
        } else {
            ShowToast("未找到 CameraSetterMMP.ini");
        }
    }

    ImGui::BeginChild("##PresetList", ImVec2(0, -145.0f), ImGuiChildFlags_Borders);
    for (int i = 0; i < static_cast<int>(cfg_.presets.size()); ++i) {
        const PresetEntry& p = cfg_.presets[i];
        std::string prefix = (i < kQuickSlotCount)
            ? ("[" + std::to_string(i) + " | " + QuickSlotHotkeyLabel(i) + "] ")
            : "[自定义] ";
        std::string row = prefix + p.name + (p.hasFreecamHint ? " ★" : "") + "##p" + std::to_string(i);
        bool sel = (selectedPresetIdx_ == i);
        if (ImGui::Selectable(row.c_str(), sel, ImGuiSelectableFlags_AllowDoubleClick)) {
            selectedPresetIdx_ = i;
            CopyNameToBuf(p.name, renameBuf_, sizeof(renameBuf_));
            if (ImGui::IsMouseDoubleClicked(0)) {
                LoadPresetAt(i);
            }
        }
    }
    ImGui::EndChild();

    ImGui::SetNextItemWidth(220.0f);
    ImGui::InputText("名称##rename", renameBuf_, sizeof(renameBuf_));
    ImGui::SameLine();
    if (ImGui::Button("重命名") && selectedPresetIdx_ >= 0 && selectedPresetIdx_ < static_cast<int>(cfg_.presets.size())) {
        if (renameBuf_[0]) {
            cfg_.presets[selectedPresetIdx_].name = renameBuf_;
            SaveConfigNow("已重命名预设");
        }
    }

    if (ImGui::Button("加载选中", ImVec2(110, 0))) LoadPresetAt(selectedPresetIdx_);
    ImGui::SameLine();
    if (ImGui::Button("覆盖保存当前", ImVec2(120, 0))) {
        const bool fcOn = engine_ && engine_->GetFreecamState().enabled;
        SavePresetAt(selectedPresetIdx_, fcOn);
    }
    ImGui::SameLine();
    if (ImGui::Button("删除自定义", ImVec2(105, 0))) {
        if (selectedPresetIdx_ >= kQuickSlotCount && selectedPresetIdx_ < static_cast<int>(cfg_.presets.size())) {
            cfg_.presets.erase(cfg_.presets.begin() + selectedPresetIdx_);
            selectedPresetIdx_ = std::min(selectedPresetIdx_, static_cast<int>(cfg_.presets.size()) - 1);
            SaveConfigNow("已删除自定义预设");
        } else {
            ShowToast("前16个快速热键槽不可删除，可重命名或覆盖");
        }
    }

    ImGui::SetNextItemWidth(220.0f);
    ImGui::InputText("##newName", newPresetNameBuf_, sizeof(newPresetNameBuf_));
    ImGui::SameLine();
    if (ImGui::Button("新建自定义预设")) {
        PresetEntry p{};
        p.name = newPresetNameBuf_[0] ? newPresetNameBuf_ : "新建自定义预设";
        p.isCustom = true;
        cfg_.presets.push_back(p);
        int idx = static_cast<int>(cfg_.presets.size()) - 1;
        selectedPresetIdx_ = idx;
        CopyNameToBuf(p.name, renameBuf_, sizeof(renameBuf_));
        const bool fcOn = engine_ && engine_->GetFreecamState().enabled;
        SavePresetAt(idx, fcOn);
    }
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginChild("##SettingsCol", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
    ImGui::Text("快捷键绑定与全局行为");

    auto renderHotkeyBtn = [&](const char* label, RebindAction act, int vk) {
        bool waiting = (rebindAction_ == act);
        std::string btnText = waiting ? "请按键盘任意键 (Esc取消)..." : VkToDisplayName(vk);
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%-18s", label);
        ImGui::SameLine(155.0f);
        if (ImGui::Button((btnText + "##hk" + std::to_string(static_cast<int>(act))).c_str(), ImVec2(160, 0))) {
            rebindAction_ = act;
        }
    };
    renderHotkeyBtn("开关控制台:", RebindAction::ToggleMenu, cfg_.hotkeys.toggleMenuVk);
    renderHotkeyBtn("开关自由相机:", RebindAction::ToggleFreecam, cfg_.hotkeys.toggleFreecamVk);
    renderHotkeyBtn("隐藏/显示 UI:", RebindAction::ToggleSprites, cfg_.hotkeys.toggleSpritesVk);
    renderHotkeyBtn("切换景深模式:", RebindAction::CycleDof, cfg_.hotkeys.cycleDofVk);
    renderHotkeyBtn("重置回原PV:", RebindAction::ResetCamera, cfg_.hotkeys.resetCameraVk);

    ImGui::Separator();
    bool genChanged = false;
    if (ImGui::Checkbox("启用相机 Hook 接管", &cfg_.enableCameraHook)) genChanged = true;
    if (ImGui::Checkbox("全场景强制覆盖 (含选歌/自定义/暂停菜单)", &cfg_.alwaysEnable)) genChanged = true;
    if (ImGui::Checkbox("纯净截图模式 (隐藏游戏UI时自动隐藏角标提示)", &cfg_.cleanScreenshotHud)) genChanged = true;
    if (ImGui::Checkbox("显示角标与切换提示 (HUD Toast)", &cfg_.showHudToast)) genChanged = true;
    if (ImGui::Checkbox("启用 16 槽快速预设快捷键 (小键盘0~9 / . / 1~5)", &cfg_.enablePresetHotkeys)) genChanged = true;

    int startUi = static_cast<int>(cfg_.startupSprites);
    const char* uiModes[] = {"不修改 (默认)", "启动时自动隐藏 UI", "启动时强制显示 UI"};
    if (ImGui::Combo("启动时 UI", &startUi, uiModes, 3)) {
        cfg_.startupSprites = static_cast<StartupUiMode>(startUi);
        genChanged = true;
    }

    int startDof = static_cast<int>(cfg_.startupDof);
    const char* dofModes[] = {"默认 (跟随PV)", "启动时强制关闭景深", "启动时开启 P1 景深"};
    if (ImGui::Combo("启动时景深", &startDof, dofModes, 3)) {
        cfg_.startupDof = static_cast<DofOverrideMode>(startDof);
        genChanged = true;
    }

    if (genChanged) CommitConfigToEngine();

    ImGui::Spacing();
    if (ImGui::Button("保存全部配置到 CameraSetterPro.ini", ImVec2(-1.0f, 34.0f))) {
        SaveConfigNow("配置与预设已全部保存");
    }
    ImGui::EndChild();
}

} // namespace campro
