#pragma once
#include <string>
#include <vector>

namespace ps4_platform {

struct ToastMessage {
    std::string text;
    double remainingSec = 0.0;
};

struct LocalPkgEntry {
    std::string name;
    std::string fullPath;
    double sizeMb = 0.0;
};

void init();
void shutdown();

// PS4'te sol üst köşedeki resmi sistem bildirimini tetikler.
void sendSystemNotification(const std::string& message);

// İndirilen veya USB'deki .pkg dosyasını PS4 AppInstUtil üzerinden kurmayı dener.
bool installLocalPkg(const std::string& pkgPath, std::string& outError);

// Dahili Dosya Yöneticisi için .pkg dosyalarını tarar.
std::vector<LocalPkgEntry> scanLocalPkgs();

// Kapak önbelleğini temizler ve silinen dosya sayısını döndürür.
int clearCoverCache();

// Uygulama veri/önbellek dizinini döndürür.
std::string getDataDir();

// PC önizleme modunda aktif toast bildirimini döndürür.
ToastMessage popOrGetActiveToast(double deltaSec);

} // namespace ps4_platform
