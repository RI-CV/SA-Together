#include "pages/help/HelpPage.h"

#include "common/lib/util/Util.h"
#include "entities/game/Game.h"
#include "entities/release/Releases.h"
#include "features/logs/Logs.h"
#include "features/update/Update.h"
#include "shared/lib/i18n/Lang.h"
#include "shared/lib/shell/Shell.h"
#include "widgets/chrome/Chrome.h"
#include "widgets/question/Preflight.h"

namespace coop::launcher::pages {

using namespace gfx;

namespace {

constexpr wchar_t kSite[] = L"https://github.com/rafaconstanzo1-commits/Grand-Theft-Auto-San-Andreas-Co-op";

class Help : public ui::Page {
public:
    bool Busy() const override { return update::Working(); }

    void Frame(ui::Ui& ui) override {
        auto& g = ui.g;
        widgets::Screen(ui, TR(L"Помощь", L"Help"), Pic::Back4, TR(L"Enter или щелчок - выбрать", L"Return or click - select"));
        const game::Check& c = game::Current();
        const bool fixed = !c.exe.empty() && game::DisplayFixed(game::CurrentDir() + c.exe);
        const std::pair<const wchar_t*, const wchar_t*> items[] = {
            {TR(L"Проверить связь", L"Check the network"),
             TR(L"Покажет, сможет ли друг войти к вам по коду, и что мешает.", L"Shows whether a friend can join you by the code, and what is in the way.")},
            {TR(L"Проверить файлы", L"Check the files"),
             TR(L"Находит повреждённые файлы мода и скачивает их заново.", L"Finds the mod's broken files and downloads them again.")},
            {TR(L"Загрузчик ASI", L"ASI loader"),
             TR(L"Без него игра не загружает мод. Ставит его или обновляет. Чужой загрузчик остаётся на месте.",
                L"Without it the game does not load the mod. Installs or renews it. Another loader stays as it is.")},
            {fixed ? TR(L"Убрать настройку экрана", L"Undo the screen setting") : TR(L"Настройка экрана", L"Screen setting"),
             TR(L"Для ошибки «Cannot find 1920x1080x32 video mode». Она бывает, когда экран в Windows увеличен.",
                L"For the error «Cannot find 1920x1080x32 video mode». It comes when Windows enlarges the screen.")},
            {TR(L"Собрать логи", L"Collect the logs"),
             TR(L"Кладёт на рабочий стол архив с логами. Его прикладывают к сообщению об ошибке.",
                L"Puts an archive with the logs on the desktop. It goes with a bug report.")},
            {TR(L"Сообщить о проблеме", L"Report a problem"), TR(L"Откроется список проблем на GitHub.", L"Opens the list of problems on GitHub.")},
            {TR(L"Руководство", L"Guide"), TR(L"Откроется страница мода на GitHub.", L"Opens the mod's page on GitHub.")}};
        int chosen = -1;
        for (int i = 0; i < 7; ++i)
            if (ui.Item(items[i].first, 30, 136 + (float)i * ui.ItemHeight())) chosen = i;
        if (ui.Focus() < 7) widgets::NoteBeside(ui, 30, 660, 136 + 7 * ui.ItemHeight(), items[ui.Focus()].first, items[ui.Focus()].second);
        switch (chosen) {
        case 0: ui.Go(ui::PageId::Network); break;
        case 1: Verify(); break;
        case 2: Loader(); break;
        case 3: Display(!fixed); break;
        case 4: Logs(); break;
        case 5: shell::Open(std::wstring(kSite) + L"/issues"); break;
        case 6: shell::Open(std::wstring(kSite) + L"#readme"); break;
        }

        update::Status up = update::Get();
        if (m_verifying && up.phase == update::Phase::Working) {
            widgets::Status(ui, 90, ui.H - 170, 436, TR(L"Проверка файлов", L"Checking the files"), colour::kSelected,
                            up.total ? std::to_wstring(up.done >> 20) + TR(L" из ", L" of ") + std::to_wstring(up.total >> 20) + TR(L" МБ", L" MB") : L"",
                            up.total ? (float)up.done / (float)up.total : 0.02f);
        } else if (m_verifying && (up.phase == update::Phase::Done || up.phase == update::Phase::Failed)) {
            m_verifying = false;
            if (up.phase == update::Phase::Failed) Say(up.error, colour::kError);
            else if (up.files) Say(TR(L"Исправлено файлов: ", L"Files put right: ") + std::to_wstring(up.files) + L".", colour::kSelected);
            else Say(TR(L"Все файлы мода на месте.", L"All the mod's files are in place."), colour::kSelected);
        }
        if (!m_message.empty()) g.Text(style::kBody, 90, ui.H - 154, m_message, m_colour);
        if (ui.Item(TR(L"Назад", L"Back"), 30, ui.H - 110)) ui.Back();
    }

private:
    void Say(std::wstring text, Colour c) { m_message = std::move(text), m_colour = c; }

