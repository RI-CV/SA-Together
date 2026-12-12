#pragma once
#include <string>
#include <string_view>

namespace launcher {

enum class Lang { ES, EN, RU };

// Every text of the launcher. Each has its Spanish, English and Russian form in Lang.cpp.
enum class S {
    InstalledVersion,
    NotInstalled,
    GameFound,
    GameMissing,
    TabHome,
    TabSkins,
    TabMods,
    TabVersions,
    Play,
    PlayVanilla,
    ModEnabled,
    ModDisabled,
    ModMissing,
    ModToggleHint,
    CloseOnPlay,
    GameFolder,
    Tips,
    Checking,
    UpToDate,
    Offline,
    NewVersion,
    SkinsInfo,
    AddSkins,
    AddSkinFolder,
    ToggleItem,
    Delete,
    OpenFolder,
    ColSkin,
    ColState,
    ColFiles,
    StateOn,
    StateOff,
    FilesOk,
    FilesNoTxd,
    SkinsAdded,
    SkinsNoTxd,
    ConfirmDeleteSkin,
    SelectFirst,
    ModsInfo,
    AddMod,
    ColMod,
    ColFolder,
    GameRoot,
    ConfirmDelete,
    Refresh,
    ModsAdded,
    ErrGameRunning,
    ErrFile,
    ErrLaunch,
    VersionsInfo,
    ColVersion,
    ColDate,
    ColKind,
    KindInstalled,
    KindUpgrade,
    KindDowngrade,
    Details,
    NoReleases,
    Back,
    Install,
    Reinstall,
    DetailUpgrade,
    DetailDowngrade,
    DetailSame,
    MajorWarning,
    DowngradeTitle,
    DowngradeText,
    YesContinue,
    Cancel,
    Downloading,
    Extracting,
    InstallDone,
    InstallRestart,
    InstallFailed,
    ErrNoAsset,
    ErrDownload,
    ErrBadZip,
    ErrNoCoop,
    ErrWrite,
    Busy,
    NoNotes,
    FilterSkins,
    FilterMods,
    PickSkinFolder,
    Yes,
    No,
    Count
};

Lang CurrentLang();
void SetCurrentLang(Lang lang);
const wchar_t* Tr(S id);
// swprintf over a text: %ls for a wide string, %hs for UTF-8 bytes of ASCII, %d, %lu
std::wstring Fmt(const wchar_t* fmt, ...);

const char* LangCode(Lang lang);           // "es", "en", "ru": the mod's own values of language in coop.ini
bool LangFromCode(std::string_view code, Lang& out);
Lang SystemLang();

}  // namespace launcher
