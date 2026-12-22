#include "common/lib/shared-data/SharedData.h"

#include <windows.h>

namespace coop::shared_data {

std::wstring Folder() {
    wchar_t dir[MAX_PATH];
    for (const wchar_t* name : {L"SATOGETHER_LAUNCHER_DATA", L"LOCALAPPDATA"}) {  // the first: tests, as the launcher's Paths
        DWORD n = GetEnvironmentVariableW(name, dir, MAX_PATH);
        if (!n || n >= MAX_PATH) continue;
        std::wstring out = dir;
        if (out.back() != L'\\') out += L'\\';
        return name[0] == L'L' ? out + L"SA-Together\\" : out;
    }
    return L"";
}

Lock::Lock(const wchar_t* name) : m_mutex(CreateMutexW(nullptr, FALSE, name)), m_held(false) {
    DWORD r = m_mutex ? WaitForSingleObject(m_mutex, 1500) : WAIT_FAILED;
    m_held = r == WAIT_OBJECT_0 || r == WAIT_ABANDONED;
}

Lock::~Lock() {
    if (m_held) ReleaseMutex(m_mutex);
    if (m_mutex) CloseHandle(m_mutex);
}

}  // namespace coop::shared_data
