#pragma once
#include "shared/ui/sa-menu/SaMenu.h"

namespace coop::ui {

// The F9 window's first tab in a session: the players with their role, money and ping, what can be done
// for each (a weapon, money, /tp and /tphere, how loud we hear that voice), the session's figures, and for the host the
// code for a friend.
void RenderPlayersView(sa::Page& p);
// Our server_id, copied by a click (common/api/lobby/HostIdentity.h): under the players and on the "Host a game" page.
// Nothing when the page has no room for it
// Under it (2.0.3): the friend's pass to copy, and the new trust secret that makes every pass given before useless
void HostIdRow(sa::Page& p);
// The players' trust and block (common/api/lobby/Favorites.h): the host for those let in by a signed request, a partner
// for the host whose server_id the list proved
void FriendRows(sa::Page& p);
void SetJoinedHost(const std::string& serverId, const std::string& host);  // the partner's host, empty: not proven
void ResetPlayersView();   // the tab is left: what was being given goes
bool ClosePlayersStrip();  // Esc: the line open under the players closes first; false: none was open

}  // namespace coop::ui
