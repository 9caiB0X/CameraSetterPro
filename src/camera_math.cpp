#include "camera_state.hpp"

#include <algorithm>
#include <cmath>

namespace campro {
namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;

Vec3 Add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 Sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 Scale(Vec3 v, float s) { return {v.x * s, v.y * s, v.z * s}; }

float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

Vec3 Cross(Vec3 a, Vec3 b) {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
}

Vec3 Normalize(Vec3 v, Vec3 fallback = {0.0f, 0.0f, -1.0f}) {
    float lenSq = Dot(v, v);
    if (lenSq < 1e-10f) return fallback;
    float inv = 1.0f / std::sqrtf(lenSq);
    return Scale(v, inv);
}

// Rodrigues rotation of v around unit axis k by angleRad.
Vec3 RotateAroundAxis(Vec3 v, Vec3 k, float angleRad) {
    float c = std::cosf(angleRad);
    float s = std::sinf(angleRad);
    Vec3 kxv = Cross(k, v);
    float kdv = Dot(k, v);
    return {
        v.x * c + kxv.x * s + k.x * kdv * (1.0f - c),
        v.y * c + kxv.y * s + k.y * kdv * (1.0f - c),
        v.z * c + kxv.z * s + k.z * kdv * (1.0f - c),
    };
}

float EvalDynamicSine(int32_t isDyn, float amp, float periodFrames, float phaseFrames, float elapsedFrames60) {
    if (isDyn != 1 || periodFrames <= 0.0f) return 0.0f;
    float wrapped = std::fmodf(elapsedFrames60 + phaseFrames, periodFrames);
    if (wrapped < 0.0f) wrapped += periodFrames;
    float angle = (2.0f * kPi * wrapped) / periodFrames;
    return amp * std::sinf(angle);
}

float EvalAxis(const LegacyCameraAxis& axis, float baseVal, float elapsedFrames60) {
    float out = (axis.isBase != 0) ? baseVal : 0.0f;
    if (axis.isStatic == 1) out += axis.staticVal;
    if (axis.isDynamic == 1) {
        out += EvalDynamicSine(axis.isDynamic, axis.dynamicVal, axis.frameA, axis.frameB, elapsedFrames60);
    }
    return out;
}

CameraPose ApplyFakeVrTransform(const LegacyFakeVrSettings& vr, const CameraPose& basePose) {
    CameraPose out = basePose;
    Vec3 fwd = Normalize(Sub(basePose.interest, basePose.position), {0.0f, 0.0f, -1.0f});
    Vec3 refUp = (std::fabsf(fwd.y) > 0.995f) ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{0.0f, 1.0f, 0.0f};
    // DIVA uses standard OpenGL Right-Handed LookAt (+X right, +Y up, -Z forward): screen right = Cross(Forward, Up)
    Vec3 right0 = Normalize(Cross(fwd, refUp), {1.0f, 0.0f, 0.0f});
    Vec3 up0 = Normalize(Cross(right0, fwd), {0.0f, 1.0f, 0.0f});

    float rollRad = basePose.roll * kDegToRad;
    Vec3 right = RotateAroundAxis(right0, fwd, -rollRad);
    Vec3 up = RotateAroundAxis(up0, fwd, -rollRad);

    if (vr.pitch == 1) {
        constexpr float kQuarterPi = 45.0f * kDegToRad;
        fwd = Normalize(RotateAroundAxis(fwd, right, kQuarterPi));
        up = Normalize(RotateAroundAxis(up, right, kQuarterPi));
    }

    Vec3 eyeOffset{0.0f, 0.0f, 0.0f};
    if (vr.eyes == 1) { // Left eye
        eyeOffset = Scale(right, -vr.pd * 0.5f);
    } else if (vr.eyes == 2) { // Right eye
        eyeOffset = Scale(right, vr.pd * 0.5f);
    }
    out.position = Add(basePose.position, eyeOffset);

    Vec3 viewDir = fwd;
    switch (vr.direction) {
    case 1: viewDir = Scale(right, -1.0f); break; // Left
    case 2: viewDir = right; break;               // Right
    case 3: viewDir = up; break;                  // Top
    case 4: viewDir = Scale(up, -1.0f); break;    // Bottom
    case 5:
        viewDir = Scale(fwd, -1.0f);
        out.roll = -basePose.roll;
        break; // Back
    case 0:
    default:
        viewDir = fwd;
        break;
    }

    out.interest = Add(out.position, viewDir);
    out.fov = std::max(5.0f, vr.fovOut);
    return out;
}

} // namespace

