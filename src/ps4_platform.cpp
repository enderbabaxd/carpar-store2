#include "ps4_platform.hpp"
#include <filesystem>
#include <mutex>

#ifdef __ORBIS__
#include <orbis/SysUtil.h>
#include <orbis/AppInstUtil.h>
#endif

namespace {
std::mutex g_toastMutex;
ps4_platform::ToastMessage g_activeToast;
} // namespace

namespace ps4_platform {

void init() {
    std::filesystem::create_directories(getDataDir() + "/cache");
    std::filesystem::create_directories(getDataDir() + "/downloads");
#ifdef __ORBIS__
    sceSysUtilSendSystemNotificationWithText(222, "CARPAR STORE başlatıldı.");
#endif
}

void shutdown() {}

void sendSystemNotification(const std::string& message) {
#ifdef __ORBIS__
    sceSysUtilSendSystemNotificationWithText(222, message.c_str());
#endif
    std::lock_guard<std::mutex> lock(g_toastMutex);
    g_activeToast.text = message;
    g_activeToast.remainingSec = 4.0;
}

bool installLocalPkg(const std::string& pkgPath, std::string& outError) {
    if (!std::filesystem::exists(pkgPath)) {
        outError = "PKG dosyası bulunamadı.";
        return false;
    }

#ifdef __ORBIS__
    if (sceAppInstUtilInitialize() < 0) {
        outError = "AppInstUtil başlatılamadı.";
        return false;
    }
    int res = sceAppInstUtilInstallTitle(pkgPath.c_str(), nullptr, nullptr);
    if (res < 0) {
        outError = "Kurulum hatası (kod: " + std::to_string(res) + ")";
        return false;
    }
    sendSystemNotification("Kurulum başlatıldı: " + std::filesystem::path(pkgPath).filename().string());
    return true;
#else
    (void)pkgPath;
    outError = "PKG kurulumu yalnızca gerçek PS4 ortamında desteklenir; PC önizlemesi kurulum yapmaz.";
    return false;
#endif
}

std::vector<LocalPkgEntry> scanLocalPkgs() {
    std::vector<LocalPkgEntry> list;
    std::vector<std::string> searchDirs = {
        getDataDir() + "/downloads"
#ifdef __ORBIS__
        , "/mnt/usb0"
        , "/mnt/usb1"
        , "/data/pkg"
#endif
    };

    for (const auto& dir : searchDirs) {
        std::error_code ec;
        if (!std::filesystem::exists(dir, ec)) continue;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (entry.is_regular_file(ec) && entry.path().extension() == ".pkg") {
                LocalPkgEntry item;
                item.name = entry.path().filename().string();
                item.fullPath = entry.path().string();
                item.sizeMb = static_cast<double>(entry.file_size(ec)) / (1024.0 * 1024.0);
                list.push_back(std::move(item));
            }
        }
    }
    return list;
}

int clearCoverCache() {
    int removed = 0;
    std::error_code ec;
    std::string cacheDir = getDataDir() + "/cache";
    if (!std::filesystem::exists(cacheDir, ec)) return 0;
    for (const auto& entry : std::filesystem::directory_iterator(cacheDir, ec)) {
        if (entry.is_regular_file(ec) && std::filesystem::remove(entry.path(), ec)) {
            ++removed;
        }
    }
    return removed;
}

std::string getDataDir() {
#ifdef __ORBIS__
    return "/data/carparstore";
#else
    return "./carparstore_data";
#endif
}

ToastMessage popOrGetActiveToast(double deltaSec) {
    std::lock_guard<std::mutex> lock(g_toastMutex);
    if (g_activeToast.remainingSec > 0.0) {
        g_activeToast.remainingSec -= deltaSec;
        if (g_activeToast.remainingSec < 0.0) {
            g_activeToast.remainingSec = 0.0;
        }
    }
    return g_activeToast;
}

} // namespace ps4_platform
