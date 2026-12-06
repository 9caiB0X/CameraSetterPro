#include "config_presets.hpp"

#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <vector>

namespace campro {
namespace {

std::string Trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
        --end;
    }
    return s.substr(start, end - start);
}

bool ParseInt(const std::string& s, int& out) {
    char* endp = nullptr;
    long v = std::strtol(s.c_str(), &endp, 10);
    if (endp == s.c_str() || *endp != '\0') return false;
    out = static_cast<int>(v);
    return true;
}

bool ParseFloat(const std::string& s, float& out) {
    char* endp = nullptr;
    float v = std::strtof(s.c_str(), &endp);
    if (endp == s.c_str() || *endp != '\0') return false;
    out = v;
    return true;
}

bool ParseBool(const std::string& s, bool& out) {
    if (s == "1" || s == "true" || s == "True" || s == "TRUE") { out = true; return true; }
    if (s == "0" || s == "false" || s == "False" || s == "FALSE") { out = false; return true; }
    return false;
}

bool ParseVec3(const std::string& s, Vec3& out) {
    std::stringstream ss(s);
    std::string a, b, c;
    if (!std::getline(ss, a, ',') || !std::getline(ss, b, ',') || !std::getline(ss, c)) return false;
    float fx = 0, fy = 0, fz = 0;
    if (!ParseFloat(Trim(a), fx) || !ParseFloat(Trim(b), fy) || !ParseFloat(Trim(c), fz)) return false;
    out = {fx, fy, fz};
    return true;
}

bool ParseFourFloats(const std::string& s, float& a, float& b, float& c, float& d) {
    std::stringstream ss(s);
    std::string sa, sb, sc, sd;
    if (!std::getline(ss, sa, ',') || !std::getline(ss, sb, ',') ||
        !std::getline(ss, sc, ',') || !std::getline(ss, sd)) return false;
    return ParseFloat(Trim(sa), a) && ParseFloat(Trim(sb), b) &&
           ParseFloat(Trim(sc), c) && ParseFloat(Trim(sd), d);
}

bool ReadFileBytes(const std::wstring& path, std::string& outBytes) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size) || size.QuadPart < 0 || size.QuadPart > 16 * 1024 * 1024) {
        CloseHandle(h);
        return false;
    }

    outBytes.resize(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    bool ok = true;
    if (size.QuadPart > 0) {
        ok = ReadFile(h, &outBytes[0], static_cast<DWORD>(size.QuadPart), &read, nullptr) != FALSE;
        outBytes.resize(read);
    }
    CloseHandle(h);
    return ok;
}

bool WriteFileBytesAtomic(const std::wstring& path, const std::string& bytes) {
    std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    DWORD written = 0;
    BOOL ok = WriteFile(h, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    CloseHandle(h);
    if (!ok || written != bytes.size()) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

std::string ConvertToUtf8(const std::string& raw) {
    if (raw.empty()) return {};

    // UTF-16LE BOM
    if (raw.size() >= 2 && static_cast<uint8_t>(raw[0]) == 0xFF && static_cast<uint8_t>(raw[1]) == 0xFE) {
        int wcharCount = static_cast<int>((raw.size() - 2) / 2);
        const wchar_t* wptr = reinterpret_cast<const wchar_t*>(raw.data() + 2);
        int utf8Len = WideCharToMultiByte(CP_UTF8, 0, wptr, wcharCount, nullptr, 0, nullptr, nullptr);
        if (utf8Len <= 0) return {};
        std::string out(utf8Len, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wptr, wcharCount, &out[0], utf8Len, nullptr, nullptr);
        return out;
    }

    // UTF-8 BOM
    size_t offset = 0;
    if (raw.size() >= 3 &&
        static_cast<uint8_t>(raw[0]) == 0xEF &&
        static_cast<uint8_t>(raw[1]) == 0xBB &&
        static_cast<uint8_t>(raw[2]) == 0xBF) {
        offset = 3;
    }

    const char* ptr = raw.data() + offset;
    int len = static_cast<int>(raw.size() - offset);
    if (len == 0) return {};

    // Validate UTF-8 first
    int wlen = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, ptr, len, nullptr, 0);
    if (wlen > 0) {
        return std::string(ptr, static_cast<size_t>(len));
    }

    // Fallback: system ACP (e.g., GBK/Shift-JIS legacy INI) -> UTF-16 -> UTF-8
    int acpWlen = MultiByteToWideChar(CP_ACP, 0, ptr, len, nullptr, 0);
    if (acpWlen <= 0) return std::string(ptr, static_cast<size_t>(len));
    std::wstring wbuf(acpWlen, L'\0');
    MultiByteToWideChar(CP_ACP, 0, ptr, len, &wbuf[0], acpWlen);
    int utf8Len = WideCharToMultiByte(CP_UTF8, 0, wbuf.data(), acpWlen, nullptr, 0, nullptr, nullptr);
    if (utf8Len <= 0) return {};
    std::string out(utf8Len, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wbuf.data(), acpWlen, &out[0], utf8Len, nullptr, nullptr);
    return out;
}

std::string SanitizeSingleLine(std::string s) {
    for (char& ch : s) {
        if (ch == '\r' || ch == '\n') ch = ' ';
    }
    return Trim(s);
}

void EnsureQuickSlots(PluginConfig& cfg) {
    if (static_cast<int>(cfg.presets.size()) < kQuickSlotCount) {
        int oldSize = static_cast<int>(cfg.presets.size());
        cfg.presets.resize(kQuickSlotCount);
        for (int i = oldSize; i < kQuickSlotCount; ++i) {
            cfg.presets[i].name = (i == 0) ? "默认初始视角" : ("快速预设 " + std::to_string(i));
            cfg.presets[i].data = MakeDefaultLegacySettings();
            cfg.presets[i].isCustom = false;
        }
    }
}

} // namespace

