#include "game_addresses.hpp"

#include <Windows.h>
#include <cstring>

namespace campro {
namespace {

bool BytesMatch(uintptr_t addr, const uint8_t* sig, size_t len) {
    if (!addr) return false;
    __try {
        return std::memcmp(reinterpret_cast<const void*>(addr), sig, len) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t ReadRipRelative(uintptr_t insnEnd, int32_t disp) {
    return static_cast<uintptr_t>(static_cast<intptr_t>(insnEnd) + disp);
}

bool ReadInt32Safe(uintptr_t addr, int32_t& out) {
    __try {
        out = *reinterpret_cast<const int32_t*>(addr);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t ResolveRipTarget(uintptr_t dispAddr, uintptr_t insnEnd) {
    int32_t disp = 0;
    if (!ReadInt32Safe(dispAddr, disp)) return 0;
    return ReadRipRelative(insnEnd, disp);
}

} // namespace

bool ResolveGameAddresses(GameAddresses& out) {
    out = GameAddresses{};
    HMODULE hExe = GetModuleHandleW(nullptr);
    if (!hExe) {
        out.errorDetail = "GetModuleHandleW(nullptr) failed";
        return false;
    }

    const uintptr_t base = reinterpret_cast<uintptr_t>(hExe);
    out.moduleBase = base;

    // Mega Mix+ runs with ASLR disabled at 0x140000000, but rebase RVA safely just in case.
    auto rva = [base](uintptr_t absV103) -> uintptr_t {
        return base + (absV103 - 0x140000000ULL);
    };

    // Signature for SetCameraPosition (Eye) on v1.03 (0x1402FB760):
    //   F2 0F 10 01             movsd xmm0, [rcx]
    //   F2 0F 11 05 xx xx xx xx movsd [CamData.Position], xmm0
    //   8B 41 08                mov eax, [rcx+8]
    const uint8_t kSetVecHead[] = {0xF2, 0x0F, 0x10, 0x01, 0xF2, 0x0F, 0x11, 0x05};
    const uint8_t kSetVecMid[] = {0x8B, 0x41, 0x08, 0x89, 0x05};
    const uint8_t kDscExecHead[] = {0x48, 0x8B, 0xC4, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57};

    // Note: in DivaMegaMix.exe, 0x1402FB760 writes Eye Position (0x14CC2B590, negated in mat4_translate)
    // and 0x1402FB780 writes Interest Target (0x14CC2B59C).
    const uintptr_t pSetPos = rva(0x1402FB760ULL);
    const uintptr_t pSetInt = rva(0x1402FB780ULL);
    const uintptr_t pSetRot = rva(0x1402FB7A0ULL);
    const uintptr_t pSetFov = rva(0x1402FB7D0ULL);
    const uintptr_t pDscExec = rva(0x140250000ULL);

    const uint8_t kSetRotHead[] = {0xF3, 0x0F, 0x11, 0x05};
    const uint8_t kSetFovHead[] = {0x80, 0x3D};

    if (!BytesMatch(pSetPos, kSetVecHead, sizeof(kSetVecHead)) ||
        !BytesMatch(pSetPos + 12, kSetVecMid, sizeof(kSetVecMid)) ||
        !BytesMatch(pSetInt, kSetVecHead, sizeof(kSetVecHead)) ||
        !BytesMatch(pSetRot, kSetRotHead, sizeof(kSetRotHead)) ||
        !BytesMatch(pSetFov, kSetFovHead, sizeof(kSetFovHead)) ||
        !BytesMatch(pDscExec, kDscExecHead, sizeof(kDscExecHead))) {
        out.errorDetail = "DivaMegaMix.exe signature mismatch (unsupported game version)";
        return false;
    }

    out.versionTag = "v1.03";
    out.fnSetCameraPosition = pSetPos;
    out.fnSetCameraInterest = pSetInt;
    out.fnSetCameraRotation = pSetRot;
    out.fnSetCameraFOV = pSetFov;
    out.fnDscExec = pDscExec;

    // Extract live CamData pointers directly from instruction operands:
    //   pSetPos + 4: movsd [disp32], xmm0 (end = pSetPos + 12 -> 0x14CC2B590)
    //   pSetInt + 4: movsd [disp32], xmm0 (end = pSetInt + 12 -> 0x14CC2B59C)
    //   pSetRot    : movss [disp32], xmm0 (end = pSetRot + 8  -> 0x14CC2B5A8)
    //   pSetFov    : cmp byte [disp32], 0 (7 bytes), +9: movss [disp32], xmm0 (end = pSetFov + 17 -> 0x14CC2B5AC)
    out.camData.position = reinterpret_cast<float*>(ResolveRipTarget(pSetPos + 8, pSetPos + 12));
    out.camData.interest = reinterpret_cast<float*>(ResolveRipTarget(pSetInt + 8, pSetInt + 12));
    out.camData.rotation = reinterpret_cast<float*>(ResolveRipTarget(pSetRot + 4, pSetRot + 8));
    out.camData.fovLock = reinterpret_cast<uint8_t*>(ResolveRipTarget(pSetFov + 2, pSetFov + 7));
    out.camData.fov = reinterpret_cast<float*>(ResolveRipTarget(pSetFov + 13, pSetFov + 17));

    if (!out.camData.interest || !out.camData.position || !out.camData.rotation || !out.camData.fov) {
        out.errorDetail = "Failed to resolve live CamData RIP-relative operands";
        return false;
    }

    out.pDscCtx = reinterpret_cast<int32_t*>(rva(0x1412C23F8ULL));
    out.pDscState = reinterpret_cast<int32_t*>(rva(0x140DAE930ULL));
    out.pDscArgCursor = reinterpret_cast<int32_t*>(rva(0x1412EE324ULL));
    out.pDscArgs = reinterpret_cast<int32_t*>(rva(0x1412C2404ULL));
    out.pFrameDelta = reinterpret_cast<float*>(rva(0x1412EE340ULL));
    out.pSpritesFlag = reinterpret_cast<uint32_t*>(rva(0x1417582DBULL));

    uintptr_t dofAddr = rva(0x141753410ULL);
    out.pDofModeFlag = reinterpret_cast<uint32_t*>(dofAddr);
    out.pDofNear = reinterpret_cast<float*>(dofAddr + 0x20);
    out.pDofRange = reinterpret_cast<float*>(dofAddr + 0x30);

    const uintptr_t kPerfBase = rva(0x14175F8ECULL);
    for (int i = 0; i < 6; ++i) {
        out.pPerformerPos[i] = reinterpret_cast<const float*>(kPerfBase + static_cast<uintptr_t>(i) * 0x8118ULL);
    }

    out.valid = true;
    return true;
}

} // namespace campro
