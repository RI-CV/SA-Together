#pragma once
#include <string>
#include <vector>

namespace coop::launcher::shell {

// The folder chooser of Windows; empty when the player closes it. The path ends with a backslash.
std::wstring PickFolder(const std::wstring& start = L"");
// The file chooser, several at once; types: "*.asi;*.cs". Empty when the player closes it.
std::vector<std::wstring> PickFiles(const wchar_t* name, const wchar_t* types);
bool Recycle(const std::vector<std::wstring>& files);  // to the recycle bin, without a question of Windows
void Open(const std::wstring& urlOrPath);   // a link in the browser, a folder in Explorer
void ShowInExplorer(const std::wstring& file);
bool Restart(bool asAdmin);                  // starts the launcher again (elevated when asked) and returns true
bool CopyText(const std::wstring& text);     // to the clipboard
std::wstring ClipboardText();                // one line of the clipboard's text, trimmed; empty when there is none

}  // namespace coop::launcher::shell
