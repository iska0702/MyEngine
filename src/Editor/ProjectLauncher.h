#pragma once
#include "Project.h"
#if defined(_WIN32)
#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include <wrl/implements.h>
#pragma comment(lib,"comctl32.lib")
namespace EngineProject {
inline fs::path ExecutableDirectory(){wchar_t path[32768]{};GetModuleFileNameW(nullptr,path,32768);return fs::path(path).parent_path();}
inline fs::path PickProject(HWND owner=nullptr){
    wchar_t file[32768]{};
    OPENFILENAMEW d{};d.lStructSize=sizeof(d);d.hwndOwner=owner;d.lpstrFilter=L"Idontknow Project (*.idkp)\0*.idkp\0\0";
    d.lpstrFile=file;d.nMaxFile=32768;d.lpstrDefExt=L"idkp";d.lpstrTitle=L"Open project";
    d.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|OFN_FILEMUSTEXIST;
    return GetOpenFileNameW(&d)?fs::path(file):fs::path();
}

inline fs::path ProjectTemplateContent() {
    const auto installation = ExecutableDirectory().parent_path();
    const auto templates = installation / "Templates/Default/Content";
    return fs::is_directory(templates) ? templates : installation / "src/Content";
}

class ProjectNameEvents final : public Microsoft::WRL::RuntimeClass<
    Microsoft::WRL::RuntimeClassFlags<Microsoft::WRL::ClassicCom>, IFileDialogEvents> {
public:
    static constexpr DWORD NameControl = 101;
    std::wstring name;

    IFACEMETHODIMP OnFileOk(IFileDialog* dialog) override {
        Microsoft::WRL::ComPtr<IFileDialogCustomize> controls;
        PWSTR value = nullptr;
        const auto result = SUCCEEDED(dialog->QueryInterface(IID_PPV_ARGS(&controls)))
            ? controls->GetEditBoxText(NameControl, &value) : E_NOINTERFACE;
        try {
            name.assign(SUCCEEDED(result) && value ? value : L"");
        } catch (...) {
            CoTaskMemFree(value);
            return E_OUTOFMEMORY;
        }
        CoTaskMemFree(value);
        if (!name.empty() && name.front() != L' ' && name.back() != L' ' &&
            name.back() != L'.' && name.find_first_of(L"<>:\"/\\|?*") == std::wstring::npos)
            return S_OK;

        Microsoft::WRL::ComPtr<IOleWindow> window;
        HWND owner = nullptr;
        if (SUCCEEDED(dialog->QueryInterface(IID_PPV_ARGS(&window)))) window->GetWindow(&owner);
        MessageBoxW(owner, L"Enter a valid name in the Project name field.",
            L"Create project", MB_OK | MB_ICONWARNING);
        return S_FALSE;
    }

    IFACEMETHODIMP OnFolderChanging(IFileDialog*, IShellItem*) override { return S_OK; }
    IFACEMETHODIMP OnFolderChange(IFileDialog*) override { return S_OK; }
    IFACEMETHODIMP OnSelectionChange(IFileDialog*) override { return S_OK; }
    IFACEMETHODIMP OnShareViolation(IFileDialog*, IShellItem*, FDE_SHAREVIOLATION_RESPONSE* response) override {
        *response = FDESVR_DEFAULT;
        return S_OK;
    }
    IFACEMETHODIMP OnTypeChange(IFileDialog*) override { return S_OK; }
    IFACEMETHODIMP OnOverwrite(IFileDialog*, IShellItem*, FDE_OVERWRITE_RESPONSE* response) override {
        *response = FDEOR_DEFAULT;
        return S_OK;
    }
};

inline fs::path PickNewProjectFolder(HWND owner = nullptr) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IFileOpenDialog> dialog;
    if (FAILED(CoCreateInstance(__uuidof(FileOpenDialog), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))))
        throw std::runtime_error("Cannot open the project folder picker");
    FILEOPENDIALOGOPTIONS options{};
    ComPtr<IFileDialogCustomize> controls;
    if (FAILED(dialog->GetOptions(&options)) ||
        FAILED(dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST)) ||
        FAILED(dialog->SetTitle(L"Create project in selected parent folder")) ||
        FAILED(dialog->SetOkButtonLabel(L"Create project")) ||
        FAILED(dialog.As(&controls)) ||
        FAILED(controls->AddText(100, L"Project name")) ||
        FAILED(controls->AddEditBox(ProjectNameEvents::NameControl, L"NewProject")))
        throw std::runtime_error("Cannot configure the project folder picker");

    const auto projects = ExecutableDirectory().parent_path() / "Projects";
    ComPtr<IShellItem> initialFolder;
    if (SUCCEEDED(SHCreateItemFromParsingName(projects.c_str(), nullptr, IID_PPV_ARGS(&initialFolder))))
        dialog->SetDefaultFolder(initialFolder.Get());

    const auto events = Microsoft::WRL::Make<ProjectNameEvents>();
    DWORD subscription = 0;
    if (!events || FAILED(dialog->Advise(events.Get(), &subscription)))
        throw std::runtime_error("Cannot subscribe to project folder confirmation");
    const auto result = dialog->Show(owner);
    dialog->Unadvise(subscription);
    if (result == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return {};
    if (FAILED(result)) throw std::runtime_error("Cannot select the project's parent folder");

    ComPtr<IShellItem> parent;
    struct DialogString {
        PWSTR value = nullptr;
        ~DialogString() { CoTaskMemFree(value); }
    } directory;
    if (FAILED(dialog->GetResult(&parent)) ||
        FAILED(parent->GetDisplayName(SIGDN_FILESYSPATH, &directory.value)) || events->name.empty())
        throw std::runtime_error("Cannot read the confirmed project folder and name");
    return fs::path(directory.value) / events->name;
}
inline void RegisterFileType(){
    std::wstring command=L"\""+(ExecutableDirectory()/L"Idontknow.exe").wstring()+L"\" \"%1\"";
    auto set=[](const wchar_t* path,const std::wstring& value){HKEY key{};if(RegCreateKeyExW(HKEY_CURRENT_USER,path,0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)==ERROR_SUCCESS){RegSetValueExW(key,nullptr,0,REG_SZ,reinterpret_cast<const BYTE*>(value.c_str()),static_cast<DWORD>((value.size()+1)*sizeof(wchar_t)));RegCloseKey(key);}};
    set(L"Software\\Classes\\Idontknow.Project\\shell\\build",L"Build project");
    set(L"Software\\Classes\\Idontknow.Project\\shell\\build\\command",L"\""+(ExecutableDirectory()/L"Idontknow.exe").wstring()+L"\" --build-project \"%1\"");
    set(L"Software\\Classes\\.idkp",L"Idontknow.Project");set(L"Software\\Classes\\Idontknow.Project",L"Idontknow Project");set(L"Software\\Classes\\Idontknow.Project\\shell\\open\\command",command);
}
inline bool LaunchProjectPicker(){
    const TASKDIALOG_BUTTON buttons[]={{101,L"Open project (.idkp)"},{102,L"Create project"}};
    TASKDIALOGCONFIG c{};c.cbSize=sizeof(c);c.pszWindowTitle=L"Idontknow — Projects";c.pszMainInstruction=L"Open or create a project";
    c.pszContent=L"The editor works with .idkp project files.";c.dwCommonButtons=TDCBF_CANCEL_BUTTON;c.pButtons=buttons;c.cButtons=2;c.nDefaultButton=101;
    int chosen=0;if(FAILED(TaskDialogIndirect(&c,&chosen,nullptr,nullptr))||chosen==IDCANCEL)return false;
    const auto path = chosen == 102 ? PickNewProjectFolder() : PickProject();
    if (path.empty()) return false;
    if (chosen == 102) CreateInFolder(path, ProjectTemplateContent());
    else Open(path);
    return true;
}

}
#endif
