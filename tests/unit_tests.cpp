#include "camera_state.hpp"
#include "config_presets.hpp"

#include <Windows.h>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>

namespace {

bool Near(float a, float b, float eps = 1e-4f) {
    return std::fabsf(a - b) <= eps;
}

bool NearVec(campro::Vec3 a, campro::Vec3 b, float eps = 1e-4f) {
    return Near(a.x, b.x, eps) && Near(a.y, b.y, eps) && Near(a.z, b.z, eps);
}

void TestBinaryLayoutAndHex() {
    static_assert(sizeof(campro::LegacyCameraSettings) == 300, "Must be 300 bytes");
    campro::LegacyCameraSettings sample = campro::MakeTrackingSampleSettings(0);
    std::string hex = campro::EncodeSettingsHex(sample);
    assert(hex.size() == 600);

    campro::LegacyCameraSettings decoded{};
    assert(campro::DecodeSettingsHex(hex, decoded));
    assert(std::memcmp(&sample, &decoded, sizeof(sample)) == 0);
    assert(decoded.dsc.disableNearClip == 1);
    assert(decoded.dsc.fixCharaSize == 1);
    assert(decoded.dsc.disableDof == 1);
    assert(decoded.interest.base == 1 && decoded.interest.target == 0);
    assert(Near(decoded.position.y.staticVal, 0.7f));
    assert(Near(decoded.position.z.staticVal, 2.0f));
    assert(decoded.fov.base == 1 && Near(decoded.fov.staticVal, 15.0f));
    std::cout << "[PASS] Suite 1: 300-byte binary compatibility & hex roundtrip\n";
}

void TestCameraMathAndFreecam() {
    std::array<campro::Vec3, 6> perfs{};
    perfs[0] = {1.0f, 0.5f, -2.0f};
    perfs[1] = {-1.5f, 0.0f, 0.5f};

    campro::CameraPose pv{};
    pv.position = {0.0f, 1.5f, 4.0f};
    pv.interest = {0.0f, 1.0f, 0.0f};
    pv.fov = 35.0f;
    pv.roll = 5.0f;

    // Default follows PV identically
    campro::LegacyCameraSettings def = campro::MakeDefaultLegacySettings();
    campro::CameraPose pDef = campro::ComputeLegacyPose(def, pv, perfs, 0.0f);
    assert(NearVec(pDef.position, pv.position));
    assert(NearVec(pDef.interest, pv.interest));
    assert(Near(pDef.fov, pv.fov));
    assert(Near(pDef.roll, pv.roll));

    // Performer tracking + dynamic oscillation check
    campro::LegacyCameraSettings track = campro::MakeTrackingSampleSettings(1);
    track.position.x.isDynamic = 1;
    track.position.x.dynamicVal = 2.0f;
    track.position.x.frameA = 60.0f; // 1 sec = 60 frames
    track.position.x.frameB = 0.0f;
    // At t=0.25s => 15 frames => sin(pi/2) = +1.0 => x = -1.5 + 2.0 = +0.5
    campro::CameraPose pTrack = campro::ComputeLegacyPose(track, pv, perfs, 0.25f);
    assert(Near(pTrack.position.x, 0.5f));
    assert(Near(pTrack.position.y, 0.7f));
    assert(Near(pTrack.position.z, 2.5f));
    assert(Near(pTrack.fov, 15.0f));

    // FakeVR stereo left/right check
    campro::LegacyCameraSettings vrCfg = campro::MakeDefaultLegacySettings();
    vrCfg.position.base = 0;
    vrCfg.position.x.isBase = 0; vrCfg.position.y.isBase = 0; vrCfg.position.z.isBase = 0;
    vrCfg.position.z.staticVal = 3.0f;
    vrCfg.interest.base = 0;
    vrCfg.interest.x.isBase = 0; vrCfg.interest.y.isBase = 0; vrCfg.interest.z.isBase = 0;
    vrCfg.vr.enabled = 1;
    vrCfg.vr.eyes = 1; // Left (RH OpenGL: -X is left when facing -Z)
    vrCfg.vr.pd = 0.08f;
    vrCfg.vr.fovOut = 95.0f;
    campro::CameraPose vrL = campro::ComputeLegacyPose(vrCfg, pv, perfs, 0.0f);
    assert(Near(vrL.position.x, -0.04f));
    assert(Near(vrL.fov, 95.0f));
    vrCfg.vr.eyes = 2; // Right
    campro::CameraPose vrR = campro::ComputeLegacyPose(vrCfg, pv, perfs, 0.0f);
    assert(Near(vrR.position.x, +0.04f));

    // Verify OpenGL RH basis when looking -Z (180 deg): right is (+1, 0, 0), D strafes +X, W moves -Z
    campro::Vec3 bf{}, br{}, bu{};
    campro::ComputeBasisFromAngles(180.0f, 0.0f, 0.0f, bf, br, bu);
    assert(NearVec(bf, {0.0f, 0.0f, -1.0f}));
    assert(NearVec(br, {1.0f, 0.0f, 0.0f}));
    assert(NearVec(bu, {0.0f, 1.0f, 0.0f}));

    campro::FreecamState dirFc{};
    dirFc.position = {0.0f, 1.0f, 3.0f};
    dirFc.yawDeg = 180.0f;
    dirFc.pitchDeg = 0.0f;
    dirFc.mouseSens = 0.5f;
    dirFc.moveSpeed = 10.0f;
    // Press W (moveForward=+1), D (moveRight=+1), move mouse Right (+20) and Up (-20)
    campro::StepFreecamPose(dirFc, 0.1f, 1.0f, 1.0f, 0.0f, false, false, 20.0f, -20.0f, 0.0f, 0.0f);
    assert(dirFc.position.z < 3.0f); // W moves forward (-Z)
    assert(dirFc.position.x > 0.0f); // D moves right (+X)
    campro::Vec3 turnedFwd = campro::ComputeForwardFromAngles(dirFc.yawDeg, dirFc.pitchDeg);
    assert(turnedFwd.x > 0.0f); // mouse right (+dx) rotates forward toward +X (right)
    assert(turnedFwd.y > 0.0f); // mouse up (-dy) pitches forward upward (+Y)
    dirFc.invertMouseX = true;
    float prevYaw = dirFc.yawDeg;
    campro::StepFreecamPose(dirFc, 0.1f, 0.0f, 0.0f, 0.0f, false, false, 20.0f, 0.0f, 0.0f, 0.0f);
    assert(dirFc.yawDeg > prevYaw); // invert toggle flips yaw sign cleanly

    // Seamless Freecam takeover & flight & snapshot back to Legacy
    campro::CameraPose live{};
    live.position = {2.0f, 1.8f, 3.5f};
    live.interest = {-1.0f, 1.2f, 0.5f};
    live.fov = 28.5f;
    live.roll = -7.0f;

    campro::FreecamState fc{};
    campro::CaptureFreecamFromLookAt(live, fc);
    campro::CameraPose fcPose = campro::ComputeFreecamPose(fc);
    assert(NearVec(fcPose.position, live.position));
    assert(Near(fcPose.fov, live.fov));
    assert(Near(fcPose.roll, live.roll));

    // Check forward direction matches normalized(live.interest - live.position)
    auto norm = [](campro::Vec3 v) {
        float l = std::sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
        return campro::Vec3{v.x / l, v.y / l, v.z / l};
    };
    campro::Vec3 expectedDir = norm({live.interest.x - live.position.x, live.interest.y - live.position.y, live.interest.z - live.position.z});
    campro::Vec3 actualDir = norm({fcPose.interest.x - fcPose.position.x, fcPose.interest.y - fcPose.position.y, fcPose.interest.z - fcPose.position.z});
    assert(NearVec(expectedDir, actualDir, 1e-4f));

    // Step forward/right/up/look/wheel
    campro::StepFreecamPose(fc, 0.1f, 1.0f, 0.0f, 0.5f, false, false, 0.0f, 0.0f, 1.0f, 0.0f);
    assert(fc.fovDeg < 28.5f); // zoom in reduces FOV

    // Snapshot to Legacy -> ComputeLegacyPose reproduces Freecam pose identically
    campro::RuntimeFilters flt{};
    flt.blockDof = true;
    campro::LegacyCameraSettings snapLegacy = campro::ExportFreecamToLegacy(fc, flt);
    campro::CameraPose snapPose = campro::ComputeLegacyPose(snapLegacy, pv, perfs, 0.0f);
    campro::CameraPose curFcPose = campro::ComputeFreecamPose(fc);
    assert(NearVec(snapPose.position, curFcPose.position));
    assert(NearVec(snapPose.interest, curFcPose.interest));
    assert(Near(snapPose.fov, curFcPose.fov));
    assert(Near(snapPose.roll, curFcPose.roll));
    assert(snapLegacy.dsc.disableDof == 1);

    std::cout << "[PASS] Suite 2: Camera math, FakeVR, Freecam takeover & snapshot export\n";
}

void TestUtf8ConfigAndMigration() {
    wchar_t tempDir[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempDir);
    const std::wstring cfgPath = std::wstring(tempDir) + L"CameraSetterPro_TestConfig.ini";
    const std::wstring legacyUtf16Path = std::wstring(tempDir) + L"CameraSetterMMP_TestUtf16.ini";
    DeleteFileW(cfgPath.c_str());
    DeleteFileW(legacyUtf16Path.c_str());

    campro::PluginConfig cfg = campro::MakeDefaultPluginConfig();
    cfg.alwaysEnable = true;
    cfg.cleanScreenshotHud = false;
    cfg.startupSprites = campro::StartupUiMode::StartHidden;
    cfg.startupDof = campro::DofOverrideMode::ForceOff;
    cfg.hotkeys.toggleMenuVk = VK_INSERT;
    cfg.filters.blockLyrics = true;
    cfg.freecamDefaults.moveSpeed = 4.25f;
    cfg.presets[2].name = "舞台俯拍中文预设";
    cfg.presets[2].hasFreecamHint = true;
    cfg.presets[2].fcPos = {1.2f, 3.4f, -5.6f};
    cfg.presets[2].fcYaw = -45.0f;

    campro::PresetEntry custom{};
    custom.name = "第17个自定义视角";
    custom.isCustom = true;
    custom.data = campro::MakeTrackingSampleSettings(3);
    cfg.presets.push_back(custom);

    assert(campro::SavePluginConfig(cfgPath, cfg));

    campro::PluginConfig loaded{};
    assert(campro::LoadPluginConfig(cfgPath, loaded));
    assert(loaded.alwaysEnable == true);
    assert(loaded.cleanScreenshotHud == false);
    assert(loaded.startupSprites == campro::StartupUiMode::StartHidden);
    assert(loaded.startupDof == campro::DofOverrideMode::ForceOff);
    assert(loaded.hotkeys.toggleMenuVk == VK_INSERT);
    assert(loaded.filters.blockLyrics == true);
    assert(Near(loaded.freecamDefaults.moveSpeed, 4.25f));
    assert(loaded.presets.size() == 17);
    assert(loaded.presets[2].name == "舞台俯拍中文预设");
    assert(loaded.presets[2].hasFreecamHint);
    assert(NearVec(loaded.presets[2].fcPos, {1.2f, 3.4f, -5.6f}));
    assert(loaded.presets[16].name == "第17个自定义视角");
    assert(loaded.presets[16].isCustom);
    assert(loaded.presets[16].data.position.target == 3);

    // Test real CameraSetterMMP.ini migration (if present on this machine)
    const std::wstring realLegacy =
        L"H:\\SteamLibrary\\steamapps\\common\\Hatsune Miku Project DIVA Mega Mix Plus\\mods\\CameraSetterMMP\\CameraSetterMMP.ini";
    if (GetFileAttributesW(realLegacy.c_str()) != INVALID_FILE_ATTRIBUTES) {
        campro::PluginConfig mig = campro::MakeDefaultPluginConfig();
        int count = campro::MigrateLegacyPresets(realLegacy, mig);
        assert(count == 16);
        std::cout << "[PASS] Suite 3b: Migrated all " << count << " real slots from CameraSetterMMP.ini\n";
    }

    // Test UTF-16LE BOM legacy INI migration
    std::string sampleHex = campro::EncodeSettingsHex(campro::MakeTrackingSampleSettings(2));
    std::wstring wHex(sampleHex.begin(), sampleHex.end());
    std::wstring u16 = L"[DATA]\r\nS05NAME=UTF16中文测试槽\r\nS05DATA=" + wHex + L"\r\n";
    HANDLE h = CreateFileW(legacyUtf16Path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    assert(h != INVALID_HANDLE_VALUE);
    uint16_t bom = 0xFEFF;
    DWORD w = 0;
    WriteFile(h, &bom, 2, &w, nullptr);
    WriteFile(h, u16.data(), static_cast<DWORD>(u16.size() * sizeof(wchar_t)), &w, nullptr);
    CloseHandle(h);

    campro::PluginConfig u16Mig = campro::MakeDefaultPluginConfig();
    int u16Cnt = campro::MigrateLegacyPresets(legacyUtf16Path, u16Mig);
    assert(u16Cnt == 1);
    assert(u16Mig.presets[5].name == "UTF16中文测试槽");
    assert(u16Mig.presets[5].data.position.target == 2);

    DeleteFileW(cfgPath.c_str());
    DeleteFileW(legacyUtf16Path.c_str());
    std::cout << "[PASS] Suite 3: UTF-8 config roundtrip & UTF-16LE legacy migration\n";
}

} // namespace

int main() {
    TestBinaryLayoutAndHex();
    TestCameraMathAndFreecam();
    TestUtf8ConfigAndMigration();
    std::cout << "ALL UNIT TESTS PASSED.\n";
    return 0;
}
