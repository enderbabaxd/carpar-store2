#include "catalog.hpp"
#include "json_lite.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <unordered_set>

namespace {
std::string toLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}
} // namespace

bool Catalog::loadFromJsonString(const std::string& jsonText) {
    try {
        auto root = json_lite::parse(jsonText);
        const auto& arr = root["items"].isArray() ? root["items"].asArray() : root.asArray();

        items_.clear();
        categories_.clear();
        categories_.push_back("Tümü");

        std::unordered_set<std::string> seenCategories;
        seenCategories.insert("Tümü");

        for (const auto& entry : arr) {
            StoreItem item;
            item.id = entry["id"].asString();
            item.title = entry["title"].asString("İsimsiz Uygulama");
            item.category = entry["category"].asString("Homebrew");
            item.version = entry["version"].asString("1.00");
            item.sizeMb = entry["size_mb"].asNumber(0.0);
            item.language = entry["language"].asString("Türkçe");
            item.coverUrl = entry["cover_url"].asString();
            item.pkgUrl = entry["pkg_url"].asString();
            item.description = entry["description"].asString();

            if (seenCategories.insert(item.category).second) {
                categories_.push_back(item.category);
            }
            items_.push_back(std::move(item));
        }
        return true;
    } catch (...) {
        return false;
    }
}

bool Catalog::loadFromFile(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    return loadFromJsonString(ss.str());
}

std::vector<const StoreItem*> Catalog::filter(const std::string& category, const std::string& query) const {
    std::vector<const StoreItem*> result;
    const std::string q = toLowerAscii(query);

    for (const auto& item : items_) {
        if (!category.empty() && category != "Tümü" && item.category != category) {
            continue;
        }
        if (!q.empty()) {
            const std::string titleLow = toLowerAscii(item.title);
            const std::string descLow = toLowerAscii(item.description);
            if (titleLow.find(q) == std::string::npos && descLow.find(q) == std::string::npos) {
                continue;
            }
        }
        result.push_back(&item);
    }
    return result;
}
