#include "hooks.hpp"

#include "MinHook.h"

#include <Windows.h>
#include <algorithm>

extern "C" {
void AsmHookSetCameraInterest();
void AsmHookSetCameraPosition();
void AsmHookSetCameraRotation();
void AsmHookSetCameraFOV();

void __fastcall CppHookSetCameraInterest(const float vec3[3]) {
    campro::CameraEngine::HookSetCameraInterest(vec3);
}
void __fastcall CppHookSetCameraPosition(const float vec3[3]) {
    campro::CameraEngine::HookSetCameraPosition(vec3);
}
void __fastcall CppHookSetCameraRotation(float rotDeg) {
    campro::CameraEngine::HookSetCameraRotation(rotDeg);
}
void __fastcall CppHookSetCameraFOV(float fovDeg) {
    campro::CameraEngine::HookSetCameraFOV(fovDeg);
}
} // extern "C"

namespace campro {
namespace {

bool ReadFloatSafe(const float* ptr, float& out) {
    if (!ptr) return false;
    __try {
        out = *ptr;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadInt32Safe(const int32_t* ptr, int32_t& out) {
    if (!ptr) return false;
    __try {
        out = *ptr;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadUint32Safe(const uint32_t* ptr, uint32_t& out) {
    if (!ptr) return false;
    __try {
        out = *ptr;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteUint32Safe(uint32_t* ptr, uint32_t val) {
    if (!ptr) return false;
    __try {
        *ptr = val;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteFloatSafe(float* ptr, float val) {
    if (!ptr) return false;
    __try {
        *ptr = val;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadVec3Safe(const float* ptr, Vec3& out) {
    if (!ptr) return false;
    __try {
        out = {ptr[0], ptr[1], ptr[2]};
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace

CameraEngine* CameraEngine::s_instance = nullptr;

bool CameraEngine::Initialize(const GameAddresses& addrs, const PluginConfig& initialCfg) {
    addrs_ = addrs;
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        cfg_ = initialCfg;
        freecam_ = initialCfg.freecamDefaults;
        freecam_.enabled = false;
        freecam_.takeoverPending = true;
        dofMode_ = initialCfg.startupDof;
    }

    if (!addrs_.valid) return false;
    s_instance = this;

    if (MH_Initialize() != MH_OK) return false;

    auto hook = [](uintptr_t target, void* detour, void** orig) -> bool {
        return MH_CreateHook(reinterpret_cast<void*>(target), detour, orig) == MH_OK;
    };

    if (!hook(addrs_.fnSetCameraInterest, reinterpret_cast<void*>(&AsmHookSetCameraInterest), reinterpret_cast<void**>(&origSetInterest_)) ||
        !hook(addrs_.fnSetCameraPosition, reinterpret_cast<void*>(&AsmHookSetCameraPosition), reinterpret_cast<void**>(&origSetPosition_)) ||
        !hook(addrs_.fnSetCameraRotation, reinterpret_cast<void*>(&AsmHookSetCameraRotation), reinterpret_cast<void**>(&origSetRotation_)) ||
        !hook(addrs_.fnSetCameraFOV, reinterpret_cast<void*>(&AsmHookSetCameraFOV), reinterpret_cast<void**>(&origSetFov_)) ||
        !hook(addrs_.fnDscExec, &HookDscExec, reinterpret_cast<void**>(&origDscExec_))) {
        MH_Uninitialize();
        return false;
    }

    if (MH_EnableHook(MH_ALL_HOOKS) != MH_OK) {
        MH_Uninitialize();
        return false;
    }

    hooksInstalled_ = true;
    return true;
}

void CameraEngine::Shutdown() {
    if (hooksInstalled_) {
        MH_DisableHook(MH_ALL_HOOKS);
        MH_Uninitialize();
        hooksInstalled_ = false;
    }
    if (s_instance == this) s_instance = nullptr;
}

void CameraEngine::SetConfig(const PluginConfig& cfg) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    cfg_ = cfg;
}

void CameraEngine::ApplySyncedState(const PluginConfig& cfg, const FreecamState& fc) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    cfg_ = cfg;
    freecam_ = fc;
}

bool CameraEngine::IsPvActive() const {
    if (!addrs_.valid) return false;
    int32_t ctx = 0, st = 0;
    return ReadInt32Safe(addrs_.pDscCtx, ctx) &&
           ReadInt32Safe(addrs_.pDscState, st) &&
           (ctx == 1) && (st == 3);
}

bool CameraEngine::ShouldOverrideLocked() const {
    if (freecam_.enabled) return cfg_.alwaysEnable || IsPvActive();
    if (!cfg_.enableCameraHook) return false;
    return cfg_.alwaysEnable || IsPvActive();
}

bool CameraEngine::IsOverrideActive() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return ShouldOverrideLocked();
}

bool CameraEngine::GetSpritesVisible() const {
    if (!addrs_.valid) return true;
    uint32_t val = 0x1010001u;
    ReadUint32Safe(addrs_.pSpritesFlag, val);
    return val != 0x10001u;
}

void CameraEngine::SetSpritesVisible(bool visible) {
    if (!addrs_.valid) return;
    WriteUint32Safe(addrs_.pSpritesFlag, visible ? 0x1010001u : 0x10001u);
}

void CameraEngine::ToggleSprites() {
    SetSpritesVisible(!GetSpritesVisible());
}

DofOverrideMode CameraEngine::GetDofMode() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return dofMode_;
}

void CameraEngine::SetDofMode(DofOverrideMode mode) {
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        dofMode_ = mode;
    }
    if (!addrs_.valid) return;
    if (mode == DofOverrideMode::Default) {
        WriteUint32Safe(addrs_.pDofModeFlag, 0u);
    } else if (mode == DofOverrideMode::ForceOff) {
        WriteUint32Safe(addrs_.pDofModeFlag, 1u);
    } else {
        WriteUint32Safe(addrs_.pDofModeFlag, 0x0Fu);
        WriteFloatSafe(addrs_.pDofNear, 0.05f);
        WriteFloatSafe(addrs_.pDofRange, 0.39f);
    }
}

void CameraEngine::CycleDofMode() {
    DofOverrideMode cur = GetDofMode();
    int next = (static_cast<int>(cur) + 1) % 3;
    SetDofMode(static_cast<DofOverrideMode>(next));
}

void CameraEngine::SetFreecamEnabled(bool enabled) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    if (enabled && !freecam_.enabled) {
        CameraPose live = ReadLiveCamDataSafe();
        CaptureFreecamFromLookAt(live, freecam_);
        freecam_.takeoverPending = false;
    }
    freecam_.enabled = enabled;
}

void CameraEngine::ToggleFreecam() {
    std::lock_guard<std::mutex> lock(stateMutex_);
    bool next = !freecam_.enabled;
    if (next) {
        CameraPose live = ReadLiveCamDataSafe();
        CaptureFreecamFromLookAt(live, freecam_);
        freecam_.takeoverPending = false;
    }
    freecam_.enabled = next;
}

void CameraEngine::ResyncFreecamFromLive() {
    std::lock_guard<std::mutex> lock(stateMutex_);
    CameraPose live = ReadLiveCamDataSafe();
    CaptureFreecamFromLookAt(live, freecam_);
    freecam_.takeoverPending = false;
}

FreecamState CameraEngine::GetFreecamState() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    return freecam_;
}

void CameraEngine::UpdateFreecamFromUi(const FreecamState& fc) {
    std::lock_guard<std::mutex> lock(stateMutex_);
    freecam_ = fc;
}

std::array<Vec3, 6> CameraEngine::ReadPerformersSafe() const {
    std::array<Vec3, 6> arr{};
    if (!addrs_.valid) return arr;
    for (int i = 0; i < 6; ++i) {
        ReadVec3Safe(addrs_.pPerformerPos[i], arr[i]);
    }
    return arr;
}

CameraPose CameraEngine::ReadLiveCamDataSafe() const {
    CameraPose p = lastPvPose_;
    if (!addrs_.valid) return p;
    ReadVec3Safe(addrs_.camData.interest, p.interest);
    ReadVec3Safe(addrs_.camData.position, p.position);
    ReadFloatSafe(addrs_.camData.rotation, p.roll);
    ReadFloatSafe(addrs_.camData.fov, p.fov);
    return p;
}

void CameraEngine::ApplyPoseDirect(const CameraPose& pose) const {
    if (!origSetInterest_ || !origSetPosition_ || !origSetFov_ || !origSetRotation_) return;
    const float iVec[3] = {pose.interest.x, pose.interest.y, pose.interest.z};
    const float pVec[3] = {pose.position.x, pose.position.y, pose.position.z};
    origSetInterest_(iVec);
    origSetPosition_(pVec);
    origSetFov_(pose.fov);
    origSetRotation_(pose.roll);
}

void CameraEngine::TickOnFrame(
    float deltaTimeSeconds,
    float moveForward,
    float moveRight,
    float moveUp,
    bool fastHeld,
    bool slowHeld,
    float mouseDeltaX,
    float mouseDeltaY,
    float wheelDelta,
    float rollInput) {
    if (!addrs_.valid) return;

    if (!startupApplied_) {
        startupApplied_ = true;
        StartupUiMode startUi;
        DofOverrideMode startDof;
        {
            std::lock_guard<std::mutex> lock(stateMutex_);
            startUi = cfg_.startupSprites;
            startDof = cfg_.startupDof;
        }
        if (startUi == StartupUiMode::StartHidden) SetSpritesVisible(false);
        else if (startUi == StartupUiMode::StartVisible) SetSpritesVisible(true);
        if (startDof != DofOverrideMode::Default) SetDofMode(startDof);
    }

    DofOverrideMode dof = GetDofMode();
    if (dof == DofOverrideMode::ForceP1) {
        WriteUint32Safe(addrs_.pDofModeFlag, 0x0Fu);
        WriteFloatSafe(addrs_.pDofNear, 0.05f);
        WriteFloatSafe(addrs_.pDofRange, 0.39f);
    } else if (dof == DofOverrideMode::ForceOff) {
        WriteUint32Safe(addrs_.pDofModeFlag, 1u);
    }

    bool shouldWriteOnFrame = false;
    CameraPose poseToWrite{};
    {
        std::lock_guard<std::mutex> lock(stateMutex_);
        if (freecam_.enabled) {
            if (freecam_.takeoverPending) {
                CaptureFreecamFromLookAt(ReadLiveCamDataSafe(), freecam_);
                freecam_.takeoverPending = false;
            }
            StepFreecamPose(
                freecam_,
                deltaTimeSeconds,
                moveForward,
                moveRight,
                moveUp,
                fastHeld,
                slowHeld,
                mouseDeltaX,
                mouseDeltaY,
                wheelDelta,
                rollInput);
        }

        if (ShouldOverrideLocked() && (freecam_.enabled || cfg_.activeLegacy.vr.enabled != 0 || cfg_.alwaysEnable)) {
            if (freecam_.enabled) {
                poseToWrite = ComputeFreecamPose(freecam_);
                lastFinalPose_ = poseToWrite;
                shouldWriteOnFrame = true;
            } else {
                float songSec = 0.0f;
                ReadFloatSafe(addrs_.pFrameDelta, songSec);
                poseToWrite = ComputeLegacyPose(cfg_.activeLegacy, lastPvPose_, ReadPerformersSafe(), songSec);
                lastFinalPose_ = poseToWrite;
                shouldWriteOnFrame = true;
            }
        }
    }

    if (shouldWriteOnFrame) {
        ApplyPoseDirect(poseToWrite);
    }
}

LiveRuntimeSnapshot CameraEngine::GetSnapshot() const {
    LiveRuntimeSnapshot snap{};
    snap.hooksInstalled = hooksInstalled_;
    snap.inPv = IsPvActive();
    snap.spritesVisible = GetSpritesVisible();
    snap.performerPos = ReadPerformersSafe();
    if (addrs_.valid) {
        ReadFloatSafe(addrs_.pFrameDelta, snap.songTimeSec);
    }

    std::lock_guard<std::mutex> lock(stateMutex_);
    snap.overrideActive = ShouldOverrideLocked();
    snap.dofMode = dofMode_;
    snap.pvPose = lastPvPose_;
    snap.finalPose = snap.overrideActive ? lastFinalPose_ : ReadLiveCamDataSafe();
    return snap;
}

void __fastcall CameraEngine::HookSetCameraInterest(const float vec3[3]) {
    CameraEngine* self = s_instance;
    if (!self) return;
    bool passThrough = true;
    {
        std::lock_guard<std::mutex> lock(self->stateMutex_);
        if (vec3) {
            self->lastPvPose_.interest = {vec3[0], vec3[1], vec3[2]};
        }
        passThrough = !self->ShouldOverrideLocked();
    }
    if (passThrough && self->origSetInterest_) {
        self->origSetInterest_(vec3);
    }
}

void __fastcall CameraEngine::HookSetCameraPosition(const float vec3[3]) {
    CameraEngine* self = s_instance;
    if (!self) return;
    bool passThrough = true;
    {
        std::lock_guard<std::mutex> lock(self->stateMutex_);
        if (vec3) {
            self->lastPvPose_.position = {vec3[0], vec3[1], vec3[2]};
        }
        passThrough = !self->ShouldOverrideLocked();
    }
    if (passThrough && self->origSetPosition_) {
        self->origSetPosition_(vec3);
    }
}

void __fastcall CameraEngine::HookSetCameraFOV(float fovDeg) {
    CameraEngine* self = s_instance;
    if (!self) return;
    bool passThrough = true;
    {
        std::lock_guard<std::mutex> lock(self->stateMutex_);
        self->lastPvPose_.fov = fovDeg;
        passThrough = !self->ShouldOverrideLocked();
    }
    if (passThrough && self->origSetFov_) {
        self->origSetFov_(fovDeg);
    }
}

void __fastcall CameraEngine::HookSetCameraRotation(float rotDeg) {
    CameraEngine* self = s_instance;
    if (!self) return;

    bool active = false;
    CameraPose outPose{};
    {
        std::lock_guard<std::mutex> lock(self->stateMutex_);
        self->lastPvPose_.roll = rotDeg;
        active = self->ShouldOverrideLocked();
        if (active) {
            if (self->freecam_.enabled) {
                if (self->freecam_.takeoverPending) {
                    CaptureFreecamFromLookAt(self->lastPvPose_, self->freecam_);
                    self->freecam_.takeoverPending = false;
                }
                outPose = ComputeFreecamPose(self->freecam_);
            } else {
                float songSec = 0.0f;
                ReadFloatSafe(self->addrs_.pFrameDelta, songSec);
                outPose = ComputeLegacyPose(self->cfg_.activeLegacy, self->lastPvPose_, self->ReadPerformersSafe(), songSec);
            }
            self->lastFinalPose_ = outPose;
        }
    }

    if (active) {
        self->ApplyPoseDirect(outPose);
    } else if (self->origSetRotation_) {
        self->origSetRotation_(rotDeg);
    }
}

bool __fastcall CameraEngine::HookDscExec(void* ctx, float unk1, void* a3, void* a4, void* a5, int a6, int a7) {
    CameraEngine* self = s_instance;
    if (!self || !self->origDscExec_) return false;

    const bool pvActive = self->IsPvActive();
    bool applyFilters = false;
    RuntimeFilters filters{};
    {
        std::lock_guard<std::mutex> lock(self->stateMutex_);
        applyFilters = self->cfg_.enableCameraHook && (pvActive || self->cfg_.alwaysEnable);
        filters = self->cfg_.filters;
    }

    if (applyFilters) {
        DscController::ApplyFilters(filters, self->addrs_);
    }

    bool res = self->origDscExec_(ctx, unk1, a3, a4, a5, a6, a7);

    if (pvActive) {
        self->dsc_.DrainQueuedOnGameThread(self->addrs_, self->origDscExec_, ctx, unk1, a3, a4, a5, a6, a7);
    }

    return res;
}

} // namespace campro
