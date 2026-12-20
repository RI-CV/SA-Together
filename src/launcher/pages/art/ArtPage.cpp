#include "pages/art/ArtPage.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <functional>

#include "entities/art/Art.h"
#include "shared/lib/i18n/Lang.h"
#include "shared/lib/shell/Shell.h"
#include "widgets/chrome/Chrome.h"
#include "widgets/chrome/Scroll.h"
#include "widgets/question/Question.h"

namespace coop::launcher::pages {

using namespace gfx;

namespace {

const wchar_t* KindName(art::Kind kind) {
    return kind == art::Kind::Hero ? TR(L"Персонажи", L"Characters") : kind == art::Kind::Back ? TR(L"Фоны", L"Backgrounds") : L"Skins";
}

const wchar_t* PlaceName(art::Kind kind) {
    return kind == art::Kind::Hero ? TR(L"Персонаж", L"Character") : kind == art::Kind::Back ? TR(L"Фон", L"Background") : L"Skins";
}

art::Kind Step(art::Kind kind, int change) { return (art::Kind)(((int)kind + (change == -1 ? art::kKinds - 1 : 1)) % art::kKinds); }

// What the launcher reads from the folder. The sizes are those the menu has on a screen of 1440 lines; the least ones, of 720.
const wchar_t* Needs(art::Kind kind) {
    switch (kind) {
        case art::Kind::Hero:
            return TR(L"Формат: PNG с прозрачным фоном, до 64 МБ и 50 мегапикселей.\nРазмер: 1300 px в высоту и до 1280 в ширину. Не меньше 650 в высоту.\nНижний край стоит на краю экрана: обрежьте персонажа ровно по пояс или по ноги.",
                      L"Format: PNG with a see-through background, up to 64 MB and 50 megapixels.\nSize: 1300 px high and up to 1280 wide. At least 650 high.\nThe picture's lower edge stands on the screen's: cut the character straight at the waist or legs.");
        case art::Kind::Back:
            return TR(L"Формат: JPG, PNG или BMP, до 64 МБ и 50 мегапикселей.\nРазмер: квадрат 1024 x 1024 px. Не меньше 600 x 600.\nЛишнее обрезается, края уходят в чёрный: главное держите в середине.",
                      L"Format: JPG, PNG or BMP, up to 64 MB and 50 megapixels.\nSize: a square of 1024 x 1024 px. At least 600 x 600.\nWhat does not fit is cut and the edges fade to black: keep what matters in the middle.");
        default:
            return TR(L"Формат: JPG, PNG или BMP, до 64 МБ и 50 мегапикселей.\nРазмер: 1000 x 1080 px. Не меньше 500 x 540.\nСкин стоит в середине, земля должна быть внизу. Видна первая нескрытая картинка.",
                      L"Format: JPG, PNG or BMP, up to 64 MB and 50 megapixels.\nSize: 1000 x 1080 px. At least 500 x 540.\nThe skin stands in the middle, with the ground below. The first picture not hidden is shown.");
    }
}

void AskDelete(widgets::Question& ask, int index, std::function<void(bool)> then) {
    ask.Ask(art::All()[index].file, TR(L"Убрать эту картинку из меню? Она попадёт в корзину. Если вы добавили её из другой папки, тот файл останется.",
                                       L"Take this picture out of the menu? It goes to the recycle bin. If you added it from another folder, that file stays."),
            {TR(L"Удалить", L"Delete"), TR(L"Отмена", L"Cancel")}, [index, then](int answer) {
                if (answer == 0) then(art::Remove(index));
            }, 1);
}

std::wstring Failed() { return TR(L"Не получилось записать файл. Попробуйте ещё раз.", L"The file could not be written. Try again."); }

class Art : public ui::Page {
public:
    Art() { art::Refresh(); }
    bool Modal() const override { return m_ask.Open(); }
    uint64_t FrameAt() const override { return m_scroll.FrameAt() ? m_scroll.FrameAt() : m_look; }
    void Shown() override {
        m_message.clear();
        // its own page may have moved it to another folder
        if (art::Chosen() >= 0 && art::Chosen() < (int)art::All().size()) m_kind = art::All()[art::Chosen()].kind;
    }

