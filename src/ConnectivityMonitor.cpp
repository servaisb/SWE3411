#include "ConnectivityMonitor.h"

#include <curl/curl.h>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
size_t discardResponse(char*, size_t size, size_t count, void*) { return size * count; }
long long monotonicNanos() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
}

std::string getServerBaseUrl(const std::string& healthUrl) {
    const std::string suffix = "/api/health";
    if (healthUrl.size() >= suffix.size() &&
        healthUrl.compare(healthUrl.size() - suffix.size(), suffix.size(), suffix) == 0) {
        return healthUrl.substr(0, healthUrl.size() - suffix.size());
    }
    throw std::invalid_argument("Health URL must end in /api/health");
}

ConnectivityMonitor::ConnectivityMonitor(
    std::string healthUrl,
    OfflineNoteStore& store,
    int pollMs
)
    : healthUrl_(std::move(healthUrl)),
      store_(store),
      pollMs_(pollMs),
      syncClient_(getServerBaseUrl(healthUrl_), store_) {
    if (pollMs_ <= 0) {
        throw std::invalid_argument("poll interval must be greater than zero");
    }
}

bool ConnectivityMonitor::probe() const {
    CURL* curl = curl_easy_init();
    if (!curl) return false;
    long status = 0;
    curl_easy_setopt(curl, CURLOPT_URL, healthUrl_.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 300L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 450L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, discardResponse);
    const CURLcode result = curl_easy_perform(curl);
    if (result == CURLE_OK) curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    curl_easy_cleanup(curl);
    return result == CURLE_OK && status >= 200 && status < 300;
}

void ConnectivityMonitor::flushWithRetry(const std::string& clientReconnectAt) {
    const auto started = std::chrono::steady_clock::now();
    int attempt = 0;

    while (running_) {
        ++attempt;
        std::cout << "Sync attempt " << attempt
                  << " (reconnect @ " << clientReconnectAt << ")\n";

        syncClient_.syncPending(clientReconnectAt);

        if (store_.pendingCount() == 0) {
            std::cout << "All pending notes acknowledged by server.\n";
            return;
        }

        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started).count();
        if (elapsedMs >= kRetryBudgetMs) {
            std::cout << "Retry budget exhausted (" << kRetryBudgetMs
                      << " ms). Pending notes remain queued: "
                      << store_.pendingCount() << '\n';
            return;
        }

        std::cout << "Pending notes remain (" << store_.pendingCount()
                  << "); retrying in " << kRetryIntervalMs << " ms...\n";

        const int slices = std::max(1, kRetryIntervalMs / 50);
        for (int i = 0; i < slices && running_; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
}

void ConnectivityMonitor::run() {
    std::cout << "Monitoring " << healthUrl_ << " every " << pollMs_
              << "ms. Press Ctrl+C to stop.\n";
    bool initialized = false;
    bool lastOnline = false;

    while (running_) {
        const bool online = probe();
        const auto observedAt = utcTimestamp();
        const auto tick = monotonicNanos();
        try {
            if (!initialized) {
                initialized = true;
                lastOnline = online;
                store_.recordConnectivityEvent(
                    online ? "ONLINE_AT_START" : "OFFLINE_AT_START",
                    observedAt,
                    tick
                );

                if (online) {
                    std::cout << "Server available. Starting synchronization...\n";
                    flushWithRetry(observedAt);
                }
                std::cout << (online ? "Online\n"
                                     : "Offline; local changes remain on this device\n");
            } else if (online && !lastOnline) {
                store_.recordConnectivityEvent("RECONNECTED", observedAt, tick);
                std::cout << "Connection restored at " << observedAt
                          << ". Synchronizing pending notes...\n";
                flushWithRetry(observedAt);
                std::cout << "Reconnected sync finished (pending changes: "
                          << store_.pendingCount() << ")\n";
            } else if (!online && lastOnline) {
                store_.recordConnectivityEvent("DISCONNECTED", observedAt, tick);
                std::cout << "Offline at " << observedAt
                          << "; local changes are retained\n";
            }
            lastOnline = online;
        } catch (const std::exception& ex) {
            std::cerr << "Could not process connectivity event: " << ex.what() << '\n';
        }

        const int slices = std::max(1, pollMs_ / 50);
        for (int i = 0; i < slices && running_; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
}

void ConnectivityMonitor::stop() { running_ = false; }
