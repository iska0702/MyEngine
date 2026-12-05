#pragma once

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <istream>
#include <ostream>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace EngineRender {
struct HlodSettings {
    std::string group;
    bool proxy = false;
    float distance = 100.f;
    bool IsProxy() const { return proxy && !group.empty(); }
};

inline void WriteHlod(std::ostream& out, const HlodSettings& settings) {
    if (!settings.group.empty())
        out << "HLOD " << std::quoted(settings.group) << ' ' << settings.proxy << ' ' << settings.distance << '\n';
}

inline bool ReadHlod(std::istream& input, HlodSettings& settings) {
    HlodSettings loaded;
    if (!(input >> std::quoted(loaded.group) >> loaded.proxy >> loaded.distance) ||
        loaded.group.size() > 127 || !std::isfinite(loaded.distance)) return false;
    loaded.distance = (std::clamp)(loaded.distance, 5.f, 50000.f);
    settings = std::move(loaded);
    return true;
}

class HlodVisibility {
    struct Group {
        unsigned proxies = 0;
        unsigned members = 0;
        float distance = 0;
        float nearest = 0;
        bool usableProxy = false;
    };
public:
    template<class Position, class StaticModels, class DynamicModels>
    void Update(const Position& eye, const StaticModels& statics, const DynamicModels& dynamics) {
        groups.clear();
        auto collect = [&](const auto& models) {
            for (const auto& model : models) {
                const auto& settings = model.hlod;
                if (settings.group.empty()) continue;
                auto& group = groups[settings.group];
                if (settings.proxy) {
                    ++group.proxies;
                    group.distance = settings.distance;
                    group.usableProxy = model.visible && model.indexCount != 0;
                } else if (model.visible && model.indexCount != 0) {
                    const auto x = model.position.x - eye.x;
                    const auto y = model.position.y - eye.y;
                    const auto z = model.position.z - eye.z;
                    const float distance = x*x + y*y + z*z;
                    group.nearest = group.members ? (std::min)(distance, group.nearest) : distance;
                    ++group.members;
                }
            }
        };
        collect(statics);
        collect(dynamics);
        next.clear();
        for (const auto& [name, group] : groups) {
            if (group.proxies != 1 || !group.usableProxy || !group.members) continue;
            const float threshold = group.distance * (active.contains(name) ? .9f : 1.f);
            if (group.nearest >= threshold * threshold) next.insert(name);
        }
        active.swap(next);
    }

    bool Visible(bool visible, const HlodSettings& settings) const {
        if (!visible || settings.group.empty()) return visible;
        return settings.proxy == active.contains(settings.group);
    }
    size_t ActiveGroups() const { return active.size(); }
private:
    std::unordered_map<std::string, Group> groups;
    std::unordered_set<std::string> active, next;
};
}