    void Frame(ui::Ui& ui) override {
        if (!m_ask.Open() && GetTickCount64() >= m_look) {  // files put in the folder meanwhile
            art::Refresh();
            m_look = GetTickCount64() + 1000;
        }
        ui.Mute(m_ask.Open(), m_ask.Under());
        Content(ui);
        ui.Mute(false);
        m_ask.Frame(ui);
    }

private:
    void Content(ui::Ui& ui) {
        auto& g = ui.g;
        auto& items = art::All();
        std::vector<int> of;  // those of the folder
        for (int i = 0; i < (int)items.size(); ++i)
            if (items[i].kind == m_kind) of.push_back(i);
        const int count = (int)of.size();
        m_shown = std::clamp(m_shown, 0, std::max(0, count - 1));
        if (int at = ui.Focus() - 2; at >= 0 && at < count) m_shown = at;
        const ui::Rect stage{ui.W - 500, 110, 470, ui.H - 304};
        if (count) Preview(ui, items[of[m_shown]], stage);
        widgets::Title(ui, TR(L"Картинки меню", L"Menu pictures"), count && ui.Focus() >= 2 && ui.Focus() < count + 2
                                                                       ? TR(L"Enter - настроить, Delete - удалить", L"Return - adjust, Delete - remove")
                                                                       : TR(L"Enter или щелчок - выбрать", L"Return or click - select"));
        const float w = std::min(760.0f, stage.x - 40), row = ui.ItemHeight();
        if (int c = ui.Row(TR(L"Показывать", L"Show"), widgets::ArtMode(), 30, 124, w)) {
            art::SetMode((art::Mode)(((int)art::Current() + (c == -1 ? 2 : 1)) % 3));
            m_message.clear();
        }
        if (int c = ui.Row(TR(L"Папка", L"Folder"), KindName(m_kind), 30, 124 + row, w)) {
            m_kind = Step(m_kind, c);
            m_shown = 0;
            m_message.clear();
            return ui.Again();
        }
        const float needs = 124 + 2 * row + 10, top = needs + g.Wrapped(style::kBody, 90, needs, w - 60, Needs(m_kind), colour::kGray) + 12;
        if (!count) g.Text(style::kBody, 90, top + 6, TR(L"В этой папке пока нет картинок.", L"This folder has no pictures yet."), colour::kDim);
        int open = -1;
        m_scroll.Begin(ui, {0, top, 30 + w, ui.H - 224 - top}, count, row, true, 2);
        for (int i = 0; i < count; ++i) {
            art::Item& it = items[of[i]];
            if (m_scroll.Seen(i)) art::Ready(it);
            const auto [pw, ph] = g.Pixels(it.pic);
            bool bad = it.state == art::Item::State::Damaged || it.state == art::Item::State::TooBig;
            std::wstring value = it.state == art::Item::State::Damaged  ? TR(L"Повреждена", L"Damaged")
                                 : it.state == art::Item::State::TooBig ? TR(L"Велика", L"Too big")
                                 : it.hidden                            ? TR(L"Скрыта", L"Not shown")
                                                                        : std::to_wstring(pw) + L" x " + std::to_wstring(ph);
            if (widgets::FileRow(ui, it.file.substr(0, it.file.find_last_of(L'.')), value, 30, m_scroll.Y(i), w, bad ? colour::kError : 0, m_scroll.Seen(i)) == 2) open = i;
        }
        m_scroll.End(ui);
        if (count && ui.In().key == VK_DELETE) Delete(of[m_shown]);

        if (!m_message.empty()) g.Text(style::kBody, 90, ui.H - 208, widgets::Fit(ui, style::kBody, m_message, ui.W - 130), m_colour);
        float x = 30;
        const float y = ui.H - 180;
        bool picked = false;
        if (widgets::Next(ui, TR(L"Добавить", L"Add"), x, y)) picked = true;
        const float second = x;
        if (picked) Add(shell::PickFiles(TR(L"Картинки (.png, .jpg, .bmp)", L"Pictures (.png, .jpg, .bmp)"), L"*.png;*.jpg;*.jpeg;*.bmp"));
        if (widgets::Next(ui, TR(L"Удалить", L"Delete"), x, y, count > 0)) Delete(of[m_shown]);
        if (widgets::Next(ui, TR(L"Открыть папку", L"Open the folder"), x, y)) {
            art::Refresh();  // makes the folder
            shell::Open(art::Folder(m_kind));
            return ui.Again();
        }
        if (ui.Item(TR(L"Скачать картинки игры", L"Get the original art"), second, ui.H - 110)) {
            const int had = Count();
            Originals();
            ui.SetFocus(ui.Focus() + Count() - had);  // the cursor stays on this item under the longer list
            return ui.Again();
        }
        if (ui.Item(TR(L"Назад", L"Back"), 30, ui.H - 110)) ui.Back();
        if (open >= 0 && art::Ready(items[of[open]])) {
            art::Chosen() = of[open];
            ui.Go(ui::PageId::ArtImage);
        }
    }

