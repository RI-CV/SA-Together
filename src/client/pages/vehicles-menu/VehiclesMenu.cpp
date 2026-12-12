// The F5 window and the question at a garage (VehiclesMenu.h). What the buttons do is done by entities/personal-car in the
// game's own step, not here in the drawing.
#include "pages/vehicles-menu/VehiclesMenu.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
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
#include "shared/ui/widgets/Widgets.h"

namespace coop::ui {

namespace {
using w::kSaBlue, w::kSaMuted, w::kSaGreen, w::kSaRed, w::kSaLine;
constexpr uint32_t kText = 0xFFE6E9EF;

bool g_visible = false, g_asking = false;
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

void Show(bool visible) {
    if (visible == g_visible) return;
    g_visible = visible;
    g_noteUntil = 0;
    if (visible && TheChat().IsOpen()) TheChat().Close();
    if (!visible) g_asking = false, g_tuning = -1;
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
    g.RectOutline(x, y, w, h, w::kSaLine, std::max(1.0f, g.Scale()));
    g.Text(FONT_SMALL, x + w * 0.5f, y + (h - g.LineHeight(FONT_SMALL)) * 0.5f, text, 0xFF1C2B6B, TEXT_CENTER);
}

bool Reachable() { return core::IsPlayerReady() && !game::MenuActive() && !core::ConnectMenuVisible(); }

// a result of a button: the window goes when the vehicle comes, or when the reason is told at the top left
void Done(bool ok, bool quiet, const std::string& error) {
    if (ok || quiet) Show(false);
    else if (!error.empty()) Note(error, true);
}

void Ask(float s) {
    auto& g = Gfx();
    float lh = g.LineHeight(FONT_NORMAL), sh = g.LineHeight(FONT_SMALL), mh = g.LineHeight(FONT_MENU), rowH = lh + 16 * s,
          room = mh * 1.6f, pad = 32 * s;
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
    g.Rect(x, y, W, H, w::Background(0xF0000000));
    g.RectOutline(x, y, W, H, kSaLine, std::max(1.0f, s));
    g.Text(FONT_MENU, cx, cy, TR("Личный транспорт", "Personal vehicle"), kSaBlue, TEXT_SHADOW);
    cy += mh + 16 * s;
    for (const std::wstring& line : lines) g.TextW(FONT_NORMAL, cx, cy, line, kText, TEXT_SHADOW), cy += lh;
    cy += 16 * s;
    g.Text(FONT_SMALL, cx, cy, TR("Номерной знак", "Plate"), kSaMuted, TEXT_SHADOW);
    cy += sh + 8 * s;
    bool enter = w::TextBox("plate", cx, cy, 260 * s, rowH, g_plate, 8);
    std::string clean = cars::CleanPlate(Narrow(g_plate));
    if (Widen(clean) != g_plate) g_plate = Widen(clean);
    cy += rowH + 6 * s;
    g.Text(FONT_SMALL, cx, cy, air ? TR("До 8 букв и цифр. Видно только в окне транспорта.", "Up to 8 letters and digits. Seen in the vehicles window only.")
                                : TR("До 8 букв и цифр. Пусто: ваш ник.", "Up to 8 letters and digits. Empty: your nickname."), kSaMuted, TEXT_SHADOW);
    cy += sh + 16 * s;
    if (full) {
        g.Text(FONT_SMALL, cx, cy, air ? TR("Оба места для авиации заняты. Что заменить?", "Both places for aircraft are taken. Which one goes?")
                                       : TR("Все 4 места заняты. Что заменить?", "All 4 places are taken. Which one goes?"), kSaMuted, TEXT_SHADOW);
        cy += sh + 8 * s;
        for (int i = first; i < first + places; ++i) {
            cars::Info c = cars::Get(i);
            bool hover = Hovered(cx, cy, cw, rowH), chosen = g_replace == i;
            g.Rect(cx, cy, cw, rowH, chosen ? w::kSaRowLit : w::kSaField);
            if (chosen || hover) g.RectOutline(cx, cy, cw, rowH, chosen ? kSaBlue : kSaLine, std::max(1.0f, s));
            float is = rowH - 14 * s;
            Icon(c.kind, cx + 12 * s, cy + 7 * s, is, chosen ? kSaBlue : kSaMuted);
            g.Text(FONT_NORMAL, cx + 24 * s + is, cy + (rowH - lh) * 0.5f, c.name, c.state == cars::State::Destroyed ? kSaRed : kText, TEXT_SHADOW);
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
    bool accept = w::Button("yes", cx, cy, g.TextWidth(FONT_MENU, yes) + 2 * room, rowH, yes, true, true) || enter;
    float noW = g.TextWidth(FONT_MENU, no) + 2 * room;
    bool decline = w::Button("no", cx + cw - noW, cy, noW, rowH, no);
    if (accept) {
        std::string plate = clean.empty() ? cars::CleanPlate(Cfg().nickname) : clean;
        cars::Accept(full ? g_replace : cars::FreeSlot(), plate);
        Show(false);
    } else if (decline) {
        CloseVehiclesMenu();
    }
}

void Ours(float cx, float& cy, float cw, float s) {
    auto& g = Gfx();
    float lh = g.LineHeight(FONT_NORMAL), sh = g.LineHeight(FONT_SMALL), rowH = lh + sh + 20 * s, room = g.LineHeight(FONT_MENU) * 1.2f;
    bool none = true;
    for (int i = 0; i < cars::kSlots; ++i) {
        cars::Info c = cars::Get(i);
        if (i == cars::kCarSlots) {
            cy += 6 * s;
            g.Text(FONT_SMALL, cx, cy, TR("Авиация: ангары аэропортов и Вердант-Медоус; вертолёты и на любой площадке", "Aircraft: the airports' hangars and Verdant Meadows; helicopters on any helipad too"), kSaMuted, TEXT_SHADOW);
            cy += sh + 6 * s;
        }
        g.Rect(cx, cy, cw, rowH, w::kSaField);
        if (c.state == cars::State::Empty) {
            g.Text(FONT_NORMAL, cx + 16 * s, cy + (rowH - lh) * 0.5f, TR("Свободное место", "Free place"), w::kSaSlate, TEXT_SHADOW);
            cy += rowH + 6 * s;
            continue;
        }
        none = false;
        bool wreck = c.state == cars::State::Destroyed, out = c.state == cars::State::Out, waits = c.state == cars::State::Waiting;
        bool air = cars::IsAircraft(c.kind);
        float is = rowH - 24 * s, tx = cx + 32 * s + is;
        Icon(c.kind, cx + 16 * s, cy + 12 * s, is, wreck ? kSaRed : out || waits ? NameColour(Net().MyId()) : 0xFFC8D0DA);
        g.Text(FONT_NORMAL, tx, cy + 10 * s, c.name, wreck ? kSaRed : 0xFFFFFFFF, TEXT_SHADOW);
        std::string state = wreck ? std::string(TR("уничтожен", "destroyed"))
                            : c.state == cars::State::Coming ? std::string(TR("в пути", "on its way"))
                            : waits ? Format(TR("ждёт вас: %s", "waits for you: %s"), c.where.c_str())
                            : air   ? Format(out ? TR("снаружи, состояние %d%%", "outside, condition %d%%") : TR("в ангаре, состояние %d%%", "in the hangar, condition %d%%"), c.condition)
                                                             : Format(out ? TR("на улице, состояние %d%%", "out, condition %d%%")
                                                                          : TR("в гараже, состояние %d%%", "in the garage, condition %d%%"),
                                                                      c.condition);
        g.Text(FONT_SMALL, tx, cy + 10 * s + lh, state, wreck ? kSaRed : out || waits ? kSaGreen : kSaMuted, TEXT_SHADOW);
        std::string label = wreck ? Format(TR("Вернуть: $%d", "Recover: $%d"), cars::kRecoverPrice)
                            : out ? std::string(TR("Убрать", "Put away"))
                            : waits ? std::string(TR("Отмена", "Cancel"))
                                  : std::string(TR("Вызвать", "Call"));
        float bw = g.TextWidth(FONT_MENU, label) + 2 * room, bx = cx + cw - bw;
        // the column of plates ends where the widest button begins
        float widest = std::max({g.TextWidth(FONT_MENU, Format(TR("Вернуть: $%d", "Recover: $%d"), cars::kRecoverPrice)),
                                 g.TextWidth(FONT_MENU, TR("Убрать", "Put away")), g.TextWidth(FONT_MENU, TR("Вызвать", "Call"))}) +
                       2 * room;
        float plateX = cx + cw - widest - 140 * s;
        const char* ids[cars::kSlots] = {"car0", "car1", "car2", "car3", "air0", "air1"};
        if (out && cars::CanTune(i)) {  // the workshop, left of the button; the plate before it while there is room
            const char* tune = TR("Мастерская", "Workshop");
            float tw = g.TextWidth(FONT_MENU, tune) + 2 * room, wx = bx - 8 * s - tw;
            if (w::Button(i == cars::kCarSlots ? "tune0" : "tune1", wx, cy + (rowH - lh - 14 * s) * 0.5f, tw, lh + 14 * s, tune)) g_tuning = i;
            plateX = std::min(plateX, wx - 140 * s);
            if (plateX < tx + std::max(g.TextWidth(FONT_NORMAL, c.name), g.TextWidth(FONT_SMALL, state)) + 12 * s) plateX = -1;
        }
        if (plateX >= 0) Plate(plateX, cy + (rowH - sh - 12 * s) * 0.5f, 130 * s, sh + 12 * s, c.plate);
        if (w::Button(ids[i], bx, cy + (rowH - lh - 14 * s) * 0.5f, bw, lh + 14 * s, label, c.state != cars::State::Coming, wreck)) {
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
            g.TextW(FONT_SMALL, cx, cy, line, kSaMuted, TEXT_SHADOW), cy += sh;
    }
}

// the workshop: the game's 128 colours for each of the two, and the repair
void Tune(float cx, float& cy, float cw, float s) {
    auto& g = Gfx();
    auto& st = In().State();
    int slot = g_tuning;
    cars::Info c = cars::Get(slot);
    float lh = g.LineHeight(FONT_NORMAL), sh = g.LineHeight(FONT_SMALL), room = g.LineHeight(FONT_MENU) * 1.2f;
    g.Text(FONT_NORMAL, cx, cy, Format(TR("Мастерская: %s, состояние %d%%", "Workshop: %s, condition %d%%"), c.name.c_str(), c.condition),
           0xFFFFFFFF, TEXT_SHADOW);
    cy += lh + 4 * s;
    g.Text(FONT_SMALL, cx, cy, Format(TR("Цвет: $%d за каждое изменение.", "Paint: $%d for each change."), cars::kPaintPrice), kSaMuted, TEXT_SHADOW);
    cy += sh + 10 * s;
    constexpr int kPerRow = 32;
    float cell = cw / kPerRow, ch = std::max(10 * s, cell * 0.8f);
    for (int which = 0; which < 2; ++which) {
        g.Text(FONT_SMALL, cx, cy, which ? TR("Второй цвет", "Secondary colour") : TR("Основной цвет", "Primary colour"), kText, TEXT_SHADOW);
        cy += sh + 4 * s;
        int now = cars::Colour(slot, which);
        for (int k = 0; k < cars::kColours; ++k) {
            float x = cx + (float)(k % kPerRow) * cell, y = cy + (float)(k / kPerRow) * (ch + 2 * s);
            bool hover = Hovered(x, y, cell - 2 * s, ch);
            g.Rect(x, y, cell - 2 * s, ch, cars::Palette(k));
            if (k == now) g.RectOutline(x - s, y - s, cell, ch + 2 * s, 0xFFFFFFFF, std::max(2.0f, 2 * s));
            else if (hover) g.RectOutline(x, y, cell - 2 * s, ch, kSaBlue, std::max(1.0f, s));
            if (hover && st.lmbPressed) {
                std::string error;
                if (!cars::Paint(slot, which, k, error) && !error.empty()) Note(error, true);
            }
        }
        cy += (float)(cars::kColours / kPerRow) * (ch + 2 * s) + 10 * s;
    }
    bool broken = cars::NeedsRepair(slot);
    std::string fix = broken ? Format(TR("Починить: $%d", "Repair: $%d"), cars::kRepairPrice) : std::string(TR("Цел", "Whole"));
    if (w::Button("repair", cx, cy, g.TextWidth(FONT_MENU, fix) + 2 * room, lh + 14 * s, fix, broken)) {
        std::string error;
        if (cars::Repair(slot, error)) Note(TR("Отремонтирован.", "Repaired."), false);
        else if (!error.empty()) Note(error, true);
    }
    const char* back = TR("Назад", "Back");
    float bw = g.TextWidth(FONT_MENU, back) + 2 * room;
    if (w::Button("back", cx + cw - bw, cy, bw, lh + 14 * s, back)) g_tuning = -1;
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
    float lh = g.LineHeight(FONT_NORMAL), msh = g.LineHeight(FONT_MENU_SMALL), rowH = lh + 12 * s;
    std::wstring before = g_search;
    bool enter = w::TextBox("search", cx, cy, cw, lh + 16 * s, g_search, 24, false, false,
                            TR("поиск по названию или номеру", "search by name or number"));
    if (g_search != before) g_scroll = 0, g_sel = -1;
    cy += lh + 24 * s;
    const char* kinds[] = {TR("Все", "All"), TR("Машины", "Cars"), TR("Мотоциклы", "Bikes"), TR("Авиация", "Aircraft"), TR("Лодки", "Boats")};
    const char* kindIds[] = {"kind0", "kind1", "kind2", "kind3", "kind4"};
    float tx = cx - 10 * s, tabH = msh + 10 * s;
    for (int k = 0; k < 5; ++k) {
        float tw = g.TextWidth(FONT_MENU_SMALL, kinds[k]) + 20 * s;
        if (w::Tab(kindIds[k], tx, cy, tw, tabH, kinds[k], g_kind == k, true)) g_kind = k, g_scroll = 0, g_sel = -1, w::SetFocus("search");
        tx += tw + 4 * s;
    }
    cy += tabH + 12 * s;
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
            g.Rect(x, cy, colW, rowH, lit ? w::kSaRowLit : w::kSaField);
            if (lit) g.RectOutline(x, cy, colW, rowH, kSaBlue, std::max(1.0f, s));
            Icon(m.kind, x + 8 * s, cy + (rowH - 20 * s) * 0.5f, 20 * s, lit ? kSaBlue : kSaMuted);
            g.Text(FONT_NORMAL, x + 38 * s, cy + (rowH - lh) * 0.5f, m.name, lit ? 0xFFFFFFFF : kText, TEXT_SHADOW);
            if ((hover && st.lmbPressed) || (enter && i == g_sel)) {
                std::string error;
                bool quiet = false, ok = cars::Spawn(m.id, error, quiet);
                Done(ok, quiet, error);
            }
        }
        cy += rowH + 4 * s;
    }
    if (found.empty()) g.Text(FONT_SMALL, cx, cy, TR("Ничего не найдено.", "Nothing found."), kSaMuted, TEXT_SHADOW);
    if (rows > shown) {
        g.Rect(barX, top, bar * 0.5f, full, w::kSaTrack);
        g.Rect(barX, thumbY(), bar * 0.5f, part, g_barHeld ? kSaBlue : kSaMuted);
    }
    cy = bottom;
}
}  // namespace

bool IsVehiclesMenuVisible() { return g_visible; }
bool VehiclesMenuAsks() { return g_visible && g_asking; }

void CloseVehiclesMenu() {
    if (g_asking) cars::Decline();
    Show(false);
}

void ToggleVehiclesMenu() {
    if (g_visible) return CloseVehiclesMenu();
    if (Reachable()) Show(true);
}

void RenderVehiclesMenu() {
    // a car waits at a garage: the question, once no other window has the keys
    if (cars::Offered() && !g_asking && Reachable() && (g_visible || !In().KeyboardCaptured()) && !game::cam::WideScreenOn()) {
        Show(true);
        g_asking = true;
        g_replace = 0;
        g_plate = Widen(cars::CleanPlate(Cfg().nickname));
        w::SetFocus("plate");
    }
    // ours landed where aircraft are kept: the window, its buttons put it away or open the workshop
    if (cars::OpenWindow() && !g_visible && Reachable() && !In().KeyboardCaptured() && !game::cam::WideScreenOn()) Show(true), g_tab = 0;
    if (!g_visible) return;
    if (!Reachable()) return Show(false);  // the question stays for later (cars::Offered)
    if (g_asking && !cars::Offered()) return Show(false);
    auto& g = Gfx();
    float s = g.Scale();
    w::BeginFrame();
    if (g_asking) {
        Ask(s);
        w::EndFrame();
        w::DrawCursor();
        return;
    }
    bool spawner = cars::SpawnerAllowed();
    if (!spawner) g_tab = 0;
    if (g_tuning >= 0 && (g_tab != 0 || !cars::CanTune(g_tuning))) g_tuning = -1;  // it left the hangar
    float lh = g.LineHeight(FONT_NORMAL), sh = g.LineHeight(FONT_SMALL), mh = g.LineHeight(FONT_MENU), rowH = lh + 16 * s, room = mh * 1.6f;
    float W = std::min(980 * s, g.Width() - 32 * s), pad = 32 * s, cw = W - 2 * pad;
    float body = cars::kSlots * (lh + sh + 26 * s) + sh + 12 * s + 8 * s + 2 * sh;
    if (g_tab == 1) body = std::max(body, 520 * s);
    float H = 24 * s + rowH + 14 * s + body + 10 * s + sh + 12 * s + rowH + 20 * s;
    float x = (g.Width() - W) * 0.5f, y = std::max(16 * s, (g.Height() - H) * 0.45f), cx = x + pad, cy = y + 24 * s;
    g.Rect(x, y, W, H, w::Background(0xF0000000));
    g.RectOutline(x, y, W, H, kSaLine, std::max(1.0f, s));
    const char* ours = TR("Личный транспорт", "Personal vehicles");
    if (spawner) {
        const char* every = TR("Весь транспорт", "Every vehicle");
        float ow = g.TextWidth(FONT_MENU, ours) + 1.6f * room, ew = g.TextWidth(FONT_MENU, every) + 1.6f * room;
        if (w::Tab("ours", cx - room * 0.8f, cy, ow, rowH, ours, g_tab == 0)) g_tab = 0;
        if (w::Tab("every", cx - room * 0.8f + ow, cy, ew, rowH, every, g_tab == 1)) {
            g_tab = 1;
            w::SetFocus("search");
        }
    } else {
        g.Text(FONT_MENU, cx, cy + (rowH - mh) * 0.5f, ours, kSaBlue, TEXT_SHADOW);
    }
    cy += rowH + 14 * s;
    float bottom = cy + body;
    if (g_tab == 1) Every(cx, cy, cw, bottom, s);
    else if (g_tuning >= 0) Tune(cx, cy, cw, s);
    else Ours(cx, cy, cw, s);
    cy = bottom + 10 * s;
    if (NowMs() < g_noteUntil) g.Text(FONT_SMALL, cx, cy, g_note, g_noteError ? kSaRed : kSaBlue, TEXT_SHADOW);
    cy += sh + 12 * s;
    const char* close = TR("Закрыть", "Close");
    float closeX = cx + cw - g.TextWidth(FONT_MENU, close);
    bool closing = w::Button("close", closeX - room, cy, g.TextWidth(FONT_MENU, close) + 2 * room, rowH, close);
    w::EndFrame();
    w::DrawCursor();
    if (closing) Show(false);
}

}  // namespace coop::ui
