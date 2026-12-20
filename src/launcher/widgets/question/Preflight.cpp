#include "widgets/question/Preflight.h"

#include "entities/game/Game.h"
#include "entities/settings/Settings.h"
#include "features/mods/Mods.h"
#include "shared/lib/i18n/Lang.h"

namespace coop::launcher::widgets {

namespace {
const wchar_t* NoRights() {
    return TR(L"Не получилось изменить файлы. Закройте игру. Если она лежит в Program Files, запустите лаунчер от администратора.",
              L"The files could not be changed. Close the game. If it is in Program Files, run the launcher as administrator.");
}
}  // namespace

std::wstring DisplayText() {
    return TR(L"Экран в Windows увеличен до ", L"Windows enlarges your screen to ") + std::to_wstring(game::ScreenScale()) +
           TR(L" %. Из-за этого игра может не запуститься с ошибкой «Cannot find 1920x1080x32 video mode». Настройка совместимости это исправляет.",
              L" %. Because of that the game may not open, with the error «Cannot find 1920x1080x32 video mode». A compatibility setting puts it right.");
}

bool FixDisplayHere(bool on) {
    bool done = game::FixDisplay(game::CurrentDir() + game::Current().exe, on);
    game::Recheck();
    return done;
}

std::wstring PutLoaderHere() {
    DWORD error = 0;
    bool done = !game::Running(game::CurrentDir()) && game::PutLoader(game::CurrentDir(), error);
    game::Recheck();
    if (done) return L"";
    return error == ERROR_FILE_NOT_FOUND ? TR(L"Не хватает vorbisFile.dll. Нажмите «Проверить файлы» в помощи.",
                                              L"vorbisFile.dll is missing. Use «Check the files» in the help.")
                                         : NoRights();
}

std::wstring DisableConflictsHere() {
    DWORD error = 0;
    std::wstring failed;
    if (game::Running(game::CurrentDir())) return NoRights();
    mods::DisableConflicts(error, failed);
    game::Recheck();
    return error ? failed + L": " + NoRights() : L"";
}

void Preflight::Go(std::function<void()> start) {
    m_start = std::move(start);
    m_step = 0;
    game::Recheck();
    Next();
}

void Preflight::Next() {
    // a step that failed says why and lets the player go on or not
    auto after = [this](std::wstring problem) {
        if (problem.empty()) return Next();
        m_ask.Ask(TR(L"Не получилось", L"It did not work"), std::move(problem), {TR(L"Всё равно играть", L"Play anyway"), TR(L"Отмена", L"Cancel")},
                  [this](int answer) {
                      if (answer == 0) Next();
                  }, 1);
    };
    const game::Check& c = game::Current();
    switch (m_step++) {
    case 0:
        if (c.disabled || c.mod.empty() || c.loader == game::Loader::Present) return Next();
        return m_ask.Ask(TR(L"Нет загрузчика ASI", L"No ASI loader"),
                         TR(L"Без него игра не загрузит мод. Загрузчик можно поставить сейчас, оригинальный vorbisFile.dll сохранится.",
                            L"Without it the game does not load the mod. It can be installed now, the original vorbisFile.dll is kept."),
                         {TR(L"Установить и играть", L"Install and play"), TR(L"Отмена", L"Cancel")},
                         [after](int answer) {
                             if (answer == 0) after(PutLoaderHere());
                         });
    case 1: {
        settings::Folder* f = settings::Current();
        if (!c.scaled || !f || f->noDisplay) return Next();
        return m_ask.Ask(TR(L"Экран увеличен", L"The screen is enlarged"), DisplayText(),
                         {TR(L"Исправить и играть", L"Fix and play"), TR(L"Не сейчас", L"Not now"), TR(L"Отмена", L"Cancel")},
                         [this, after](int answer) {
                             if (answer == 2) return;
                             if (answer == 1) {
                                 if (settings::Folder* here = settings::Current()) here->noDisplay = true, settings::Save();
                                 return Next();
                             }
                             after(FixDisplayHere(true) ? L"" : NoRights());
                         });
    }
    case 2: {
        std::vector<mods::Item> clash;
        if (!c.disabled && !c.mod.empty()) clash = mods::Conflicts();
        if (clash.empty()) return Next();
        std::wstring list = TR(L"Эти моды мешают SA:Together. Их можно выключить, файлы останутся на месте.",
                               L"These mods clash with SA:Together. They can be turned off, their files stay.");
        for (size_t i = 0; i < clash.size() && i < 5; ++i) list += L"\n• " + clash[i].file + L" (" + mods::Label(clash[i].conflict) + L")";
        if (clash.size() > 5) list += L"\n• +" + std::to_wstring(clash.size() - 5);
        return m_ask.Ask(TR(L"Моды, которые мешают", L"Mods that clash"), list,
                         {TR(L"Выключить и играть", L"Turn off and play"), TR(L"Всё равно играть", L"Play anyway"), TR(L"Отмена", L"Cancel")},
                         [this, after](int answer) {
                             if (answer == 2) return;
                             if (answer == 1) return Next();
                             after(DisableConflictsHere());
                         });
    }
    default: {
        auto start = std::move(m_start);
        if (start) start();
    }
    }
}

}  // namespace coop::launcher::widgets
