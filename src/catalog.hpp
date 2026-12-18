#pragma once
#include <string>
#include <vector>

struct StoreItem {
    std::string id;
    std::string title;
    std::string category;
    std::string version;
    double sizeMb = 0.0;
    std::string language;
    std::string coverUrl;
    std::string pkgUrl;
    std::string description;
};

class Catalog {
public:
    bool loadFromJsonString(const std::string& jsonText);
    bool loadFromFile(const std::string& path);

    const std::vector<std::string>& categories() const { return categories_; }
    std::vector<const StoreItem*> filter(const std::string& category, const std::string& query) const;
    size_t totalCount() const { return items_.size(); }

private:
    std::vector<StoreItem> items_;
    std::vector<std::string> categories_;
};
