#pragma once
#include <windows.h>

namespace launcher {

// Creates the launcher's window and runs it until it closes. The return value is the process's exit code.
int RunMainWindow(HINSTANCE instance);

}  // namespace launcher
