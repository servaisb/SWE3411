#pragma once

#include "OfflineNoteStore.h"
#include <atomic>
#include <string>
#include "SyncClient.h"

class ConnectivityMonitor {
public:
    ConnectivityMonitor(std::string healthUrl, OfflineNoteStore& store, int pollMs = 500);
    void run();
    void stop();
private:
    bool probe() const;
    std::string healthUrl_;
    OfflineNoteStore& store_;
    int pollMs_;
    std::atomic<bool> running_{true};
    SyncClient syncClient_;
};