    // the whole picture, as large as the place lets it
    static void Preview(ui::Ui& ui, art::Item& it, const ui::Rect& box) {
        if (!art::Ready(it)) {
            ui.g.Wrapped(style::kBody, box.x, box.y + 60, box.w,
                         it.state == art::Item::State::TooBig ? TR(L"Картинка слишком большая: до 64 МБ и 50 мегапикселей.", L"The picture is too big: up to 64 MB and 50 megapixels.")
                                                              : TR(L"Этот файл не читается как картинка.", L"This file cannot be read as a picture."),
                         colour::kDim);
            return;
        }
        float aspect = it.kind == art::Kind::Hero ? ui.g.Aspect(it.pic) : it.kind == art::Kind::Back ? 1.0f : 500.0f / 540;
        float w = std::min(box.w, box.h * aspect), h = w / aspect;
        ui.g.Picture(it.pic, box.x + box.w - w, box.y + box.h - h, w, h);
    }

    void Add(const std::vector<std::wstring>& files) {
        if (files.empty()) return;
        art::Added r = art::Add(files, m_kind);
        m_colour = colour::kSelected;
        m_message.clear();
        if (r.count) {
            m_message = TR(L"Добавлено картинок: ", L"Pictures added: ") + std::to_wstring(r.count) + L".";
            m_shown = Count() - 1;
            if (art::Current() == art::Mode::Game) {  // else nothing would change in the menu
                art::SetMode(art::Mode::Mixed);
                m_message += TR(L" Теперь в меню они вместе с картинками игры.", L" The menu now shows them along with the game's.");
            }
        }
        auto list = [&](const std::vector<std::wstring>& names, const wchar_t* why) {
            if (names.empty()) return;
            m_message += (m_message.empty() ? L"" : L" ") + std::wstring(why);
            for (size_t i = 0; i < names.size(); ++i) m_message += (i ? L", " : L"") + names[i];
            m_message += L".";
            m_colour = colour::kError;
        };
        list(r.solid, TR(L"Без прозрачного фона, виден прямоугольник: ", L"No see-through background, shown as a rectangle: "));
        list(r.damaged, TR(L"Не читаются: ", L"Cannot be read: "));
        list(r.tooBig, TR(L"Слишком большие: ", L"Too big: "));
        if (r.error) m_message = Failed(), m_colour = colour::kError;
    }

    int Count() const {
        return (int)std::count_if(art::All().begin(), art::All().end(), [this](const art::Item& i) { return i.kind == m_kind; });
    }

    void Originals() {
        const art::Originals r = art::SaveOriginals();
        m_colour = colour::kSelected;
        if (r.error) m_message = Failed(), m_colour = colour::kError;
        else if (r.full) m_message = TR(L"Не всё поместилось: в папках может быть до 60 картинок.", L"Not all of it fits: the folders hold up to 60 pictures."), m_colour = colour::kError;
        else if (!r.written) m_message = TR(L"Все картинки игры уже лежат в папках.", L"All of the original art is in the folders already.");
        else
            m_message = TR(L"Картинок скопировано: ", L"Original pictures copied: ") + std::to_wstring(r.written) +
                        TR(L". Они скрыты, чтобы не повторять картинки игры.", L". They are hidden so as not to repeat the game's.");
    }

    void Delete(int index) {
        AskDelete(m_ask, index, [this](bool done) {
            m_message = done ? L"" : Failed();
            m_colour = colour::kError;
        });
    }

    art::Kind m_kind = art::Kind::Hero;
    int m_shown = 0;
    uint64_t m_look = 0;  // when the folders are looked at again
    widgets::Scroll m_scroll;
    widgets::Question m_ask;
    std::wstring m_message;
    Colour m_colour = colour::kSelected;
};

// One picture in its place on the screen, as the menu will show it
class ArtImage : public ui::Page {
public:
    ~ArtImage() override { Keep(); }
    bool Modal() const override { return m_ask.Open(); }

