#include "windows_scene_dialog.hpp"

#include <windows.h>
#include <shobjidl.h>
#include <wrl/client.h>
#include <filesystem>
#include <memory>
#include <string>

namespace {
using Microsoft::WRL::ComPtr;

struct Request {
    HWND owner;
    bool allowImport;
    SDL_DialogFileCallback callback;
    void* userdata;
    std::filesystem::path folder;
};

HRESULT pick(const Request& request, std::string& path) {
    ComPtr<IFileOpenDialog> dialog;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(dialog.GetAddressOf()));
    if (FAILED(hr)) return hr;
    ComPtr<IShellItem> folder;
    hr = SHCreateItemFromParsingName(request.folder.c_str(), nullptr, IID_PPV_ARGS(folder.GetAddressOf()));
    if (FAILED(hr)) return hr;
    // SetFolder overrides the shell's remembered location for this invocation.
    hr = dialog->SetFolder(folder.Get());
    if (FAILED(hr)) return hr;
    const COMDLG_FILTERSPEC types[] = {{L"ToyFix scenes and FBX", L"*.toyfix;*.fbx"},
                                      {L"ToyFix scenes", L"*.toyfix"}, {L"FBX scenes", L"*.fbx"}};
    hr = dialog->SetFileTypes(request.allowImport ? 3 : 1, request.allowImport ? types : types + 1);
    if (FAILED(hr)) return hr;
    FILEOPENDIALOGOPTIONS options;
    hr = dialog->GetOptions(&options);
    if (FAILED(hr)) return hr;
    hr = dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR);
    if (FAILED(hr)) return hr;
    hr = dialog->Show(request.owner);
    if (FAILED(hr)) return hr;
    ComPtr<IShellItem> item;
    hr = dialog->GetResult(item.GetAddressOf());
    if (FAILED(hr)) return hr;
    PWSTR filename = nullptr;
    hr = item->GetDisplayName(SIGDN_FILESYSPATH, &filename);
    if (FAILED(hr)) return hr;
    std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owned(filename, CoTaskMemFree);
    path = std::filesystem::path(filename).u8string();
    return S_OK;
}

int SDLCALL run(void* data) {
    std::unique_ptr<Request> request(static_cast<Request*>(data));
    std::string path;
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(hr)) {
        try {
            hr = pick(*request, path);
        } catch (const std::exception& e) {
            SDL_Log("Scene dialog: %s", e.what());
            hr = E_FAIL;
        }
        CoUninitialize();
    }
    if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return 0;
    if (FAILED(hr)) {
        SDL_SetError("Windows scene dialog failed (HRESULT 0x%08lx)", static_cast<unsigned long>(hr));
        request->callback(request->userdata, nullptr, -1);
        return 1;
    }
    const char* files[] = {path.c_str(), nullptr};
    request->callback(request->userdata, files, 0);
    return 0;
}
}

void openWindowsSceneDialog(SDL_Window* window, bool allowImport,
                            SDL_DialogFileCallback callback, void* userdata) {
    const char* base = SDL_GetBasePath();
    if (!base) return callback(userdata, nullptr, -1);
    auto owner = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                                          SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    auto* request = new Request{owner, allowImport, callback, userdata, std::filesystem::u8path(base)};
    if (auto* thread = SDL_CreateThread(run, "scene dialog", request)) {
        SDL_DetachThread(thread);
    } else {
        delete request;
        callback(userdata, nullptr, -1);
    }
}
