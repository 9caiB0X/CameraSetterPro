#include "camera_state.hpp"
#include "config_presets.hpp"
#include "game_addresses.hpp"
#include "hooks.hpp"
#include "imgui_overlay.hpp"

#include <Windows.h>
#include <cstdio>
#include <string>

namespace {

campro::GameAddresses g_addrs{};
campro::CameraEngine g_engine{};
campro::ImGuiOverlay g_overlay{};
std::wstring g_modDir;
bool g_initialized = false;
LPTOP_LEVEL_EXCEPTION_FILTER g_prevCrashFilter = nullptr;

std::wstring GetThisDllDirectory() {
    HMODULE hMod = nullptr;
    if (!GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&GetThisDllDirectory),
            &hMod) ||
        !hMod) {
        return L".\\";
    }
    wchar_t buf[MAX_PATH]{};
    DWORD n = GetModuleFileNameW(hMod, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L".\\";
    std::wstring full(buf, n);
    size_t pos = full.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return L".\\";
    return full.substr(0, pos + 1);
}

void WriteLog(const std::string& msg) {
    if (g_modDir.empty()) return;
    std::wstring logPath = g_modDir + L"CameraSetterPro.log";
    HANDLE h = CreateFileW(logPath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    std::string line = msg + "\r\n";
    DWORD written = 0;
    WriteFile(h, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    CloseHandle(h);
}

LONG WINAPI CrashDiagnosticFilter(EXCEPTION_POINTERS* ep) {
    if (ep && ep->ExceptionRecord) {
        const void* addr = ep->ExceptionRecord->ExceptionAddress;
        HMODULE mod = nullptr;
        char modName[MAX_PATH] = "unknown";
        uintptr_t offset = reinterpret_cast<uintptr_t>(addr);
        if (GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(addr),
                &mod) &&
            mod) {
            GetModuleFileNameA(mod, modName, MAX_PATH);
            offset = reinterpret_cast<uintptr_t>(addr) - reinterpret_cast<uintptr_t>(mod);
        }
        char buf[512]{};
        std::snprintf(
            buf, sizeof(buf),
            "[CRASH] Exception 0x%08lX at %p (%s + 0x%llX)",
            ep->ExceptionRecord->ExceptionCode,
            addr,
            modName,
            static_cast<unsigned long long>(offset));
        WriteLog(buf);
    }
    if (g_prevCrashFilter) return g_prevCrashFilter(ep);
    return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

extern "C" __declspec(dllexport) void Init() {
    if (g_initialized) return;
    g_initialized = true;

    g_modDir = GetThisDllDirectory();
    DeleteFileW((g_modDir + L"CameraSetterPro.log").c_str());
    g_prevCrashFilter = SetUnhandledExceptionFilter(CrashDiagnosticFilter);

    const std::wstring cfgPath = g_modDir + L"CameraSetterPro.ini";
    const std::wstring legacyIni = g_modDir + L"..\\CameraSetterMMP\\CameraSetterMMP.ini";

    campro::PluginConfig cfg = campro::MakeDefaultPluginConfig();
    if (GetFileAttributesW(cfgPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
        campro::LoadPluginConfig(cfgPath, cfg);
        WriteLog("[Init] Loaded CameraSetterPro.ini");
    } else {
        int migrated = campro::MigrateLegacyPresets(legacyIni, cfg);
        if (migrated >= 0) {
            WriteLog("[Init] Migrated " + std::to_string(migrated) + " presets from CameraSetterMMP.ini");
        }
        campro::SavePluginConfig(cfgPath, cfg);
    }

    if (!campro::ResolveGameAddresses(g_addrs)) {
        WriteLog("[Init][WARN] ResolveGameAddresses failed: " + g_addrs.errorDetail);
    } else {
        WriteLog("[Init] Game version verified: " + g_addrs.versionTag);
        if (!g_engine.Initialize(g_addrs, cfg)) {
            WriteLog("[Init][ERROR] MinHook initialization failed.");
        } else {
            WriteLog("[Init] Camera hooks installed successfully (with LTCG register-preserving thunks).");
        }
    }

    g_overlay.InitializePaths(g_modDir);
    g_overlay.SetEngineAndConfig(&g_engine, cfg);
}

extern "C" __declspec(dllexport) void OnFrame(IDXGISwapChain* sc) {
    g_overlay.OnFrame(sc);
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(hModule);
    } else if (ul_reason_for_call == DLL_PROCESS_DETACH) {
        g_overlay.Shutdown();
        g_engine.Shutdown();
    }
    return TRUE;
}
