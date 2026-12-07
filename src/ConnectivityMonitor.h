#pragma once

#include "OfflineNoteStore.h"
#include "SyncClient.h"

#include <atomic>
#include <string>

class ConnectivityMonitor {
public:
    ConnectivityMonitor(std::string healthUrl, OfflineNoteStore& store, int pollMs = 500);
    void run();
    void stop();

private:
    bool probe() const;
    // SLICE-3: flush pending notes with bounded retry after reconnect.
    void flushWithRetry(const std::string& clientReconnectAt);

    std::string healthUrl_;
    OfflineNoteStore& store_;
    int pollMs_;
    std::atomic<bool> running_{true};
    SyncClient syncClient_;

    static constexpr int kRetryIntervalMs = 500;
    static constexpr int kRetryBudgetMs = 10000;
};
