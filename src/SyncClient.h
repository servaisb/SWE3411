#pragma once

#include "OfflineNoteStore.h"
#include "SyncMetrics.h"

#include <optional>
#include <string>
#include <vector>

struct SyncAttemptResult {
    std::string changeId;
    bool success = false;
    std::string status;
    std::string serverReceivedAt;
    std::string clientAckAt;
    std::optional<long long> latencyMs;
    std::optional<long long> roundTripMs;
    bool withinQa3Budget = false;
};

class SyncClient {
public:
    SyncClient(std::string serverUrl, OfflineNoteStore& store);

    // Flushes pending notes to INT-3. When clientReconnectAt is provided,
    // computes QA-3 latency and stores sync_results rows.
    int syncPending(const std::optional<std::string>& clientReconnectAt = std::nullopt);

    // Same as syncPending, but also returns per-note measurement details.
    std::vector<SyncAttemptResult> syncPendingDetailed(
        const std::optional<std::string>& clientReconnectAt = std::nullopt);

private:
    SyncAttemptResult syncNote(const NoteChange& note,
                               const std::optional<std::string>& clientReconnectAt);

    std::string serverUrl_;
    OfflineNoteStore& store_;
};
