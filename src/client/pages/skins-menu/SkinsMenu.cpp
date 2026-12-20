// The F4 window (SkinsMenu.h). The list, wearing one and the preview's picture are the features' (features/skins,
// features/anims), the look is the U window's.
#include "pages/skins-menu/SkinsMenu.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "entities/skin/OwnSkins.h"
#include "features/anims/Emotes.h"
#include "features/skin-share/SkinShare.h"
#include "features/skins/Skins.h"
#include "shared/config/Config.h"
#include "shared/game/Game.h"
#include "shared/lib/core/Core.h"
#include "shared/ui/chat/Chat.h"
#include "shared/ui/input/Input.h"
#include "shared/ui/renderer/Renderer.h"
#include "shared/ui/widgets/Widgets.h"

namespace coop::ui {

namespace {
using skins::Skin;
using w::kSaBlue, w::kSaMuted, w::kSaRed, w::kSaLine;
constexpr uint32_t kText = 0xFFE6E9EF;
constexpr uint32_t kGold = 0xFFE2C063;
using skin::kPortrait;

bool g_visible = false;
bool g_captured = false;
int g_arrivals = 0;  // skin::Arrivals() the list was last drawn with
skins::Group g_group = skins::MEN;
int g_sel[skins::GROUPS] = {};
std::wstring g_find;  // typed: the skins of every tab with these words, instead of the tab's
int g_findSel = 0;
std::map<std::wstring, void*> g_portraits;  // by path, null: no such picture. Made when a row first shows it
int g_scroll = 0;
float g_view = 0.0f;
uint64_t g_viewMs = 0;
bool g_reveal = false;
int g_clickRow = -1;  // a double click: the same row of the same tab
uint64_t g_clickMs = 0;
float g_dragX = -1.0f;
int g_shown = -1;        // the model in the preview
uint64_t g_movedMs = 0;  // a key last moved the choice then
std::string g_note;
bool g_noteError = false;
uint64_t g_noteUntil = 0;

void Note(const std::string& text, bool error) { g_note = text, g_noteError = error, g_noteUntil = NowMs() + 6000; }

// the text cut to the width with an ellipsis (a long title of a pack)
std::string Fit(FontId f, std::string text, float width) {
    auto& g = Gfx();
    if (g.TextWidth(f, text) <= width) return text;
    std::wstring w = Widen(text);
    while (!w.empty() && g.TextWidthW(f, w + L"\u2026") > width) w.pop_back();
    return Narrow(w + L"\u2026");
}

bool Hovered(float x, float y, float w, float h) {
    auto& st = In().State();
    return st.mouseX >= x && st.mouseX < x + w && st.mouseY >= y && st.mouseY < y + h;
}

std::vector<const Skin*> Items(skins::Group g) {
    std::vector<const Skin*> v;
    for (const Skin& s : skins::List())
        if (g == skins::FAVOURITES ? skins::IsFavourite(s) : s.group == g) v.push_back(&s);
    return v;
}

// small letters without their accents: "pinera" finds "Piñera"
std::wstring Plain(const std::wstring& text) {
    std::wstring out(text.size() * 4 + 4, L'\0');
    int n = text.empty() ? 0 : FoldStringW(MAP_COMPOSITE, text.data(), (int)text.size(), out.data(), (int)out.size());
    out.resize((size_t)std::max(n, 0));
    std::erase_if(out, [](wchar_t c) { return c >= 0x300 && c < 0x370; });
    CharLowerBuffW(out.data(), (DWORD)out.size());
    return out;
}

// every word typed is in its name, its file's, its title or its number
std::vector<const Skin*> Found() {
    std::vector<std::string> words;
    for (const std::string& w : Split(Narrow(Plain(g_find)), ' '))
        if (!w.empty()) words.push_back(w);
    std::vector<const Skin*> v;
    for (const Skin& s : skins::List()) {
        std::string in = Narrow(Plain(Widen(s.name + "\n" + s.file + "\n" + s.pack + (s.file.empty() ? "\n" + std::to_string(s.model) : ""))));
        if (std::all_of(words.begin(), words.end(), [&](const std::string& w) { return in.find(w) != std::string::npos; })) v.push_back(&s);
    }
    return v;
}

void* Portrait(const std::wstring& path) {
    if (path.empty()) return nullptr;
    auto [it, fresh] = g_portraits.try_emplace(path, nullptr);
    if (!fresh) return it->second;
    std::vector<uint8_t> bytes;
    WIN32_FILE_ATTRIBUTE_DATA at;
    constexpr size_t size = kPortrait * kPortrait * 4;
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &at) && !at.nFileSizeHigh && at.nFileSizeLow == size &&
        ReadFileBytes(path, bytes) && bytes.size() == size)
        it->second = Gfx().CreateImage(bytes.data(), kPortrait, kPortrait);
    if (!it->second) LOGW("Skins: no portrait of %dx%d RGBA in %s", kPortrait, kPortrait, WideToUtf8(path).c_str());
    return it->second;
}

