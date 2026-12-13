#include "shared/i18n/Lang.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>

namespace launcher {

namespace {

struct Text {
    S id;
    const wchar_t* es;
    const wchar_t* en;
    const wchar_t* ru;
};

// clang-format off
constexpr Text kTexts[] = {
    {S::InstalledVersion, L"Versión instalada: %ls", L"Installed version: %ls", L"Установленная версия: %ls"},
    {S::NotInstalled, L"SA:Together no está instalado", L"SA:Together is not installed", L"SA:Together не установлен"},
    {S::GameFound, L"gta_sa.exe encontrado", L"gta_sa.exe found", L"gta_sa.exe найден"},
    {S::GameMissing, L"No hay gta_sa.exe en esta carpeta: pon sa_together.exe en la carpeta del juego.",
        L"There is no gta_sa.exe in this folder: put sa_together.exe in the game folder.",
        L"В этой папке нет gta_sa.exe: положите sa_together.exe в папку игры."},
    {S::TabHome, L"Inicio", L"Home", L"Главная"},
    {S::TabSkins, L"Skins", L"Skins", L"Скины"},
    {S::TabMods, L"Mods", L"Mods", L"Моды"},
    {S::TabVersions, L"Versiones", L"Versions", L"Версии"},
    {S::Play, L"Jugar SA:Together", L"Play SA:Together", L"Играть в SA:Together"},
    {S::PlayVanilla, L"Iniciar GTA San Andreas", L"Start GTA San Andreas", L"Запустить GTA San Andreas"},
    {S::ModEnabled, L"SA:Together está Activo", L"SA:Together is Enabled", L"SA:Together включён"},
    {S::ModDisabled, L"SA:Together está Desactivado", L"SA:Together is Disabled", L"SA:Together выключен"},
    {S::ModMissing, L"No se encontró coop.asi: instala una versión desde la pestaña Versiones.",
        L"coop.asi was not found: install a version from the Versions tab.",
        L"coop.asi не найден: установите версию на вкладке «Версии»."},
    {S::ModToggleHint, L"Desactivarlo no borra coop.ini ni tus partidas guardadas.",
        L"Disabling it keeps coop.ini and your saved games.",
        L"Выключение не удаляет coop.ini и ваши сохранения."},
    {S::CloseOnPlay, L"Cerrar el lanzador al iniciar el juego (si no, se minimiza)",
        L"Close the launcher when the game starts (otherwise it is minimised)",
        L"Закрывать лаунчер при запуске игры (иначе он сворачивается)"},
    {S::GameFolder, L"Carpeta del juego: %ls", L"Game folder: %ls", L"Папка игры: %ls"},
    {S::Tips, L"En el juego:\nF9  menú de SA:Together y conexión\nF4  skins\nF5  vehículos\nU   animaciones\nF10 rueda de gestos",
        L"In the game:\nF9  SA:Together menu and connection\nF4  skins\nF5  vehicles\nU   animations\nF10 emote wheel",
        L"В игре:\nF9  меню SA:Together и подключение\nF4  скины\nF5  транспорт\nU   анимации\nF10 колесо эмоций"},
    {S::Checking, L"Buscando actualizaciones…", L"Checking for updates…", L"Проверка обновлений…"},
    {S::UpToDate, L"Tienes la última versión (%ls).", L"You have the latest version (%ls).", L"У вас последняя версия (%ls)."},
    {S::Offline, L"No se pudo consultar GitHub (sin conexión). El lanzador funciona igual.",
        L"Could not reach GitHub (offline). The launcher works as usual.",
        L"Не удалось связаться с GitHub (нет сети). Лаунчер работает как обычно."},
    {S::NewVersion, L"¡Nueva versión disponible! (%ls)", L"New version available! (%ls)", L"Доступна новая версия! (%ls)"},
    {S::SkinsInfo, L"Tus skins se guardan en coop\\skins y aparecen en la ventana de skins del juego (F4).",
        L"Your skins are kept in coop\\skins and show up in the in-game skins window (F4).",
        L"Ваши скины хранятся в coop\\skins и появляются в окне скинов в игре (F4)."},
    {S::AddSkins, L"Añadir skins…", L"Add skins…", L"Добавить скины…"},
    {S::AddSkinFolder, L"Añadir carpeta…", L"Add folder…", L"Добавить папку…"},
    {S::ToggleItem, L"Activar / Desactivar", L"Enable / Disable", L"Включить / Выключить"},
    {S::Delete, L"Borrar", L"Delete", L"Удалить"},
    {S::OpenFolder, L"Abrir carpeta", L"Open folder", L"Открыть папку"},
    {S::ColSkin, L"Skin", L"Skin", L"Скин"},
    {S::ColState, L"Estado", L"State", L"Состояние"},
    {S::ColFiles, L"Archivos", L"Files", L"Файлы"},
    {S::StateOn, L"Activado", L"Enabled", L"Включено"},
    {S::StateOff, L"Desactivado", L"Disabled", L"Выключено"},
    {S::FilesOk, L".dff + .txd", L".dff + .txd", L".dff + .txd"},
    {S::FilesNoTxd, L"falta el .txd", L".txd missing", L"нет .txd"},
    {S::SkinsAdded, L"Skins añadidas: %d.", L"Skins added: %d.", L"Добавлено скинов: %d."},
    {S::SkinsNoTxd, L"Sin su .txd no se añadieron (cada skin necesita un .dff y un .txd con el mismo nombre): %ls",
        L"Not added without their .txd (each skin needs a .dff and a .txd of the same name): %ls",
        L"Не добавлены без .txd (каждому скину нужны .dff и .txd с одинаковым именем): %ls"},
    {S::ConfirmDeleteSkin, L"¿Borrar la skin %ls? Se eliminarán sus archivos .dff y .txd.",
        L"Delete the skin %ls? Its .dff and .txd files will be removed.",
        L"Удалить скин %ls? Его файлы .dff и .txd будут удалены."},
    {S::SelectFirst, L"Selecciona un elemento de la lista.", L"Select an item in the list.", L"Выберите элемент в списке."},
    {S::ModsInfo, L"Mods .asi, .cs y .cleo de la carpeta del juego, scripts\\, cleo\\ y modloader\\. coop.asi se gestiona en Inicio.",
        L".asi, .cs and .cleo mods of the game folder, scripts\\, cleo\\ and modloader\\. coop.asi is managed on Home.",
        L"Моды .asi, .cs и .cleo в папке игры, scripts\\, cleo\\ и modloader\\. coop.asi включается на главной."},
    {S::AddMod, L"Añadir mod…", L"Add mod…", L"Добавить мод…"},
    {S::ColMod, L"Mod", L"Mod", L"Мод"},
    {S::ColFolder, L"Carpeta", L"Folder", L"Папка"},
    {S::GameRoot, L"(carpeta del juego)", L"(game folder)", L"(папка игры)"},
    {S::ConfirmDelete, L"¿Borrar %ls?", L"Delete %ls?", L"Удалить %ls?"},
    {S::Refresh, L"Actualizar lista", L"Refresh", L"Обновить"},
    {S::ModsAdded, L"Mods añadidos: %d.", L"Mods added: %d.", L"Добавлено модов: %d."},
    {S::ErrGameRunning, L"Cierra GTA San Andreas antes de hacer este cambio.",
        L"Close GTA San Andreas before making this change.",
        L"Закройте GTA San Andreas перед этим изменением."},
    {S::ErrFile, L"No se pudo modificar %ls (error %lu).", L"Could not change %ls (error %lu).",
        L"Не удалось изменить %ls (ошибка %lu)."},
    {S::ErrLaunch, L"No se pudo iniciar gta_sa.exe (error %lu).", L"Could not start gta_sa.exe (error %lu).",
        L"Не удалось запустить gta_sa.exe (ошибка %lu)."},
    {S::VersionsInfo, L"Elige una versión publicada en GitHub para actualizar o volver a una anterior.",
        L"Pick a version published on GitHub to upgrade or go back to an older one.",
        L"Выберите версию с GitHub, чтобы обновиться или вернуться к более старой."},
    {S::ColVersion, L"Versión", L"Version", L"Версия"},
    {S::ColDate, L"Fecha", L"Date", L"Дата"},
    {S::ColKind, L"Tipo", L"Type", L"Тип"},
    {S::KindInstalled, L"Instalada", L"Installed", L"Установлена"},
    {S::KindUpgrade, L"Actualización", L"Upgrade", L"Обновление"},
    {S::KindDowngrade, L"Anterior", L"Older", L"Старая"},
    {S::Details, L"Ver detalles", L"View details", L"Подробнее"},
    {S::NoReleases, L"No hay versiones para mostrar (sin conexión o sin releases publicadas).",
        L"No versions to show (offline or no published releases).",
        L"Нет версий для показа (нет сети или опубликованных релизов)."},
    {S::Back, L"Volver", L"Back", L"Назад"},
    {S::Install, L"Instalar esta versión", L"Install this version", L"Установить эту версию"},
    {S::Reinstall, L"Reinstalar esta versión", L"Reinstall this version", L"Переустановить эту версию"},
    {S::DetailUpgrade, L"%ls: actualización (instalada: %ls)", L"%ls: upgrade (installed: %ls)",
        L"%ls: обновление (установлена: %ls)"},
    {S::DetailDowngrade, L"%ls: versión anterior (instalada: %ls)", L"%ls: older version (installed: %ls)",
        L"%ls: более старая версия (установлена: %ls)"},
    {S::DetailSame, L"%ls: es la versión instalada", L"%ls: this is the installed version", L"%ls: это установленная версия"},
    {S::MajorWarning,
        L"Atención: cambia el número principal de la versión (%d → %d). Todos los jugadores deben usar la misma versión "
        L"para jugar juntos, y coop.ini puede traer opciones nuevas o distintas (las tuyas se conservan y solo se añaden "
        L"las que falten).",
        L"Warning: the major version number changes (%d → %d). All players must use the same version to play together, "
        L"and coop.ini may bring new or different options (yours are kept and only missing ones are added).",
        L"Внимание: меняется основной номер версии (%d → %d). Чтобы играть вместе, у всех игроков должна быть одна "
        L"версия, а в coop.ini могут появиться новые или другие настройки (ваши сохранятся, добавятся только недостающие)."},
    {S::DowngradeTitle, L"Instalar una versión anterior", L"Install an older version", L"Установка старой версии"},
    {S::DowngradeText,
        L"Versiones anteriores pueden ser menos estables y no ser compatibles con los nuevos archivos, generando "
        L"problemas. ¿Estás segur@?",
        L"Previous versions may be less stable and incompatible with newer files, causing issues. Are you sure?",
        L"Предыдущие версии могут быть менее стабильными и несовместимыми с новыми файлами, что может вызвать проблемы. "
        L"Вы уверены?"},
    {S::YesContinue, L"Sí, continuar", L"Yes, continue", L"Да, продолжить"},
    {S::Cancel, L"Cancelar", L"Cancel", L"Отмена"},
    {S::Downloading, L"Descargando %ls… %d %%", L"Downloading %ls… %d %%", L"Загрузка %ls… %d %%"},
    {S::Extracting, L"Instalando archivos… %d %%", L"Installing files… %d %%", L"Установка файлов… %d %%"},
    {S::InstallDone, L"Versión %ls instalada. coop.ini y tus partidas se conservaron.",
        L"Version %ls installed. coop.ini and your saves were kept.",
        L"Версия %ls установлена. coop.ini и сохранения не тронуты."},
    {S::InstallRestart, L"Versión %ls instalada. El lanzador se reiniciará para actualizarse.",
        L"Version %ls installed. The launcher will restart to update itself.",
        L"Версия %ls установлена. Лаунчер перезапустится, чтобы обновиться."},
    {S::InstallFailed, L"No se pudo instalar: %ls", L"Installation failed: %ls", L"Не удалось установить: %ls"},
    {S::ErrNoAsset, L"esta versión no tiene adjunto el paquete SA-Together-vX.Y.Z.zip (solo el código fuente o el lanzador .exe). Elige otra versión.",
        L"this version has no SA-Together-vX.Y.Z.zip package attached (only the source code or the .exe launcher). Choose another version.",
        L"к этой версии не приложен архив SA-Together-vX.Y.Z.zip (только исходный код или лаунчер .exe). Выберите другую версию."},
    {S::NoPackages, L"Ninguna versión publicada trae el paquete .zip que se instala. Vuelve a intentarlo más tarde o descarga el .zip a mano desde GitHub.",
        L"No published version has the .zip package that gets installed. Try again later or download the .zip by hand from GitHub.",
        L"Ни у одной опубликованной версии нет устанавливаемого архива .zip. Попробуйте позже или скачайте .zip вручную с GitHub."},
    {S::KindNoPackage, L"Sin paquete .zip", L"No .zip package", L"Нет архива .zip"},
    {S::ErrDownload, L"error de descarga (%ls)", L"download error (%ls)", L"ошибка загрузки (%ls)"},
    {S::ErrBadZip, L"el paquete descargado está dañado (%ls)", L"the downloaded package is damaged (%ls)",
        L"скачанный архив повреждён (%ls)"},
    {S::ErrNoCoop, L"el paquete no contiene coop.asi", L"the package has no coop.asi", L"в архиве нет coop.asi"},
    {S::ErrWrite, L"no se pudo escribir %ls (error %lu)", L"could not write %ls (error %lu)",
        L"не удалось записать %ls (ошибка %lu)"},
    {S::Busy, L"Espera a que termine la instalación.", L"Wait until the installation finishes.",
        L"Дождитесь окончания установки."},
    {S::NoNotes, L"(Esta versión no tiene notas.)", L"(This version has no notes.)", L"(У этой версии нет описания.)"},
    {S::FilterSkins, L"Skins (*.dff, *.txd)", L"Skins (*.dff, *.txd)", L"Скины (*.dff, *.txd)"},
    {S::FilterMods, L"Mods (*.asi, *.cs, *.cleo)", L"Mods (*.asi, *.cs, *.cleo)", L"Моды (*.asi, *.cs, *.cleo)"},
    {S::PickSkinFolder, L"Elige una carpeta con skins (.dff y .txd)", L"Pick a folder with skins (.dff and .txd)",
        L"Выберите папку со скинами (.dff и .txd)"},
    {S::Yes, L"Sí", L"Yes", L"Да"},
    {S::No, L"No", L"No", L"Нет"},
    {S::SetupNoGameTitle, L"No se encontró GTA San Andreas",
        L"GTA San Andreas was not found",
        L"GTA San Andreas не найдена"},
    {S::SetupNoGameText, L"sa_together.exe no está en la carpeta del juego. Elige la carpeta donde está gta_sa.exe (GTA San Andreas 1.0 US) y el lanzador instalará SA:Together ahí.",
        L"sa_together.exe is not in the game folder. Pick the folder with gta_sa.exe (GTA San Andreas 1.0 US) and the launcher will install SA:Together there.",
        L"sa_together.exe лежит не в папке игры. Выберите папку с gta_sa.exe (GTA San Andreas 1.0 US), и лаунчер установит туда SA:Together."},
    {S::PickGameFolder, L"Seleccionar carpeta de GTA San Andreas",
        L"Select the GTA San Andreas folder",
        L"Выбрать папку GTA San Andreas"},
    {S::PickGameTitle, L"Elige la carpeta de GTA San Andreas (donde está gta_sa.exe)",
        L"Pick the GTA San Andreas folder (the one with gta_sa.exe)",
        L"Выберите папку GTA San Andreas (где лежит gta_sa.exe)"},
    {S::ErrNoExeThere, L"En %ls no está gta_sa.exe. Elige la carpeta raíz del juego.",
        L"There is no gta_sa.exe in %ls. Pick the game's root folder.",
        L"В %ls нет gta_sa.exe. Выберите корневую папку игры."},
    {S::SetupTitle, L"Instalación inicial de SA:Together",
        L"SA:Together first-time installation",
        L"Первая установка SA:Together"},
    {S::SetupText, L"SA:Together no está instalado en %ls. Instala la última versión (recomendado) o elige otra.",
        L"SA:Together is not installed in %ls. Install the latest version (recommended) or choose another one.",
        L"SA:Together не установлен в %ls. Установите последнюю версию (рекомендуется) или выберите другую."},
    {S::ChangeFolder, L"Cambiar carpeta",
        L"Change folder",
        L"Сменить папку"},
    {S::InstallLatest, L"Instalar última versión (%ls) — Recomendado",
        L"Install the latest version (%ls) — Recommended",
        L"Установить последнюю версию (%ls) — рекомендуется"},
    {S::ChooseOther, L"Elegir otra versión…",
        L"Choose another version…",
        L"Выбрать другую версию…"},
    {S::FindingVersions, L"Buscando versiones…",
        L"Looking for versions…",
        L"Поиск версий…"},
    {S::Retry, L"Reintentar",
        L"Retry",
        L"Повторить"},
    {S::KindLatest, L"Recomendada",
        L"Recommended",
        L"Рекомендуется"},
    {S::DetailFresh, L"%ls: instalación nueva",
        L"%ls: new installation",
        L"%ls: новая установка"},
    {S::LatestIs, L"Última versión publicada: %ls",
        L"Latest published version: %ls",
        L"Последняя опубликованная версия: %ls"},
    {S::LoaderMissing, L"No hay cargador ASI: el juego no cargará SA:Together.",
        L"No ASI loader: the game will not load SA:Together.",
        L"Нет загрузчика ASI: игра не загрузит SA:Together."},
    {S::LoaderAsk, L"No se encontró un cargador ASI y sin él el juego no carga SA:Together. ¿Instalar ahora el de SA:Together? El vorbisFile.dll original se guarda como vorbisHooked.dll.",
        L"No ASI loader was found, and without one the game does not load SA:Together. Install SA:Together's loader now? The original vorbisFile.dll is kept as vorbisHooked.dll.",
        L"Загрузчик ASI не найден, а без него игра не загрузит SA:Together. Установить загрузчик SA:Together сейчас? Оригинальный vorbisFile.dll сохранится как vorbisHooked.dll."},
    {S::InstallLoader, L"Instalar cargador ASI",
        L"Install ASI loader",
        L"Установить загрузчик ASI"},
    {S::LoaderDone, L"Cargador ASI instalado. Ya puedes jugar.",
        L"ASI loader installed. You can play now.",
        L"Загрузчик ASI установлен. Можно играть."},
    {S::LoaderFailed, L"No se pudo instalar el cargador ASI (error %lu). Si el juego está en Program Files, ejecuta install.bat como administrador.",
        L"Could not install the ASI loader (error %lu). If the game is in Program Files, run install.bat as administrator.",
        L"Не удалось установить загрузчик ASI (ошибка %lu). Если игра лежит в Program Files, запустите install.bat от имени администратора."},
    {S::SetupDone, L"SA:Together %ls quedó instalado en %ls. Ya puedes pulsar «Jugar SA:Together».",
        L"SA:Together %ls is installed in %ls. You can press “Play SA:Together” now.",
        L"SA:Together %ls установлен в %ls. Теперь можно нажать «Играть в SA:Together»."},
    {S::PreviewNone, L"Selecciona una skin para verla aquí.", L"Select a skin to see it here.",
        L"Выберите скин, чтобы увидеть его здесь."},
    {S::PreviewLoading, L"Cargando el modelo…", L"Loading the model…", L"Загрузка модели…"},
    {S::PreviewFailed, L"No se pudo leer el modelo (.dff) de esta skin.", L"This skin's model (.dff) could not be read.",
        L"Не удалось прочитать модель (.dff) этого скина."},
    {S::PreviewHint, L"Arrastra para girar · rueda para acercar", L"Drag to turn · wheel to zoom",
        L"Тяните, чтобы повернуть · колесо — приблизить"},
    {S::ColConflict, L"Aviso", L"Warning", L"Предупреждение"},
    {S::ConflictReplaced, L"Reemplazado por SA:Together", L"Replaced by SA:Together", L"Заменён SA:Together"},
    {S::ConflictClash, L"Conflicto", L"Conflict", L"Конфликт"},
    {S::ConflictRisk, L"Riesgo al cerrar", L"Crash on exit", L"Вылет при выходе"},
    {S::ReasonProject2dfx, L"[Reemplazado por SA:Together] SA:Together ya trae Project2DFX (F9 → Ajustes → Juego): con este, las luces lejanas y la distancia de visión se aplicarían dos veces, así que el suyo queda apagado mientras este esté activo.",
        L"[Replaced by SA:Together] SA:Together has Project2DFX built in (F9 → Settings → Game): with this one the distant lights and the view distance would be applied twice, so its own stays off while this one is enabled.",
        L"[Заменён SA:Together] Project2DFX уже встроен в SA:Together (F9 → Настройки → Игра): с этим модом огни и дальность обзора применялись бы дважды, поэтому встроенный выключен, пока этот включён."},
    {S::ReasonSamp, L"[Conflicto] SA-MP es otro multijugador: modifica las mismas partes del juego que SA:Together y el juego puede fallar al iniciar.",
        L"[Conflict] SA-MP is another multiplayer: it changes the same parts of the game as SA:Together and the game may crash on start.",
        L"[Конфликт] SA-MP — другой мультиплеер: он меняет те же части игры, что и SA:Together, и игра может вылететь при запуске."},
    {S::ReasonDuplicate, L"[Conflicto] Otra copia de coop.asi: el juego cargaría SA:Together dos veces. Solo vale la de la carpeta del juego.",
        L"[Conflict] Another copy of coop.asi: the game would load SA:Together twice. Only the one in the game folder belongs.",
        L"[Конфликт] Ещё одна копия coop.asi: игра загрузила бы SA:Together дважды. Нужна только та, что в папке игры."},
    {S::ReasonLimits, L"[Conflicto] Este limit adjuster amplía los mismos pools (tareas y eventos) que SA:Together: se pisan y el juego puede fallar.",
        L"[Conflict] This limit adjuster enlarges the same pools (tasks and events) as SA:Together: they clash and the game may crash.",
        L"[Конфликт] Этот limit adjuster расширяет те же пулы (задачи и события), что и SA:Together: они мешают друг другу, и игра может вылететь."},
    {S::ReasonCloseCrash, L"[Aviso] Con este plugin el juego puede fallar al cerrarse. Desactívalo si ves un error al salir.",
        L"[Warning] With this plugin the game may crash while closing. Disable it if you see an error on exit.",
        L"[Предупреждение] С этим плагином игра может вылетать при закрытии. Выключите его, если видите ошибку при выходе."},
    {S::DisableConflicts, L"Desactivar conflictos", L"Disable conflicts", L"Выключить конфликты"},
    {S::ConflictsDisabled, L"Mods desactivados: %d. Puedes reactivarlos aquí cuando quieras.",
        L"Mods disabled: %d. You can enable them here again at any time.",
        L"Выключено модов: %d. Их можно снова включить здесь в любой момент."},
    {S::ConflictsBanner, L"⚠  Mods en conflicto con SA:Together (%d): %ls. Revísalos en la pestaña Mods.",
        L"⚠  Mods in conflict with SA:Together (%d): %ls. Check them in the Mods tab.",
        L"⚠  Моды, конфликтующие с SA:Together (%d): %ls. Проверьте их на вкладке «Моды»."},
    {S::ConflictsAsk, L"Estos mods chocan con SA:Together:\n\n%ls\n¿Desactivarlos antes de jugar? Se renombran a .disabled y puedes reactivarlos en la pestaña Mods.",
        L"These mods clash with SA:Together:\n\n%ls\nDisable them before playing? They are renamed to .disabled and you can enable them again in the Mods tab.",
        L"Эти моды конфликтуют с SA:Together:\n\n%ls\nВыключить их перед игрой? Они переименовываются в .disabled, и их можно снова включить на вкладке «Моды»."},
    {S::DisableAndPlay, L"Desactivar y jugar", L"Disable and play", L"Выключить и играть"},
    {S::PlayAnyway, L"Jugar igual", L"Play anyway", L"Всё равно играть"},
    {S::RecommendedTitle, L"Mods recomendados", L"Recommended mods", L"Рекомендуемые моды"},
    {S::RecommendedGet, L"Descargar", L"Download", L"Скачать"},
    {S::RecSkyGfx,
     L"Devuelve la luz cálida, los reflejos de los coches, las sombras y la vegetación de PS2/Xbox. Instálalo con "
     L"«Añadir mod…» (con su .ini al lado).",
     L"Brings back the PS2/Xbox warm lighting, car reflections, shadows and vegetation. Install it with "
     L"\"Add mod…\" (its .ini next to it).",
     L"Возвращает тёплый свет, отражения машин, тени и растительность PS2/Xbox. Установите через "
     L"«Добавить мод…» (рядом с его .ini)."},
    {S::RecTrafficFix,
     L"Tráfico más realista: frena en las curvas, esquiva obstáculos y los vehículos grandes van por la derecha. "
     L"Instálalo con «Añadir mod…» (con su .ini).",
     L"More realistic traffic: cars slow down on turns, avoid obstacles, and big vehicles keep right. Install it with "
     L"\"Add mod…\" (its .ini next to it).",
     L"Реалистичный трафик: торможение в поворотах, объезд препятствий, грузовики правее. Установите через "
     L"«Добавить мод…» (рядом с его .ini)."},
    {S::RecProjectProps,
     L"Objetos del propio juego en las zonas vacías del mapa, como basura junto a las carreteras. Copia su carpeta en "
     L"modloader\\ (clave del .zip: libertycity).",
     L"The game's own objects in the map's empty places, like litter by the roads. Copy its folder into modloader\\ "
     L"(.zip password: libertycity).",
     L"Объекты самой игры в пустых местах карты, например мусор у дорог. Скопируйте папку в modloader\\ (пароль "
     L"архива: libertycity)."},
    {S::RecBaxotic,
     L"Límites del motor, memoria, distancia de LOD y densidad del tráfico, con menú en el juego (F10, se cambia). Copia "
     L"su carpeta en modloader\\.",
     L"Engine limits, memory, LOD distance and traffic density, with an in-game menu (F10, can be changed). Copy its "
     L"folder into modloader\\.",
     L"Лимиты движка, память, дальность LOD и плотность трафика, с меню в игре (F10, меняется). Скопируйте его папку "
     L"в modloader\\."},
};
// clang-format on
static_assert(sizeof kTexts / sizeof kTexts[0] == (size_t)S::Count, "every text needs its three forms");
constexpr bool InOrder() {
    for (size_t i = 0; i < (size_t)S::Count; ++i)
        if ((size_t)kTexts[i].id != i) return false;
    return true;
}
static_assert(InOrder(), "kTexts lists the texts in the order of enum S (Tr indexes it)");

Lang g_lang = Lang::ES;

}  // namespace

Lang CurrentLang() { return g_lang; }
void SetCurrentLang(Lang lang) { g_lang = lang; }

const wchar_t* Tr(S id) {
    const Text& t = kTexts[(size_t)id];
    return g_lang == Lang::ES ? t.es : g_lang == Lang::EN ? t.en : t.ru;
}

std::wstring Fmt(const wchar_t* fmt, ...) {
    wchar_t buf[2048];
    va_list ap;
    va_start(ap, fmt);
    int n = vswprintf(buf, sizeof buf / sizeof buf[0], fmt, ap);
    va_end(ap);
    return n < 0 ? std::wstring(fmt) : std::wstring(buf, (size_t)n);
}

const char* LangCode(Lang lang) { return lang == Lang::ES ? "es" : lang == Lang::EN ? "en" : "ru"; }

bool LangFromCode(std::string_view code, Lang& out) {
    if (code == "es") out = Lang::ES;
    else if (code == "en") out = Lang::EN;
    else if (code == "ru") out = Lang::RU;
    else return false;
    return true;
}

Lang SystemLang() {
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
        case LANG_SPANISH: return Lang::ES;
        case LANG_RUSSIAN:
        case LANG_UKRAINIAN:
        case LANG_BELARUSIAN:
        case LANG_KAZAK: return Lang::RU;
        default: return Lang::EN;
    }
}

}  // namespace launcher
