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
    return kind == art::Kind::Hero ? TR(L"Персонаж", L"Character") : kind == art::Kind::Back ? TR(L"Фон", L"Background") : L"Skins";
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
    uint64_t FrameAt() const override { return m_scroll.FrameAt(); }
    void Shown() override { m_message.clear(); }

    void Frame(ui::Ui& ui) override {
        ui.Mute(m_ask.Open(), m_ask.Under());
        Content(ui);
        ui.Mute(false);
        m_ask.Frame(ui);
    }

private:
    void Content(ui::Ui& ui) {
        auto& g = ui.g;
        auto& items = art::All();
        const int count = (int)items.size();
        m_shown = std::clamp(m_shown, 0, std::max(0, count - 1));
        if (int at = ui.Focus() - 1; at >= 0 && at < count) m_shown = at;
        const ui::Rect stage{ui.W - 500, 110, 470, ui.H - 304};
        if (count) Preview(ui, items[m_shown], stage);
        widgets::Title(ui, TR(L"Картинки меню", L"Menu pictures"), count && ui.Focus() >= 1 && ui.Focus() <= count
                                                                       ? TR(L"Enter - настроить, Delete - удалить", L"Return - adjust, Delete - remove")
                                                                       : TR(L"Enter или щелчок - выбрать", L"Return or click - select"));
        const float w = std::min(760.0f, stage.x - 40), row = ui.ItemHeight(), top = 128 + row + 14;
        if (int c = ui.Row(TR(L"Показывать", L"Show"), widgets::ArtMode(), 30, 124, w)) {
            art::SetMode((art::Mode)(((int)art::Current() + (c == -1 ? 2 : 1)) % 3));
            m_message.clear();
        }
        if (!count)
            g.Wrapped(style::kBody, 90, top + 14, w - 120,
                      TR(L"Своих картинок пока нет. PNG с прозрачным фоном станет персонажем, остальные станут фоном. Их видно только на этом компьютере.",
                         L"No pictures of yours yet. A PNG with a see-through background becomes a character, any other a background. Only this PC shows them."),
                      colour::kDim);
        int open = -1;
        m_scroll.Begin(ui, {0, top, 30 + w, ui.H - 224 - top}, count, row, true, 1);
        for (int i = 0; i < count; ++i) {
            art::Item& it = items[i];
            bool bad = it.state == art::Item::State::Damaged || it.state == art::Item::State::TooBig;
            std::wstring value = it.state == art::Item::State::Damaged  ? TR(L"Повреждена", L"Damaged")
                                 : it.state == art::Item::State::TooBig ? TR(L"Велика", L"Too big")
                                 : it.hidden                            ? TR(L"Скрыта", L"Hidden")
                                                                        : KindName(it.kind);
            if (widgets::FileRow(ui, it.file.substr(0, it.file.find_last_of(L'.')), value, 30, m_scroll.Y(i), w, bad ? colour::kError : 0, m_scroll.Seen(i)) == 2) open = i;
        }
        m_scroll.End(ui);
        if (count && ui.In().key == VK_DELETE) Delete(m_shown);

        if (!m_message.empty()) g.Text(style::kBody, 90, ui.H - 208, widgets::Fit(ui, style::kBody, m_message, ui.W - 130), m_colour);
        float x = 30;
        const float y = ui.H - 180;
        if (widgets::Next(ui, TR(L"Добавить", L"Add"), x, y)) Add(shell::PickFiles(TR(L"Картинки (.png, .jpg, .bmp)", L"Pictures (.png, .jpg, .bmp)"), L"*.png;*.jpg;*.jpeg;*.bmp"));
        if (widgets::Next(ui, TR(L"Удалить", L"Delete"), x, y, count > 0)) Delete(m_shown);
        if (widgets::Next(ui, TR(L"Открыть папку", L"Open the folder"), x, y)) {
            art::Save();  // makes the folder
            shell::Open(art::Folder());
        }
        if (ui.Item(TR(L"Назад", L"Back"), 30, ui.H - 110)) ui.Back();
        if (open >= 0 && art::Ready(items[open])) {
            art::Chosen() = open;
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
        art::Added r = art::Add(files);
        m_colour = colour::kSelected;
        m_message.clear();
        if (r.count) {
            m_message = TR(L"Добавлено картинок: ", L"Pictures added: ") + std::to_wstring(r.count) + L".";
            m_shown = (int)art::All().size() - 1;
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
        list(r.damaged, TR(L"Не читаются: ", L"Cannot be read: "));
        list(r.tooBig, TR(L"Слишком большие: ", L"Too big: "));
        if (r.error) m_message = Failed(), m_colour = colour::kError;
    }

    void Delete(int index) {
        AskDelete(m_ask, index, [this](bool done) {
            m_message = done ? L"" : Failed();
            m_colour = colour::kError;
        });
    }

    int m_shown = 0;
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
        if (int c = ui.Row(TR(L"Место", L"Place"), KindName(it.kind), 30, y, w)) {
            it.kind = (art::Kind)(((int)it.kind + (c == -1 ? art::kKinds - 1 : 1)) % art::kKinds);
            art::Reset(it);
            m_dirty = true;
        }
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