    void Frame(ui::Ui& ui) override {
        if (m_gone || art::Chosen() < 0 || art::Chosen() >= (int)art::All().size()) return ui.Back();
        ui.Mute(m_ask.Open(), m_ask.Under());
        Content(ui, art::All()[art::Chosen()]);
        ui.Mute(false);
        m_ask.Frame(ui);
    }

private:
    void Content(ui::Ui& ui, art::Item& it) {
        auto& g = ui.g;
        Place(ui, it);
        if (!ui.In().down) Keep();
        widgets::Title(ui, TR(L"Картинка", L"Picture"), TR(L"Мышью: перетащить, колесо - размер", L"Mouse: drag to move, wheel - size"));
        g.Text(style::kInput, 90, 128, widgets::Fit(ui, style::kInput, it.file, 520), colour::kGray, Edge::Thin);
        const float w = 640, h = ui.ItemHeight();
        float y = 168;
        if (int c = ui.Row(TR(L"Место", L"Place"), PlaceName(it.kind), 30, y, w)) m_error = art::Move(it, Step(it.kind, c)) ? L"" : Failed();
        y += h;
        if (ui.Row(TR(L"Видна в меню", L"Seen in the menu"), it.hidden ? TR(L"Нет", L"No") : TR(L"Да", L"Yes"), 30, y, w)) it.hidden = !it.hidden, m_dirty = true;
        y += h;
        bool moved = ui.Bars(TR(L"Размер", L"Size"), it.size, 30, y, w);
        y += h;
        moved |= ui.Bars(TR(L"Вбок", L"Across"), it.x, 30, y, w);
        y += h;
        moved |= ui.Bars(TR(L"Вниз", L"Up and down"), it.y, 30, y, w);
        if (moved) art::Changed(it), m_dirty = true, ui.Again();

        if (!m_error.empty()) g.Text(style::kBody, 90, ui.H - 208, m_error, colour::kError, Edge::Thin);
        float x = 30;
        if (widgets::Next(ui, TR(L"Вернуть как было", L"Put back"), x, ui.H - 180)) art::Reset(it), m_dirty = true;
        if (widgets::Next(ui, TR(L"Удалить", L"Delete"), x, ui.H - 180) || ui.In().key == VK_DELETE)
            AskDelete(m_ask, art::Chosen(), [this](bool done) {
                if (done) m_gone = true, m_dirty = false;
                else m_error = Failed();
            });
        if (ui.Item(TR(L"Назад", L"Back"), 30, ui.H - 110)) ui.Back();
    }

    // where the menu shows it; the mouse moves it there right of the rows
    void Place(ui::Ui& ui, art::Item& it) {
        auto& g = ui.g;
        ui::Rect box;
        float spanX = 800, spanY = 600;  // how far the mouse takes the whole bar
        if (it.kind == art::Kind::Hero) {
            const Pic back = art::Backdrop(Pic::Back8);
            g.Picture(back, ui.W - 482, 0, 482, 321, !art::IsOwn(back));
            const art::Place p = art::PlaceOf(it);
            box = {ui.W - p.right - p.w, ui.H - p.h + p.down, p.w, p.h};
        } else {
            box = it.kind == art::Kind::Back ? ui::Rect{ui.W - 384, 0, 384, 384} : ui::Rect{ui.W - 500, 0, 500, ui.H - 180};
            const float aspect = g.Aspect(it.pic), zoom = 1 + 2 * it.size, wide = std::max(box.w, box.h * aspect) * zoom;
            spanX = box.w - wide, spanY = box.h - wide / aspect;  // what is cut off goes the other way
        }
        g.Picture(it.pic, box.x, box.y, box.w, box.h);
        const ui::Rect grab{std::max(box.x, 690.0f), std::max(box.y, 50.0f), box.x + box.w - std::max(box.x, 690.0f), box.y + box.h - std::max(box.y, 50.0f)};
        float down = 0, right = ui.Drag(grab, &down);
        float size = it.size + (ui.Over(grab) ? ui.In().wheel * 0.04f : 0);
        if (!right && !down && size == it.size) return;
        it.size = std::clamp(size, 0.0f, 1.0f);
        if (std::fabs(spanX) > 1) it.x = std::clamp(it.x + right / spanX, 0.0f, 1.0f);
        if (std::fabs(spanY) > 1) it.y = std::clamp(it.y + down / spanY, 0.0f, 1.0f);
        art::Changed(it);
        m_dirty = true;
        ui.Again();
    }

    void Keep() {
        if (m_dirty) art::Save(), m_dirty = false;
    }

    widgets::Question m_ask;
    std::wstring m_error;
    bool m_dirty = false, m_gone = false;
};

}  // namespace

std::unique_ptr<ui::Page> MakeArt() { return std::make_unique<Art>(); }
std::unique_ptr<ui::Page> MakeArtImage() { return std::make_unique<ArtImage>(); }

}  // namespace coop::launcher::pages
