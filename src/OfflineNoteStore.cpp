#include "OfflineNoteStore.h"

#include <stdexcept>

namespace {
void check(int rc, sqlite3* db, const char* operation) {
    if (rc != SQLITE_OK && rc != SQLITE_DONE && rc != SQLITE_ROW) {
        throw std::runtime_error(std::string(operation) + ": " + sqlite3_errmsg(db));
    }
}
class Statement {
public:
    Statement(sqlite3* db, const char* sql) : db_(db) {
        check(sqlite3_prepare_v2(db, sql, -1, &stmt_, nullptr), db, "prepare SQL");
    }
    ~Statement() { sqlite3_finalize(stmt_); }
    sqlite3_stmt* get() const { return stmt_; }
private:
    sqlite3* db_;
    sqlite3_stmt* stmt_ = nullptr;
};
void bindText(sqlite3* db, sqlite3_stmt* stmt, int index, const std::string& value) {
    check(sqlite3_bind_text(stmt, index, value.c_str(), -1, SQLITE_TRANSIENT), db, "bind text");
}
std::string columnText(sqlite3_stmt* stmt, int index) {
    const auto* value = sqlite3_column_text(stmt, index);
    return value ? reinterpret_cast<const char*>(value) : "";
}
}

OfflineNoteStore::OfflineNoteStore(const std::string& databasePath) {
    const int rc = sqlite3_open(databasePath.c_str(), &db_);
    if (rc != SQLITE_OK) {
        const std::string message = db_ ? sqlite3_errmsg(db_) : "could not allocate SQLite connection";
        if (db_) sqlite3_close(db_);
        db_ = nullptr;
        throw std::runtime_error("open database: " + message);
    }
    execute("PRAGMA journal_mode=WAL;");
    execute("PRAGMA synchronous=FULL;");
    execute("CREATE TABLE IF NOT EXISTS pending_note_changes ("
            "change_id TEXT PRIMARY KEY, note_id TEXT NOT NULL, content TEXT NOT NULL, "
            "created_at TEXT NOT NULL, updated_at TEXT NOT NULL, status TEXT NOT NULL);");
    execute("CREATE INDEX IF NOT EXISTS idx_pending_status "
            "ON pending_note_changes(status, created_at);");
    execute("CREATE TABLE IF NOT EXISTS connectivity_events ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT, event_type TEXT NOT NULL, "
            "observed_at TEXT NOT NULL, monotonic_nanos INTEGER NOT NULL);");
    execute("CREATE TABLE IF NOT EXISTS sync_results ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT, "
            "change_id TEXT NOT NULL, "
            "client_reconnect_at TEXT NOT NULL, "
            "server_received_at TEXT NOT NULL, "
            "client_ack_at TEXT NOT NULL, "
            "latency_ms INTEGER NOT NULL, "
            "round_trip_ms INTEGER NOT NULL, "
            "within_qa3_budget INTEGER NOT NULL);");
}

OfflineNoteStore::~OfflineNoteStore() {
    if (db_) sqlite3_close(db_);
}

void OfflineNoteStore::execute(const char* sql) const {
    char* error = nullptr;
    const int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &error);
    if (rc != SQLITE_OK) {
        const std::string message = error ? error : sqlite3_errmsg(db_);
        sqlite3_free(error);
        throw std::runtime_error("execute SQL: " + message);
    }
}

void OfflineNoteStore::enqueue(const NoteChange& note) {
    Statement statement(db_, "INSERT INTO pending_note_changes "
        "(change_id,note_id,content,created_at,updated_at,status) VALUES(?,?,?,?,?,?);");
    auto* s = statement.get();
    bindText(db_, s, 1, note.changeId);
    bindText(db_, s, 2, note.noteId);
    bindText(db_, s, 3, note.content);
    bindText(db_, s, 4, note.createdAt);
    bindText(db_, s, 5, note.updatedAt);
    bindText(db_, s, 6, "PENDING");
    check(sqlite3_step(s), db_, "insert note");
}