std::string EncodeSettingsHex(const LegacyCameraSettings& s) {
    static const char kHex[] = "0123456789ABCDEF";
    const auto* bytes = reinterpret_cast<const uint8_t*>(&s);
    std::string out;
    out.resize(sizeof(LegacyCameraSettings) * 2);
    for (size_t i = 0; i < sizeof(LegacyCameraSettings); ++i) {
        out[i * 2] = kHex[(bytes[i] >> 4) & 0x0F];
        out[i * 2 + 1] = kHex[bytes[i] & 0x0F];
    }
    return out;
}

bool DecodeSettingsHex(const std::string& hex, LegacyCameraSettings& out) {
    std::string clean = Trim(hex);
    if (clean.size() != sizeof(LegacyCameraSettings) * 2) return false;
    uint8_t buf[sizeof(LegacyCameraSettings)]{};
    auto hexVal = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    for (size_t i = 0; i < sizeof(LegacyCameraSettings); ++i) {
        int hi = hexVal(clean[i * 2]);
        int lo = hexVal(clean[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        buf[i] = static_cast<uint8_t>((hi << 4) | lo);
    }
    std::memcpy(&out, buf, sizeof(LegacyCameraSettings));
    return true;
}

PluginConfig MakeDefaultPluginConfig() {
    PluginConfig cfg{};
    cfg.activeLegacy = MakeDefaultLegacySettings();
    cfg.presets.resize(kQuickSlotCount);
    cfg.presets[0].name = "默认原PV视角";
    cfg.presets[0].data = MakeDefaultLegacySettings();
    cfg.presets[1].name = "追踪P1近景样板";
    cfg.presets[1].data = MakeTrackingSampleSettings(0);
    for (int i = 2; i < kQuickSlotCount; ++i) {
        cfg.presets[i].name = "空槽位 #" + std::to_string(i);
        cfg.presets[i].data = MakeDefaultLegacySettings();
    }
    return cfg;
}

bool LoadPluginConfig(const std::wstring& iniPath, PluginConfig& outCfg) {
    outCfg = MakeDefaultPluginConfig();

    std::string raw;
    if (!ReadFileBytes(iniPath, raw)) return false;
    std::string text = ConvertToUtf8(raw);

    std::string section;
    std::vector<PresetEntry> loadedPresets;
    int maxPresetIdx = -1;

    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line)) {
        std::string t = Trim(line);
        if (t.empty() || t[0] == ';' || t[0] == '#') continue;

        if (t.front() == '[' && t.back() == ']') {
            section = Trim(t.substr(1, t.size() - 2));
            if (section.rfind("Preset.", 0) == 0) {
                int idx = -1;
                if (ParseInt(section.substr(7), idx) && idx >= 0 && idx < 256) {
                    if (idx >= static_cast<int>(loadedPresets.size())) {
                        size_t oldSize = loadedPresets.size();
                        loadedPresets.resize(static_cast<size_t>(idx) + 1);
                        for (size_t k = oldSize; k < loadedPresets.size(); ++k) {
                            loadedPresets[k].data = MakeDefaultLegacySettings();
                        }
                    }
                    maxPresetIdx = std::max(maxPresetIdx, idx);
                }
            }
            continue;
        }

        size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        std::string key = Trim(t.substr(0, eq));
        std::string val = Trim(t.substr(eq + 1));

        int iv = 0;
        float fv = 0.0f;
        bool bv = false;

        if (section == "General") {
            if (key == "EnableCameraHook" && ParseBool(val, bv)) outCfg.enableCameraHook = bv;
            else if (key == "AlwaysEnable" && ParseBool(val, bv)) outCfg.alwaysEnable = bv;
            else if (key == "CleanScreenshotHud" && ParseBool(val, bv)) outCfg.cleanScreenshotHud = bv;
            else if (key == "ShowHudToast" && ParseBool(val, bv)) outCfg.showHudToast = bv;
            else if (key == "EnablePresetHotkeys" && ParseBool(val, bv)) outCfg.enablePresetHotkeys = bv;
            else if (key == "StartupSprites" && ParseInt(val, iv)) outCfg.startupSprites = static_cast<StartupUiMode>(std::clamp(iv, 0, 2));
            else if (key == "StartupDof" && ParseInt(val, iv)) outCfg.startupDof = static_cast<DofOverrideMode>(std::clamp(iv, 0, 2));
        } else if (section == "Hotkeys") {
            if (key == "ToggleMenuVk" && ParseInt(val, iv)) outCfg.hotkeys.toggleMenuVk = iv;
            else if (key == "ToggleFreecamVk" && ParseInt(val, iv)) outCfg.hotkeys.toggleFreecamVk = iv;
            else if (key == "ToggleSpritesVk" && ParseInt(val, iv)) outCfg.hotkeys.toggleSpritesVk = iv;
            else if (key == "CycleDofVk" && ParseInt(val, iv)) outCfg.hotkeys.cycleDofVk = iv;
            else if (key == "ResetCameraVk" && ParseInt(val, iv)) outCfg.hotkeys.resetCameraVk = iv;
        } else if (section == "Filters") {
            if (key == "BlockDof" && ParseBool(val, bv)) outCfg.filters.blockDof = bv;
            else if (key == "BlockNearClip" && ParseBool(val, bv)) outCfg.filters.blockNearClip = bv;
            else if (key == "BlockCharaSize" && ParseBool(val, bv)) outCfg.filters.blockCharaSize = bv;
            else if (key == "BlockLyrics" && ParseBool(val, bv)) outCfg.filters.blockLyrics = bv;
            else if (key == "BlockHandItems" && ParseBool(val, bv)) outCfg.filters.blockHandItems = bv;
            else if (key == "BlockDataCamera" && ParseBool(val, bv)) outCfg.filters.blockDataCamera = bv;
        } else if (section == "Freecam") {
            if (key == "DirectMouseLook" && ParseBool(val, bv)) outCfg.freecamDefaults.directMouseLook = bv;
            else if (key == "MoveSpeed" && ParseFloat(val, fv)) outCfg.freecamDefaults.moveSpeed = std::clamp(fv, 0.1f, 50.0f);
            else if (key == "FastMult" && ParseFloat(val, fv)) outCfg.freecamDefaults.fastMult = std::clamp(fv, 1.0f, 20.0f);
            else if (key == "SlowMult" && ParseFloat(val, fv)) outCfg.freecamDefaults.slowMult = std::clamp(fv, 0.02f, 1.0f);
            else if (key == "MouseSens" && ParseFloat(val, fv)) outCfg.freecamDefaults.mouseSens = std::clamp(fv, 0.01f, 2.0f);
            else if (key == "FovWheelStep" && ParseFloat(val, fv)) outCfg.freecamDefaults.fovWheelStep = std::clamp(fv, 0.2f, 15.0f);
            else if (key == "InvertMouseX" && ParseBool(val, bv)) outCfg.freecamDefaults.invertMouseX = bv;
            else if (key == "InvertMouseY" && ParseBool(val, bv)) outCfg.freecamDefaults.invertMouseY = bv;
        } else if (section == "Active") {
            if (key == "DataHex") DecodeSettingsHex(val, outCfg.activeLegacy);
        } else if (section.rfind("Preset.", 0) == 0) {
            int idx = -1;
            if (ParseInt(section.substr(7), idx) && idx >= 0 && idx < static_cast<int>(loadedPresets.size())) {
                PresetEntry& p = loadedPresets[idx];
                if (key == "Name") p.name = SanitizeSingleLine(val);
                else if (key == "IsCustom" && ParseBool(val, bv)) p.isCustom = bv;
                else if (key == "HasFreecamHint" && ParseBool(val, bv)) p.hasFreecamHint = bv;
                else if (key == "FcPos") ParseVec3(val, p.fcPos);
                else if (key == "FcAngles") ParseFourFloats(val, p.fcYaw, p.fcPitch, p.fcRoll, p.fcFov);
                else if (key == "DataHex") DecodeSettingsHex(val, p.data);
            }
        }
    }

    if (maxPresetIdx >= 0) {
        outCfg.presets = std::move(loadedPresets);
        for (int i = 0; i < static_cast<int>(outCfg.presets.size()); ++i) {
            if (outCfg.presets[i].name.empty()) {
                outCfg.presets[i].name = "预设 #" + std::to_string(i);
            }
            if (i >= kQuickSlotCount) outCfg.presets[i].isCustom = true;
        }
    }
    EnsureQuickSlots(outCfg);
    return true;
}

