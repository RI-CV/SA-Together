#pragma once
#include <string>

namespace coop::launcher {

enum class Language { Spanish, English, Russian };

// The launcher speaks the language of the mod in the chosen game folder ([player] language of coop.ini), else the one
// chosen in it before, else the language of Windows.
Language CurrentLanguage();
void SetLanguage(Language language);
Language SystemLanguage();
const char* LanguageCode(Language language);                   // "es", "en", "ru": as coop.ini has it
bool LanguageFromCode(const std::string& code, Language& out);  // false: no such language, out is left as it was
const wchar_t* LanguageName(Language language);                // in itself: «Español»
bool Russian();
// «4 de diciembre» / «December 4» / «4 декабря»; month 1..12
std::wstring MonthDay(int day, int month);

// The Spanish text of an English one (Spanish.cpp), the English one when there is none
const wchar_t* Spanish(const wchar_t* english);
const wchar_t* Text(const wchar_t* ru, const wchar_t* en);

}  // namespace coop::launcher

// A text of the interface, where it is used: TR(L"Начать игру", L"Start game"). The Spanish one is in Spanish.cpp, by the
// English one, so the pages stay as SA:COOP has them (tools/launcher_texts.py finds those without it).
#define TR(ru, en) (::coop::launcher::Text((ru), (en)))
