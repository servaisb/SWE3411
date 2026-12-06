#include "NoteChange.h"
#include "OfflineNoteStore.h"

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>

namespace {
int passed = 0;
int failed = 0;

void check(bool condition, const std::string& message) {
    if (condition) {
        ++passed;
        std::cout << "[PASS] " << message << '\n';
    } else {
        ++failed;
        std::cerr << "[FAIL] " << message << '\n';
    }
}

template <typename Function>
void test(const std::string& name, Function function) {
    try {
        function();
    } catch (const std::exception& ex) {
        ++failed;
        std::cerr << "[FAIL] " << name << " (unexpected exception: "
                  << ex.what() << ")\n";
    } catch (...) {
        ++failed;
        std::cerr << "[FAIL] " << name << " (unknown exception)\n";
    }
}

void removeDatabaseFiles(const std::string& path) {
    std::remove(path.c_str());
    std::remove((path + "-wal").c_str());
    std::remove((path + "-shm").c_str());
}
}

int main() {
    const std::string dbPath = "quicknotes-test.db";
    removeDatabaseFiles(dbPath);

    std::cout << "Running QuickNotes SLICE-2 tests...\n\n";

    test("NoteChange preserves supplied note ID and content", [] {
        const NoteChange note = NoteChange::create("note-123", "Test content");
        check(note.noteId == "note-123", "note ID is preserved");
        check(note.content == "Test content", "content is preserved");
    });

    test("NoteChange generates a nonempty change ID", [] {
        const NoteChange note = NoteChange::create("note-1", "hello");
        check(!note.changeId.empty(), "change ID is not empty");
    });

    test("successive NoteChange objects have distinct IDs", [] {
        const NoteChange first = NoteChange::create("note-1", "same");
        const NoteChange second = NoteChange::create("note-1", "same");
        check(first.changeId != second.changeId, "successive change IDs differ");
    });

    test("NoteChange initializes matching UTC timestamps", [] {
        const NoteChange note = NoteChange::create("note-1", "hello");
        check(!note.createdAt.empty(), "createdAt is not empty");
        check(note.createdAt == note.updatedAt, "createdAt and updatedAt initially match");
        check(note.createdAt.size() == 24 && note.createdAt.back() == 'Z',
              "timestamp has UTC ISO-8601 millisecond format");
    });

    test("new OfflineNoteStore has no pending notes", [&] {
        OfflineNoteStore store(dbPath);
        check(store.pendingCount() == 0, "new store has zero pending notes");
        check(store.listPending().empty(), "new store returns an empty list");
    });

    test("enqueue stores a note and updates pending count", [&] {
        OfflineNoteStore store(dbPath);
        const NoteChange note = NoteChange::create("note-A", "First offline note");
        store.enqueue(note);
        check(store.pendingCount() == 1, "pending count becomes one");
        const auto notes = store.listPending();
        check(notes.size() == 1, "one note is returned");
        if (!notes.empty()) {
            check(notes[0].changeId == note.changeId, "stored change ID matches");
            check(notes[0].noteId == note.noteId, "stored note ID matches");
            check(notes[0].content == note.content, "stored content matches");
            check(notes[0].status == "PENDING", "stored status is PENDING");
            check(notes[0].createdAt == note.createdAt, "stored creation time matches");
            check(notes[0].updatedAt == note.updatedAt, "stored update time matches");
        }
    });

    test("multiple notes are retained", [&] {
        OfflineNoteStore store(dbPath);
        const int before = store.pendingCount();
        store.enqueue(NoteChange::create("note-B", "Second note"));
        store.enqueue(NoteChange::create("note-C", "Third note"));
        check(store.pendingCount() == before + 2, "pending count increases by two");
        check(store.listPending().size() == static_cast<std::size_t>(before + 2),
              "pending list contains both added notes");
    });

    test("acknowledged note is removed from pending results", [&] {
        OfflineNoteStore store(dbPath);
        const NoteChange note = NoteChange::create("note-D", "Acknowledge me");
        store.enqueue(note);
        const int before = store.pendingCount();
        store.markAcknowledged(note.changeId);
        check(store.pendingCount() == before - 1, "pending count decreases by one");
        bool found = false;
        for (const auto& item : store.listPending()) {
            if (item.changeId == note.changeId) found = true;
        }
        check(!found, "acknowledged note is absent from pending list");
    });

    test("lastReconnectTime is empty before a reconnect", [&] {
        OfflineNoteStore store(dbPath);
        check(!store.lastReconnectTime().has_value(), "no reconnect time initially");
    });

    test("lastReconnectTime returns the latest reconnect event", [&] {
        OfflineNoteStore store(dbPath);
        store.recordConnectivityEvent("DISCONNECTED", "2026-01-01T10:00:00.000Z", 100);
        store.recordConnectivityEvent("RECONNECTED", "2026-01-01T10:05:00.000Z", 200);
        store.recordConnectivityEvent("DISCONNECTED", "2026-01-01T10:10:00.000Z", 300);
        store.recordConnectivityEvent("RECONNECTED", "2026-01-01T10:15:00.000Z", 400);
        const auto reconnect = store.lastReconnectTime();
        check(reconnect.has_value(), "reconnect timestamp is present");
        if (reconnect) {
            check(*reconnect == "2026-01-01T10:15:00.000Z",
                  "most recent reconnect timestamp is returned");
        }
    });

    test("pending notes persist after closing and reopening the database", [&] {
        std::string expectedId;
        {
            OfflineNoteStore store(dbPath);
            const NoteChange note = NoteChange::create("persistent-note", "Survives reopening");
            expectedId = note.changeId;
            store.enqueue(note);
        }
        {
            OfflineNoteStore reopened(dbPath);
            bool found = false;
            for (const auto& note : reopened.listPending()) {
                if (note.changeId == expectedId && note.content == "Survives reopening") {
                    found = true;
                    break;
                }
            }
            check(found, "note remains after reopening the SQLite database");
        }
    });

    removeDatabaseFiles(dbPath);
    std::cout << "\nTest summary: " << passed << " passed, " << failed << " failed.\n";
    return failed == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
