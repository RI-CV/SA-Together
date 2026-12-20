#pragma once
#include <string>
#include <vector>

#include "shared/gfx/Painter.h"

namespace coop::launcher::art {

// The player's own pictures of the menu: copies in %LOCALAPPDATA%\SA-Together\arte, out of the game's folder so that an
// update leaves them alone. arte.ini there has how each one is shown.

enum class Mode { Game, Own, Mixed };     // whose pictures the menu shows
enum class Kind { Hero, Back, Viewer };  // a character of the main screen, a picture of the top right corner, the skins' place
constexpr int kKinds = 3;

struct Item {
    std::wstring file;  // its name in the folder
    Kind kind = Kind::Hero;
    bool hidden = false;
    float size = 0.5f, x = 0.5f, y = 0.5f;  // 0..1, what the bars show
    enum class State { Unread, Ready, Damaged, TooBig } state = State::Unread;
    gfx::Pic pic = gfx::Pic::Count;
};

// Where a character stands, from the window's bottom right corner (canvas px)
struct Place {
    gfx::Pic pic;
    float right, w, h, down = 0;
};

void Load();     // the settings and the folder's pictures
void Refresh();  // the folder may have changed
void Save();
std::vector<Item>& All();
Mode Current();
void SetMode(Mode mode);

bool Ready(Item& item);      // reads its picture on the first call; false: damaged or too big
void Changed(Item& item);    // after its size, place or kind changed
void Reset(Item& item);      // the size and place a picture of its kind begins with
Place PlaceOf(const Item& item);

struct Added {
    int count = 0;
    std::vector<std::wstring> damaged, tooBig;
    bool error = false;  // the copy could not be written
};
Added Add(const std::vector<std::wstring>& files);
bool Remove(int index);  // the copy goes to the recycle bin

// What the menu shows: own pictures not hidden and readable, as the mode says
std::vector<int> Heroes();               // indexes in All()
gfx::Pic Backdrop(gfx::Pic game);        // the picture of a screen that has this one of the game's
gfx::Pic Stage();                        // behind the model of «Skins»
inline bool IsOwn(gfx::Pic pic) { return pic > gfx::Pic::Count; }

int& Chosen();  // the one whose page is open

std::wstring Folder();

}  // namespace coop::launcher::art
