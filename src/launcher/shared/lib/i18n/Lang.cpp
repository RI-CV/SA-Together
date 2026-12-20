#include "shared/lib/i18n/Lang.h"

#include <windows.h>

namespace coop::launcher {

namespace {
Language g_language = SystemLanguage();
}

Language SystemLanguage() {
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_SPANISH: return Language::Spanish;
    case LANG_RUSSIAN: return Language::Russian;
    default: return Language::English;
    }
}

Language CurrentLanguage() { return g_language; }
void SetLanguage(Language language) { g_language = language; }
bool Russian() { return g_language == Language::Russian; }

const char* LanguageCode(Language language) { return language == Language::Spanish ? "es" : language == Language::Russian ? "ru" : "en"; }

bool LanguageFromCode(const std::string& code, Language& out) {
    for (Language l : {Language::Spanish, Language::English, Language::Russian})
        if (code == LanguageCode(l)) return out = l, true;
    return false;
}

const wchar_t* LanguageName(Language language) {
    return language == Language::Spanish ? L"Español" : language == Language::Russian ? L"\u0420\u0443\u0441\u0441\u043A\u0438\u0439" : L"English";
}

const wchar_t* Text(const wchar_t* ru, const wchar_t* en) {
    return g_language == Language::Russian ? ru : g_language == Language::Spanish ? Spanish(en) : en;
}

std::wstring MonthDay(int day, int month) {
    const wchar_t* const months[] = {TR(L"января", L"January"),  TR(L"февраля", L"February"), TR(L"марта", L"March"),
                                     TR(L"апреля", L"April"),    TR(L"мая", L"May"),          TR(L"июня", L"June"),
                                     TR(L"июля", L"July"),       TR(L"августа", L"August"),   TR(L"сентября", L"September"),
                                     TR(L"октября", L"October"), TR(L"ноября", L"November"),  TR(L"декабря", L"December")};
    if (month < 1 || month > 12) return std::to_wstring(day);
    if (g_language == Language::English) return std::wstring(months[month - 1]) + L" " + std::to_wstring(day);
    return std::to_wstring(day) + (g_language == Language::Spanish ? L" de " : L" ") + months[month - 1];
}

}  // namespace coop::launcher
