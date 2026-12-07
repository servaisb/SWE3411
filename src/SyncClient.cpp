#include "SyncClient.h"

#include "NoteChange.h"

#include <curl/curl.h>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

size_t receiveResponse(char* data, size_t size, size_t count, void* userData) {
    const size_t bytes = size * count;
    auto* response = static_cast<std::string*>(userData);
    response->append(data, bytes);
    return bytes;
}

std::string jsonEscape(const std::string& input) {
    std::string output;
    for (unsigned char c : input) {
        switch (c) {
            case '"':  output += "\\\""; break;
            case '\\': output += "\\\\"; break;
            case '\b': output += "\\b"; break;
            case '\f': output += "\\f"; break;
            case '\n': output += "\\n"; break;
            case '\r': output += "\\r"; break;
            case '\t': output += "\\t"; break;
            default:
                if (c < 0x20) {
                    const char hex[] = "0123456789abcdef";
                    output += "\\u00";
                    output += hex[c >> 4];
                    output += hex[c & 0x0f];
                } else {
                    output += static_cast<char>(c);
                }
        }
    }
    return output;
}

} // namespace

SyncClient::SyncClient(std::string serverUrl, OfflineNoteStore& store)
    : serverUrl_(std::move(serverUrl)), store_(store) {
    static const CURLcode initResult = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (initResult != CURLE_OK) {
        throw std::runtime_error("Could not initialize libcurl");
    }

    while (!serverUrl_.empty() && serverUrl_.back() == '/') {
        serverUrl_.pop_back();
    }
    if (serverUrl_.empty()) {
        throw std::invalid_argument("Server URL cannot be empty");
    }
}

SyncAttemptResult SyncClient::syncNote(
    const NoteChange& note,
    const std::optional<std::string>& clientReconnectAt
) {
    SyncAttemptResult result;
    result.changeId = note.changeId;

    CURL* curl = curl_easy_init();
    if (!curl) {
        std::cerr << "Could not initialize HTTP request\n";
        return result;
    }

    const std::string url = serverUrl_ + "/api/notes/sync";
    const std::string payload =
        "{"
        "\"change_id\":\"" + jsonEscape(note.changeId) + "\","
        "\"note_id\":\"" + jsonEscape(note.noteId) + "\","
        "\"content\":\"" + jsonEscape(note.content) + "\","
        "\"created_at\":\"" + jsonEscape(note.createdAt) + "\","
        "\"updated_at\":\"" + jsonEscape(note.updatedAt) + "\""
        "}";

    std::string response;
    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, static_cast<long>(payload.size()));
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receiveResponse);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 2000L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 5000L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    const CURLcode curlResult = curl_easy_perform(curl);
    long httpStatus = 0;
    if (curlResult == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpStatus);
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    result.clientAckAt = utcTimestamp();

    if (curlResult != CURLE_OK) {
        std::cerr << "Sync request failed: " << curl_easy_strerror(curlResult) << '\n';
        return result;
    }

    SyncAck ack;
    if ((httpStatus != 200 && httpStatus != 201) ||
        !parseSyncAcknowledgement(response, note.changeId, ack)) {
        std::cerr << "Server rejected synchronization for " << note.changeId
                  << " (HTTP " << httpStatus << ")\n";
        return result;
    }

    result.success = true;
    result.status = ack.status;
    result.serverReceivedAt = ack.serverReceivedAt;

    if (clientReconnectAt) {
        result.latencyMs = syncLatencyMs(*clientReconnectAt, result.serverReceivedAt);
        result.roundTripMs = roundTripMs(*clientReconnectAt, result.clientAckAt);
        if (result.latencyMs) {
            result.withinQa3Budget = meetsQa3Budget(*result.latencyMs);
            store_.recordSyncResult(
                note.changeId,
                *clientReconnectAt,
                result.serverReceivedAt,
                result.clientAckAt,
                *result.latencyMs,
                result.roundTripMs.value_or(-1),
                result.withinQa3Budget
            );
        }
    }

    return result;
}

std::vector<SyncAttemptResult> SyncClient::syncPendingDetailed(
    const std::optional<std::string>& clientReconnectAt
) {
    const auto notes = store_.listPending();
    std::vector<SyncAttemptResult> results;

    if (notes.empty()) {
        std::cout << "No pending notes to synchronize.\n";
        return results;
    }

    int synchronized = 0;
    for (const auto& note : notes) {
        std::cout << "Synchronizing note " << note.changeId << "...\n";
        SyncAttemptResult outcome = syncNote(note, clientReconnectAt);
        if (outcome.success) {
            store_.markAcknowledged(note.changeId);
            ++synchronized;
            std::cout << "Successfully synchronized: " << note.changeId
                      << " [" << outcome.status << "]\n";
            if (outcome.latencyMs) {
                std::cout << "  DB_Receive_Time: " << outcome.serverReceivedAt << '\n'
                          << "  Client_Reconnect_Time: "
                          << (clientReconnectAt ? *clientReconnectAt : "n/a") << '\n'
                          << "  Client_Ack_Time: " << outcome.clientAckAt << '\n'
                          << "  Sync latency (DB - reconnect): "
                          << *outcome.latencyMs << " ms\n"
                          << "  Round-trip (ack - reconnect): "
                          << outcome.roundTripMs.value_or(-1) << " ms\n"
                          << "  QA-3 <=10s: "
                          << (outcome.withinQa3Budget ? "PASS" : "FAIL") << '\n';
            }
        } else {
            std::cout << "Note remains in local pending queue: " << note.changeId << '\n';
        }
        results.push_back(std::move(outcome));
    }

    std::cout << "Synchronization complete: " << synchronized << "/" << notes.size()
              << " notes synchronized.\n";
    return results;
}

int SyncClient::syncPending(const std::optional<std::string>& clientReconnectAt) {
    const auto results = syncPendingDetailed(clientReconnectAt);
    int synchronized = 0;
    for (const auto& result : results) {
        if (result.success) ++synchronized;
    }
    return synchronized;
}