// the other players' skins for good: one, or all that are here
void KeepSkins(std::vector<std::string> files) {
    std::string why;
    int n = 0;
    for (const std::string& file : files) n += skin::Keep(file, why);
    if (!why.empty()) Note(why, true);
    else if (n == 1) Note(TR("Скин сохранён. Он во вкладке «Свои».", "The skin is kept. It is in the Own tab."), false);
    else Note(Format(TR("Скинов сохранено: %d. Они во вкладке «Свои».", "Skins kept: %d. They are in the Own tab."), n), false);
}

void WearChosen(const Skin* s) {
    if (s && s->group == skins::PLAYERS) return KeepSkins({s->file});  // it would be gone with the session
    std::string why;
    if (skins::Wear(s, why)) Note(s ? Format(TR("Надет скин %s.", "Skin %s is on."), s->name.c_str()) : TR("Вы снова CJ.", "You are CJ again."), false);
    else Note(why, true);
}
}  // namespace

void SetSkinsMenuVisible(bool visible) {
    if (visible == g_visible) return;
    g_visible = visible;
    g_noteUntil = 0;
    g_dragX = -1.0f;
    g_shown = -1;
    if (visible) {
        if (TheChat().IsOpen()) TheChat().Close();
        skins::Rescan();  // files put into coop\skins meanwhile
        g_find.clear();
        for (auto& [path, tex] : g_portraits) Renderer::FreeImage(tex);  // the last opening's: nothing draws them now
        g_portraits.clear();
        // the worn one chosen in its tab
        for (int k = 0; k < skins::FAVOURITES; ++k) {
            auto items = Items((skins::Group)k);
            for (size_t i = 0; i < items.size(); ++i)
                if (skins::IsChosen(*items[i])) g_group = (skins::Group)k, g_sel[k] = (int)i, g_reveal = true;
        }
        return;
    }
    anims::PreviewHide();
    skins::LetUnusedGo();
    if (!std::exchange(g_captured, false) || core::ConnectMenuVisible()) return;
    In().SetKeyboardCapture(false);
    In().SetMouseCapture(false);
}

bool IsSkinsMenuVisible() { return g_visible; }

void TestSkinsMenu(const std::string& item) {
    if (item == "-") return SetSkinsMenuVisible(false);
    SetSkinsMenuVisible(true);
    for (int k = 0; k < skins::GROUPS; ++k) {
        auto items = Items((skins::Group)k);
        for (size_t i = 0; i < items.size(); ++i)
            if (items[i]->file.empty() ? std::to_string(items[i]->model) == item : items[i]->file == item)
                g_group = (skins::Group)k, g_sel[k] = (int)i, g_scroll = 0, g_view = 0.0f, g_reveal = true;
    }
}

void ToggleSkinsMenu() {
    if (g_visible) return SetSkinsMenuVisible(false);
    if (!core::IsPlayerReady() || game::MenuActive() || core::ConnectMenuVisible() || Gfx().Failed()) return;
    if (std::string why = skins::WhyNot(); !why.empty()) return TheChat().AddError(why);
    SetSkinsMenuVisible(true);
}