bool SavePluginConfig(const std::wstring& iniPath, const PluginConfig& cfg) {
    PluginConfig copy = cfg;
    EnsureQuickSlots(copy);

    std::ostringstream oss;
    oss << "\xEF\xBB\xBF"; // UTF-8 BOM for clean Windows Notepad display
    oss << "; CameraSetterPro 配置文件 (UTF-8)\r\n\r\n";

    oss << "[General]\r\n";
    oss << "EnableCameraHook=" << (copy.enableCameraHook ? 1 : 0) << "\r\n";
    oss << "AlwaysEnable=" << (copy.alwaysEnable ? 1 : 0) << "\r\n";
    oss << "CleanScreenshotHud=" << (copy.cleanScreenshotHud ? 1 : 0) << "\r\n";
    oss << "ShowHudToast=" << (copy.showHudToast ? 1 : 0) << "\r\n";
    oss << "EnablePresetHotkeys=" << (copy.enablePresetHotkeys ? 1 : 0) << "\r\n";
    oss << "StartupSprites=" << static_cast<int>(copy.startupSprites) << "\r\n";
    oss << "StartupDof=" << static_cast<int>(copy.startupDof) << "\r\n\r\n";

    oss << "[Hotkeys]\r\n";
    oss << "ToggleMenuVk=" << copy.hotkeys.toggleMenuVk << "\r\n";
    oss << "ToggleFreecamVk=" << copy.hotkeys.toggleFreecamVk << "\r\n";
    oss << "ToggleSpritesVk=" << copy.hotkeys.toggleSpritesVk << "\r\n";
    oss << "CycleDofVk=" << copy.hotkeys.cycleDofVk << "\r\n";
    oss << "ResetCameraVk=" << copy.hotkeys.resetCameraVk << "\r\n\r\n";

    oss << "[Filters]\r\n";
    oss << "BlockDof=" << (copy.filters.blockDof ? 1 : 0) << "\r\n";
    oss << "BlockNearClip=" << (copy.filters.blockNearClip ? 1 : 0) << "\r\n";
    oss << "BlockCharaSize=" << (copy.filters.blockCharaSize ? 1 : 0) << "\r\n";
    oss << "BlockLyrics=" << (copy.filters.blockLyrics ? 1 : 0) << "\r\n";
    oss << "BlockHandItems=" << (copy.filters.blockHandItems ? 1 : 0) << "\r\n";
    oss << "BlockDataCamera=" << (copy.filters.blockDataCamera ? 1 : 0) << "\r\n\r\n";

    oss << "[Freecam]\r\n";
    oss << "DirectMouseLook=" << (copy.freecamDefaults.directMouseLook ? 1 : 0) << "\r\n";
    oss << "MoveSpeed=" << copy.freecamDefaults.moveSpeed << "\r\n";
    oss << "FastMult=" << copy.freecamDefaults.fastMult << "\r\n";
    oss << "SlowMult=" << copy.freecamDefaults.slowMult << "\r\n";
    oss << "MouseSens=" << copy.freecamDefaults.mouseSens << "\r\n";
    oss << "FovWheelStep=" << copy.freecamDefaults.fovWheelStep << "\r\n";
    oss << "InvertMouseX=" << (copy.freecamDefaults.invertMouseX ? 1 : 0) << "\r\n";
    oss << "InvertMouseY=" << (copy.freecamDefaults.invertMouseY ? 1 : 0) << "\r\n\r\n";

    oss << "[Active]\r\n";
    oss << "DataHex=" << EncodeSettingsHex(copy.activeLegacy) << "\r\n\r\n";

    for (size_t i = 0; i < copy.presets.size(); ++i) {
        const PresetEntry& p = copy.presets[i];
        oss << "[Preset." << i << "]\r\n";
        oss << "Name=" << SanitizeSingleLine(p.name.empty() ? ("预设 #" + std::to_string(i)) : p.name) << "\r\n";
        oss << "IsCustom=" << ((i >= kQuickSlotCount || p.isCustom) ? 1 : 0) << "\r\n";
        oss << "HasFreecamHint=" << (p.hasFreecamHint ? 1 : 0) << "\r\n";
        if (p.hasFreecamHint) {
            oss << "FcPos=" << p.fcPos.x << "," << p.fcPos.y << "," << p.fcPos.z << "\r\n";
            oss << "FcAngles=" << p.fcYaw << "," << p.fcPitch << "," << p.fcRoll << "," << p.fcFov << "\r\n";
        }
        oss << "DataHex=" << EncodeSettingsHex(p.data) << "\r\n\r\n";
    }

    return WriteFileBytesAtomic(iniPath, oss.str());
}

