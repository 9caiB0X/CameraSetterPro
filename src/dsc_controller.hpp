#pragma once

#include "camera_state.hpp"
#include "game_addresses.hpp"

#include <array>
#include <cstdint>
#include <mutex>
#include <vector>

namespace campro {

struct QueuedDscCommand {
    int32_t count = 0;
    std::array<int32_t, 8> options{};
};

class DscController {
public:
    void EnqueueRaw(std::initializer_list<int32_t> args);
    void EnqueueWind(int32_t performer, int32_t strength);
    void EnqueueClothWet(int32_t performer, int32_t wetness);
    void EnqueueCharaSize(int32_t performer, int32_t sizeThousandths);
    void EnqueueToneTrans(int32_t rOff, int32_t gOff, int32_t bOff, int32_t rMul, int32_t gMul, int32_t bMul);
    void EnqueueExpression(int32_t performer, int32_t expressionId);
    void EnqueueLookCamera(int32_t performer, int32_t mode); // 0=Off, 1=Eye, 2=Eye+Face

    // Applies active DSC rejection filters (returns true if args were modified)
    static void ApplyFilters(const RuntimeFilters& filters, const GameAddresses& addr);

    // Must run on the DscExec thread inside DscHook when PV context & state are active.
    using DscExecFn = bool(__fastcall*)(void* ctx, float unk1, void* a3, void* a4, void* a5, int a6, int a7);
    void DrainQueuedOnGameThread(
        const GameAddresses& addr,
        DscExecFn origFn,
        void* ctx,
        float unk1,
        void* a3,
        void* a4,
        void* a5,
        int a6,
        int a7);

    int PendingCount() const;

private:
    mutable std::mutex mutex_;
    std::vector<QueuedDscCommand> queue_;
};

} // namespace campro
