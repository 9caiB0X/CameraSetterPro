#include "dsc_controller.hpp"

#include <algorithm>
#include <cstring>

namespace campro {

void DscController::EnqueueRaw(std::initializer_list<int32_t> args) {
    QueuedDscCommand cmd{};
    for (int32_t v : args) {
        if (cmd.count >= 8) break;
        cmd.options[cmd.count++] = v;
    }
    if (cmd.count <= 0) return;
    std::lock_guard<std::mutex> lock(mutex_);
    if (queue_.size() < 64) {
        queue_.push_back(cmd);
    }
}

void DscController::EnqueueWind(int32_t performer, int32_t strength) {
    EnqueueRaw({69, std::clamp(performer, 0, 5), 0, strength});
}

void DscController::EnqueueClothWet(int32_t performer, int32_t wetness) {
    EnqueueRaw({50, std::clamp(performer, 0, 5), wetness});
}

void DscController::EnqueueCharaSize(int32_t performer, int32_t sizeThousandths) {
    EnqueueRaw({59, std::clamp(performer, 0, 5), sizeThousandths});
}

void DscController::EnqueueToneTrans(int32_t rOff, int32_t gOff, int32_t bOff, int32_t rMul, int32_t gMul, int32_t bMul) {
    EnqueueRaw({53, rOff, gOff, bOff, rMul, gMul, bMul});
}

void DscController::EnqueueExpression(int32_t performer, int32_t expressionId) {
    EnqueueRaw({22, std::clamp(performer, 0, 5), expressionId, -1, -1});
}

void DscController::EnqueueLookCamera(int32_t performer, int32_t mode) {
    int p = std::clamp(performer, 0, 5);
    if (mode <= 0) {
        EnqueueRaw({23, p, 0, -1, -1, -1});
    } else if (mode == 1) {
        EnqueueRaw({23, p, 1, 0, 0, 30000});
    } else {
        EnqueueRaw({23, p, 1, 0, 30000, 30000});
    }
}

void DscController::ApplyFilters(const RuntimeFilters& filters, const GameAddresses& addr) {
    if (!addr.pDscArgCursor || !addr.pDscArgs) return;
    const int32_t cursor = *addr.pDscArgCursor;
    if (cursor < 0) return;
    int32_t* args = addr.pDscArgs + cursor;
    const int32_t opcode = args[0];

    if (filters.blockLyrics && opcode == 0x18) { // LYRIC
        if (args[1] != 0 || args[2] != -1) {
            args[1] = 0;
            args[2] = -1;
        }
    }

    if (filters.blockHandItems) {
        if (opcode == 0x2A) { // EDIT_ITEM
            args[1] = -1;
        } else if (opcode == 0x2F && args[3] != -1) { // HAND_ITEM
            args[3] = -1;
        } else if (opcode == 0x3D && args[3] != 0) { // ITEM_ANIM
            args[3] = 0;
        }
    }

    if (filters.blockNearClip && opcode == 0x31) { // NEAR_CLIP
        if (args[1] != -1 || args[2] != -1) {
            args[1] = -1;
            args[2] = -1;
        }
    }

    if (filters.blockCharaSize && opcode == 0x3B) { // CHARA_SIZE
        if (args[2] != 0) {
            args[2] = 0;
        }
    }

    if (filters.blockDof && opcode == 0x5F) { // DOF
        if (args[1] != -1 || args[2] != -1) {
            args[1] = 0;
            args[2] = -1;
            args[3] = -1;
        }
    }
}

void DscController::DrainQueuedOnGameThread(
    const GameAddresses& addr,
    DscExecFn origFn,
    void* ctx,
    float unk1,
    void* a3,
    void* a4,
    void* a5,
    int a6,
    int a7) {
    if (!origFn || !addr.pDscArgCursor || !addr.pDscArgs) return;

    std::vector<QueuedDscCommand> batch;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (queue_.empty()) return;
        batch.swap(queue_);
    }

    const int32_t savedCursor = *addr.pDscArgCursor;
    for (const QueuedDscCommand& cmd : batch) {
        if (cmd.count <= 0 || cmd.count > 8) continue;
        int32_t backup[8]{};
        std::memcpy(backup, addr.pDscArgs, static_cast<size_t>(cmd.count) * sizeof(int32_t));
        std::memcpy(addr.pDscArgs, cmd.options.data(), static_cast<size_t>(cmd.count) * sizeof(int32_t));
        *addr.pDscArgCursor = 0;

        origFn(ctx, unk1, a3, a4, a5, a6, a7);

        *addr.pDscArgCursor = savedCursor;
        std::memcpy(addr.pDscArgs, backup, static_cast<size_t>(cmd.count) * sizeof(int32_t));
    }
}

int DscController::PendingCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return static_cast<int>(queue_.size());
}

} // namespace campro
