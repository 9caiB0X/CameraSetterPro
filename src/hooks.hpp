#pragma once

#include "camera_state.hpp"
#include "dsc_controller.hpp"
#include "game_addresses.hpp"

#include <array>
#include <mutex>

namespace campro {

struct LiveRuntimeSnapshot {
    bool hooksInstalled = false;
    bool inPv = false;
    bool overrideActive = false;
    bool spritesVisible = true;
    DofOverrideMode dofMode = DofOverrideMode::Default;
    CameraPose pvPose{};
    CameraPose finalPose{};
    std::array<Vec3, 6> performerPos{};
    float songTimeSec = 0.0f;
};

class CameraEngine {
public:
    bool Initialize(const GameAddresses& addrs, const PluginConfig& initialCfg);
    void Shutdown();

    // Thread-safe config/state access for UI thread (OnFrame)
    void SetConfig(const PluginConfig& cfg);
    void ApplySyncedState(const PluginConfig& cfg, const FreecamState& fc);

    bool IsPvActive() const;
    bool IsOverrideActive() const;

    bool GetSpritesVisible() const;
    void SetSpritesVisible(bool visible);
    void ToggleSprites();

    DofOverrideMode GetDofMode() const;
    void SetDofMode(DofOverrideMode mode);
    void CycleDofMode();

    void SetFreecamEnabled(bool enabled);
    void ToggleFreecam();
    void ResyncFreecamFromLive();
    FreecamState GetFreecamState() const;
    void UpdateFreecamFromUi(const FreecamState& fc);

    // Advances freecam movement and applies per-frame DOF/pause camera writes
    void TickOnFrame(
        float deltaTimeSeconds,
        float moveForward,
        float moveRight,
        float moveUp,
        bool fastHeld,
        bool slowHeld,
        float mouseDeltaX,
        float mouseDeltaY,
        float wheelDelta,
        float rollInput);

    LiveRuntimeSnapshot GetSnapshot() const;
    DscController& Dsc() { return dsc_; }

    // Invoked by LTCG register-preserving ASM thunks
    static void __fastcall HookSetCameraInterest(const float vec3[3]);
    static void __fastcall HookSetCameraPosition(const float vec3[3]);
    static void __fastcall HookSetCameraRotation(float rotDeg);
    static void __fastcall HookSetCameraFOV(float fovDeg);

private:
    static bool __fastcall HookDscExec(void* ctx, float unk1, void* a3, void* a4, void* a5, int a6, int a7);

    using SetVecFn = void(__fastcall*)(const float vec3[3]);
    using SetFloatFn = void(__fastcall*)(float val);
    using DscExecFn = bool(__fastcall*)(void* ctx, float unk1, void* a3, void* a4, void* a5, int a6, int a7);

    bool ShouldOverrideLocked() const;
    std::array<Vec3, 6> ReadPerformersSafe() const;
    CameraPose ReadLiveCamDataSafe() const;
    void ApplyPoseDirect(const CameraPose& pose) const;

    static CameraEngine* s_instance;

    GameAddresses addrs_{};
    DscController dsc_{};

    SetVecFn origSetInterest_ = nullptr;
    SetVecFn origSetPosition_ = nullptr;
    SetFloatFn origSetRotation_ = nullptr;
    SetFloatFn origSetFov_ = nullptr;
    DscExecFn origDscExec_ = nullptr;

    mutable std::mutex stateMutex_;
    PluginConfig cfg_{};
    FreecamState freecam_{};
    DofOverrideMode dofMode_ = DofOverrideMode::Default;
    bool hooksInstalled_ = false;
    bool startupApplied_ = false;

    CameraPose lastPvPose_{};
    CameraPose lastFinalPose_{};
};

} // namespace campro
