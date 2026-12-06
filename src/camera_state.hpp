#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace campro {

// Exact binary layout compatible with CameraSetterMMP v0.1.5 (284 bytes).
#pragma pack(push, 1)
struct LegacyCameraAxis {
    int32_t isBase = 1;
    int32_t isStatic = 1;
    float staticVal = 0.0f;
    int32_t isDynamic = 0;
    float dynamicVal = 0.0f;
    float frameA = 600.0f;
    float frameB = 0.0f;
};

struct LegacyCameraAxes {
    int32_t base = 0;   // 0 = PV / Origin (per-axis isBase), 1 = Performer P1..P6
    int32_t target = 0; // 0..5 = P1..P6
    LegacyCameraAxis x{};
    LegacyCameraAxis y{};
    LegacyCameraAxis z{};
};

struct LegacyCameraFov {
    int32_t base = 0; // 0 = Follow PV, 1 = Manual override (reset to 0 + add static/dynamic)
    float minimum = 5.0f;
    int32_t isStatic = 1;
    float staticVal = 0.0f;
    int32_t isDynamic = 0;
    float dynamicVal = 0.0f;
    float frameA = 600.0f;
    float frameB = 0.0f;
};

struct LegacyCameraRotation {
    int32_t base = 0; // 0 = Follow PV, 1 = Manual override
    int32_t isStatic = 1;
    float staticVal = 0.0f;
    int32_t isDynamic = 0;
    float dynamicVal = 0.0f;
    float frameA = 600.0f;
    float frameB = 0.0f;
};

struct LegacyFakeVrSettings {
    uint8_t enabled = 0;
    uint8_t direction = 0; // 0=Front, 1=Left, 2=Right, 3=Top, 4=Bottom, 5=Back
    uint8_t eyes = 0;      // 0=Center, 1=Left, 2=Right
    uint8_t pitch = 0;     // 0=Off, 1=Pitch +45 deg
    float fov1 = 30.0f;
    float fovOut = 95.0f;
    float pd = 0.066f;
};

struct LegacyDscPacket {
    uint8_t disableNearClip = 0;
    uint8_t disableDataCamera = 0;
    uint8_t fixCharaSize = 0;
    uint8_t disableDof = 0;
    int32_t optionSize = 0;
    int32_t options[8]{};
};

struct LegacyCameraSettings {
    LegacyDscPacket dsc{};
    LegacyCameraAxes interest{};
    LegacyCameraAxes position{};
    LegacyCameraFov fov{};
    LegacyCameraRotation rotation{};
    LegacyFakeVrSettings vr{};
};
#pragma pack(pop)

static_assert(sizeof(LegacyCameraSettings) == 300, "LegacyCameraSettings must remain 300 bytes");

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct CameraPose {
    Vec3 position{0.0f, 1.0f, 3.0f};
    Vec3 interest{0.0f, 1.0f, 0.0f};
    float fov = 32.0f;
    float roll = 0.0f;
};

struct FreecamState {
    bool enabled = false;
    bool takeoverPending = true; // initialize from live game camera on activation
    bool directMouseLook = false; // false = Hold RMB drag, true = cursor lock when menu hidden
    Vec3 position{0.0f, 1.2f, 3.0f};
    float yawDeg = 180.0f;  // 180 deg faces -Z (standard DIVA stage forward)
    float pitchDeg = 0.0f;  // [-89.5, +89.5]
    float rollDeg = 0.0f;
    float fovDeg = 32.0f;

    float moveSpeed = 2.5f;   // meters / sec
    float fastMult = 3.0f;    // Shift multiplier
    float slowMult = 0.25f;   // Alt multiplier
    float mouseSens = 0.16f;  // deg / pixel
    float fovWheelStep = 2.0f;
    bool invertMouseX = false;
    bool invertMouseY = false;
};

struct RuntimeFilters {
    bool blockDof = false;
    bool blockNearClip = false;
    bool blockCharaSize = false;
    bool blockLyrics = false;
    bool blockHandItems = false;
    bool blockDataCamera = false; // metadata / compat toggle
};

enum class DofOverrideMode : int {
    Default = 0,
    ForceOff = 1,
    ForceP1 = 2,
};

enum class StartupUiMode : int {
    KeepGameDefault = 0,
    StartHidden = 1,
    StartVisible = 2,
};

struct HotkeyConfig {
    int toggleMenuVk = 0x73;    // VK_F4 (avoids DivaSaveSlots F9 load key)
    int toggleFreecamVk = 0x79; // VK_F10
    int toggleSpritesVk = 'N';  // N key
    int cycleDofVk = 'M';       // M key
    int resetCameraVk = 0x7A;   // VK_F11
};

struct PresetEntry {
    std::string name;
    bool isCustom = false;
    LegacyCameraSettings data{};
    // Optional freecam metadata (when snapshot was saved from freecam)
    bool hasFreecamHint = false;
    Vec3 fcPos{};
    float fcYaw = 180.0f;
    float fcPitch = 0.0f;
    float fcRoll = 0.0f;
    float fcFov = 32.0f;
};

struct PluginConfig {
    bool enableCameraHook = true;
    bool alwaysEnable = false;       // allow overrides outside active PV state
    bool cleanScreenshotHud = true;  // hide toast/pill whenever UI sprites are hidden or menu closed option
    bool showHudToast = true;
    bool enablePresetHotkeys = true; // quick slot hotkeys (Numpad0..9/./1..5)

    StartupUiMode startupSprites = StartupUiMode::KeepGameDefault;
    DofOverrideMode startupDof = DofOverrideMode::Default;

    HotkeyConfig hotkeys{};
    RuntimeFilters filters{};

    FreecamState freecamDefaults{};
    LegacyCameraSettings activeLegacy{};

    // First 16 slots match S00..S15 hotkeys; extra presets can be appended.
    std::vector<PresetEntry> presets;
};

// Creates clean defaults matching original CameraSetterMMP semantics.
LegacyCameraSettings MakeDefaultLegacySettings();
LegacyCameraSettings MakeTrackingSampleSettings(int targetPerformer);

// Evaluates final camera pose from PV live inputs + performer positions + elapsed song time (seconds).
CameraPose ComputeLegacyPose(
    const LegacyCameraSettings& cfg,
    const CameraPose& pvPose,
    const std::array<Vec3, 6>& performerPositions,
    float songTimeSeconds);

// Freecam helpers
Vec3 ComputeForwardFromAngles(float yawDeg, float pitchDeg);
void ComputeBasisFromAngles(float yawDeg, float pitchDeg, float rollDeg, Vec3& outForward, Vec3& outRight, Vec3& outUp);

// Seamlessly initializes yaw/pitch/pos/fov/roll from a live LookAt camera pose.
void CaptureFreecamFromLookAt(const CameraPose& livePose, FreecamState& fc);

// Applies relative movement/look inputs cleanly scaled by deltaTimeSeconds.
void StepFreecamPose(
    FreecamState& fc,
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

CameraPose ComputeFreecamPose(const FreecamState& fc);

// Converts current Freecam pose to a world-origin static LegacyCameraSettings snapshot.
LegacyCameraSettings ExportFreecamToLegacy(const FreecamState& fc, const RuntimeFilters& filters);

} // namespace campro
