#pragma once

#include "NoteChange.h"
#include <sqlite3.h>
#include <optional>
#include <string>
#include <vector>

class OfflineNoteStore {
public:
    explicit OfflineNoteStore(const std::string& databasePath);
    ~OfflineNoteStore();
    OfflineNoteStore(const OfflineNoteStore&) = delete;
    OfflineNoteStore& operator=(const OfflineNoteStore&) = delete;

    void enqueue(const NoteChange& note);
    std::vector<NoteChange> listPending() const;
    int pendingCount() const;
    void recordConnectivityEvent(const std::string& eventType,
                                 const std::string& observedAt,
                                 long long monotonicNanos);
    std::optional<std::string> lastReconnectTime() const;
    void markAcknowledged(const std::string& changeId);

private:
    sqlite3* db_ = nullptr;
    void execute(const char* sql) const;
};