void RenderSkinsMenu() {
    if (!g_visible) return;
    if (!core::IsPlayerReady() || game::MenuActive() || core::ConnectMenuVisible() || game::Ref<uint8_t>(0xB5F851))  // a cutscene
        return SetSkinsMenuVisible(false);
    bool first = !g_captured;
    if (first) {
        In().SetKeyboardCapture(true);
        In().SetMouseCapture(true);
        g_captured = true;
    }
    auto& g = Gfx();
    auto& st = In().State();
    float s = g.Scale();
    float lh = g.LineHeight(FONT_NORMAL), sh = g.LineHeight(FONT_SMALL), mh = g.LineHeight(FONT_MENU), ch = g.LineHeight(FONT_MENU_SMALL);
    float pad = 28 * s, room = mh * 1.6f;
    float W = std::min(1280 * s, g.Width() - 32 * s), H = std::min(720 * s, g.Height() - 32 * s);
    float x = (g.Width() - W) * 0.5f, y = std::max(16 * s, (g.Height() - H) * 0.45f);
    float cx = x + pad, cy = y + 22 * s, cw = W - 2 * pad;
    w::BeginFrame();
    g.Rect(x, y, W, H, w::Background(0xF0000000));
    g.RectOutline(x, y, W, H, kSaLine, std::max(1.0f, s));
    g.Text(FONT_MENU, cx, cy, TR("Скины", "Skins"), kSaBlue, TEXT_SHADOW);
    float findW = 380 * s, findX = cx + cw - findW, findY = cy - 6 * s, findH = mh + 10 * s;
    cy += mh + 14 * s;

    // the keys: up and down the list, left and right between the tabs, Enter wears, Tab makes a favourite of it; the
    // letters go to the search
    bool star = false;
    int step = 0;
    bool wear = false, moved = false, home = false, end = false;
    int pages = 0;
    if (!first)
        for (int vk : st.keyDowns) {
            if (vk == VK_UP || vk == VK_DOWN) step += vk == VK_UP ? -1 : 1, moved = true;
            if (vk == VK_LEFT || vk == VK_RIGHT)
                g_group = (skins::Group)((g_group + (vk == VK_LEFT ? skins::GROUPS - 1 : 1)) % skins::GROUPS), g_scroll = 0, g_view = 0.0f, g_find.clear();
            if (vk == VK_TAB) star = true;
            if (vk == VK_BACK && !g_find.empty()) g_find.pop_back(), g_findSel = g_scroll = 0, g_view = 0.0f;
            if (vk == VK_RETURN) wear = true;
            if (vk == VK_PRIOR || vk == VK_NEXT) pages += vk == VK_PRIOR ? -1 : 1;
            if (vk == VK_HOME) home = true;
            if (vk == VK_END) end = true;
        }
    if (!first)
        for (wchar_t c : st.chars)
            if (g_find.size() < 32 && (c != L' ' || !g_find.empty())) g_find += c, g_findSel = g_scroll = 0, g_view = 0.0f;
    bool finding = !g_find.empty();
    g.Rect(findX, findY, findW, findH, w::kSaField);
    g.RectOutline(findX, findY, findW, findH, finding ? kSaBlue : kSaLine, std::max(1.0f, s));
    if (finding) {
        g.TextW(FONT_NORMAL, findX + 10 * s, findY + (findH - lh) * 0.5f, g_find, 0xFFFFFFFF, 0);
        if ((NowMs() / 500) % 2 == 0)
            g.Rect(findX + 12 * s + g.TextWidthW(FONT_NORMAL, g_find), findY + 5 * s, 2 * s, findH - 10 * s, kSaBlue);
    } else {
        g.Text(FONT_SMALL, findX + 10 * s, findY + (findH - sh) * 0.5f, TR("Печатайте, чтобы искать", "Type to search"), kSaMuted, 0);
    }

    float names = 0.0f;
    for (int k = 0; k < skins::GROUPS; ++k) names += g.TextWidth(FONT_MENU_SMALL, skins::GroupName((skins::Group)k));
    float space = std::clamp((cw - names) / (float)skins::GROUPS, 8 * s, 60 * s), tx = cx;
    for (int k = 0; k < skins::GROUPS; ++k) {
        const char* label = skins::GroupName((skins::Group)k);
        float tw = g.TextWidth(FONT_MENU_SMALL, label) + space;
        if (w::Tab("skin-tab", tx, cy, tw, ch + 12 * s, label, !finding && g_group == k, true))
            g_group = (skins::Group)k, g_scroll = 0, g_view = 0.0f, g_find.clear(), finding = false;
        tx += tw;
    }
    cy += ch + 26 * s;

    float rowH = lh + 12 * s;
    float footY = y + H - 18 * s - rowH;
    float bodyH = footY - sh - 22 * s - cy;
    float pv = std::min(bodyH, cw * 0.45f);
    float listW = cw - pv - 24 * s;

    // skins came from another player while the window is open: the same one stays chosen
    if (std::exchange(g_arrivals, skin::Arrivals()) != skin::Arrivals()) {
        auto before = finding ? Found() : Items(g_group);
        int& at = finding ? g_findSel : g_sel[g_group];
        std::string file = at < (int)before.size() ? before[at]->file : "";
        int model = at < (int)before.size() ? before[at]->model : 0;
        if (skins::Refresh()) {
            auto now = finding ? Found() : Items(g_group);
            for (size_t i = 0; i < now.size(); ++i)
                if (now[i]->file == file && now[i]->model == model) at = (int)i;
        }
    }

    // the list; in the packs' tab each pack's rows go under its title. A row is an item's index, or -1 - i for the
    // title over item i
    auto items = finding ? Found() : Items(g_group);
    std::vector<int> rows;
    for (int i = 0; i < (int)items.size(); ++i) {
        if (!items[i]->pack.empty() && (i == 0 || items[i]->pack != items[i - 1]->pack)) rows.push_back(-1 - i);
        rows.push_back(i);
    }
    int n = (int)items.size(), nr = (int)rows.size(), shown = std::max(1, (int)(bodyH / rowH));
    int& sel = finding ? g_findSel : g_sel[g_group];
    sel += step;
    if (pages) sel += pages * std::max(1, shown - 1), moved = true;
    if (home) sel = 0, moved = true;
    if (end) sel = n - 1, moved = true;
    sel = n ? std::clamp(sel, 0, n - 1) : 0;
    int selRow = (int)(std::find(rows.begin(), rows.end(), sel) - rows.begin());
    float listH = (float)shown * rowH - 3 * s;
    if (st.wheel && Hovered(cx, cy, listW, listH)) g_scroll -= st.wheel * 3;
    if (moved || std::exchange(g_reveal, false)) {  // the chosen row in sight, with its pack's title when it is the first
        int top = selRow > 0 && rows[selRow - 1] < 0 ? selRow - 1 : selRow, low = selRow - shown + 1;
        g_scroll = std::clamp(g_scroll, low, std::max(low, top));
    }
    g_scroll = std::clamp(g_scroll, 0, std::max(0, nr - shown));
    uint64_t nowMs = NowMs();
    g_view += ((float)g_scroll - g_view) * (1.0f - std::exp(-(float)std::min<uint64_t>(nowMs - g_viewMs, 100) / 60.0f));
    g_viewMs = nowMs;
    if (std::fabs((float)g_scroll - g_view) < 0.01f) g_view = (float)g_scroll;
    const Skin* chosen = n ? items[sel] : nullptr;
    if (moved) g_movedMs = nowMs;
    g.Clip(cx, cy, listW, listH);
    for (int r = (int)g_view; r < std::min(nr, (int)g_view + shown + 1); ++r) {
        float ry = cy + ((float)r - g_view) * rowH;
        if (rows[r] < 0) {
            g.Text(FONT_SMALL, cx + 10 * s, ry + (rowH - sh) * 0.5f, Fit(FONT_SMALL, items[-1 - rows[r]]->pack, listW - 20 * s),
                   kSaMuted, TEXT_SHADOW);
            continue;
        }
        int i = rows[r];
        bool hover = Hovered(cx, ry, listW, rowH) && Hovered(cx, cy, listW, listH);
        g.Rect(cx, ry, listW, rowH - 3 * s, i == sel ? w::kSaRowLit : hover ? 0xFF10161D : w::kSaField);
        bool own = !items[i]->file.empty();
        if (!own) g.Text(FONT_SMALL, cx + 58 * s, ry + (rowH - sh) * 0.5f, std::to_string(items[i]->model), kSaMuted, TEXT_RIGHT);
        bool favourite = skins::IsFavourite(*items[i]);
        float starW = 40 * s, starX = cx + listW - starW - 6 * s;
        bool onStar = hover && Hovered(starX, ry, starW, rowH);
        if (favourite || hover || i == sel)
            g.Text(FONT_NORMAL, starX + starW * 0.5f, ry + (rowH - lh) * 0.5f, kStarIconUtf8, favourite ? kGold : onStar ? kText : w::kSaOff,
                   TEXT_CENTER);
        std::string label = items[i]->name + (skins::IsChosen(*items[i]) ? TR(" · надет", " · worn") : "");
        float lx = cx + (own ? 18 : 74) * s;
        if (void* picture = Portrait(items[i]->portrait)) {
            float side = rowH - 3 * s;
            g.Image(picture, cx, ry, side, side);
            lx = cx + side + 10 * s;
        }
        g.Text(FONT_NORMAL, lx, ry + (rowH - lh) * 0.5f, Fit(FONT_NORMAL, label, starX - 4 * s - lx), i == sel ? kSaBlue : kText,
               TEXT_SHADOW);
        if (onStar && st.lmbPressed) {
            skins::SetFavourite(*items[i], !favourite);
        } else if (hover && st.lmbPressed) {
            int row = (finding ? (int)skins::GROUPS : (int)g_group) * 1000 + i;
            if (i == sel && g_clickRow == row && NowMs() - g_clickMs < 450) wear = true;
            sel = i, chosen = items[i], g_clickRow = row, g_clickMs = NowMs();
        }
    }
    g.ClipEnd();
    if (star && chosen) skins::SetFavourite(*chosen, !skins::IsFavourite(*chosen));
    if (!n && finding) g.Text(FONT_SMALL, cx, cy + 6 * s, TR("Ничего не найдено.", "Nothing found."), kSaMuted, TEXT_SHADOW);
    if (!n && !finding && g_group == skins::FAVOURITES)
        g.Text(FONT_SMALL, cx, cy + 6 * s, TR("Отметьте скин звездой или клавишей Tab.", "Mark a skin with its star or the Tab key."), kSaMuted,
               TEXT_SHADOW);
    if (!n && !finding && g_group == skins::PACKS)
        g.Text(FONT_SMALL, cx, cy + 6 * s, TR("В папке coop\\skinpacks нет паков скинов.", "There are no skin packs in coop\\skinpacks."),
               kSaMuted, TEXT_SHADOW);
    if (!n && !finding && g_group == skins::PLAYERS)
        g.Text(FONT_SMALL, cx, cy + 6 * s, TR("Здесь появляются скины, надетые другими игроками.", "The skins the other players wear come here."), kSaMuted,
               TEXT_SHADOW);
    if (!n && !finding && g_group == skins::OWN)
        g.Text(FONT_SMALL, cx, cy + 6 * s, TR("Положите файлы .dff и .txd с одним именем в папку coop\\skins.", "Put a .dff and a .txd of one name into coop\\skins."),
               kSaMuted, TEXT_SHADOW);
    if (nr > shown) {  // where the list is scrolled to
        float bh = listH * (float)shown / (float)nr, by = cy + listH * g_view / (float)nr;
        g.Rect(cx + listW - 4 * s, by, 3 * s, bh, kSaMuted);
    }

    // the preview: the chosen model standing, turned by dragging it; an own skin or a story character is loaded to be
    // shown. Not while a held key runs down the list: each row's files were read on the spot, a freeze a row. The row it
    // stops at is shown.
    std::string broken;
    bool running = chosen && (!chosen->file.empty() || !chosen->special.empty()) && nowMs - g_movedMs < 250;
    int model = running ? g_shown : chosen ? skins::ModelOf(*chosen, &broken, true) : -1;
    float px = cx + listW + 24 * s, py = y + mh + ch + 62 * s;
    g.Rect(px, py, pv, pv, 0xFF0C1117);
    if (void* tex = model > 0 ? anims::PreviewTexture() : nullptr) g.Image(tex, px, py, pv, pv);
    else if (!broken.empty()) g.Text(FONT_SMALL, px + 14 * s, py + 14 * s, broken, kSaRed, TEXT_SHADOW);
    g.RectOutline(px, py, pv, pv, kSaLine, std::max(1.0f, s));
    if (st.lmb && (g_dragX >= 0.0f || (st.lmbPressed && Hovered(px, py, pv, pv)))) {
        if (g_dragX >= 0.0f) anims::PreviewTurn((st.mouseX - g_dragX) * 0.01f);
        g_dragX = st.mouseX;
    } else {
        g_dragX = -1.0f;
    }
    if (model > 0) anims::PreviewModel(model, pv);
    // the skin shown before goes out of memory now that its body is freed: they all stayed until the window closed, and
    // the whole list of the packs took 200 MB more
    if (model > 0 && model != std::exchange(g_shown, model)) skins::LetUnusedGo(chosen);

    float ny = footY - sh - 12 * s;
    if (NowMs() < g_noteUntil) g.Text(FONT_SMALL, cx, ny, g_note, g_noteError ? kSaRed : kSaBlue, TEXT_SHADOW);
    else if (std::string coming = skinshare::Status(); !coming.empty()) g.Text(FONT_SMALL, cx, ny, coming, kSaBlue, TEXT_SHADOW);
    else if (chosen && chosen->group == skins::PLAYERS)
        g.Text(FONT_SMALL, cx, ny, TR("Скин другого игрока, только на эту игру. Сохраните его, чтобы надевать самому.",
                                      "Another player's skin, here for this session only. Keep it to wear it yourself."),
               kSaMuted, TEXT_SHADOW);
    else if (chosen && chosen->group == skins::OWN)
        g.Text(FONT_SMALL, cx, ny, Cfg().skinShare ? TR("Свой скин загрузится у других игроков сам. Он остаётся и в катсценах.",
                                                        "The other players download your own skin by themselves. It stays in cutscenes too.")
                                                   : TR("Свой скин видят игроки с такими же файлами. Он остаётся и в катсценах.",
                                                        "Players with the same files see your own skin. It stays in cutscenes too."),
               kSaMuted, TEXT_SHADOW);
    else g.Text(FONT_SMALL, cx, ny, TR("Скин видят все игроки. Он остаётся и в катсценах.", "Everybody sees the skin. It stays in cutscenes too."),
                kSaMuted, TEXT_SHADOW);
    bool theirs = chosen && chosen->group == skins::PLAYERS, players = !finding && g_group == skins::PLAYERS;
    const char* wearText = theirs || players ? TR("Сохранить", "Keep") : TR("Надеть", "Wear");
    const char* cjText = players ? TR("Сохранить все", "Keep all") : TR("Вернуть CJ", "CJ again");
    const char* close = TR("Закрыть", "Close");
    float closeX = cx + cw - g.TextWidth(FONT_MENU, close);
    float cjX = closeX - room - 40 * s - g.TextWidth(FONT_MENU, cjText);
    float wearX = cjX - room - 40 * s - g.TextWidth(FONT_MENU, wearText);
    if (w::Button("skin-wear", wearX - room, footY, g.TextWidth(FONT_MENU, wearText) + 2 * room, rowH, wearText, theirs || model > 0)) wear = true;
    bool cj = w::Button("skin-cj", cjX - room, footY, g.TextWidth(FONT_MENU, cjText) + 2 * room, rowH, cjText, players ? n > 0 : skins::AnyChosen());
    if (players) {  // all the host has, for good
        skinshare::Pack pack = skinshare::HostPack();
        std::string label = pack.coming ? TR("Остановить", "Stop the pack")
                                        : Format(TR("Пак хоста: %d (%d МБ)", "Host's pack: %d (%d MB)"), pack.skins, (int)((pack.bytes + 1048575) >> 20));
        if ((pack.coming || pack.skins) &&
            w::Button("skin-pack", cx - room, footY, g.TextWidth(FONT_MENU, label) + 2 * room, rowH, label)) {
            if (pack.coming) skinshare::StopHostPack();
            else if (std::string why = skinshare::GetHostPack(); !why.empty()) Note(why, true);
        }
    }
    bool closing = w::Button("skin-close", closeX - room, footY, g.TextWidth(FONT_MENU, close) + 2 * room, rowH, close);
    w::EndFrame();
    w::DrawCursor();
    if (wear && chosen && (theirs || model > 0)) WearChosen(chosen);
    else if (cj && players) KeepSkins(skin::Temporary());
    else if (cj) WearChosen(nullptr);
    else if (closing) SetSkinsMenuVisible(false);
}

}  // namespace coop::ui