int MigrateLegacyPresets(const std::wstring& legacyIniPath, PluginConfig& cfg) {
    std::string raw;
    if (!ReadFileBytes(legacyIniPath, raw)) return -1;

    EnsureQuickSlots(cfg);
    std::string text = ConvertToUtf8(raw);

    std::string names[kQuickSlotCount];
    std::string hexes[kQuickSlotCount];
    std::string section;

    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line)) {
        std::string t = Trim(line);
        if (t.empty() || t[0] == ';' || t[0] == '#') continue;
        if (t.front() == '[' && t.back() == ']') {
            section = Trim(t.substr(1, t.size() - 2));
            continue;
        }
        if (section != "DATA" && section != "data") continue;

        size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        std::string key = Trim(t.substr(0, eq));
        std::string val = Trim(t.substr(eq + 1));

        if (key.size() == 7 && (key[0] == 'S' || key[0] == 's') &&
            std::isdigit(static_cast<unsigned char>(key[1])) &&
            std::isdigit(static_cast<unsigned char>(key[2]))) {
            int idx = (key[1] - '0') * 10 + (key[2] - '0');
            if (idx >= 0 && idx < kQuickSlotCount) {
                std::string suffix = key.substr(3);
                for (char& ch : suffix) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                if (suffix == "NAME") names[idx] = SanitizeSingleLine(val);
                else if (suffix == "DATA") hexes[idx] = val;
            }
        }
    }

    int imported = 0;
    for (int i = 0; i < kQuickSlotCount; ++i) {
        LegacyCameraSettings decoded{};
        if (!hexes[i].empty() && DecodeSettingsHex(hexes[i], decoded)) {
            cfg.presets[i].data = decoded;
            cfg.presets[i].hasFreecamHint = false;
            cfg.presets[i].isCustom = false;
            if (!names[i].empty()) cfg.presets[i].name = names[i];
            ++imported;
        } else if (!names[i].empty()) {
            cfg.presets[i].name = names[i];
        }
    }
    return imported;
}

