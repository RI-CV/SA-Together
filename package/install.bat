@echo off
chcp 65001 >nul
rem SA:Together: installs the ASI loader when the game has none. Run it from the game folder.
cd /d "%~dp0"
rem the game's own files, not its exe: some builds name it otherwise (gta-sa.exe), issue #54
if not exist models\gta3.img (
    echo Aquí no están los archivos del juego. Extrae el archivo de SA:Together en la carpeta del juego y ejecuta install.bat desde ahí.
    echo Здесь нет файлов игры. Распакуйте архив SA:Together прямо в папку игры и запустите install.bat оттуда.
    echo The game's files are not here. Unpack the SA:Together archive into the game folder and run install.bat from there.
    pause
    exit /b 1
)
if not exist coop.asi (
    echo Falta coop.asi. Extrae el archivo completo de SA:Together en la carpeta del juego.
    echo Не хватает coop.asi. Распакуйте архив SA:Together в папку игры целиком.
    echo coop.asi is missing. Unpack the whole SA:Together archive into the game folder.
    pause
    exit /b 1
)
rem The game's own vorbisFile.dll has its name inside in lower case ("vorbisfile.dll"), an ASI loader in its place has not.
rem Ultimate ASI Loader (Widescreen Fix brings it as vorbisFile.dll) needs no vorbisHooked.dll: install.bat took it for the
rem game's library and renamed it, and under that name it closed the game ("This library isn't supported", 28.10).
if exist vorbisHooked.dll (
    findstr /m /c:"vorbisfile.dll" vorbisHooked.dll >nul
    if errorlevel 1 (
        findstr /m /c:"vorbisHooked" vorbisFile.dll >nul
        if not errorlevel 1 goto restore
    )
    echo El cargador ASI ya está instalado. No hay nada que cambiar. Ya puedes abrir el juego.
    echo Загрузчик ASI уже установлен. Ничего менять не нужно.
    echo Можно запускать игру.
    echo The ASI loader is already installed. There is nothing to change. You can start the game.
    pause
    exit /b 0
)
if not exist vorbisFile.dll (
    echo No hay vorbisFile.dll en la carpeta del juego. Esto no parece GTA San Andreas 1.0.
    echo В папке игры нет vorbisFile.dll. Похоже, это не GTA San Andreas 1.0.
    echo There is no vorbisFile.dll in the game folder. This does not look like GTA San Andreas 1.0.
    pause
    exit /b 1
)
findstr /m /c:"vorbisfile.dll" vorbisFile.dll >nul
if errorlevel 1 (
    echo El juego ya tiene un cargador ASI: su vorbisFile.dll es otro, por ejemplo el de Widescreen Fix.
    echo Ese cargador abre SA:Together, no hay nada que cambiar. Ya puedes abrir el juego.
    echo В игре уже стоит загрузчик ASI: vorbisFile.dll не оригинальный, например из Widescreen Fix.
    echo Он сам загрузит SA:Together, ничего менять не нужно. Можно запускать игру.
    echo The game already has an ASI loader: its vorbisFile.dll is another one, for example from Widescreen Fix.
    echo It loads SA:Together by itself, there is nothing to change. You can start the game.
    pause
    exit /b 0
)
ren vorbisFile.dll vorbisHooked.dll
copy /y "coop\loader\vorbisFile.dll" vorbisFile.dll >nul
if errorlevel 1 (
    ren vorbisHooked.dll vorbisFile.dll
    echo No se pudo copiar el cargador. Si el juego está en Archivos de programa, ejecuta install.bat como administrador.
    echo Не получилось скопировать загрузчик. Если игра лежит в Program Files, запустите install.bat от имени администратора.
    echo Could not copy the loader. If the game is in Program Files, run install.bat as administrator.
    pause
    exit /b 1
)
echo El cargador ASI está instalado. El vorbisFile.dll original queda como vorbisHooked.dll. Ya puedes abrir el juego.
echo Загрузчик ASI установлен. Оригинальный vorbisFile.dll сохранён как vorbisHooked.dll.
echo Можно запускать игру.
echo The ASI loader is installed. The original vorbisFile.dll is kept as vorbisHooked.dll. You can start the game.
pause
exit /b 0

:restore
rem vorbisHooked.dll is another loader the old install.bat renamed, and vorbisFile.dll is ours: that one comes back
del vorbisFile.dll
if exist vorbisFile.dll (
    echo No se pudo quitar el cargador de SA:Together. Cierra el juego y ejecuta install.bat otra vez. Si el juego está en
    echo Archivos de programa, ejecuta install.bat como administrador.
    echo Не получилось убрать загрузчик SA:Together. Закройте игру и запустите install.bat ещё раз. Если игра лежит
    echo в Program Files, запустите install.bat от имени администратора.
    echo Could not remove the loader of SA:Together. Close the game and run install.bat again. If the game is in
    echo Program Files, run install.bat as administrator.
    pause
    exit /b 1
)
ren vorbisHooked.dll vorbisFile.dll
if not exist vorbisFile.dll (
    echo No se pudo cambiar el nombre de vorbisHooked.dll a vorbisFile.dll. Cámbialo a mano.
    echo Не получилось переименовать vorbisHooked.dll в vorbisFile.dll. Переименуйте его вручную.
    echo Could not rename vorbisHooked.dll to vorbisFile.dll. Rename it by hand.
    pause
    exit /b 1
)
echo Tu cargador ASI volvió a su lugar: un install.bat anterior lo había renombrado a vorbisHooked.dll, y el juego se
echo cerraba con el error "This library isn't supported". Ese cargador abre SA:Together. Ya puedes abrir el juego.
echo Ваш загрузчик ASI ^(например, из Widescreen Fix^) возвращён на место: прежний install.bat переименовал его
echo в vorbisHooked.dll, и игра закрывалась с ошибкой «This library isn't supported». Он сам загрузит SA:Together.
echo Можно запускать игру.
echo Your ASI loader is back in place: an older install.bat had renamed it to vorbisHooked.dll, and the game closed
echo with the error "This library isn't supported". It loads SA:Together by itself. You can start the game.
pause
