#pragma once
#include <cstdint>
#include <string>

namespace coop::ui {

// The mod's window (F9 / shown automatically in the main menu), laid out as the game's own menus (SaMenu.h): at the left
// joining, hosting and the open games, or the session's players; the game's tabs while it is played; the settings' four
// pages. At the right the one that is open. It alone takes the keys and the mouse, whatever it shows.
void SetConnectMenuVisible(bool visible);
bool IsConnectMenuVisible();
// The tabs' own keys, when the player gave them any: the window open on that tab, or closed when it shows it already.
// Home: the players of a session
enum class MenuTab { Home, Skins, Anims, Vehicles };
void ToggleConnectMenuTab(MenuTab tab);
// when their key opened it on the animations (0: it did not): a cheat code beginning with it (U) and typed on closes it
// and goes to the game
uint64_t ConnectMenuAnimsMs();
// the window on its list of open games, as its item opens it but without asking the servers (the stand's pictures fill
// the list themselves)
void ShowOpenGames();
// the launcher gives an invite link opened while the game runs: the window asks its host at once and
// shows how it goes. False: no link in the text.
bool OpenInviteLink(const std::string& text);
void ConnectMenuKey(int vk);  // a key pressed while it is open: none of them reaches the game
void ProcessConnectMenu();  // per frame, before rendering
void RenderConnectMenu();

}  // namespace coop::ui