LegacyCameraSettings MakeDefaultLegacySettings() {
    LegacyCameraSettings s{};
    s.interest.x.isBase = 1; s.interest.x.isStatic = 1; s.interest.x.frameA = 600.0f;
    s.interest.y.isBase = 1; s.interest.y.isStatic = 1; s.interest.y.frameA = 600.0f;
    s.interest.z.isBase = 1; s.interest.z.isStatic = 1; s.interest.z.frameA = 600.0f;

    s.position.x.isBase = 1; s.position.x.isStatic = 1; s.position.x.frameA = 600.0f;
    s.position.y.isBase = 1; s.position.y.isStatic = 1; s.position.y.frameA = 600.0f;
    s.position.z.isBase = 1; s.position.z.isStatic = 1; s.position.z.frameA = 600.0f;

    s.fov.base = 0;
    s.fov.minimum = 5.0f;
    s.fov.isStatic = 1;
    s.fov.frameA = 600.0f;

    s.rotation.base = 0;
    s.rotation.isStatic = 1;
    s.rotation.frameA = 600.0f;

    s.vr.enabled = 0;
    s.vr.fov1 = 30.0f;
    s.vr.fovOut = 95.0f;
    s.vr.pd = 0.066f;
    return s;
}

LegacyCameraSettings MakeTrackingSampleSettings(int targetPerformer) {
    int target = std::clamp(targetPerformer, 0, 5);
    LegacyCameraSettings s = MakeDefaultLegacySettings();
    s.dsc.disableNearClip = 1;
    s.dsc.fixCharaSize = 1;
    s.dsc.disableDof = 1;

    s.interest.base = 1;
    s.interest.target = target;
    s.interest.y.staticVal = 0.2f;

    s.position.base = 1;
    s.position.target = target;
    s.position.y.staticVal = 0.7f;
    s.position.z.staticVal = 2.0f;

    s.fov.base = 1;
    s.fov.staticVal = 15.0f;
    s.rotation.base = 1;
    return s;
}

CameraPose ComputeLegacyPose(
    const LegacyCameraSettings& cfg,
    const CameraPose& pvPose,
    const std::array<Vec3, 6>& performerPositions,
    float songTimeSeconds) {
    const float frames60 = songTimeSeconds * 60.0f;

    int intTarget = std::clamp(cfg.interest.target, 0, 5);
    int posTarget = std::clamp(cfg.position.target, 0, 5);

    const Vec3 intBase = (cfg.interest.base == 1) ? performerPositions[intTarget] : pvPose.interest;
    const Vec3 posBase = (cfg.position.base == 1) ? performerPositions[posTarget] : pvPose.position;

    CameraPose out{};
    out.interest.x = EvalAxis(cfg.interest.x, intBase.x, frames60);
    out.interest.y = EvalAxis(cfg.interest.y, intBase.y, frames60);
    out.interest.z = EvalAxis(cfg.interest.z, intBase.z, frames60);

    out.position.x = EvalAxis(cfg.position.x, posBase.x, frames60);
    out.position.y = EvalAxis(cfg.position.y, posBase.y, frames60);
    out.position.z = EvalAxis(cfg.position.z, posBase.z, frames60);

    float outFov = (cfg.fov.base == 1) ? 0.0f : pvPose.fov;
    if (cfg.fov.isStatic == 1) outFov += cfg.fov.staticVal;
    if (cfg.fov.isDynamic == 1) {
        outFov += EvalDynamicSine(cfg.fov.isDynamic, cfg.fov.dynamicVal, cfg.fov.frameA, cfg.fov.frameB, frames60);
    }
    if (cfg.fov.base == 1 || cfg.fov.isStatic == 1 || cfg.fov.isDynamic == 1) {
        outFov = std::max(outFov, std::max(1.0f, cfg.fov.minimum));
    }
    out.fov = outFov;

    float outRot = (cfg.rotation.base == 1) ? 0.0f : pvPose.roll;
    if (cfg.rotation.isStatic == 1) outRot += cfg.rotation.staticVal;
    if (cfg.rotation.isDynamic == 1) {
        outRot += EvalDynamicSine(cfg.rotation.isDynamic, cfg.rotation.dynamicVal, cfg.rotation.frameA, cfg.rotation.frameB, frames60);
    }
    out.roll = outRot;

    if (cfg.vr.enabled != 0) {
        return ApplyFakeVrTransform(cfg.vr, out);
    }
    return out;
}

Vec3 ComputeForwardFromAngles(float yawDeg, float pitchDeg) {
    float yaw = yawDeg * kDegToRad;
    float pitch = pitchDeg * kDegToRad;
    float cp = std::cosf(pitch);
    return {
        cp * std::sinf(yaw),
        std::sinf(pitch),
        cp * std::cosf(yaw),
    };
}

void ComputeBasisFromAngles(float yawDeg, float pitchDeg, float rollDeg, Vec3& outForward, Vec3& outRight, Vec3& outUp) {
    outForward = Normalize(ComputeForwardFromAngles(yawDeg, pitchDeg));
    Vec3 worldUp{0.0f, 1.0f, 0.0f};
    // DIVA uses OpenGL Right-Handed camera (+X right, +Y up, -Z forward): screen right = Cross(Forward, Up)
    Vec3 flatRight = Normalize(Cross(outForward, worldUp), {1.0f, 0.0f, 0.0f});
    Vec3 flatUp = Normalize(Cross(flatRight, outForward), worldUp);

    if (std::fabsf(rollDeg) > 1e-4f) {
        float rollRad = rollDeg * kDegToRad;
        outRight = RotateAroundAxis(flatRight, outForward, -rollRad);
        outUp = RotateAroundAxis(flatUp, outForward, -rollRad);
    } else {
        outRight = flatRight;
        outUp = flatUp;
    }
}

