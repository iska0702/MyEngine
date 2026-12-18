namespace {
class RainCatchmentSurface {
public:
    void Update(Renderer& renderer, EnginePhysics::PhysicsSystem& physics, double seconds, float rainIntensity,
                const EngineRain::PrecipitationZone& zone) {
        auto& water = EnginePhysics::WaterSimulation::Get();
        const auto& settings = water.settings;
        const std::array layout{settings.catchX, settings.catchZ, settings.catchTop, settings.catchWidth};
        if (revision != water.sceneRevision || bounds != layout || enabled != settings.collectRain) {
            revision = water.sceneRevision;
            bounds = layout;
            enabled = settings.collectRain;
            nextSample = 0;
            pendingTime = rainIntegral = 0;
            if (water.rainMeshId) renderer.RemoveDynamicModel(water.rainMeshId);
            water.rainMeshId = 0;
        }
        auto* scene = physics.GetScene();
        if (!enabled || !scene) return;

        constexpr int grid = EnginePhysics::RainCatchment::Grid;
        constexpr int count = EnginePhysics::RainCatchment::Count;
        const float step = settings.catchWidth / grid;
        const float left = settings.catchX - settings.catchWidth * .5f;
        const float startZ = settings.catchZ - settings.catchWidth * .5f;
        if (nextSample < count) {
            const int end = (std::min)(nextSample + 64, count);
            const physx::PxQueryFilterData query(physx::PxQueryFlag::eSTATIC);
            for (; nextSample < end; ++nextSample) {
                physx::PxRaycastBuffer hit;
                const physx::PxVec3 origin(left + (nextSample % grid + .5f) * step,
                    settings.catchTop, startZ + (nextSample / grid + .5f) * step);
                catchment.floor[nextSample] = scene->raycast(origin, physx::PxVec3(0,-1,0), 60.f,
                    hit, physx::PxHitFlag::ePOSITION, query) && hit.hasBlock
                    ? hit.block.position.y : EnginePhysics::RainCatchment::Drain;
            }
            if (nextSample != count) return;
            catchment.FindBasins();
        }
        if (!std::isfinite(seconds) || seconds <= 0 || !catchment.BasinCount()) return;
        pendingTime += seconds;
        rainIntegral += seconds * settings.rainRate * (std::clamp)(rainIntensity, 0.f, 1.f);
        if (pendingTime < 1.0) return;
        std::array<bool, count> rainMask{};
        if (zone.enabled) for (int i = 0; i < count; ++i) {
            rainMask[i] = zone.Contains(left + (i % grid + .5f) * step,
                                       startZ + (i / grid + .5f) * step);
        }
        catchment.Advance(pendingTime, static_cast<float>(rainIntegral / pendingTime),
                          settings.evaporationRate, zone.enabled ? &rainMask : nullptr);
        pendingTime = rainIntegral = 0;

        vertices.clear();
        indices.clear();
        for (int i = 0; i < count; ++i) {
            const float level = catchment.Level(i);
            if (!std::isfinite(level) || level - catchment.floor[i] < .0002f) continue;
            const float x = left + (i % grid) * step;
            const float z = startZ + (i / grid) * step;
            const float y = level + .0015f;
            if (settings.enabled && water.Contains(x + step * .5f, z + step * .5f) && y <= settings.y) continue;
            const auto base = static_cast<uint32_t>(vertices.size());
            vertices.insert(vertices.end(), {{{x,y,z},{0,1,0},{1,1,0,0}},
                {{x,y,z+step},{0,1,0},{1,1,0,1}}, {{x+step,y,z},{0,1,0},{1,1,1,0}},
                {{x+step,y,z+step},{0,1,0},{1,1,1,1}}});
            indices.insert(indices.end(), {base,base+1,base+2,base+2,base+1,base+3});
        }
        if (indices.empty()) {
            if (water.rainMeshId) renderer.RemoveDynamicModel(water.rainMeshId);
            water.rainMeshId = 0;
            return;
        }
        if (!water.rainMeshId) {
            Renderer::PBRMaterial material;
            material.ApplyPreset(Renderer::MaterialPreset::Water);
            material.albedo = {.018f,.034f,.038f};
            water.rainMeshId = renderer.CreateDynamicClothModel("Collected rainwater", vertices, indices, material);
        } else {
            renderer.UpdateDynamicModelTopology(water.rainMeshId, vertices, indices);
        }
    }

private:
    EnginePhysics::RainCatchment catchment;
    std::vector<Renderer::Vertex> vertices;
    std::vector<uint32_t> indices;
    std::array<float, 4> bounds{};
    uint64_t revision = 0;
    int nextSample = 0;
    bool enabled = false;
    double pendingTime = 0, rainIntegral = 0;
};
}
