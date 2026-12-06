#pragma once

#include "camera_state.hpp"

#include <string>

namespace campro {

constexpr int kQuickSlotCount = 16;

// Encodes/decodes 284-byte LegacyCameraSettings as 568-char uppercase hex.
std::string EncodeSettingsHex(const LegacyCameraSettings& s);
bool DecodeSettingsHex(const std::string& hex, LegacyCameraSettings& out);

// Ensures config has sane defaults and at least 16 quick slots.
PluginConfig MakeDefaultPluginConfig();

// Loads/saves UTF-8 CameraSetterPro.ini cleanly via atomic temp replacement.
bool LoadPluginConfig(const std::wstring& iniPath, PluginConfig& outCfg);
bool SavePluginConfig(const std::wstring& iniPath, const PluginConfig& cfg);

// Imports S00..S15 presets from CameraSetterMMP.ini (supports UTF-16LE, UTF-8, or ACP).
// Returns number of slots imported (>= 0), or -1 if file missing/unreadable.
int MigrateLegacyPresets(const std::wstring& legacyIniPath, PluginConfig& cfg);

// Human-readable key labels for ImGui display & preset slot badges.
std::string VkToDisplayName(int vk);
std::string QuickSlotHotkeyLabel(int index);

} // namespace campro
