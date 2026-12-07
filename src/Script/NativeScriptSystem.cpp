#include "NativeScriptSystem.h"
#if defined(_WIN32) && !defined(ENGINE_SERVER)
#include "NativeScriptAPI.h"
#include "Core/Project.h"
#include "Core/EngineLog.h"
#include "Editor/ProjectLauncher.h"
#include "Core/Window.h"
#include "Renderer/Renderer.h"
#include "Physics/PhysicsSystem.h"
#include "Scene/SceneGraph.h"
#include "Audio/AudioSystem.h"
#include "AI/NavigationSystem.h"
#include "Input/InputMapping.h"
#include "Platform/PlatformUtils.h"
#include "PostProcess/PostProcessSystem.h"
#include "Terrain/TerrainSystem.h"
#include "VFX/ParticleSystem.h"
#include "ScriptSystem.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <utility>
#include <iterator>
#if defined(ENGINE_EDITOR)
#include <future>
#include <imgui.h>
#include <shlobj.h>
#endif

#if defined(ENGINE_RELEASE)
extern "C" __declspec(dllexport) std::uint32_t IdkNativeScriptAbi1() {
    return Idontknow::Script::AbiVersion;
}
#endif

namespace EngineScript::Native {
namespace {
using namespace Idontknow::Script;
using EngineProject::fs::path;
namespace fs = std::filesystem;
using EntityScript = std::pair<uint32_t, std::string>;

struct Instance {
    const Type* type;
    void* object;
    bool enabled;
};

Renderer* renderer = nullptr;
Window* window = nullptr;
HMODULE library = nullptr;
std::map<std::string, const Type*> types;
std::map<EntityScript, Instance> instances;
std::set<EntityScript> failed;
std::vector<std::pair<std::string, std::string>> events;

void Log(const std::string& message) {
    std::cout << "[C++ Scripts] " << message << std::endl;
    ScriptSystem::Get().LogConsole("[C++] " + message);
}

template<class Callback>
bool Guard(const std::string& type, Callback callback) {
    try {
        callback();
        return true;
    } catch (const std::exception& error) {
        Log(type + ": " + error.what());
    } catch (...) {
        Log(type + ": unknown C++ exception");
    }
    return false;
}

template<class Callback>
bool WithModel(uint32_t id, Callback callback) {
    if (!renderer) return false;
    auto find = [&](auto& models) {
        auto it = std::find_if(models.begin(), models.end(), [id](const auto& model) { return model.modelId == id; });
        return it != models.end() && callback(*it);
    };
    return find(renderer->GetModels()) || find(renderer->GetDynamicModels());
}

Vec3 ToScript(const DirectX::XMFLOAT3& v) { return {v.x, v.y, v.z}; }
bool Finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

const Api api = {
    [](const char* message) { if (message) Log(message); },
    [](uint32_t id, Vec3* position, Vec3* rotation, Vec3* scale) {
        return WithModel(id, [&](const auto& model) {
            if (position) *position = ToScript(model.position);
            if (rotation) *rotation = ToScript(model.rotation);
            if (scale) *scale = ToScript(model.scale);
            return true;
        });
    },
    [](uint32_t id, Vec3 position, Vec3 rotation) {
        if (!Finite(position) || !Finite(rotation)) return false;
        if (!WithModel(id, [&](auto& model) {
            model.position = {position.x, position.y, position.z};
            model.rotation = {rotation.x, rotation.y, rotation.z};
            EnginePhysics::PhysicsSystem::Get().SetActorTransform(id, model.position, model.rotation);
            return true;
        })) return false;
        EngineScene::SceneGraph::Get().SyncNodeFromModel(renderer, id);
        renderer->InvalidateRaytracingScene(false);
        return true;
    },
    [](int key) { return window && key >= 0 && key <= 255 && window->IsKeyDown(key); },
    [](uint32_t id, Vec3 force) {
        return Finite(force) && WithModel(id, [&](const auto& model) {
            if (model.physicsBodyType != 2) return false;
            EnginePhysics::PhysicsSystem::Get().AddForce(id, {force.x, force.y, force.z});
            return true;
        });
    },
    [](const char* asset, Vec3 p, float volume) -> uint32_t {
        if (!asset || !*asset || !Finite(p) || !std::isfinite(volume)) return 0;
        return EngineAudio::AudioSystem::Get().Play3D(
            EnginePlatform::PlatformUtils::ResolveContentPath(asset), p.x, p.y, p.z,
            EngineAudio::AudioBus::SFX, std::clamp(volume, 0.f, 1.f));
    },
    [](Vec3 p, float intensity) {
        if (Finite(p) && std::isfinite(intensity) && intensity > 0)
            EngineVFX::ParticleSystem::Get().SpawnFire({p.x, p.y, p.z}, intensity);
    },
    [](Vec3 p, float seconds) {
        if (Finite(p) && std::isfinite(seconds) && seconds > 0)
            EngineVFX::ParticleSystem::Get().SpawnSmoke({p.x, p.y, p.z}, seconds);
    },
    [](const char* name) { return name && EngineInput::InputMapping::Get().IsActionDown(name); },
    [](const char* name) { return name && EngineInput::InputMapping::Get().IsActionPressed(name); },
    [](const char* name) { return name ? EngineInput::InputMapping::Get().GetActionAxis(name) : 0.f; },
    [](float x, float z) {
        return std::isfinite(x) && std::isfinite(z) ? EngineTerrain::TerrainSystem::Get().GetHeightAt(x, z) : 0.f;
    },
    [](const char* name, Vec3 position) -> uint32_t {
        if (!Finite(position)) return 0;
        auto* agent = EngineAI::NavigationSystem::Get().SpawnAgent(
            {position.x, position.y, position.z}, EngineAI::AgentState::Patrol, name ? name : "Script Agent");
        return agent ? agent->GetId() : 0;
    },
    [](uint32_t id, Vec3 target) {
        if (!Finite(target)) return false;
        auto& navigation = EngineAI::NavigationSystem::Get();
        auto* agent = navigation.GetAgent(id);
        return agent && agent->SetDestination({target.x, target.y, target.z}, navigation.GetNavMesh());
    },
    [](Vec3 p, float scale) {
        if (Finite(p) && std::isfinite(scale) && scale > 0)
            EngineVFX::ParticleSystem::Get().SpawnExplosion({p.x, p.y, p.z}, scale);
    },
    [](float value) {
        if (std::isfinite(value) && value > 0)
            EnginePostProcess::PostProcessSystem::Get().GetGlobalSettings().exposure = value;
    }
};

void Destroy(const EntityScript& key, const Instance& instance) {
    Guard(key.second, [&] { instance.type->stop(instance.object); });
    Guard(key.second, [&] { instance.type->destroy(instance.object); });
}

void Unload() {
    EndScene();
    types.clear();
    if (library) FreeLibrary(std::exchange(library, nullptr));
}

void Load(const path& file) {
    const auto candidate = LoadLibraryExW(file.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!candidate) throw std::runtime_error("LoadLibrary failed (" + std::to_string(GetLastError()) + ")");
    std::map<std::string, const Type*> newTypes;
    try {
        const auto query = reinterpret_cast<QueryModule>(GetProcAddress(candidate, "IdkGetScriptModule"));
        Idontknow::Script::Module module{};
        if (!query || !query(AbiVersion, &module) || !module.types || !module.count || module.count > 1024)
            throw std::runtime_error("Invalid C++ script module or incompatible ABI");
        for (uint32_t index = 0; index < module.count; ++index) {
            const auto& type = module.types[index];
            if (!type.name || !*type.name || !type.create || !type.destroy || !type.start || !type.update ||
                !type.stop || !type.event)
                throw std::runtime_error("Incomplete C++ script type");
            const std::string name(type.name);
            if (name.size() > 128 || name.find_first_of("\r\n") != std::string::npos ||
                !newTypes.emplace(name, &type).second)
                throw std::runtime_error("Invalid or duplicate C++ script type name");
        }
    } catch (...) {
        FreeLibrary(candidate);
        throw;
    }
    Unload();
    types.swap(newTypes);
    library = candidate;
    Log("Loaded " + std::to_string(types.size()) + " script types");
}
} // namespace

void Initialize(Renderer& render, Window& input) {
    renderer = &render;
    window = &input;
#if defined(ENGINE_RELEASE)
    if (EngineProject::active) Guard("GameScripts", [&] {
        const auto module = EngineProject::ExecutableDirectory() / RuntimeModule;
        if (fs::is_regular_file(module)) Load(module);
    });
#endif
}

void EndScene() {
    for (const auto& [key, instance] : instances) Destroy(key, instance);
    instances.clear();
    failed.clear();
    events.clear();
}

void QueueEvent(const char* name, const char* data) {
    if (library && name && events.size() < 64) events.emplace_back(name, data ? data : "");
}

void Update(float dt, bool playing, bool paused) {
    if (!playing) {
        if (!instances.empty() || !failed.empty()) EndScene();
        events.clear();
        return;
    }
    if (paused) {
        events.clear();
        return;
    }
    if (!library || !renderer) return;
    std::set<EntityScript> active;
    const auto collect = [&](const auto& models) {
        for (const auto& model : models)
            for (const auto& name : model.gameplay.nativeScripts)
                active.emplace(model.modelId, name);
    };
    collect(renderer->GetModels());
    collect(renderer->GetDynamicModels());

    for (auto it = instances.begin(); it != instances.end();) {
        if (active.contains(it->first)) { ++it; continue; }
        Destroy(it->first, it->second);
        it = instances.erase(it);
    }
    std::erase_if(failed, [&](const auto& key) { return !active.contains(key); });
    for (const auto& key : active) {
        if (failed.contains(key)) continue;
        auto existing = instances.find(key);
        if (existing == instances.end()) {
            auto type = types.find(key.second);
            if (type == types.end()) {
                Log("Unknown script type: " + key.second);
                failed.insert(key);
                continue;
            }
            void* object = nullptr;
            if (!Guard(key.second, [&] { object = type->second->create({&api, key.first}); }) || !object) {
                failed.insert(key);
                continue;
            }
            Instance instance{type->second, object, true};
            instance.enabled = Guard(key.second, [&] { instance.type->start(object); });
            existing = instances.emplace(key, instance).first;
        }
        auto& instance = existing->second;
        if (instance.enabled) {
            instance.enabled = Guard(key.second, [&] {
                for (const auto& [name, data] : events)
                    instance.type->event(instance.object, name.c_str(), data.c_str());
                instance.type->update(instance.object, dt);
            });
        }
    }
    events.clear();
}

#if defined(ENGINE_EDITOR)
namespace {
struct Handle {
    HANDLE value;
    ~Handle() { if (value && value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};

std::future<path> build;
path editorModule;
std::string buildStatus;
std::atomic<bool> cancelEditorBuild{false};

constexpr auto Example = R"cpp(#include "NativeScriptAPI.h"
#include <string_view>

using namespace Idontknow::Script;

class Rotate final : public Behaviour {
public:
    using Behaviour::Behaviour;
    void OnStart() { context.api->log("Rotate started"); }
    void OnUpdate(float dt) {
        Vec3 position{}, rotation{};
        if (context.api->getTransform(context.entity, &position, &rotation, nullptr)) {
            rotation.y += 45.0f * dt;
            if (rotation.y >= 360.0f) rotation.y -= 360.0f;
            context.api->setPose(context.entity, position, rotation);
        }
    }
};

class GameplayDemo final : public Behaviour {
public:
    using Behaviour::Behaviour;
    void OnStart() { context.api->log("Gameplay demo started"); }
    void OnUpdate(float dt) {
        elapsed += dt;
        if (elapsed < 2.0f) return;
        elapsed -= 2.0f;
        context.api->log("Gameplay demo tick");
    }
    void OnEvent(const char* name, const char*) {
        if (std::string_view(name) == "player_shoot") context.api->log("Player fired");
    }

private:
    float elapsed = 0.0f;
};

IDK_SCRIPT_EXPORT bool IdkGetScriptModule(std::uint32_t version, Module* module) {
    if (version != AbiVersion || !module) return false;
    static constexpr Type types[] = {
        MakeType<Rotate>("Rotate"), MakeType<GameplayDemo>("GameplayDemo")
    };
    *module = {types, 2};
    return true;
}
)cpp";

constexpr auto BuildDefinition = R"cmake(cmake_minimum_required(VERSION 3.20)
project(IdkGameScripts LANGUAGES CXX)
file(GLOB_RECURSE project_sources LIST_DIRECTORIES false "${IDK_SCRIPTS}/*.cpp")
add_library(GameScripts SHARED ${project_sources})
target_include_directories(GameScripts PRIVATE "${IDK_SDK}")
target_compile_features(GameScripts PRIVATE cxx_std_20)
target_compile_options(GameScripts PRIVATE /utf-8 /EHsc)
set_target_properties(GameScripts PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/module")
)cmake";

path ScriptSDK() {
    return EngineProject::ExecutableDirectory() / "ScriptSDK";
}

path FindCMake() {
    std::wstring search(32768, L'\0'), result(32768, L'\0');
    const DWORD length = GetEnvironmentVariableW(L"PATH", search.data(), static_cast<DWORD>(search.size()));
    if (length && length < search.size()) {
        const DWORD found = SearchPathW(search.c_str(), L"cmake.exe", nullptr,
            static_cast<DWORD>(result.size()), result.data(), nullptr);
        if (found && found < result.size()) return path(result.substr(0, found));
    }
    throw std::runtime_error("CMake was not found. Install CMake and add it to PATH.");
}

void RunCMake(const path& cmake, const std::wstring& arguments, const path& directory,
              const std::function<void()>& checkpoint) {
    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    Handle output{CreateFileW((directory / "compile.log").c_str(), FILE_APPEND_DATA,
        FILE_SHARE_READ, &security, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)};
    Handle input{CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        &security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)};
    Handle job{CreateJobObjectW(nullptr, nullptr)};
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (output.value == INVALID_HANDLE_VALUE || input.value == INVALID_HANDLE_VALUE || !job.value ||
        !SetInformationJobObject(job.value, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
        throw std::runtime_error("Cannot prepare C++ compiler process");

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = input.value;
    startup.hStdOutput = startup.hStdError = output.value;
    PROCESS_INFORMATION process{};
    std::wstring command = L"\"" + cmake.wstring() + L"\" " + arguments;
    if (!CreateProcessW(cmake.c_str(), command.data(), nullptr, nullptr, TRUE,
            CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, directory.c_str(), &startup, &process))
        throw std::runtime_error("Cannot start CMake for C++ scripts");

    Handle child{process.hProcess}, thread{process.hThread};
    if (!AssignProcessToJobObject(job.value, child.value)) {
        TerminateProcess(child.value, 1);
        throw std::runtime_error("Cannot track the C++ compiler process");
    }
    if (ResumeThread(thread.value) == DWORD(-1)) throw std::runtime_error("Cannot resume CMake");
    DWORD wait;
    while ((wait = WaitForSingleObject(child.value, 100)) == WAIT_TIMEOUT) {
        if (checkpoint) checkpoint();
    }
    DWORD exitCode = 0;
    if (wait != WAIT_OBJECT_0 || !GetExitCodeProcess(child.value, &exitCode) || exitCode != 0) {
        const auto logFile = directory / "compile.log";
        std::ifstream log(logFile, std::ios::binary | std::ios::ate);
        std::string error = "C++ compilation failed. Log: " + EngineProject::Utf8(logFile);
        if (log) {
            const auto length = static_cast<std::streamoff>(log.tellg());
            log.seekg((std::max)(std::streamoff{0}, length - 4096));
            error.append("\n");
            error.append(std::istreambuf_iterator<char>(log), std::istreambuf_iterator<char>());
        }
        throw std::runtime_error(error);
    }
}

void PollBuild() {
    if (!build.valid() || build.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
    path module;
    try {
        module = build.get();
        if (module.empty()) {
            Unload();
            std::error_code ignored;
            if (!editorModule.empty()) fs::remove(std::exchange(editorModule, {}), ignored);
            buildStatus = "No .cpp sources found in Source.";
            return;
        }
        Load(module);
        std::error_code ignored;
        if (!editorModule.empty()) fs::remove(editorModule, ignored);
        editorModule = std::move(module);
        buildStatus = "C++ scripts loaded.";
    } catch (const std::exception& error) {
        std::error_code ignored;
        if (!module.empty()) fs::remove(module, ignored);
        buildStatus = error.what();
        Log(buildStatus);
    }
}
} // namespace

path SourceDirectory(const EngineProject::Project& project) {
    const auto source = project.Resolve("Source");
    const auto legacy = project.Root() / "Scripts";
    std::error_code error;
    const auto status = fs::symlink_status(legacy, error);
    if (error && error != std::errc::no_such_file_or_directory)
        throw fs::filesystem_error("Cannot inspect the old Scripts folder", legacy, error);
    if (status.type() == fs::file_type::not_found) return source;
    const auto attributes = GetFileAttributesW(legacy.c_str());
    if (!fs::is_directory(status) || attributes == INVALID_FILE_ATTRIBUTES ||
        (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
        throw std::runtime_error("The old Scripts path is not a regular directory");
    if (fs::is_empty(legacy)) return source;
    if (fs::exists(source))
        throw std::runtime_error("Source and Scripts both contain project paths. Move the old files into Source after checking for duplicates.");

    fs::rename(legacy, source, error);
    if (error && !(fs::is_directory(source) && !fs::exists(legacy)))
        throw fs::filesystem_error("Cannot move Scripts to Source", legacy, source, error);
    return source;
}

bool Compile(const path& sources, const path& work, const path& destination,
             const std::function<void()>& checkpoint) {
    if (!fs::exists(sources)) return false;
    bool hasSources = false;
    for (const auto& entry : fs::recursive_directory_iterator(sources)) {
        if (checkpoint) checkpoint();
        if (GetFileAttributesW(entry.path().c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)
            throw std::runtime_error("C++ script folders cannot contain linked files");
        hasSources |= entry.is_regular_file() && entry.path().extension() == L".cpp";
    }
    if (!hasSources) return false;

    const auto sdk = ScriptSDK();
    if (!fs::is_regular_file(sdk / "NativeScriptAPI.h"))
        throw std::runtime_error("NativeScriptAPI.h is missing from the engine ScriptSDK folder");
    const auto cmake = FindCMake();
    fs::create_directories(work);
    Handle lock{CreateFileW((work / "compile.lock").c_str(), GENERIC_WRITE, 0, nullptr,
        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr)};
    if (lock.value == INVALID_HANDLE_VALUE) throw std::runtime_error("C++ compiler workspace is in use");
    std::ofstream(work / "compile.log", std::ios::trunc).close();
    std::ofstream recipe(work / "CMakeLists.txt", std::ios::binary);
    recipe << BuildDefinition;
    recipe.close();
    if (!recipe) throw std::runtime_error("Cannot write the C++ scripts build configuration");

    RunCMake(cmake, L"-S . -B build -A x64 \"-DIDK_SCRIPTS=" + sources.wstring() +
        L"\" \"-DIDK_SDK=" + sdk.wstring() + L"\"", work, checkpoint);
    RunCMake(cmake, L"--build build --config Release --parallel 2", work, checkpoint);
    fs::create_directories(destination.parent_path());
    fs::copy_file(work / "build/module/GameScripts.dll", destination, fs::copy_options::overwrite_existing);
    return true;
}

bool SupportsRuntime(const path& executable) {
    // Inspect the ABI export without resolving imports or running initializers.
    const auto image = LoadLibraryExW(executable.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    if (!image) return false;
    const bool supported = GetProcAddress(image, "IdkNativeScriptAbi1") != nullptr;
    FreeLibrary(image);
    return supported;
}

void DrawStudio(bool& open) {
    PollBuild();
    if (!open) return;
    if (ImGui::Begin("C++ Script Studio", &open) && EngineProject::active) {
        const auto& project = EngineProject::current;
        const auto openSource = [&](const path& file) {
            const auto directory = file.parent_path();
            SHELLEXECUTEINFOW request{};
            request.cbSize = sizeof(request);
            request.fMask = SEE_MASK_FLAG_NO_UI;
            request.hwnd = window ? window->GetHWND() : nullptr;
            request.lpVerb = L"open";
            request.lpFile = file.c_str();
            request.lpDirectory = directory.c_str();
            request.nShow = SW_SHOWNORMAL;
            if (ShellExecuteExW(&request)) return;

            const DWORD error = GetLastError();
            if (error == ERROR_NO_ASSOCIATION) {
                const OPENASINFO choice{file.c_str(), nullptr, OAIF_EXEC};
                const HRESULT result = SHOpenWithDialog(request.hwnd, &choice);
                if (SUCCEEDED(result) || result == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return;
                throw std::runtime_error("Windows could not open the app picker (" + std::to_string(result) + ")");
            }
            throw std::runtime_error("Cannot open " + EngineProject::Utf8(file) +
                " (" + std::to_string(error) + ")");
        };
        const auto reportAction = [&](const char* label, const auto& action) {
            try {
                action();
            } catch (const std::exception& error) {
                buildStatus = error.what();
                Log(std::string(label) + ": " + buildStatus);
            }
        };
        ImGui::TextUnformatted("Project sources: Source/");
        ImGui::BeginDisabled(build.valid());
        if (ImGui::Button("Create example script")) reportAction("Create example", [&] {
            SourceDirectory(project);
            const auto file = project.Resolve("Source/GameScripts.cpp");
            fs::create_directories(file.parent_path());
            {
                Handle output{CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr,
                    CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr)};
                if (output.value == INVALID_HANDLE_VALUE) {
                    if (GetLastError() != ERROR_FILE_EXISTS)
                        throw std::runtime_error("Cannot create Source/GameScripts.cpp");
                    buildStatus = "Opening Source/GameScripts.cpp";
                } else {
                    const auto length = static_cast<DWORD>(std::char_traits<char>::length(Example));
                    DWORD written = 0;
                    if (!WriteFile(output.value, Example, length, &written, nullptr) || written != length)
                        throw std::runtime_error("Cannot write the example script");
                    buildStatus = "Created Source/GameScripts.cpp";
                }
            }
            openSource(file);
        });
        ImGui::SameLine();
        if (ImGui::Button("Build and reload")) reportAction("Build scripts", [&] {
            const auto sources = SourceDirectory(project);
            const auto work = project.Resolve("Saved/NativeScripts");
            const auto destination = work / ("GameScripts-" +
                std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()) + ".dll");
            buildStatus = "Compiling C++ scripts...";
            cancelEditorBuild.store(false);
            build = std::async(std::launch::async, [sources, work, destination] {
                return Compile(sources, work, destination, [] {
                    if (cancelEditorBuild.load() || EngineLog::closeRequested)
                        throw std::runtime_error("C++ compilation cancelled");
                }) ? destination : path{};
            });
        });
        ImGui::EndDisabled();
        if (ImGui::BeginCombo("##sourceFile", "Open in default editor")) {
            reportAction("Open source", [&] {
                const auto sources = SourceDirectory(project);
                std::vector<path> files;
                if (fs::is_directory(sources)) {
                    for (const auto& entry : fs::recursive_directory_iterator(sources)) {
                        const auto ext = entry.path().extension();
                        if (entry.is_regular_file() && (ext == L".cpp" || ext == L".h" ||
                            ext == L".hpp" || ext == L".inl"))
                            files.push_back(entry.path().lexically_relative(sources));
                    }
                }
                std::sort(files.begin(), files.end());
                for (const auto& file : files) {
                    const auto label = EngineProject::Utf8(file);
                    if (ImGui::Selectable(label.c_str()))
                        openSource(project.Resolve("Source/" + label));
                }
                if (files.empty()) ImGui::TextDisabled("No C++ source files");
            });
            ImGui::EndCombo();
        }
        if (!buildStatus.empty()) ImGui::TextWrapped("%s", buildStatus.c_str());
        for (const auto& [name, type] : types) ImGui::BulletText("%s", name.c_str());
    }
    ImGui::End();
}

bool DrawInspector(std::vector<std::string>& scripts) {
    ImGui::SeparatorText("C++ Scripts");
    bool changed = false;
    for (size_t i = 0; i < scripts.size();) {
        ImGui::PushID(static_cast<int>(i));
        const auto& name = scripts[i];
        ImGui::TextUnformatted(name.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove script")) {
            scripts.erase(scripts.begin() + i);
            changed = true;
        } else {
            if (!types.contains(name)) {
                ImGui::SameLine();
                ImGui::TextDisabled("(not loaded)");
            }
            ++i;
        }
        ImGui::PopID();
    }
    ImGui::BeginDisabled(types.empty() || scripts.size() >= EngineScene::MaxNativeScripts);
    if (ImGui::BeginCombo("Add C++ script", "Select a script type")) {
        for (const auto& entry : types) {
            if (std::find(scripts.begin(), scripts.end(), entry.first) == scripts.end() &&
                ImGui::Selectable(entry.first.c_str())) {
                scripts.push_back(entry.first);
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();
    return changed;
}
#endif

void Shutdown() {
#if defined(ENGINE_EDITOR)
    if (build.valid()) {
        cancelEditorBuild.store(true);
        try {
            const auto module = build.get();
            std::error_code ignored;
            if (!module.empty()) fs::remove(module, ignored);
        } catch (const std::exception& error) {
            Log(error.what());
        }
    }
#endif
    Unload();
#if defined(ENGINE_EDITOR)
    std::error_code ignored;
    if (!editorModule.empty()) fs::remove(std::exchange(editorModule, {}), ignored);
#endif
    renderer = nullptr;
    window = nullptr;
}

} // namespace EngineScript::Native
#endif
