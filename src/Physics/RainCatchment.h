#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <queue>
#include <vector>

namespace EnginePhysics {

class RainCatchment {
public:
    static constexpr int Grid = 41;
    static constexpr int Count = Grid * Grid;
    static constexpr float Drain = -std::numeric_limits<float>::infinity();
    std::array<float, Count> floor{};

    void FindBasins() {
        basinOf.fill(-1);
        basins.clear();
        std::array<float, Count> spill;
        spill.fill(std::numeric_limits<float>::infinity());
        using Cell = std::pair<float, int>;
        std::priority_queue<Cell, std::vector<Cell>, std::greater<Cell>> pending;
        for (int i = 0; i < Count; ++i) {
            if (i < Grid || i >= Count - Grid || i % Grid == 0 || i % Grid == Grid - 1 || floor[i] == Drain) {
                spill[i] = floor[i];
                pending.emplace(spill[i], i);
            }
        }
        while (!pending.empty()) {
            const auto [height, i] = pending.top();
            pending.pop();
            if (height != spill[i]) continue;
            Neighbors(i, [&](int j) {
                const float next = (std::max)(height, floor[j]);
                if (next >= spill[j]) return;
                spill[j] = next;
                pending.emplace(next, j);
            });
        }
        for (int i = 0; i < Count; ++i) {
            if (basinOf[i] >= 0 || !std::isfinite(floor[i]) || spill[i] - floor[i] < .008f) continue;
            const int index = static_cast<int>(basins.size());
            Basin basin;
            basin.rim = spill[i];
            basin.cells.push_back(i);
            basinOf[i] = index;
            for (size_t n = 0; n < basin.cells.size(); ++n) {
                const int cell = basin.cells[n];
                basin.capacity += basin.rim - floor[cell];
                basin.bottom = (std::min)(basin.bottom, floor[cell]);
                Neighbors(cell, [&](int j) {
                    if (basinOf[j] >= 0 || spill[j] != basin.rim || !std::isfinite(floor[j]) ||
                        spill[j] - floor[j] < .008f) return;
                    basinOf[j] = index;
                    basin.cells.push_back(j);
                });
            }
            basin.level = basin.bottom;
            basins.push_back(std::move(basin));
        }
    }

    void Advance(double seconds, float rainMillimetersPerHour, float evaporationMillimetersPerHour,
                 const std::array<bool, Count>* rainMask = nullptr) {
        constexpr double metersPerMillimeterPerHour = 1.0 / 3600000.0;
        for (auto& basin : basins) {
            size_t wetCells = 0;
            size_t rainCells = 0;
            for (const int i : basin.cells) {
                wetCells += floor[i] < basin.level;
                rainCells += !rainMask || (*rainMask)[i];
            }
            const double delta = seconds * metersPerMillimeterPerHour *
                (rainMillimetersPerHour * rainCells - evaporationMillimetersPerHour * wetCells);
            basin.volume = (std::clamp)(basin.volume + delta, 0.0, basin.capacity);
            double low = basin.bottom, high = basin.rim;
            for (int iteration = 0; iteration < 20; ++iteration) {
                const double mid = (low + high) * .5;
                double volume = 0;
                for (const int i : basin.cells) volume += (std::max)(0.0, mid - floor[i]);
                if (volume < basin.volume) low = mid;
                else high = mid;
            }
            basin.level = static_cast<float>(low);
        }
    }

    float Level(int cell) const {
        const int basin = basinOf[cell];
        return basin < 0 ? Drain : basins[basin].level;
    }
    size_t BasinCount() const { return basins.size(); }

private:
    struct Basin {
        std::vector<int> cells;
        float bottom = std::numeric_limits<float>::infinity();
        float rim = 0, level = 0;
        double capacity = 0, volume = 0;
    };
    template<typename Visit>
    static void Neighbors(int i, Visit visit) {
        if (i >= Grid) visit(i - Grid);
        if (i < Count - Grid) visit(i + Grid);
        if (i % Grid != 0) visit(i - 1);
        if (i % Grid != Grid - 1) visit(i + 1);
    }
    std::array<int, Count> basinOf{};
    std::vector<Basin> basins;
};
}
