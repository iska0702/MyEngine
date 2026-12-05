#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <istream>
#include <ostream>

namespace EnginePhysics {
struct WaterSettings {
    bool enabled = false;
    float x = 0, y = .75f, z = 0;
    float width = 24, length = 24, depth = 5;
    float density = 1000, drag = 1.2f;
    float currentX = 0, currentZ = 0, waves = .08f;
    bool collectRain = false;
    float catchX = 0, catchZ = 0, catchTop = 20, catchWidth = 8;
    float rainRate = 25, evaporationRate = .2f;

    void Sanitize() {
        auto limit = [](float& value, float lo, float hi, float fallback) {
            value = std::isfinite(value) ? (std::clamp)(value, lo, hi) : fallback;
        };
        limit(x,-50000,50000,0); limit(y,-50000,50000,.75f); limit(z,-50000,50000,0);
        limit(width,4,256,24); limit(length,4,256,24); limit(depth,.25f,100,5);
        limit(density,500,1500,1000); limit(drag,0,5,1.2f);
        limit(currentX,-5,5,0); limit(currentZ,-5,5,0); limit(waves,0,.5f,.08f);
        limit(catchX,-50000,50000,0); limit(catchZ,-50000,50000,0);
        limit(catchTop,-50000,50000,20); limit(catchWidth,2,64,8);
        limit(rainRate,0,120,25); limit(evaporationRate,0,5,.2f);
    }
};

inline void WriteWater(std::ostream& out, const WaterSettings& s) {
    out << "WATER_VOLUME " << s.enabled << ' ' << s.x << ' ' << s.y << ' ' << s.z << ' '
        << s.width << ' ' << s.length << ' ' << s.depth << ' ' << s.density << ' '
        << s.drag << ' ' << s.currentX << ' ' << s.currentZ << ' ' << s.waves << ' '
        << s.collectRain << ' ' << s.catchX << ' ' << s.catchZ << ' ' << s.catchTop << ' '
        << s.catchWidth << ' ' << s.rainRate << ' ' << s.evaporationRate << '\n';
}
inline bool ReadWater(std::istream& in, WaterSettings& settings) {
    WaterSettings row;
    if (!(in >> row.enabled >> row.x >> row.y >> row.z >> row.width >> row.length
        >> row.depth >> row.density >> row.drag >> row.currentX >> row.currentZ >> row.waves)) return false;
    if (in >> std::ws && in.peek() != std::char_traits<char>::eof()) {
        if (!(in >> row.collectRain >> row.catchX >> row.catchZ >> row.catchTop
            >> row.catchWidth >> row.rainRate >> row.evaporationRate)) return false;
    }
    row.Sanitize();
    settings = row;
    return true;
}

class WaterSimulation {
public:
    static constexpr int Grid = 33;
    static WaterSimulation& Get() { static WaterSimulation instance; return instance; }

    WaterSettings settings;
    uint32_t meshId = 0;
    uint32_t rainMeshId = 0;
    uint64_t sceneRevision = 0;
    bool IsWaterMesh(uint32_t id) const { return id && (id == meshId || id == rainMeshId); }
    uint64_t surfaceRevision = 0;
    void ResetWaves() { height.fill(0.f); velocity.fill(0.f); time = 0.f; ++surfaceRevision; }
    bool Contains(float x, float z) const {
        return std::abs(x - settings.x) <= settings.width * .5f &&
               std::abs(z - settings.z) <= settings.length * .5f;
    }
    float Surface(float x, float z) const {
        const float u = (std::clamp)((x - settings.x) / settings.width + .5f, 0.f, 1.f) * (Grid-1);
        const float v = (std::clamp)((z - settings.z) / settings.length + .5f, 0.f, 1.f) * (Grid-1);
        const int col = (std::min)(static_cast<int>(u), Grid-2);
        const int row = (std::min)(static_cast<int>(v), Grid-2);
        const float a = std::lerp(height[row*Grid+col], height[row*Grid+col+1], u-col);
        const float b = std::lerp(height[(row+1)*Grid+col], height[(row+1)*Grid+col+1], u-col);
        return settings.y + std::lerp(a,b,v-row) + settings.waves *
            (.65f * std::sin(x*.55f+z*.38f-time*1.6f) + .35f * std::sin(z*.94f-x*.32f-time*2.3f));
    }
    void Disturb(float x, float z, float impulse) {
        if (!Contains(x,z) || !std::isfinite(impulse)) return;
        const int col = (std::clamp)(static_cast<int>(((x-settings.x)/settings.width+.5f)*(Grid-1)),1,Grid-2);
        const int row = (std::clamp)(static_cast<int>(((z-settings.z)/settings.length+.5f)*(Grid-1)),1,Grid-2);
        auto& speed = velocity[row*Grid+col];
        speed = (std::clamp)(speed+impulse,-3.f,3.f);
    }
    void Step(float dt) {
        if (!settings.enabled || !std::isfinite(dt) || dt <= 0) return;
        time += dt;
        ++surfaceRevision;
        const float dx = settings.width/(Grid-1), dz = settings.length/(Grid-1);
        constexpr float waveSpeed = 2.4f;
        const float hMax = .45f * (std::min)(dx,dz)/waveSpeed;
        const int steps = (std::max)(1,static_cast<int>(std::ceil(dt/hMax)));
        const float h = dt/steps;
        for (int step=0; step<steps; ++step) {
            for (int z=1;z<Grid-1;++z) for (int x=1;x<Grid-1;++x) {
                const int i=z*Grid+x;
                const float laplace=(height[i-1]+height[i+1]-2*height[i])/(dx*dx)
                    +(height[i-Grid]+height[i+Grid]-2*height[i])/(dz*dz);
                velocity[i] += (waveSpeed*waveSpeed*laplace - 1.35f*velocity[i])*h;
            }
            for (size_t i=0;i<height.size();++i)
                height[i]=(std::clamp)(height[i]+velocity[i]*h,-.45f,.45f);
        }
    }
private:
    std::array<float,Grid*Grid> height{}, velocity{};
    float time = 0.f;
};
}
