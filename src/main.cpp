#include "catalog.hpp"
#include "network.hpp"
#include "ps4_platform.hpp"

#include <SDL.h>
#include <SDL_image.h>
#include <SDL_ttf.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace {

constexpr int SCREEN_W = 1920;
constexpr int SCREEN_H = 1080;
constexpr int GRID_COLS = 5;
constexpr int CARD_W = 310;
constexpr int CARD_H = 380;
constexpr int CARD_GAP = 36;
constexpr double PI = 3.14159265358979323846;

struct Particle {
    float x, y, z;
    float vx, vy;
    float radius;
    Uint8 alpha;
};

struct CoverCacheEntry {
    SDL_Texture* texture = nullptr;
    bool requested = false;
};

struct IntroAudioState {
    double phase1 = 0.0;
    double phase2 = 0.0;
    double phase3 = 0.0;
    double elapsed = 0.0;
    double duration = 3.2;
    bool active = true;
};

void introAudioCallback(void* userdata, Uint8* stream, int len) {
    auto* st = static_cast<IntroAudioState*>(userdata);
    auto* out = reinterpret_cast<Sint16*>(stream);
    int samples = len / static_cast<int>(sizeof(Sint16));

    if (!st->active || st->elapsed >= st->duration) {
        std::fill(out, out + samples, 0);
        st->active = false;
        return;
    }

    constexpr double sampleRate = 44100.0;
    for (int i = 0; i < samples; ++i) {
        double t = st->elapsed;
        double env = 1.0;
        if (t < 0.4) env = t / 0.4;
        else if (t > st->duration - 0.8) env = std::max(0.0, (st->duration - t) / 0.8);

        // Derin sinematik bas (55 Hz -> 65 Hz) + parlak harmonik akor
        double freq1 = 55.0 + 10.0 * std::min(1.0, t / 1.5);
        double freq2 = 220.0;
        double freq3 = 329.63; // E4

        st->phase1 += 2.0 * PI * freq1 / sampleRate;
        st->phase2 += 2.0 * PI * freq2 / sampleRate;
        st->phase3 += 2.0 * PI * freq3 / sampleRate;

        double wave = 0.55 * std::sin(st->phase1)
                    + 0.25 * std::sin(st->phase2) * std::min(1.0, t / 1.2)
                    + 0.20 * std::sin(st->phase3) * std::max(0.0, (t - 0.6) / 1.0);

        out[i] = static_cast<Sint16>(wave * env * 9000.0);
        st->elapsed += 1.0 / sampleRate;
    }
}

std::string sanitizeFilename(const std::string& id) {
    std::string out;
    for (char c : id) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-') {
            out.push_back(c);
        } else {
            out.push_back('_');
        }
    }
    return out.empty() ? "item" : out;
}

void drawFilledRect(SDL_Renderer* r, int x, int y, int w, int h, SDL_Color col) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, col.r, col.g, col.b, col.a);
    SDL_Rect rc{x, y, w, h};
    SDL_RenderFillRect(r, &rc);
}

void drawOutlineRect(SDL_Renderer* r, int x, int y, int w, int h, SDL_Color col, int thickness = 2) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, col.r, col.g, col.b, col.a);
    for (int i = 0; i < thickness; ++i) {
        SDL_Rect rc{x - i, y - i, w + i * 2, h + i * 2};
        SDL_RenderDrawRect(r, &rc);
    }
}

void drawText(SDL_Renderer* r, TTF_Font* font, const std::string& text,
              int x, int y, SDL_Color col, int maxWidth = 0) {
    if (!font || text.empty()) return;
    SDL_Surface* surf = maxWidth > 0
        ? TTF_RenderUTF8_Blended_Wrapped(font, text.c_str(), col, static_cast<Uint32>(maxWidth))
        : TTF_RenderUTF8_Blended(font, text.c_str(), col);
    if (!surf) return;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(r, surf);
    if (tex) {
        SDL_Rect dst{x, y, surf->w, surf->h};
        SDL_RenderCopy(r, tex, nullptr, &dst);
        SDL_DestroyTexture(tex);
    }
    SDL_FreeSurface(surf);
}

