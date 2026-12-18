#pragma once

#include <atomic>
#include <cstddef>
#include <string>

struct DownloadProgress {
    std::atomic<double> percent{0.0};
    std::atomic<double> speedMbps{0.0};
    std::atomic<long long> bytesDownloaded{0};
    std::atomic<long long> totalBytes{0};
    std::atomic<long long> resumedBytes{0};
    std::atomic<bool> active{false};
    std::atomic<bool> cancelRequested{false};
};

struct NetworkConfig {
    long bufferSizeBytes = 262144L;
    bool tcpNoDelay = true;
};

class NetworkClient {
public:
    static void globalInit();
    static void globalCleanup();

    static void setConfig(const NetworkConfig& cfg);
    static NetworkConfig getConfig();

    // Fetch a small HTTP(S) resource (for example, a JSON catalogue).
    static bool fetchToString(const std::string& url,
                              std::string& outBody,
                              long timeoutSec = 15);

    // Download to a temporary .part file; use HTTP Range only when supported.
    // The final destination is published only after a successful transfer.
    static bool downloadFile(const std::string& url,
                             const std::string& destPath,
                             DownloadProgress& progress);
};
