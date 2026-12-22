#include "shared/lib/shell/Shell.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

namespace coop::launcher::shell {

std::wstring PickFolder(const std::wstring& start) {
    std::wstring out;
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return out;
    DWORD options = 0;
    dlg->GetOptions(&options);
    dlg->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    if (!start.empty()) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(start.c_str(), nullptr, IID_PPV_ARGS(&item)))) {
            dlg->SetFolder(item);
            item->Release();
        }
    }
    if (SUCCEEDED(dlg->Show(GetActiveWindow()))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                out = path;
                if (!out.empty() && out.back() != L'\\') out += L'\\';
            }
            CoTaskMemFree(path);
            item->Release();
        }
    }
    dlg->Release();
    return out;
}

std::vector<std::wstring> PickFiles(const wchar_t* name, const wchar_t* types) {
    std::vector<std::wstring> out;
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return out;
    DWORD options = 0;
    dlg->GetOptions(&options);
    dlg->SetOptions(options | FOS_ALLOWMULTISELECT | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST);
    COMDLG_FILTERSPEC filter{name, types};
    dlg->SetFileTypes(1, &filter);
    IShellItemArray* items = nullptr;
    if (SUCCEEDED(dlg->Show(GetActiveWindow())) && SUCCEEDED(dlg->GetResults(&items))) {
        DWORD count = 0;
        items->GetCount(&count);
        for (DWORD i = 0; i < count; ++i) {
            IShellItem* item = nullptr;
            if (FAILED(items->GetItemAt(i, &item))) continue;
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) out.push_back(path);
            CoTaskMemFree(path);
            item->Release();
        }
        items->Release();
    }
    dlg->Release();
    return out;
}

bool Recycle(const std::vector<std::wstring>& files) {
    if (files.empty()) return true;
    std::wstring list;
    for (const std::wstring& f : files) list += f + L'\0';
    list += L'\0';
    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = list.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    return SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted;
}

void Open(const std::wstring& urlOrPath) { ShellExecuteW(nullptr, L"open", urlOrPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL); }

void ShowInExplorer(const std::wstring& file) {
    std::wstring args = L"/select,\"" + file + L"\"";
    ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
}

bool Restart(bool asAdmin) {
    wchar_t self[MAX_PATH * 2];
    GetModuleFileNameW(nullptr, self, MAX_PATH * 2);
    return (INT_PTR)ShellExecuteW(nullptr, asAdmin ? L"runas" : L"open", self, nullptr, nullptr, SW_SHOWNORMAL) > 32;
}

bool CopyText(const std::wstring& text) {
    if (!OpenClipboard(nullptr)) return false;
    EmptyClipboard();
    bool done = false;
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t))) {
        memcpy(GlobalLock(mem), text.c_str(), (text.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(mem);
        done = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
        if (!done) GlobalFree(mem);
    }
    CloseClipboard();
    return done;
}

std::wstring ClipboardText() {
    std::wstring out;
    if (!OpenClipboard(nullptr)) return out;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (auto* p = (const wchar_t*)GlobalLock(h)) {
            out.assign(p, wcsnlen(p, 512));
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    if (size_t nl = out.find_first_of(L"\r\n"); nl != std::wstring::npos) out.resize(nl);
    while (!out.empty() && (out.back() == L' ' || out.back() == L'\t')) out.pop_back();
    while (!out.empty() && (out.front() == L' ' || out.front() == L'\t')) out.erase(out.begin());
    return out;
}

}  // namespace coop::launcher::shell