TTF_Font* loadFirstAvailableFont(int size) {
    const char* candidates[] = {
#ifdef __ORBIS__
        "/app0/assets/font.ttf",
        "/data/carparstore/font.ttf",
#endif
        "assets/font.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
    };
    for (const char* path : candidates) {
        if (std::filesystem::exists(path)) {
            if (TTF_Font* f = TTF_OpenFont(path, size)) return f;
        }
    }
    return nullptr;
}

std::string formatBufferLabel(long bytes) {
    if (bytes >= 1048576L) return "1 MB (Maksimum)";
    if (bytes >= 524288L) return "512 KB (Hızlı)";
    if (bytes >= 262144L) return "256 KB (Dengeli)";
    return "128 KB (Standart)";
}

} // namespace

int main(int argc, char* argv[]) {
    (void)argc;
    (void)argv;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) < 0) return 1;
    IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);
    TTF_Init();
    NetworkClient::globalInit();
    ps4_platform::init();

    // Sinematik açılış sesi için SDL ses cihazı
    IntroAudioState introAudio;
    SDL_AudioSpec want{}, have{};
    want.freq = 44100;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 1024;
    want.callback = introAudioCallback;
    want.userdata = &introAudio;
    SDL_AudioDeviceID audioDev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (audioDev != 0) SDL_PauseAudioDevice(audioDev, 0);

    // Bağlı PS4 DualShock 4 / DualSense kollarını otomatik aç
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i)) SDL_GameControllerOpen(i);
    }

    SDL_Window* window = SDL_CreateWindow(
        "CARPAR STORE - PS4 Mağaza",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        SCREEN_W, SCREEN_H,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE
    );
    SDL_Renderer* renderer = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );
    SDL_RenderSetLogicalSize(renderer, SCREEN_W, SCREEN_H);

    TTF_Font* fontHero  = loadFirstAvailableFont(72);
    TTF_Font* fontTitle = loadFirstAvailableFont(44);
    TTF_Font* fontLarge = loadFirstAvailableFont(28);
    TTF_Font* fontMed   = loadFirstAvailableFont(21);
    TTF_Font* fontSmall = loadFirstAvailableFont(17);

    Catalog catalog;
    if (!catalog.loadFromFile("catalog.json")) {
        catalog.loadFromFile(ps4_platform::getDataDir() + "/catalog.json");
    }

    std::vector<std::string> tabs = catalog.categories();
    tabs.push_back("Araçlar & Ayarlar");

    // 3D derinlikli partikül yıldız alanı
    std::vector<Particle> particles(110);
    std::mt19937 rng(42);
    std::uniform_real_distribution<float> distX(-1.0f, 1.0f);
    std::uniform_real_distribution<float> distZ(0.2f, 1.0f);
    std::uniform_real_distribution<float> distV(-20.0f, 20.0f);
    for (auto& p : particles) {
        p.x = (distX(rng) + 1.0f) * 0.5f * SCREEN_W;
        p.y = (distX(rng) + 1.0f) * 0.5f * SCREEN_H;
        p.z = distZ(rng);
        p.vx = distV(rng);
        p.vy = distV(rng) - 8.0f;
        p.radius = 1.5f + p.z * 3.5f;
        p.alpha = static_cast<Uint8>(50 + p.z * 110);
    }

    bool running = true;
    double introElapsed = 0.0;
    constexpr double introDuration = 3.2;

    size_t selectedTabIdx = 0;
    int selectedItemIdx = 0;
    int scrollRow = 0;
    bool searchMode = false;
    std::string searchQuery;
    bool detailOpen = false;

    // Kol ile yazmak için sanal klavye (4x10 düzen)
    const std::vector<std::string> vkbKeys = {
        "1","2","3","4","5","6","7","8","9","0",
        "Q","W","E","R","T","Y","U","I","O","P",
        "A","S","D","F","G","H","J","K","L","SIL",
        "Z","X","C","V","B","N","M","BOSLUK","TEMIZLE","TAMAM"
    };
    int vkbIdx = 0;

    int toolsRow = 0;
    const long bufferOptions[] = {131072L, 262144L, 524288L, 1048576L};
    int bufferIdx = 1;
    std::vector<ps4_platform::LocalPkgEntry> localPkgs = ps4_platform::scanLocalPkgs();

    DownloadProgress dlProgress;
    std::thread dlThread;
    std::vector<std::thread> coverThreads;
    std::mutex cacheMutex;
    std::unordered_map<std::string, CoverCacheEntry> coverCache;

    auto startCoverFetch = [&](const StoreItem* item) {
        if (!item || item->coverUrl.empty()) return;
        std::lock_guard<std::mutex> lock(cacheMutex);
        auto& entry = coverCache[item->id];
        if (entry.requested) return;
        entry.requested = true;

        std::string cachePath = ps4_platform::getDataDir() + "/cache/" + sanitizeFilename(item->id) + ".img";
        std::string url = item->coverUrl;
        // Keep worker ownership in the application so shutdown can join every
        // network task before curl/SDL resources are released.
        coverThreads.emplace_back([url, cachePath]() {
            if (!std::filesystem::exists(cachePath)) {
                DownloadProgress dummy;
                NetworkClient::downloadFile(url, cachePath, dummy);
            }
        });
    };

    auto getCoverTexture = [&](const StoreItem* item) -> SDL_Texture* {
        if (!item) return nullptr;
        std::lock_guard<std::mutex> lock(cacheMutex);
        auto it = coverCache.find(item->id);
        if (it != coverCache.end() && it->second.texture) {
            return it->second.texture;
        }
        std::string cachePath = ps4_platform::getDataDir() + "/cache/" + sanitizeFilename(item->id) + ".img";
        if (std::filesystem::exists(cachePath)) {
            if (SDL_Surface* s = IMG_Load(cachePath.c_str())) {
                SDL_Texture* t = SDL_CreateTextureFromSurface(renderer, s);
                SDL_FreeSurface(s);
                coverCache[item->id].texture = t;
                return t;
            }
        }
        return nullptr;
    };

    auto handleConfirm = [&](const std::string& activeTab,
                             bool isToolsTab,
                             const std::vector<const StoreItem*>& visibleItems) {
        if (searchMode) {
            const std::string& k = vkbKeys[vkbIdx];
            if (k == "SIL") {
                if (!searchQuery.empty()) searchQuery.pop_back();
            } else if (k == "BOSLUK") {
                searchQuery.push_back(' ');
            } else if (k == "TEMIZLE") {
                searchQuery.clear();
            } else if (k == "TAMAM") {
                searchMode = false;
                SDL_StopTextInput();
            } else {
                searchQuery += k;
            }
            selectedItemIdx = 0;
            scrollRow = 0;
            return;
        }

        if (isToolsTab) {
            if (toolsRow == 0) {
                bufferIdx = (bufferIdx + 1) % 4;
                NetworkConfig cfg = NetworkClient::getConfig();
                cfg.bufferSizeBytes = bufferOptions[bufferIdx];
                NetworkClient::setConfig(cfg);
                ps4_platform::sendSystemNotification("Tampon boyutu: " + formatBufferLabel(cfg.bufferSizeBytes));
            } else if (toolsRow == 1) {
                NetworkConfig cfg = NetworkClient::getConfig();
                cfg.tcpNoDelay = !cfg.tcpNoDelay;
                NetworkClient::setConfig(cfg);
                ps4_platform::sendSystemNotification(std::string("TCP NoDelay: ") + (cfg.tcpNoDelay ? "Açık" : "Kapalı"));
            } else if (toolsRow == 2) {
                int count = ps4_platform::clearCoverCache();
                for (auto& kv : coverCache) {
                    if (kv.second.texture) SDL_DestroyTexture(kv.second.texture);
                }
                coverCache.clear();
                ps4_platform::sendSystemNotification("Önbellek temizlendi (" + std::to_string(count) + " dosya).");
            } else if (toolsRow == 3) {
                localPkgs = ps4_platform::scanLocalPkgs();
                ps4_platform::sendSystemNotification(std::to_string(localPkgs.size()) + " adet PKG bulundu.");
            } else if (toolsRow >= 4) {
                int pkgIdx = toolsRow - 4;
                if (pkgIdx >= 0 && pkgIdx < static_cast<int>(localPkgs.size())) {
                    std::string err;
                    if (!ps4_platform::installLocalPkg(localPkgs[pkgIdx].fullPath, err)) {
                        ps4_platform::sendSystemNotification("Hata: " + err);
                    }
                }
            }
            return;
        }

        (void)activeTab;
        if (!detailOpen && !visibleItems.empty()) {
            detailOpen = true;
        } else if (detailOpen && !visibleItems.empty() && !dlProgress.active.load()) {
            const StoreItem* item = visibleItems[selectedItemIdx];
            if (!item->pkgUrl.empty()) {
                ps4_platform::sendSystemNotification("İndirme başlatıldı: " + item->title);
                if (dlThread.joinable()) dlThread.join();
                std::string url = item->pkgUrl;
                std::string dest = ps4_platform::getDataDir() + "/downloads/" + sanitizeFilename(item->id) + ".pkg";
                std::string title = item->title;
                dlThread = std::thread([url, dest, title, &dlProgress]() {
                    if (NetworkClient::downloadFile(url, dest, dlProgress)) {
                        ps4_platform::sendSystemNotification("İndirme tamamlandı: " + title);
                    } else {
                        ps4_platform::sendSystemNotification("İndirme başarısız: " + title);
                    }
                });
            } else {
                ps4_platform::sendSystemNotification("Bu öğe için PKG bağlantısı tanımlı değil.");
            }
        }
    };

    Uint64 lastTick = SDL_GetPerformanceCounter();
    const double freq = static_cast<double>(SDL_GetPerformanceFrequency());
    double stickCooldown = 0.0;

    while (running) {
        Uint64 now = SDL_GetPerformanceCounter();
        double dt = static_cast<double>(now - lastTick) / freq;
        lastTick = now;
        if (stickCooldown > 0.0) stickCooldown -= dt;

        const std::string activeTab = tabs[selectedTabIdx % tabs.size()];
        const bool isToolsTab = (activeTab == "Araçlar & Ayarlar");
        auto visibleItems = isToolsTab ? std::vector<const StoreItem*>{} : catalog.filter(activeTab, searchQuery);

        if (!visibleItems.empty() && selectedItemIdx >= static_cast<int>(visibleItems.size())) {
            selectedItemIdx = static_cast<int>(visibleItems.size()) - 1;
        }

        auto moveNav = [&](int dx, int dy) {
            if (searchMode) {
                int col = vkbIdx % 10;
                int row = vkbIdx / 10;
                col = (col + dx + 10) % 10;
                row = (row + dy + 4) % 4;
                vkbIdx = row * 10 + col;
            } else if (isToolsTab) {
                int maxToolsRow = 3 + static_cast<int>(localPkgs.size());
                toolsRow = std::clamp(toolsRow + dy, 0, maxToolsRow);
            } else if (!detailOpen && !visibleItems.empty()) {
                int next = selectedItemIdx + dx + dy * GRID_COLS;
                selectedItemIdx = std::clamp(next, 0, static_cast<int>(visibleItems.size()) - 1);
            }
        };

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                running = false;
            } else if (ev.type == SDL_CONTROLLERDEVICEADDED) {
                SDL_GameControllerOpen(ev.cdevice.which);
            } else if (ev.type == SDL_CONTROLLERBUTTONDOWN) {
                Uint8 btn = ev.cbutton.button;
                if (btn == SDL_CONTROLLER_BUTTON_A) { // Çarpı (Cross)
                    handleConfirm(activeTab, isToolsTab, visibleItems);
                } else if (btn == SDL_CONTROLLER_BUTTON_B) { // Yuvarlak (Circle)
                    if (searchMode) { searchMode = false; SDL_StopTextInput(); }
                    else if (detailOpen) detailOpen = false;
                } else if (btn == SDL_CONTROLLER_BUTTON_Y && !isToolsTab) { // Üçgen (Triangle) -> Arama
                    searchMode = !searchMode;
                    if (searchMode) SDL_StartTextInput();
                    else SDL_StopTextInput();
                } else if (btn == SDL_CONTROLLER_BUTTON_LEFTSHOULDER && !searchMode) { // L1
                    selectedTabIdx = (selectedTabIdx + tabs.size() - 1) % tabs.size();
                    selectedItemIdx = 0; scrollRow = 0; detailOpen = false;
                } else if (btn == SDL_CONTROLLER_BUTTON_RIGHTSHOULDER && !searchMode) { // R1
                    selectedTabIdx = (selectedTabIdx + 1) % tabs.size();
                    selectedItemIdx = 0; scrollRow = 0; detailOpen = false;
                } else if (btn == SDL_CONTROLLER_BUTTON_DPAD_LEFT)  moveNav(-1, 0);
                else if (btn == SDL_CONTROLLER_BUTTON_DPAD_RIGHT)   moveNav(1, 0);
                else if (btn == SDL_CONTROLLER_BUTTON_DPAD_UP)      moveNav(0, -1);
                else if (btn == SDL_CONTROLLER_BUTTON_DPAD_DOWN)    moveNav(0, 1);
            } else if (ev.type == SDL_CONTROLLERAXISMOTION && stickCooldown <= 0.0) {
                if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX && std::abs(ev.caxis.value) > 18000) {
                    moveNav(ev.caxis.value > 0 ? 1 : -1, 0);
                    stickCooldown = 0.18;
                } else if (ev.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY && std::abs(ev.caxis.value) > 18000) {
                    moveNav(0, ev.caxis.value > 0 ? 1 : -1);
                    stickCooldown = 0.18;
                }
            } else if (ev.type == SDL_TEXTINPUT && searchMode) {
                searchQuery += ev.text.text;
                selectedItemIdx = 0;
                scrollRow = 0;
            } else if (ev.type == SDL_KEYDOWN) {
                SDL_Keycode key = ev.key.keysym.sym;
                if (searchMode) {
                    if (key == SDLK_BACKSPACE && !searchQuery.empty()) {
                        searchQuery.pop_back();
                        selectedItemIdx = 0;
                    } else if (key == SDLK_ESCAPE) {
                        searchMode = false;
                        SDL_StopTextInput();
                    } else if (key == SDLK_RETURN) {
                        handleConfirm(activeTab, isToolsTab, visibleItems);
                    } else if (key == SDLK_LEFT)  moveNav(-1, 0);
                    else if (key == SDLK_RIGHT)   moveNav(1, 0);
                    else if (key == SDLK_UP)      moveNav(0, -1);
                    else if (key == SDLK_DOWN)    moveNav(0, 1);
                    continue;
                }

                if (key == SDLK_ESCAPE) {
                    if (detailOpen) detailOpen = false;
                    else running = false;
                } else if ((key == SDLK_f || key == SDLK_SLASH) && !isToolsTab) {
                    searchMode = true;
                    SDL_StartTextInput();
                } else if (key == SDLK_q) {
                    selectedTabIdx = (selectedTabIdx + tabs.size() - 1) % tabs.size();
                    selectedItemIdx = 0; scrollRow = 0; detailOpen = false;
                } else if (key == SDLK_e) {
                    selectedTabIdx = (selectedTabIdx + 1) % tabs.size();
                    selectedItemIdx = 0; scrollRow = 0; detailOpen = false;
                } else if (key == SDLK_LEFT)  moveNav(-1, 0);
                else if (key == SDLK_RIGHT)   moveNav(1, 0);
                else if (key == SDLK_UP)      moveNav(0, -1);
                else if (key == SDLK_DOWN)    moveNav(0, 1);
                else if (key == SDLK_RETURN)  handleConfirm(activeTab, isToolsTab, visibleItems);
            }
        }

        for (auto& p : particles) {
            p.x += p.vx * p.z * static_cast<float>(dt);
            p.y += p.vy * p.z * static_cast<float>(dt);
            if (p.x < 0) p.x += SCREEN_W;
            if (p.x >= SCREEN_W) p.x -= SCREEN_W;
            if (p.y < 0) p.y += SCREEN_H;
            if (p.y >= SCREEN_H) p.y -= SCREEN_H;
        }

        SDL_SetRenderDrawColor(renderer, 8, 14, 28, 255);
        SDL_RenderClear(renderer);

        for (const auto& p : particles) {
            drawFilledRect(renderer, static_cast<int>(p.x), static_cast<int>(p.y),
                           static_cast<int>(p.radius * 2), static_cast<int>(p.radius * 2),
                           SDL_Color{70, 180, 255, p.alpha});
        }

        // Sinematik 3D-perspektifli açılış introsu
        if (introElapsed < introDuration) {
            introElapsed += dt;
            double progress = introElapsed / introDuration;
            double fade = (progress < 0.2) ? (progress / 0.2) : ((progress > 0.8) ? (1.0 - progress) / 0.2 : 1.0);
            Uint8 a = static_cast<Uint8>(std::clamp(fade * 255.0, 0.0, 255.0));

            drawFilledRect(renderer, 0, 0, SCREEN_W, SCREEN_H, SDL_Color{4, 8, 18, 220});

            // Dönen 3D-efektli ışık halkaları / elmas çerçeveler
            int cx = SCREEN_W / 2;
            int cy = SCREEN_H / 2 - 20;
            for (int k = 0; k < 5; ++k) {
                double ang = introElapsed * (1.2 + k * 0.35);
                int rx = static_cast<int>(std::abs(std::cos(ang)) * (180 + k * 55));
                int ry = 120 + k * 32;
                SDL_Color ringCol = (k % 2 == 0)
                    ? SDL_Color{0, 200, 255, static_cast<Uint8>(a / 2)}
                    : SDL_Color{255, 190, 60, static_cast<Uint8>(a / 3)};
                drawOutlineRect(renderer, cx - rx, cy - ry, rx * 2, ry * 2, ringCol, 2);
            }

            drawText(renderer, fontHero ? fontHero : fontTitle, "CARPAR STORE",
                     cx - 265, cy - 45, SDL_Color{0, 210, 255, a});
            drawText(renderer, fontLarge, "PS4 TÜRKÇE OYUN & ARAÇ MERKEZİ",
                     cx - 255, cy + 45, SDL_Color{245, 210, 110, a});
            SDL_RenderPresent(renderer);
            continue;
        }

        // Üst bar
        drawFilledRect(renderer, 0, 0, SCREEN_W, 134, SDL_Color{14, 22, 42, 230});
        drawText(renderer, fontTitle, "CARPAR STORE", 60, 22, SDL_Color{0, 200, 255, 255});

        // Arama kutusu
        drawFilledRect(renderer, 1280, 26, 560, 48,
                       searchMode ? SDL_Color{28, 48, 84, 255} : SDL_Color{20, 32, 58, 220});
        drawOutlineRect(renderer, 1280, 26, 560, 48,
                        searchMode ? SDL_Color{0, 200, 255, 255} : SDL_Color{60, 90, 140, 180}, 2);
        std::string searchLabel = searchQuery.empty()
            ? (searchMode ? "Kol ile seçin veya yazın..." : "Ara [△ / F]")
            : searchQuery;
        drawText(renderer, fontMed, searchLabel, 1300, 37, SDL_Color{220, 235, 255, 255});

        // Sekmeler
        int tabX = 60;
        for (size_t i = 0; i < tabs.size(); ++i) {
            bool active = (i == selectedTabIdx);
            int tabW = (tabs[i].size() > 16) ? 240 : 185;
            drawFilledRect(renderer, tabX, 86, tabW, 38,
                           active ? SDL_Color{0, 150, 235, 230} : SDL_Color{24, 38, 66, 180});
            drawText(renderer, fontSmall, tabs[i], tabX + 14, 94,
                     active ? SDL_Color{255, 255, 255, 255} : SDL_Color{170, 190, 220, 255});
            tabX += tabW + 10;
        }

        if (isToolsTab) {
            drawFilledRect(renderer, 100, 175, 1720, 810, SDL_Color{16, 26, 48, 230});
            drawOutlineRect(renderer, 100, 175, 1720, 810, SDL_Color{45, 85, 145, 200}, 2);
            drawText(renderer, fontLarge, "Ağ Hızı, Önbellek ve Dahili PKG Dosya Yöneticisi", 140, 205, SDL_Color{0, 200, 255, 255});

            NetworkConfig cfg = NetworkClient::getConfig();
            const std::vector<std::string> settingsRows = {
                "İndirme Tampon Boyutu: " + formatBufferLabel(cfg.bufferSizeBytes),
                std::string("TCP NoDelay (Düşük Gecikme): ") + (cfg.tcpNoDelay ? "Açık" : "Kapalı"),
                "Kapak Önbelleğini Temizle (" + ps4_platform::getDataDir() + "/cache)",
                "USB ve Dahili Diskteki .PKG Dosyalarını Yeniden Tara"
            };

            int rowY = 270;
            for (int i = 0; i < static_cast<int>(settingsRows.size()); ++i) {
                bool sel = (toolsRow == i);
                drawFilledRect(renderer, 140, rowY, 1640, 56,
                               sel ? SDL_Color{0, 140, 220, 220} : SDL_Color{24, 38, 66, 200});
                drawText(renderer, fontMed, settingsRows[i], 165, rowY + 15, SDL_Color{255, 255, 255, 255});
                rowY += 68;
            }

            drawText(renderer, fontLarge, "Bulunan Yerel / USB .PKG Paketleri (" + std::to_string(localPkgs.size()) + ")",
                     140, rowY + 18, SDL_Color{0, 200, 255, 255});
            rowY += 62;

            for (int i = 0; i < static_cast<int>(localPkgs.size()) && i < 6; ++i) {
                bool sel = (toolsRow == 4 + i);
                drawFilledRect(renderer, 140, rowY, 1640, 52,
                               sel ? SDL_Color{0, 140, 220, 220} : SDL_Color{22, 34, 60, 190});
                std::string label = localPkgs[i].name + "  [" + std::to_string(static_cast<int>(localPkgs[i].sizeMb)) + " MB]  -  " + localPkgs[i].fullPath;
                drawText(renderer, fontSmall, label, 165, rowY + 15, SDL_Color{230, 240, 255, 255});
                rowY += 60;
            }
        } else {
            int currentRow = selectedItemIdx / GRID_COLS;
            if (currentRow < scrollRow) scrollRow = currentRow;
            if (currentRow >= scrollRow + 2) scrollRow = currentRow - 1;

            int startX = 110;
            int startY = 175;
            for (int i = 0; i < static_cast<int>(visibleItems.size()); ++i) {
                int row = i / GRID_COLS;
                int col = i % GRID_COLS;
                if (row < scrollRow || row > scrollRow + 1) continue;

                const StoreItem* item = visibleItems[i];
                startCoverFetch(item);

                int cx = startX + col * (CARD_W + CARD_GAP);
                int cy = startY + (row - scrollRow) * (CARD_H + CARD_GAP);
                bool focused = (i == selectedItemIdx);

                drawFilledRect(renderer, cx, cy, CARD_W, CARD_H, SDL_Color{20, 30, 52, 235});
                if (focused) {
                    drawOutlineRect(renderer, cx, cy, CARD_W, CARD_H, SDL_Color{0, 210, 255, 255}, 3);
                }

                SDL_Rect coverDst{cx + 12, cy + 12, CARD_W - 24, 240};
                if (SDL_Texture* tex = getCoverTexture(item)) {
                    SDL_RenderCopy(renderer, tex, nullptr, &coverDst);
                } else {
                    drawFilledRect(renderer, coverDst.x, coverDst.y, coverDst.w, coverDst.h, SDL_Color{32, 48, 80, 255});
                    drawText(renderer, fontMed, "KAPAK", coverDst.x + 100, coverDst.y + 105, SDL_Color{120, 150, 195, 255});
                }

                drawText(renderer, fontMed, item->title, cx + 14, cy + 266, SDL_Color{240, 248, 255, 255}, CARD_W - 28);
                std::string meta = item->language + " • " + std::to_string(static_cast<int>(item->sizeMb)) + " MB";
                drawText(renderer, fontSmall, meta, cx + 14, cy + 338, SDL_Color{120, 200, 255, 255});
            }
        }

        // DualShock 4 Kontrolcü İpuçları
        drawFilledRect(renderer, 0, SCREEN_H - 54, SCREEN_W, 54, SDL_Color{12, 20, 38, 235});
        drawText(renderer, fontSmall,
                 "D-Pad / Analog: Gezin   |   ✕ (Cross): Seç / İndir   |   ○ (Circle): Geri   |   L1 / R1: Sekme   |   △ (Triangle): Ara",
                 60, SCREEN_H - 36, SDL_Color{180, 200, 230, 255});

        // Kol ile yazma sanal klavyesi
        if (searchMode) {
            drawFilledRect(renderer, 360, 620, 1200, 370, SDL_Color{14, 22, 42, 245});
            drawOutlineRect(renderer, 360, 620, 1200, 370, SDL_Color{0, 200, 255, 255}, 3);
            drawText(renderer, fontMed, "Arama: " + searchQuery + "_", 390, 640, SDL_Color{255, 255, 255, 255});
            for (int k = 0; k < static_cast<int>(vkbKeys.size()); ++k) {
                int r = k / 10;
                int c = k % 10;
                int kx = 390 + c * 114;
                int ky = 685 + r * 70;
                bool sel = (k == vkbIdx);
                drawFilledRect(renderer, kx, ky, 104, 56,
                               sel ? SDL_Color{0, 175, 245, 255} : SDL_Color{28, 42, 74, 230});
                drawText(renderer, fontSmall, vkbKeys[k], kx + 14, ky + 17, SDL_Color{255, 255, 255, 255});
            }
        }

        if (detailOpen && !isToolsTab && !visibleItems.empty()) {
            const StoreItem* item = visibleItems[selectedItemIdx];
            drawFilledRect(renderer, 0, 0, SCREEN_W, SCREEN_H, SDL_Color{5, 8, 16, 200});
            drawFilledRect(renderer, 320, 180, 1280, 700, SDL_Color{18, 28, 52, 250});
            drawOutlineRect(renderer, 320, 180, 1280, 700, SDL_Color{0, 195, 255, 255}, 3);

            drawText(renderer, fontTitle, item->title, 370, 220, SDL_Color{255, 255, 255, 255});
            drawText(renderer, fontMed,
                     "Kategori: " + item->category + "  |  Sürüm: " + item->version + "  |  Dil: " + item->language,
                     370, 290, SDL_Color{0, 200, 255, 255});
            drawText(renderer, fontLarge, item->description, 370, 360, SDL_Color{220, 230, 245, 255}, 1160);

            if (dlProgress.active.load()) {
                double pct = dlProgress.percent.load();
                drawFilledRect(renderer, 370, 740, 1180, 34, SDL_Color{35, 50, 80, 255});
                drawFilledRect(renderer, 370, 740, static_cast<int>(1180.0 * (pct / 100.0)), 34,
                               SDL_Color{0, 200, 255, 255});
                drawText(renderer, fontMed,
                         "İndiriliyor: %" + std::to_string(static_cast<int>(pct)),
                         370, 790, SDL_Color{255, 255, 255, 255});
            } else {
                drawFilledRect(renderer, 370, 740, 360, 62, SDL_Color{0, 155, 235, 255});
                drawText(renderer, fontLarge, "İNDİR (✕ / Enter)", 392, 755, SDL_Color{255, 255, 255, 255});
            }
        }

        auto toast = ps4_platform::popOrGetActiveToast(dt);
        if (toast.remainingSec > 0.0 && !toast.text.empty()) {
            drawFilledRect(renderer, 36, 36, 540, 64, SDL_Color{18, 28, 48, 240});
            drawOutlineRect(renderer, 36, 36, 540, 64, SDL_Color{0, 195, 255, 255}, 2);
            drawText(renderer, fontMed, toast.text, 56, 55, SDL_Color{255, 255, 255, 255}, 500);
        }

        SDL_RenderPresent(renderer);
    }

    dlProgress.cancelRequested.store(true);
    if (dlThread.joinable()) dlThread.join();
    for (auto& worker : coverThreads) {
        if (worker.joinable()) worker.join();
    }

    if (audioDev != 0) SDL_CloseAudioDevice(audioDev);

    for (auto& kv : coverCache) {
        if (kv.second.texture) SDL_DestroyTexture(kv.second.texture);
    }

    if (fontHero)  TTF_CloseFont(fontHero);
    if (fontTitle) TTF_CloseFont(fontTitle);
    if (fontLarge) TTF_CloseFont(fontLarge);
    if (fontMed)   TTF_CloseFont(fontMed);
    if (fontSmall) TTF_CloseFont(fontSmall);

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    ps4_platform::shutdown();
    NetworkClient::globalCleanup();
    TTF_Quit();
    IMG_Quit();
    SDL_Quit();
    return 0;
}
