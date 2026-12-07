#pragma once

#if defined(_WIN32) && !defined(ENGINE_SERVER)

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

class Renderer;
class Window;
namespace EngineProject { struct Project; }

namespace EngineScript::Native {

inline constexpr auto RuntimeModule = "ThirdParty/Idontknow/GameScripts.dll";

void Initialize(Renderer& renderer, Window& window);
void EndScene();
void Shutdown();
void Update(float dt, bool playing, bool paused);
void QueueEvent(const char* name, const char* data = "");

#if defined(ENGINE_EDITOR)
std::filesystem::path SourceDirectory(const EngineProject::Project& project);
bool Compile(const std::filesystem::path& sources, const std::filesystem::path& work,
             const std::filesystem::path& destination, const std::function<void()>& checkpoint = {});
bool SupportsRuntime(const std::filesystem::path& executable);
void DrawStudio(bool& open);
bool DrawInspector(std::vector<std::string>& types);
#endif

} // namespace EngineScript::Native

#endif
