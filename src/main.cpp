#include "ConnectivityMonitor.h"
#include "NoteChange.h"
#include "OfflineNoteStore.h"
#include "SyncClient.h"

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

static std::string databasePath() {
    const char* configured = std::getenv("QN_LOCAL_DB");
    return configured ? configured : "quicknotes-local.db";
}

static void usage() {
    std::cout << "QuickNotes SLICE-3\n"
              << "Commands:\n"
              << "  quicknotes add <note-id> <note-content>\n"
              << "  quicknotes list\n"
              << "  quicknotes status\n"
              << "  quicknotes sync <server-base-url>\n"
              << "  quicknotes watch <health-url> [poll-ms]\n"
              << "\n"
              << "Examples:\n"
              << "  quicknotes watch http://127.0.0.1:5000/api/health\n"
              << "  quicknotes sync http://127.0.0.1:5000\n";
}

int main(int argc, char* argv[]) {
    try {
        if (argc < 2) { usage(); return 1; }
        const std::string command = argv[1];
        OfflineNoteStore store(databasePath());

        if (command == "add") {
            if (argc < 4) { usage(); return 1; }
            std::ostringstream content;
            for (int i = 3; i < argc; ++i) {
                if (i > 3) content << ' ';
                content << argv[i];
            }
            const auto note = NoteChange::create(argv[2], content.str());
            store.enqueue(note);
            std::cout << "Saved locally: " << note.changeId << "\n"
                      << "Status: Offline / Queued (local save is not server acknowledgement)\n"
                      << "Created at: " << note.createdAt << '\n';
        } else if (command == "list") {
            const auto notes = store.listPending();
            if (notes.empty()) std::cout << "No pending note changes.\n";
            for (const auto& note : notes) {
                std::cout << note.changeId << " | note=" << note.noteId
                          << " | updated=" << note.updatedAt << " | " << note.content << '\n';
            }
        } else if (command == "status") {
            const auto reconnect = store.lastReconnectTime();
            std::cout << "Pending local changes: " << store.pendingCount() << '\n'
                      << "Recorded sync results: " << store.syncResultCount() << '\n'
                      << "Last reconnect timestamp: "
                      << (reconnect ? *reconnect : "Not recorded") << '\n'
                      << "Status: local pending state is separate from server synchronization status.\n";
        } else if (command == "sync") {
            if (argc < 3) { usage(); return 1; }
            SyncClient client(argv[2], store);
            const auto reconnect = store.lastReconnectTime();
            client.syncPending(reconnect);
        } else if (command == "watch") {
            if (argc < 3) { usage(); return 1; }
            const int pollMs = argc >= 4 ? std::stoi(argv[3]) : 500;
            ConnectivityMonitor monitor(argv[2], store, pollMs);
            monitor.run();
        } else {
            usage();
            return 1;
        }
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << '\n';
        return 2;
    }
    return 0;
}
