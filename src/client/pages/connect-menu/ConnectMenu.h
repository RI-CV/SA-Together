#pragma once
#include <string>

namespace coop::ui {

// The mod's window (F9 / shown automatically in the main menu), laid out as the game's own menus (SaMenu.h): at the left
// joining, hosting, the open games or the session, and the settings' four pages; at the right the one that is open.
void SetConnectMenuVisible(bool visible);
bool IsConnectMenuVisible();
// the window on its list of open games, as its item opens it but without asking the servers (the stand's pictures fill
// the list themselves)
void ShowOpenGames();
// the launcher gives an invite link opened while the game runs: the window asks its host at once and
// shows how it goes. False: no link in the text.
bool OpenInviteLink(const std::string& text);
// a key pressed while its keys page waits for one: taken as that action's key (true: the key is used up)
bool ConnectMenuKey(int vk);
void ProcessConnectMenu();  // per frame, before rendering
void RenderConnectMenu();

}  // namespace coop::ui