    void Logs() {
        std::wstring zip = logs::Collect();
        if (zip.empty()) return Say(TR(L"Логов нет: игра с модом ещё не запускалась.", L"No logs: the game has not run with the mod yet."), colour::kError);
        Say(TR(L"Готово: архив «", L"Done: the archive «") + zip.substr(zip.find_last_of(L'\\') + 1) + TR(L"» на рабочем столе.", L"» is on the desktop."), colour::kSelected);
        shell::ShowInExplorer(zip);
    }

    void Loader() {
        const game::Check& c = game::Current();
        if (c.mod.empty()) return Say(TR(L"Мод не установлен.", L"The mod is not installed."), colour::kError);
        if (c.loader == game::Loader::Present && !game::LoaderStale(game::CurrentDir()))
            return Say(c.ourLoader ? TR(L"Загрузчик ASI на месте, он последний.", L"The ASI loader is in place and up to date.")
                                   : TR(L"Стоит другой загрузчик ASI, он подходит.", L"Another ASI loader is there, it works as well."), colour::kSelected);
        std::wstring problem = widgets::PutLoaderHere();
        Say(problem.empty() ? std::wstring(TR(L"Загрузчик ASI установлен.", L"The ASI loader is installed.")) : problem, problem.empty() ? colour::kSelected : colour::kError);
    }

    void Display(bool on) {
        if (game::Current().exe.empty()) return Say(TR(L"Игра не найдена.", L"The game is not found."), colour::kError);
        if (!widgets::FixDisplayHere(on)) return Say(TR(L"Windows не дала изменить настройку.", L"Windows did not let the setting change."), colour::kError);
        Say(on ? TR(L"Готово. Запустите игру ещё раз.", L"Done. Start the game again.") : TR(L"Настройка убрана.", L"The setting is gone."), colour::kSelected);
    }

    void Verify() {
        const game::Check& c = game::Current();
        const release::Release* latest = release::Latest();
        if (update::Working()) return;
        if (c.mod.empty()) return Say(TR(L"Мод не установлен.", L"The mod is not installed."), colour::kError);
        if (!latest) return Say(TR(L"Нет связи с GitHub.", L"No connection to GitHub."), colour::kError);
        if (c.mod != "?" && release::Compare(c.mod, latest->version) > 0)
            return Say(TR(L"У вас версия новее, чем на GitHub (", L"Your version is newer than the one on GitHub (") + Utf8ToWide(latest->version) +
                           TR(L"). Лаунчер её не меняет.", L"). The launcher leaves it as it is."),
                       colour::kSelected);
        if (game::Running(game::CurrentDir())) return Say(TR(L"Закройте игру и сервер.", L"Close the game and its server."), colour::kError);
        m_message.clear();
        m_verifying = true;
        update::Run(true);
    }

    std::wstring m_message;
    Colour m_colour = colour::kSelected;
    bool m_verifying = false;
};

}  // namespace

std::unique_ptr<ui::Page> MakeHelp() { return std::make_unique<Help>(); }

}  // namespace coop::launcher::pages
