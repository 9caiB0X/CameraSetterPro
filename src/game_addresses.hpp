#pragma once

#include <cstdint>
#include <string>

namespace campro {

struct CamDataPointers {
    float* interest = nullptr;  // 3 floats [x, y, z]
    float* position = nullptr;  // 3 floats [x, y, z]
    float* rotation = nullptr;  // 1 float (roll deg)
    float* fov = nullptr;       // 1 float (fov deg)
    uint8_t* fovLock = nullptr; // byte lock check in SetCameraFOV
};

struct GameAddresses {
    bool valid = false;
    std::string versionTag;
    std::string errorDetail;

    uintptr_t moduleBase = 0;

    // Hook targets (functions)
    uintptr_t fnSetCameraInterest = 0;
    uintptr_t fnSetCameraPosition = 0;
    uintptr_t fnSetCameraRotation = 0;
    uintptr_t fnSetCameraFOV = 0;
    uintptr_t fnDscExec = 0;

    // Game globals
    int32_t* pDscCtx = nullptr;      // == 1 when PV/DSC context is active
    int32_t* pDscState = nullptr;    // == 3 during PV playback
    int32_t* pDscArgCursor = nullptr;// current instruction index in pDscArgs
    int32_t* pDscArgs = nullptr;     // DSC bytecode integer stream buffer
    float* pFrameDelta = nullptr;    // song elapsed time in seconds (*60 = frames)
    uint32_t* pSpritesFlag = nullptr;// 0x10001 = off, 0x1010001 = on
    uint32_t* pDofModeFlag = nullptr;// 0 = default, 1 = force off, 0x0F = P1 force on
    float* pDofNear = nullptr;       // pDofModeFlag byte offset +0x20 (0.05f when forced)
    float* pDofRange = nullptr;      // pDofModeFlag byte offset +0x30 (0.39f when forced)
    const float* pPerformerPos[6] = {};

    // Live camera state extracted dynamically from SetCamera* instructions
    CamDataPointers camData{};
};

// Inspects the loaded DivaMegaMix.exe image and verifies exact signatures.
bool ResolveGameAddresses(GameAddresses& out);

} // namespace campro
