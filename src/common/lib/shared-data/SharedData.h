#pragma once
// The folder of the files the launcher and the game share, %LOCALAPPDATA%\SA-Together: the favourite hosts and the
// host's identity (common/api/lobby).
#include <string>

namespace coop::shared_data {

std::wstring Folder();  // with its backslash; empty when Windows names none. SATOGETHER_LAUNCHER_DATA (tests) replaces it

// One program at a time, from reading a file to writing it; the other waits a second and a half at most
class Lock {
public:
    explicit Lock(const wchar_t* name);
    ~Lock();
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
    bool Held() const { return m_held; }

private:
    void* m_mutex;
    bool m_held;
};

}  // namespace coop::shared_data
