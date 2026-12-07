#pragma once

#include <cstdint>

namespace Idontknow::Script {

inline constexpr std::uint32_t AbiVersion = 1;

struct Vec3 { float x, y, z; };

// All calls run on the game thread. Angles are degrees and dt is in seconds.
// The API pointer is owned by the engine and valid until the script is destroyed.
struct Api {
    void (*log)(const char* message);
    bool (*getTransform)(std::uint32_t entity, Vec3* position, Vec3* rotation, Vec3* scale);
    bool (*setPose)(std::uint32_t entity, Vec3 position, Vec3 rotation);
    bool (*keyDown)(int key);
    bool (*addForce)(std::uint32_t entity, Vec3 force);
    std::uint32_t (*playSound)(const char* path, Vec3 position, float volume);
    void (*spawnFire)(Vec3 position, float intensity);
    void (*spawnSmoke)(Vec3 position, float seconds);
    bool (*actionDown)(const char* name);
    bool (*actionPressed)(const char* name);
    float (*actionAxis)(const char* name);
    float (*terrainHeight)(float x, float z);
    std::uint32_t (*spawnAgent)(const char* name, Vec3 position);
    bool (*setAgentDestination)(std::uint32_t agent, Vec3 target);
    void (*spawnExplosion)(Vec3 position, float scale);
    void (*setExposure)(float exposure);
};

struct Context {
    const Api* api;
    std::uint32_t entity;
};

struct Type {
    const char* name;
    void* (*create)(Context);
    void (*destroy)(void*);
    void (*start)(void*);
    void (*update)(void*, float);
    void (*stop)(void*);
    void (*event)(void*, const char*, const char*);
};

struct Module {
    const Type* types;
    std::uint32_t count;
};

using QueryModule = bool (*)(std::uint32_t abiVersion, Module* result);

class Behaviour {
public:
    explicit Behaviour(Context context) : context(context) {}
    void OnStart() {}
    void OnUpdate(float) {}
    void OnStop() {}
    void OnEvent(const char*, const char*) {}

protected:
    Context context;
};

template<class T>
constexpr Type MakeType(const char* name) {
    return {
        name,
        [](Context context) -> void* { return new T(context); },
        [](void* instance) { delete static_cast<T*>(instance); },
        [](void* instance) { static_cast<T*>(instance)->OnStart(); },
        [](void* instance, float dt) { static_cast<T*>(instance)->OnUpdate(dt); },
        [](void* instance) { static_cast<T*>(instance)->OnStop(); },
        [](void* instance, const char* name, const char* data) { static_cast<T*>(instance)->OnEvent(name, data); }
    };
}

} // namespace Idontknow::Script

#define IDK_SCRIPT_EXPORT extern "C" __declspec(dllexport)
