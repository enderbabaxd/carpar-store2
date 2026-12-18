#include "network.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <string>

namespace {
std::mutex g_cfgMutex;
NetworkConfig g_netConfig;

bool isHttpUrl(const std::string& url) {
    if (url.size() < 7) return false;
    std::string scheme = url.substr(0, std::min<std::size_t>(8, url.size()));
    std::transform(scheme.begin(), scheme.end(), scheme.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return scheme.rfind("http://", 0) == 0 || scheme.rfind("https://", 0) == 0;
}

void restrictToHttpProtocols(CURL* curl) {
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
#else
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
#endif
}

size_t writeToStringCb(void* contents, size_t size, size_t nmemb, void* userp) {
    const size_t bytes = size * nmemb;
    auto* str = static_cast<std::string*>(userp);
    str->append(static_cast<const char*>(contents), bytes);
    return bytes;
}

size_t writeToFileCb(void* ptr, size_t size, size_t nmemb, void* stream) {
    return std::fwrite(ptr, size, nmemb, static_cast<FILE*>(stream));
}

int xferProgressCb(void* clientp,
                   curl_off_t dltotal,
                   curl_off_t dlnow,
                   curl_off_t,
                   curl_off_t) {
    auto* progress = static_cast<DownloadProgress*>(clientp);
    if (progress->cancelRequested.load()) return 1;

    const curl_off_t offset = static_cast<curl_off_t>(progress->resumedBytes.load());
    const curl_off_t current = offset + dlnow;
    progress->bytesDownloaded.store(static_cast<long long>(current));

    if (dltotal > 0) {
        const curl_off_t total = offset + dltotal;
        progress->totalBytes.store(static_cast<long long>(total));
        if (total > 0) {
            const double pct = static_cast<double>(current) * 100.0 /
                               static_cast<double>(total);
            progress->percent.store(std::max(0.0, std::min(100.0, pct)));
        }
    }
    return 0;
}

struct TransferResult {
    CURLcode code = CURLE_FAILED_INIT;
    long httpCode = 0;
    double speedBytesPerSecond = 0.0;
};

TransferResult transferToPart(const std::string& url,
                               const std::string& partPath,
                               DownloadProgress& progress,
                               curl_off_t resumeOffset,
                               const NetworkConfig& cfg) {
    TransferResult result;
    FILE* fp = std::fopen(partPath.c_str(), resumeOffset > 0 ? "ab" : "wb");
    if (!fp) return result;

    CURL* curl = curl_easy_init();
    if (!curl) {
        std::fclose(fp);
        return result;
    }

    progress.resumedBytes.store(static_cast<long long>(resumeOffset));
    progress.bytesDownloaded.store(static_cast<long long>(resumeOffset));

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    restrictToHttpProtocols(curl);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 20L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 30L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 0L);
    const long safeBufferSize = std::max(16384L, std::min(cfg.bufferSizeBytes, 524288L));
    curl_easy_setopt(curl, CURLOPT_BUFFERSIZE, safeBufferSize);
    curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);
    curl_easy_setopt(curl, CURLOPT_TCP_NODELAY, cfg.tcpNoDelay ? 1L : 0L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeToFileCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, fp);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, xferProgressCb);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &progress);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "CarparStore-PS4/2.0");
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);

    if (resumeOffset > 0) {
        curl_easy_setopt(curl, CURLOPT_RESUME_FROM_LARGE, resumeOffset);
    }

    result.code = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &result.httpCode);
#if LIBCURL_VERSION_NUM >= 0x073700
    curl_off_t speedBytes = 0;
    curl_easy_getinfo(curl, CURLINFO_SPEED_DOWNLOAD_T, &speedBytes);
    result.speedBytesPerSecond = static_cast<double>(speedBytes);
#else
    curl_easy_getinfo(curl, CURLINFO_SPEED_DOWNLOAD, &result.speedBytesPerSecond);
#endif
    curl_easy_cleanup(curl);
    std::fflush(fp);
    std::fclose(fp);
    return result;
}
} // namespace