void CaptureFreecamFromLookAt(const CameraPose& livePose, FreecamState& fc) {
    fc.position = livePose.position;
    Vec3 dir = Normalize(Sub(livePose.interest, livePose.position), {0.0f, 0.0f, -1.0f});
    float horiz = std::sqrtf(dir.x * dir.x + dir.z * dir.z);
    fc.pitchDeg = std::clamp(std::atan2f(dir.y, horiz) * kRadToDeg, -89.5f, 89.5f);
    fc.yawDeg = std::atan2f(dir.x, dir.z) * kRadToDeg;
    fc.rollDeg = livePose.roll;
    fc.fovDeg = (livePose.fov >= 1.0f && livePose.fov <= 160.0f) ? livePose.fov : 32.0f;
}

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
    float rollInput) {
    float dt = std::clamp(deltaTimeSeconds, 0.0f, 0.1f);

    const float xSign = fc.invertMouseX ? -1.0f : 1.0f;
    const float ySign = fc.invertMouseY ? -1.0f : 1.0f;
    fc.yawDeg -= xSign * mouseDeltaX * fc.mouseSens;
    if (fc.yawDeg > 180.0f) fc.yawDeg -= 360.0f;
    if (fc.yawDeg < -180.0f) fc.yawDeg += 360.0f;

    fc.pitchDeg = std::clamp(fc.pitchDeg - ySign * mouseDeltaY * fc.mouseSens, -89.5f, 89.5f);

    if (std::fabsf(wheelDelta) > 1e-5f) {
        fc.fovDeg = std::clamp(fc.fovDeg - wheelDelta * fc.fovWheelStep, 1.0f, 140.0f);
    }

    if (std::fabsf(rollInput) > 1e-5f) {
        fc.rollDeg += rollInput * 60.0f * dt;
    }

    float mult = 1.0f;
    if (fastHeld) mult *= fc.fastMult;
    if (slowHeld) mult *= fc.slowMult;
    float dist = fc.moveSpeed * mult * dt;

    Vec3 fwd{}, right{}, up{};
    ComputeBasisFromAngles(fc.yawDeg, fc.pitchDeg, fc.rollDeg, fwd, right, up);

    Vec3 delta{};
    delta = Add(delta, Scale(fwd, moveForward * dist));
    delta = Add(delta, Scale(right, moveRight * dist));
    delta = Add(delta, Scale(Vec3{0.0f, 1.0f, 0.0f}, moveUp * dist));
    fc.position = Add(fc.position, delta);
}

CameraPose ComputeFreecamPose(const FreecamState& fc) {
    CameraPose out{};
    Vec3 fwd = Normalize(ComputeForwardFromAngles(fc.yawDeg, fc.pitchDeg));
    out.position = fc.position;
    out.interest = Add(fc.position, Scale(fwd, 1.0f));
    out.fov = std::clamp(fc.fovDeg, 1.0f, 140.0f);
    out.roll = fc.rollDeg;
    return out;
}

LegacyCameraSettings ExportFreecamToLegacy(const FreecamState& fc, const RuntimeFilters& filters) {
    CameraPose p = ComputeFreecamPose(fc);
    LegacyCameraSettings out = MakeDefaultLegacySettings();
    out.dsc.disableNearClip = filters.blockNearClip ? 1 : 0;
    out.dsc.disableDataCamera = filters.blockDataCamera ? 1 : 0;
    out.dsc.fixCharaSize = filters.blockCharaSize ? 1 : 0;
    out.dsc.disableDof = filters.blockDof ? 1 : 0;

    // World origin absolute coordinates
    out.position.base = 0;
    out.position.x.isBase = 0; out.position.x.isStatic = 1; out.position.x.staticVal = p.position.x;
    out.position.y.isBase = 0; out.position.y.isStatic = 1; out.position.y.staticVal = p.position.y;
    out.position.z.isBase = 0; out.position.z.isStatic = 1; out.position.z.staticVal = p.position.z;

    out.interest.base = 0;
    out.interest.x.isBase = 0; out.interest.x.isStatic = 1; out.interest.x.staticVal = p.interest.x;
    out.interest.y.isBase = 0; out.interest.y.isStatic = 1; out.interest.y.staticVal = p.interest.y;
    out.interest.z.isBase = 0; out.interest.z.isStatic = 1; out.interest.z.staticVal = p.interest.z;

    out.fov.base = 1;
    out.fov.isStatic = 1;
    out.fov.staticVal = p.fov;

    out.rotation.base = 1;
    out.rotation.isStatic = 1;
    out.rotation.staticVal = p.roll;
    return out;
}

} // namespace campro