std::vector<NoteChange> OfflineNoteStore::listPending() const {
    Statement statement(db_, "SELECT change_id,note_id,content,created_at,updated_at,status "
                             "FROM pending_note_changes WHERE status='PENDING' ORDER BY created_at;");
    std::vector<NoteChange> notes;
    int rc;
    while ((rc = sqlite3_step(statement.get())) == SQLITE_ROW) {
        auto* s = statement.get();
        notes.push_back({columnText(s, 0), columnText(s, 1), columnText(s, 2),
                         columnText(s, 3), columnText(s, 4), columnText(s, 5)});
    }
    check(rc, db_, "list pending notes");
    return notes;
}

int OfflineNoteStore::pendingCount() const {
    Statement statement(db_, "SELECT COUNT(*) FROM pending_note_changes WHERE status='PENDING';");
    const int rc = sqlite3_step(statement.get());
    check(rc, db_, "count pending notes");
    return sqlite3_column_int(statement.get(), 0);
}

void OfflineNoteStore::recordConnectivityEvent(const std::string& eventType,
        const std::string& observedAt, long long monotonicNanos) {
    Statement statement(db_, "INSERT INTO connectivity_events(event_type,observed_at,monotonic_nanos) "
                             "VALUES(?,?,?);");
    bindText(db_, statement.get(), 1, eventType);
    bindText(db_, statement.get(), 2, observedAt);
    check(sqlite3_bind_int64(statement.get(), 3, monotonicNanos), db_, "bind monotonic time");
    check(sqlite3_step(statement.get()), db_, "record connectivity event");
}

std::optional<std::string> OfflineNoteStore::lastReconnectTime() const {
    Statement statement(db_, "SELECT observed_at FROM connectivity_events "
                             "WHERE event_type='RECONNECTED' ORDER BY id DESC LIMIT 1;");
    const int rc = sqlite3_step(statement.get());
    if (rc == SQLITE_DONE) return std::nullopt;
    check(rc, db_, "read reconnect timestamp");
    return columnText(statement.get(), 0);
}

void OfflineNoteStore::markAcknowledged(const std::string& changeId) {
    Statement statement(db_, "UPDATE pending_note_changes SET status='SYNCED' WHERE change_id=?;");
    bindText(db_, statement.get(), 1, changeId);
    check(sqlite3_step(statement.get()), db_, "mark acknowledged");
}

void OfflineNoteStore::recordSyncResult(const std::string& changeId,
                                        const std::string& clientReconnectAt,
                                        const std::string& serverReceivedAt,
                                        const std::string& clientAckAt,
                                        long long latencyMs,
                                        long long roundTripMs,
                                        bool withinBudget) {
    Statement statement(db_,
        "INSERT INTO sync_results("
        "change_id, client_reconnect_at, server_received_at, client_ack_at, "
        "latency_ms, round_trip_ms, within_qa3_budget) VALUES(?,?,?,?,?,?,?);");
    auto* s = statement.get();
    bindText(db_, s, 1, changeId);
    bindText(db_, s, 2, clientReconnectAt);
    bindText(db_, s, 3, serverReceivedAt);
    bindText(db_, s, 4, clientAckAt);
    check(sqlite3_bind_int64(s, 5, latencyMs), db_, "bind latency");
    check(sqlite3_bind_int64(s, 6, roundTripMs), db_, "bind round trip");
    check(sqlite3_bind_int(s, 7, withinBudget ? 1 : 0), db_, "bind budget flag");
    check(sqlite3_step(s), db_, "record sync result");
}

int OfflineNoteStore::syncResultCount() const {
    Statement statement(db_, "SELECT COUNT(*) FROM sync_results;");
    const int rc = sqlite3_step(statement.get());
    check(rc, db_, "count sync results");
    return sqlite3_column_int(statement.get(), 0);
}
