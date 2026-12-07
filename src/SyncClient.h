#pragma once

#include "OfflineNoteStore.h"
#include <string>

class SyncClient {
public:
    SyncClient(std::string serverUrl, OfflineNoteStore& store);

    int syncPending();

private:
    bool syncNote(const NoteChange& note);

    std::string serverUrl_;
    OfflineNoteStore& store_;
};