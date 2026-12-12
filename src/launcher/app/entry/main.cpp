// sa_together.exe: SA:Together's launcher. It lies in the game folder: plays the game, switches the mod on and off,
// manages skins and other mods, and installs any version published on GitHub (newer or older).
#include <windows.h>
#include <commctrl.h>
#include <objbase.h>

#include "app/window/MainWindow.h"
#include "shared/config/Settings.h"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);  // the file dialogs
    INITCOMMONCONTROLSEX icc{sizeof icc, ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    launcher::settings::Load();
    int code = launcher::RunMainWindow(instance);
    CoUninitialize();
    return code;
}