std::string VkToDisplayName(int vk) {
    if (vk >= '0' && vk <= '9') return std::string(1, static_cast<char>(vk));
    if (vk >= 'A' && vk <= 'Z') return std::string(1, static_cast<char>(vk));
    if (vk >= VK_F1 && vk <= VK_F12) return "F" + std::to_string(vk - VK_F1 + 1);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "Num " + std::to_string(vk - VK_NUMPAD0);
    switch (vk) {
    case VK_INSERT: return "Insert";
    case VK_DELETE: return "Delete";
    case VK_HOME: return "Home";
    case VK_END: return "End";
    case VK_PRIOR: return "PageUp";
    case VK_NEXT: return "PageDown";
    case VK_DECIMAL: return "Num .";
    case VK_OEM_3: return "~";
    case VK_TAB: return "Tab";
    case VK_SPACE: return "Space";
    case VK_BACK: return "Backspace";
    case VK_PAUSE: return "Pause";
    default: {
        char buf[32]{};
        std::snprintf(buf, sizeof(buf), "VK 0x%02X", vk);
        return buf;
    }
    }
}

std::string QuickSlotHotkeyLabel(int index) {
    if (index >= 0 && index <= 9) return "小键盘 " + std::to_string(index);
    if (index == 10) return "小键盘 .";
    if (index >= 11 && index <= 15) return "主键盘 " + std::to_string(index - 10);
    return "自定义";
}

} // namespace campro
