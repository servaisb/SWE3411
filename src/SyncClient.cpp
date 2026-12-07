
#include "SyncClient.h"

#include <curl/curl.h>
#include <stdexcept>
#include <string>
#include <regex>
#include <iostream>

namespace {

size_t receiveResponse(char* data, size_t size,
                       size_t count, void* userData) {
    const size_t bytes = size * count;
    auto* response = static_cast<std::string*>(userData);
    response->append(data, bytes);
    return bytes;
}

// Escape strings before inserting them into JSON.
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



bool responseHasSuccessfulSync(
    const std::string& response,
    const std::string& changeId
) {
    const bool success =
        response.find("\"success\": true") != std::string::npos ||
        response.find("\"success\":true") != std::string::npos;

    const bool synced =
        response.find("\"status\": \"SYNCED\"") != std::string::npos ||
        response.find("\"status\":\"SYNCED\"") != std::string::npos;

    const bool alreadySynced =
        response.find("\"status\": \"ALREADY_SYNCED\"") != std::string::npos ||
        response.find("\"status\":\"ALREADY_SYNCED\"") != std::string::npos;

    const bool hasReceipt =
        response.find("\"server_received_at\"") != std::string::npos;

    const std::string expectedId =
        "\"change_id\": \"" + changeId + "\"";

    const std::string expectedIdNoSpaces =
        "\"change_id\":\"" + changeId + "\"";

    const bool matchingId =
        response.find(expectedId) != std::string::npos ||
        response.find(expectedIdNoSpaces) != std::string::npos;

    return success &&
           (synced || alreadySynced) &&
           hasReceipt &&
           matchingId;
}



} // namespace

SyncClient::SyncClient(std::string serverUrl,
                       OfflineNoteStore& store)
    : serverUrl_(std::move(serverUrl)),
      store_(store) {

    static const CURLcode initResult =
        curl_global_init(CURL_GLOBAL_DEFAULT);

    if (initResult != CURLE_OK) {
        throw std::runtime_error("Could not initialize libcurl");
    }

    // Remove trailing slashes.
    while (!serverUrl_.empty() && serverUrl_.back() == '/') {
        serverUrl_.pop_back();
    }

    if (serverUrl_.empty()) {
        throw std::invalid_argument("Server URL cannot be empty");
    }
}

bool SyncClient::syncNote(const NoteChange& note) {
    CURL* curl = curl_easy_init();

    if (!curl) {
        std::cerr << "Could not initialize HTTP request\n";
        return false;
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
    headers = curl_slist_append(
        headers, "Content-Type: application/json");

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, payload.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE,
                     static_cast<long>(payload.size()));

    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, receiveResponse);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);

    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 2000L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 5000L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    const CURLcode result = curl_easy_perform(curl);

    long httpStatus = 0;

    if (result == CURLE_OK) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpStatus);
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (result != CURLE_OK) {
        std::cerr << "Sync request failed: "
                  << curl_easy_strerror(result) << '\n';
        return false;
    }

    if ((httpStatus != 200 && httpStatus != 201) ||
        !responseHasSuccessfulSync(response, note.changeId)) {

        std::cerr << "Server rejected synchronization for "
                  << note.changeId
                  << " (HTTP " << httpStatus << ")\n";

        return false;
    }

    return true;
}

int SyncClient::syncPending() {
    const auto notes = store_.listPending();

    if (notes.empty()) {
        std::cout << "No pending notes to synchronize.\n";
        return 0;
    }

    int synchronized = 0;

    for (const auto& note : notes) {
        std::cout << "Synchronizing note "
                  << note.changeId << "...\n";

        if (syncNote(note)) {
            store_.markAcknowledged(note.changeId);

            ++synchronized;

            std::cout << "Successfully synchronized: "
                      << note.changeId << '\n';
        } else {
            std::cout << "Note remains in local pending queue: "
                      << note.changeId << '\n';
        }
    }

    std::cout << "Synchronization complete: "
              << synchronized << "/" << notes.size()
              << " notes synchronized.\n";

    return synchronized;
}
