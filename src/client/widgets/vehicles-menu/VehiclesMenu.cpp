// The vehicles in the F9 window and the question at a garage (VehiclesMenu.h). What the buttons do is done by entities/personal-car in the
// game's own step, not here in the drawing.
#include "widgets/vehicles-menu/VehiclesMenu.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>
#include <vector>

#include "common/lib/util/Util.h"
#include "entities/personal-car/PersonalCars.h"
#include "entities/player/Players.h"
#include "shared/api/net-session/Session.h"
#include "shared/config/Config.h"
#include "shared/game/Game.h"
#include "shared/lib/core/Core.h"
#include "shared/ui/chat/Chat.h"
#include "shared/ui/input/Input.h"
#include "shared/ui/renderer/Renderer.h"
#include "shared/ui/sa-menu/SaMenu.h"
#include "shared/ui/widgets/Widgets.h"

namespace coop::ui {

namespace {
bool g_asking = false;  // the question at a garage is on screen
int g_tab = 0;      // 0 ours, 1 every vehicle
int g_replace = 0;  // the question: the place it takes
int g_tuning = -1;  // the workshop of this place's aircraft
std::wstring g_plate, g_search;
int g_scroll = 0;
// "Every vehicle": its kind of vehicle (0 all, then cars, bikes, aircraft, boats), the one chosen by the keys (-1: none
// yet; Enter calls it), and the scroll bar held by the mouse (where on its thumb it was taken)
int g_kind = 0, g_sel = -1;
bool g_barHeld = false;
float g_barGrab = 0.0f;
std::string g_note;
bool g_noteError = false;
uint64_t g_noteUntil = 0;

void Note(const std::string& text, bool error) { g_note = text, g_noteError = error, g_noteUntil = NowMs() + 6000; }

bool Hovered(float x, float y, float w, float h) {
    auto& st = In().State();
    return st.mouseX >= x && st.mouseX < x + w && st.mouseY >= y && st.mouseY < y + h;
}

void ShowQuestion(bool visible) {
    if (visible == g_asking) return;
    g_asking = visible;
    if (visible && TheChat().IsOpen()) TheChat().Close();
    if (!visible && core::ConnectMenuVisible()) return;  // F9 opened over it keeps the mouse and the keys
    In().SetKeyboardCapture(visible);
    In().SetMouseCapture(visible);
}

// the same picture as on the map
void Icon(cars::Kind kind, float x, float y, float size, uint32_t argb) {
    const uint16_t* rows = cars::IconRows(kind);
    float u = size / 16.0f;
    for (int r = 0; r < 16; ++r)
        for (int c = 0; c < 16;) {
            if (!((rows[r] >> (15 - c)) & 1)) {
                ++c;
                continue;
            }
            int from = c;
            while (c < 16 && ((rows[r] >> (15 - c)) & 1)) ++c;
            Gfx().Rect(x + (float)from * u, y + (float)r * u, (float)(c - from) * u, u, argb);
        }
}

// a plate, as on the car
void Plate(float x, float y, float w, float h, const std::string& text) {
    auto& g = Gfx();
    g.Rect(x, y, w, h, 0xFFE8E8E0);
    g.Text(FONT_SMALL, x + w * 0.5f, y + (h - g.LineHeight(FONT_SMALL)) * 0.5f, text, 0xFF1C2B6B, TEXT_CENTER);
}

bool Reachable() { return core::IsPlayerReady() && !game::MenuActive() && !core::ConnectMenuVisible(); }

// a result of a button: the window goes when the vehicle comes, or when the reason is told at the top left
void Done(bool ok, bool quiet, const std::string& error) {
    if (ok || quiet) core::ShowConnectMenu(false);
    else if (!error.empty()) Note(error, true);
}

void Ask(float s) {
    auto& g = Gfx();
    float lh = g.LineHeight(FONT_NORMAL), sh = g.LineHeight(FONT_SMALL), mh = g.LineHeight(FONT_MENU), rowH = lh + 16 * s,
          pad = 40 * s;
    bool full = cars::FreeSlot() < 0, air = cars::OfferedAircraft();
    int first = air ? cars::kCarSlots : 0, places = air ? cars::kAirSlots : cars::kCarSlots;
    if (g_replace < first || g_replace >= first + places) g_replace = first;
    float W = std::min(760 * s, g.Width() - 32 * s), cw = W - 2 * pad;
    std::string name = cars::OfferedName();
    auto lines = g.Wrap(FONT_NORMAL, Widen(Format(TR("Сделать %s своим личным транспортом? Его можно вызвать в любой момент.",
                                                     "Keep the %s as a personal vehicle? You can call it whenever you want."),
                                                  name.c_str())),
                        cw);
    float H = 24 * s + mh + 16 * s + (float)lines.size() * lh + 16 * s + sh + 8 * s + rowH + 6 * s + sh + 16 * s + rowH + 20 * s;
    if (full) H += sh + 8 * s + (float)places * (rowH + 6 * s) + 12 * s;
    float x = (g.Width() - W) * 0.5f, y = std::max(16 * s, (g.Height() - H) * 0.45f), cx = x + pad, cy = y + 24 * s;
    g.Rect(x, y, W, H, w::Background(sa::kSheet));
    g.Text(FONT_MENU, cx, cy, TR("Личный транспорт", "Personal vehicle"), sa::kLit, TEXT_SHADOW);
    cy += mh + 16 * s;
    for (const std::wstring& line : lines) g.TextW(FONT_NORMAL, cx, cy, line, sa::kText, TEXT_SHADOW), cy += lh;
    cy += 16 * s;
    g.Text(FONT_SMALL, cx, cy, TR("Номерной знак", "Plate"), sa::kName, TEXT_SHADOW);
    cy += sh + 8 * s;
    bool enter = w::TextBox("plate", cx, cy, 260 * s, rowH, g_plate, 8);
    std::string clean = cars::CleanPlate(Narrow(g_plate));
    if (Widen(clean) != g_plate) g_plate = Widen(clean);
    cy += rowH + 6 * s;
    g.Text(FONT_SMALL, cx, cy, air ? TR("До 8 букв и цифр. Видно только в окне транспорта.", "Up to 8 letters and digits. Seen in the vehicles window only.")
                                : TR("До 8 букв и цифр. Пусто: ваш ник.", "Up to 8 letters and digits. Empty: your nickname."), sa::kName, TEXT_SHADOW);
    cy += sh + 16 * s;
    if (full) {
        g.Text(FONT_SMALL, cx, cy, air ? TR("Оба места для авиации заняты. Что заменить?", "Both places for aircraft are taken. Which one goes?")
                                       : TR("Все 4 места заняты. Что заменить?", "All 4 places are taken. Which one goes?"), sa::kName, TEXT_SHADOW);
        cy += sh + 8 * s;
        for (int i = first; i < first + places; ++i) {
            cars::Info c = cars::Get(i);
            bool hover = Hovered(cx, cy, cw, rowH), chosen = g_replace == i;
            if (chosen || hover) g.Rect(cx, cy, cw, rowH, sa::kGlow);
            float is = rowH - 14 * s;
            Icon(c.kind, cx + 12 * s, cy + 7 * s, is, chosen ? sa::kLit : sa::kItem);
            g.Text(FONT_NORMAL, cx + 24 * s + is, cy + (rowH - lh) * 0.5f, c.name, c.state == cars::State::Destroyed ? sa::kError : chosen ? sa::kLit : sa::kText, TEXT_SHADOW);
            Plate(cx + cw - 142 * s, cy + 7 * s, 130 * s, rowH - 14 * s, c.plate);
            if (hover && In().State().lmbPressed) {
                g_replace = i;
                w::SetFocus("plate");  // the click took it away, and Enter with it
            }
            cy += rowH + 6 * s;
        }
        cy += 12 * s;
    }
    const char* yes = full ? TR("Заменить", "Replace") : TR("Сохранить", "Keep it");
    const char* no = TR("Нет", "No");
    bool accept = sa::Item(cx, cy, g.TextWidth(FONT_MENU, yes), rowH, yes, false, true, true) || enter;
    float noW = g.TextWidth(FONT_MENU, no);
    bool decline = sa::Item(cx + cw - noW, cy, noW, rowH, no, false);
    if (accept) {
        std::string plate = clean.empty() ? cars::CleanPlate(Cfg().nickname) : clean;
        cars::Accept(full ? g_replace : cars::FreeSlot(), plate);
        ShowQuestion(false);
    } else if (decline) {
        RefuseVehicle();
    }
}

void Ours(float cx, float& cy, float cw, float s) {
    auto& g = Gfx();
    float lh = g.LineHeight(FONT_NORMAL), sh = g.LineHeight(FONT_SMALL), rowH = lh + sh + 20 * s, space = 56 * s;
    bool none = true;
    for (int i = 0; i < cars::kSlots; ++i) {
        cars::Info c = cars::Get(i);
        if (i == cars::kCarSlots) {
            cy += 6 * s;
            FontId font = FONT_SMALL;
            g.Text(FONT_SMALL, cx, cy, sa::Fit(TR("Авиация: ангары аэропортов и Вердант-Медоус; вертолёты и на любой площадке", "Aircraft: the airports' hangars and Verdant Meadows; helicopters on any helipad too"), cw, font), sa::kName, TEXT_SHADOW);
            cy += sh + 6 * s;
        }
        g.Rect(cx, cy + rowH + 2 * s, cw, std::max(1.0f, s), sa::kLine);
        if (c.state == cars::State::Empty) {
            g.Text(FONT_NORMAL, cx + 8 * s, cy + (rowH - lh) * 0.5f, TR("Свободное место", "Free place"), sa::kOff, TEXT_SHADOW);
            cy += rowH + 6 * s;
            continue;
        }
        none = false;
        bool wreck = c.state == cars::State::Destroyed, out = c.state == cars::State::Out, waits = c.state == cars::State::Waiting;
        bool air = cars::IsAircraft(c.kind);
        float is = rowH - 24 * s, tx = cx + 24 * s + is;
        Icon(c.kind, cx + 8 * s, cy + 12 * s, is, wreck ? sa::kError : out || waits ? NameColour(Net().MyId()) : sa::kName);
        g.Text(FONT_NORMAL, tx, cy + 10 * s, c.name, wreck ? sa::kError : sa::kText, TEXT_SHADOW);
        std::string state = wreck ? std::string(TR("уничтожен", "destroyed"))
                            : c.state == cars::State::Coming ? std::string(TR("в пути", "on its way"))
                            : waits ? Format(TR("ждёт вас: %s", "waits for you: %s"), c.where.c_str())
                            : air   ? Format(out ? TR("снаружи, состояние %d%%", "outside, condition %d%%") : TR("в ангаре, состояние %d%%", "in the hangar, condition %d%%"), c.condition)
                                                             : Format(out ? TR("на улице, состояние %d%%", "out, condition %d%%")
                                                                          : TR("в гараже, состояние %d%%", "in the garage, condition %d%%"),
                                                                      c.condition);
        g.Text(FONT_SMALL, tx, cy + 10 * s + lh, state, wreck ? sa::kError : out || waits ? sa::kGood : sa::kName, TEXT_SHADOW);
        std::string label = wreck ? Format(TR("Вернуть: $%d", "Recover: $%d"), cars::kRecoverPrice)
                            : out ? std::string(TR("Убрать", "Put away"))
                            : waits ? std::string(TR("Отмена", "Cancel"))
                                  : std::string(TR("Вызвать", "Call"));
        float bw = g.TextWidth(FONT_MENU, label), bx = cx + cw - bw, bh = lh + 14 * s, by = cy + (rowH - bh) * 0.5f;
        // the column of plates ends where the widest button begins
        float widest = std::max({g.TextWidth(FONT_MENU, Format(TR("Вернуть: $%d", "Recover: $%d"), cars::kRecoverPrice)),
                                 g.TextWidth(FONT_MENU, TR("Убрать", "Put away")), g.TextWidth(FONT_MENU, TR("Вызвать", "Call"))});
        float plateX = cx + cw - widest - space - 130 * s;
        if (out && cars::CanTune(i)) {  // the workshop, left of the button; the plate before it while there is room
            const char* tune = TR("Мастерская", "Workshop");
            float tw = g.TextWidth(FONT_MENU, tune), wx = bx - space - tw;
            if (sa::Item(wx, by, tw, bh, tune, false)) g_tuning = i;
            plateX = std::min(plateX, wx - space - 130 * s);
            if (plateX < tx + std::max(g.TextWidth(FONT_NORMAL, c.name), g.TextWidth(FONT_SMALL, state)) + 12 * s) plateX = -1;
        }
        if (plateX >= 0) Plate(plateX, cy + (rowH - sh - 12 * s) * 0.5f, 130 * s, sh + 12 * s, c.plate);
        if (sa::Item(bx, by, bw, bh, label, false, c.state != cars::State::Coming, wreck)) {
            std::string error;
            bool quiet = false;
            if (wreck) {
                if (cars::Recover(i, error)) Note(Format(TR("%s снова цел и стоит в гараже.", "Your %s is whole again, in the garage."), c.name.c_str()), false);
                else if (!error.empty()) Note(error, true);
            } else if (waits) {
                cars::StopWaiting();
            } else if (out) {
                if (!cars::PutAway(error) && !error.empty()) Note(error, true);
            } else {
                bool ok = cars::TakeOut(i, error, quiet);
                Done(ok, quiet, error);
            }
        }
        cy += rowH + 6 * s;
    }
    cy += 8 * s;
    if (none) {
        for (const std::wstring& line : g.Wrap(FONT_SMALL, Widen(TR("Чтобы получить личный транспорт, оставьте его в гараже любого своего дома.",
                                                                    "To get a personal vehicle, leave one in the garage of any safe house.")),
                                               cw))
            g.TextW(FONT_SMALL, cx, cy, line, sa::kName, TEXT_SHADOW), cy += sh;
    }
}

// the workshop: the game's 128 colours for each of the two, and the repair
void Tune(float cx, float& cy, float cw, float s) {
    auto& g = Gfx();
    auto& st = In().State();
    int slot = g_tuning;
    cars::Info c = cars::Get(slot);
    float lh = g.LineHeight(FONT_NORMAL), sh = g.LineHeight(FONT_SMALL);
    g.Text(FONT_NORMAL, cx, cy, Format(TR("Мастерская: %s, состояние %d%%", "Workshop: %s, condition %d%%"), c.name.c_str(), c.condition),
           0xFFFFFFFF, TEXT_SHADOW);
    cy += lh + 4 * s;
    g.Text(FONT_SMALL, cx, cy, Format(TR("Цвет: $%d за каждое изменение.", "Paint: $%d for each change."), cars::kPaintPrice), sa::kName, TEXT_SHADOW);
    cy += sh + 10 * s;
    constexpr int kPerRow = 32;
    float cell = cw / kPerRow, ch = std::max(10 * s, cell * 0.8f);
    for (int which = 0; which < 2; ++which) {
        g.Text(FONT_SMALL, cx, cy, which ? TR("Второй цвет", "Secondary colour") : TR("Основной цвет", "Primary colour"), sa::kText, TEXT_SHADOW);
        cy += sh + 4 * s;
        int now = cars::Colour(slot, which);
        for (int k = 0; k < cars::kColours; ++k) {
            float x = cx + (float)(k % kPerRow) * cell, y = cy + (float)(k / kPerRow) * (ch + 2 * s);
            bool hover = Hovered(x, y, cell - 2 * s, ch);
            g.Rect(x, y, cell - 2 * s, ch, cars::Palette(k));
            if (k == now) g.RectOutline(x - s, y - s, cell, ch + 2 * s, 0xFFFFFFFF, std::max(2.0f, 2 * s));
            else if (hover) g.RectOutline(x, y, cell - 2 * s, ch, sa::kLit, std::max(1.0f, s));
            if (hover && st.lmbPressed) {
                std::string error;
                if (!cars::Paint(slot, which, k, error) && !error.empty()) Note(error, true);
            }
        }
        cy += (float)(cars::kColours / kPerRow) * (ch + 2 * s) + 10 * s;
    }
    bool broken = cars::NeedsRepair(slot);
    std::string fix = broken ? Format(TR("Починить: $%d", "Repair: $%d"), cars::kRepairPrice) : std::string(TR("Цел", "Whole"));
    if (sa::Item(cx, cy, g.TextWidth(FONT_MENU, fix), lh + 14 * s, fix, false, broken)) {
        std::string error;
        if (cars::Repair(slot, error)) Note(TR("Отремонтирован.", "Repaired."), false);
        else if (!error.empty()) Note(error, true);
    }
    const char* back = TR("Назад", "Back");
    float bw = g.TextWidth(FONT_MENU, back);
    if (sa::Item(cx + cw - bw, cy, bw, lh + 14 * s, back, false)) g_tuning = -1;
    cy += lh + 14 * s;
}

bool OfKind(cars::Kind kind, int filter) {
    switch (filter) {
        case 1: return kind == cars::KIND_CAR;
        case 2: return kind == cars::KIND_BIKE;  // bicycles too
        case 3: return cars::IsAircraft(kind);
        case 4: return kind == cars::KIND_BOAT;
        default: return true;
    }
}

// The list of every vehicle: the search, the kinds, and a grid scrolled by the wheel, by its bar held with the mouse, and
// by the keys (up and down a row, Page Up and Down a page; the search box keeps left, right, Home and End for its text)
void Every(float cx, float& cy, float cw, float bottom, float s) {
    auto& g = Gfx();
    auto& st = In().State();
    float lh = g.LineHeight(FONT_NORMAL), rowH = lh + 12 * s;
    std::wstring before = g_search;
    bool enter = w::TextBox("search", cx, cy, cw, lh + 16 * s, g_search, 24, false, false,
                            TR("поиск по названию или номеру", "search by name or number"));
    if (g_search != before) g_scroll = 0, g_sel = -1;
    cy += lh + 24 * s;
    const char* kinds[] = {TR("Все", "All"), TR("Машины", "Cars"), TR("Мотоциклы", "Bikes"), TR("Авиация", "Aircraft"), TR("Лодки", "Boats")};
    sa::Page tabs{cx, cy, cw, bottom, cy};
    if (int k = tabs.Tabs({std::begin(kinds), std::end(kinds)}, g_kind); k >= 0) g_kind = k, g_scroll = 0, g_sel = -1, w::SetFocus("search");
    cy = tabs.y + 4 * s;
    std::vector<const cars::Model*> found;
    std::string want = ToLower(Trim(Narrow(g_search)));
    for (const cars::Model& m : cars::Models())
        if (OfKind(m.kind, g_kind) &&
            (want.empty() || ToLower(m.name).find(want) != std::string::npos || std::to_string(m.id) == want))
            found.push_back(&m);
    constexpr int kColumns = 3;
    int count = (int)found.size(), rows = (count + kColumns - 1) / kColumns;
    int shown = std::max(1, (int)((bottom - cy) / (rowH + 4 * s))), most = std::max(0, rows - shown);
    if (g_sel >= count) g_sel = -1;

    // the keys: the choice moves, and the list follows it
    int step = 0;
    for (int vk : st.keyDowns) {
        if (vk == VK_UP || vk == VK_DOWN) step += (vk == VK_UP ? -1 : 1) * kColumns;
        if (vk == VK_PRIOR || vk == VK_NEXT) step += (vk == VK_PRIOR ? -1 : 1) * shown * kColumns;
    }
    if (step && count) {
        if (g_sel < 0) g_sel = std::min(count - 1, g_scroll * kColumns);  // the first one seen
        else g_sel = std::clamp(g_sel + step, 0, count - 1);
        int row = g_sel / kColumns;
        if (row < g_scroll) g_scroll = row;
        else if (row >= g_scroll + shown) g_scroll = row - shown + 1;
    }
    g_scroll = std::clamp(g_scroll - st.wheel * 2, 0, most);

    // the bar: its thumb taken where it was clicked, or the track clicked brings the thumb's middle there. Held, it
    // follows the mouse up and down only, wherever the mouse goes sideways, till the button is let go
    float bar = 10 * s, colW = (cw - bar - kColumns * 8 * s) / kColumns, top = cy;
    float full = (float)shown * (rowH + 4 * s), part = rows > shown ? std::max(24 * s, full * (float)shown / (float)rows) : full;
    float barX = cx + cw - bar * 0.5f;
    auto thumbY = [&] { return top + (most ? (full - part) * (float)g_scroll / (float)most : 0.0f); };
    if (!st.lmb) g_barHeld = false;
    if (rows > shown && st.lmbPressed && Hovered(barX - 8 * s, top, bar * 0.5f + 16 * s, full)) {
        float ty = thumbY();
        g_barHeld = true;
        g_barGrab = st.mouseY >= ty && st.mouseY < ty + part ? st.mouseY - ty : part * 0.5f;
    }
    if (g_barHeld && rows > shown && full > part)
        g_scroll = std::clamp((int)std::lround((st.mouseY - g_barGrab - top) / (full - part) * (float)most), 0, most);

    for (int r = g_scroll; r < std::min(rows, g_scroll + shown); ++r) {
        for (int c = 0; c < kColumns && r * kColumns + c < count; ++c) {
            int i = r * kColumns + c;
            const cars::Model& m = *found[(size_t)i];
            float x = cx + (float)c * (colW + 8 * s);
            bool hover = !g_barHeld && Hovered(x, cy, colW, rowH), lit = hover || i == g_sel;
            if (lit) g.Rect(x, cy, colW, rowH, sa::kGlow);
            Icon(m.kind, x + 8 * s, cy + (rowH - 20 * s) * 0.5f, 20 * s, lit ? sa::kLit : sa::kItem);
            g.Text(FONT_NORMAL, x + 38 * s, cy + (rowH - lh) * 0.5f, m.name, lit ? sa::kLit : sa::kText, TEXT_SHADOW);
            if ((hover && st.lmbPressed) || (enter && i == g_sel)) {
                std::string error;
                bool quiet = false, ok = cars::Spawn(m.id, error, quiet);
                Done(ok, quiet, error);
            }
        }
        cy += rowH + 4 * s;
    }
    if (found.empty()) g.Text(FONT_SMALL, cx, cy, TR("Ничего не найдено.", "Nothing found."), sa::kName, TEXT_SHADOW);
    if (rows > shown) {
        g.Rect(barX, top, bar * 0.5f, full, sa::kLine);
        g.Rect(barX, thumbY(), bar * 0.5f, part, g_barHeld ? sa::kLit : sa::kItem);
    }
    cy = bottom;
}
}  // namespace

bool VehicleQuestionOpen() { return g_asking; }

void RefuseVehicle() {
    cars::Decline();
    ShowQuestion(false);
}

void RenderVehicleQuestion() {
    // a car waits at a garage: the question, once no other window has the keys
    if (cars::Offered() && !g_asking && Reachable() && !In().KeyboardCaptured() && !game::cam::WideScreenOn()) {
        ShowQuestion(true);
        g_replace = 0;
        g_plate = Widen(cars::CleanPlate(Cfg().nickname));
        w::SetFocus("plate");
    }
    if (!g_asking) return;
    if (!Reachable() || !cars::Offered()) return ShowQuestion(false);  // not answered: it comes again later (cars::Offered)
    sa::Look look;
    w::BeginFrame();
    Ask(Gfx().Scale());
    w::EndFrame();
    w::DrawCursor();
}

void ShowVehiclesView(bool visible, bool ours) {
    g_noteUntil = 0;
    g_tuning = -1;
    if (visible && ours) g_tab = 0;
}

void RenderVehiclesView(sa::Page& p) {
    auto& g = Gfx();
    float s = g.Scale(), noteY = p.bottom - g.LineHeight(FONT_SMALL), bottom = noteY - 8 * s;
    if (!cars::SpawnerAllowed()) {
        g_tab = 0;
        p.Section(TR("Личный транспорт", "Personal vehicles"));
    } else if (int tab = p.Tabs({TR("Личный транспорт", "Personal vehicles"), TR("Весь транспорт", "Every vehicle")}, g_tab); tab >= 0) {
        g_tab = tab;
        w::SetFocus(tab == 1 ? "search" : "");
    }
    if (g_tuning >= 0 && (g_tab != 0 || !cars::CanTune(g_tuning))) g_tuning = -1;  // it left the hangar
    p.Gap(6);
    if (g_tab == 1) Every(p.x, p.y, p.w, bottom, s);
    else if (g_tuning >= 0) Tune(p.x, p.y, p.w, s);
    else Ours(p.x, p.y, p.w, s);
    if (NowMs() < g_noteUntil) g.Text(FONT_SMALL, p.x, noteY, g_note, g_noteError ? sa::kError : sa::kLit, TEXT_SHADOW);
}

}  // namespace coop::ui