void NetworkClient::globalInit() {
    curl_global_init(CURL_GLOBAL_DEFAULT);
}

void NetworkClient::globalCleanup() {
    curl_global_cleanup();
}

void NetworkClient::setConfig(const NetworkConfig& cfg) {
    std::lock_guard<std::mutex> lock(g_cfgMutex);
    g_netConfig = cfg;
}

NetworkConfig NetworkClient::getConfig() {
    std::lock_guard<std::mutex> lock(g_cfgMutex);
    return g_netConfig;
}

bool NetworkClient::fetchToString(const std::string& url,
                                  std::string& outBody,
                                  long timeoutSec) {
    if (!isHttpUrl(url)) return false;

    CURL* curl = curl_easy_init();
    if (!curl) return false;

    outBody.clear();
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    restrictToHttpProtocols(curl);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, timeoutSec);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, timeoutSec);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeToStringCb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &outBody);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "CarparStore-PS4/2.0");
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);

    const CURLcode res = curl_easy_perform(curl);
    long httpCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK || httpCode < 200 || httpCode >= 300) {
        outBody.clear();
        return false;
    }
    return true;
}

bool NetworkClient::downloadFile(const std::string& url,
                                 const std::string& destPath,
                                 DownloadProgress& progress) {
    progress.active.store(true);
    progress.cancelRequested.store(false);
    progress.percent.store(0.0);
    progress.speedMbps.store(0.0);
    progress.bytesDownloaded.store(0);
    progress.totalBytes.store(0);
    progress.resumedBytes.store(0);

    if (!isHttpUrl(url) || destPath.empty()) {
        progress.active.store(false);
        return false;
    }

    const std::filesystem::path destination(destPath);
    const std::filesystem::path parent = destination.parent_path();
    std::error_code fsError;
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, fsError);
        if (fsError) {
            progress.active.store(false);
            return false;
        }
    }

    const std::string partPath = destPath + ".part";
    curl_off_t resumeOffset = 0;
    if (std::filesystem::exists(partPath, fsError) && !fsError) {
        const auto partSize = std::filesystem::file_size(partPath, fsError);
        if (!fsError) resumeOffset = static_cast<curl_off_t>(partSize);
    }

    const NetworkConfig cfg = getConfig();
    TransferResult transfer = transferToPart(url, partPath, progress, resumeOffset, cfg);

    // A server may ignore Range and reply with a full HTTP 200 response.
    // Never append that full response to a partial file: discard the part and retry cleanly.
    const bool rangeRejected = resumeOffset > 0 &&
        (transfer.code == CURLE_RANGE_ERROR || transfer.httpCode == 200);
    if (rangeRejected) {
        // HTTP 200 means the server ignored Range. Since this attempt opened
        // the existing part in append mode, even a cancelled transfer may
        // have appended bytes from the beginning of the file. That part is
        // no longer resumable and must be discarded.
        std::remove(partPath.c_str());
        if (!progress.cancelRequested.load()) {
            progress.percent.store(0.0);
            progress.bytesDownloaded.store(0);
            progress.totalBytes.store(0);
            progress.resumedBytes.store(0);
            transfer = transferToPart(url, partPath, progress, 0, cfg);
        }
    }

    progress.speedMbps.store((transfer.speedBytesPerSecond * 8.0) / 1000000.0);

    const bool cancelled = progress.cancelRequested.load();
    const bool successfulHttp = transfer.httpCode >= 200 && transfer.httpCode < 300 &&
        (resumeOffset == 0 || rangeRejected || transfer.httpCode == 206);
    const bool ok = !cancelled && transfer.code == CURLE_OK && successfulHttp;

    if (ok) {
        std::error_code renameError;
        std::filesystem::rename(partPath, destPath, renameError);
        if (renameError) {
            progress.active.store(false);
            return false;
        }
        progress.percent.store(100.0);
        progress.totalBytes.store(progress.bytesDownloaded.load());
    }

    progress.active.store(false);
    return ok;
}
