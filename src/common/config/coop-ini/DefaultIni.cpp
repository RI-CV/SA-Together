#include "common/config/coop-ini/DefaultIni.h"

#include <windows.h>

#include "common/config/version/Version.h"
#include "common/lib/ini/Ini.h"
#include "common/lib/util/Util.h"

namespace coop::coopini {

void WriteDefault(const std::wstring& path) {
    WORD windows = PRIMARYLANGID(GetUserDefaultUILanguage());  // a new install speaks the language of Windows
    bool ru = windows == LANG_RUSSIAN, es = windows == LANG_SPANISH;
    std::string text =
        std::string("; Настройки " COOP_NAME " (файл в кодировке UTF-8). Ник, адрес и пароль проще менять в игре, в окне F9.\r\n"
                    "\r\n"
                    "[player]\r\n"
                    "; Ник: до 20 символов (буквы, цифры, знаки _-.[])\r\n") +
        (ru ? "name = Игрок\r\n" : es ? "name = Jugador\r\n" : "name = Player\r\n") +
        "; Язык окна F9, чата и подсказок: ru, en или es. Переключается и в окне F9.\r\n"
        "language = " + (ru ? "ru" : es ? "es" : "en") + "\r\n"
        "\r\n"
        "[connect]\r\n"
        "; Поставьте 1, чтобы подключаться сразу при запуске игры, без окна F9.\r\n"
        "auto_connect = 0\r\n"
        "; Режим: join (подключиться к другу) или host (создать свой сервер)\r\n"
        "mode = join\r\n"
        "; Адрес друга (IP или имя компьютера) или код приглашения вида XXXX-XXXX-XXXX\r\n"
        "host = 127.0.0.1\r\n"
        "port = 7788\r\n"
        "password =\r\n"
        "; Для хоста: номер сохранения (1–8), которое загрузится при автозапуске. Если 0, сохранение выбирается в меню.\r\n"
        "load_slot = 0\r\n"
        "; Для хоста: поставьте 1, чтобы игроки могли ранить и убивать друг друга. Это галочка в окне F9.\r\n"
        "friendly_fire = 0\r\n"
        "; Для хоста: поставьте 0, чтобы напарники не могли перемещаться командами /tp и /tphere. Это галочка в окне F9.\r\n"
        "partner_teleport = 1\r\n"
        "; Для хоста: поставьте 1, чтобы гибель напарника проваливала сюжетную миссию хоста. Это галочка в окне F9.\r\n"
        "shared_life = 0\r\n"
        "; Для хоста: поставьте 0, чтобы чит-коды не работали ни у кого, и у хоста тоже. Это галочка в окне F9.\r\n"
        "partner_cheats = 1\r\n"
        "; Для хоста: режим Freeroam. Поставьте 1, чтобы всем игрокам открылось мод-меню (и в миссиях истории)\r\n"
        "; и вызов любого транспорта. Это галочка в окне F9.\r\n"
        "freeroam = 0\r\n"
        "\r\n"
        "[game]\r\n"
        "; Поставьте 1, чтобы играть в окне.\r\n"
        "windowed = 0\r\n"
        "; Игра не встаёт на паузу, когда окно не в фокусе. Для совместной игры это нужно.\r\n"
        "run_in_background = 1\r\n"
        "; Меню паузы не останавливает мир, чтобы напарник мог играть дальше.\r\n"
        "no_pause_menu = 1\r\n"
        "skip_intro = 1\r\n"
        "; Поставьте 0, чтобы радар в машине не рисовал путь до метки и цели миссии (например, с модом на радар).\r\n"
        "gps = 1\r\n"
        "\r\n"
        "[voice]\r\n"
        "enabled = 1\r\n"
        "; Клавиша голосовой связи (код клавиши Windows, 66 = B)\r\n"
        "push_to_talk_key = 66\r\n"
        "; Поставьте 1, чтобы микрофон работал всегда, без клавиши.\r\n"
        "always_on = 0\r\n"
        "; Поставьте 1, чтобы нажатие клавиши включало микрофон, а следующее выключало.\r\n"
        "toggle = 0\r\n"
        "; Громкость напарника и усиление микрофона. Значение 1.0 оставляет их без изменений.\r\n"
        "volume = 1.0\r\n"
        "mic_gain = 1.0\r\n"
        "; 1: чем дальше напарник, тем тише его слышно, но совсем он не пропадает. 2: дальше 60 м\r\n"
        "; и в другом помещении его не слышно. 0: громкость не зависит от расстояния.\r\n"
        "proximity = 1\r\n"
        "\r\n"
        "[discord]\r\n"
        "; Поставьте 0, чтобы друзья в Discord не видели, что вы играете в " COOP_NAME ".\r\n"
        "enabled = 1\r\n"
        "\r\n"
        "[steam]\r\n"
        "; Вход через Steam: хост зовёт друга приглашением Steam, и его игра входит сама. Steam при этом\r\n"
        "; показывает в профиле игру «Spacewar». Поставьте 0, чтобы мод не запускал Steam.\r\n"
        "enabled = 1\r\n"
        "; Оверлей Steam в игре. Если игра закрылась при запуске вместе с ним, мод сам ставит 0. Тогда друзей\r\n"
        "; зовут из окна друзей Steam.\r\n"
        "overlay = 1\r\n"
        "\r\n"
        "[lobby]\r\n"
        "; Для хоста: поставьте 1, чтобы игра была в списке открытых игр лаунчера. Войти можно только по заявке,\r\n"
        "; которую хост принимает в игре. Это галочка в окне F9.\r\n"
        "public = 0\r\n"
        "\r\n"
        "[keys]\r\n"
        "; Коды клавиш Windows: чат (84 = T), сесть пассажиром (71 = G), список игроков. 0 - без клавиши.\r\n"
        "; Их проще поменять в окне F9, «Клавиши».\r\n"
        "chat = 84\r\n"
        "enter_as_passenger = 71\r\n"
        "player_list = 0\r\n"
        "; Мод-меню режима Freeroam (117 = F6) и быстрая рампа перед машиной (74 = J).\r\n"
        "mod_menu = 117\r\n"
        "ramp = 74\r\n"
        "only_f9 = 1\r\n"
        "\r\n"
        "[debug]\r\n"
        "; Отладочная информация на экране и подробный лог. Включайте, если вас попросили прислать лог.\r\n"
        "overlay = 0\r\n"
        "verbose_log = 0\r\n";
    WriteFileBytes(path, text.data(), text.size());
}

bool DropOldTabKeys(Ini& ini) {
    if (ini.GetBool("keys", "only_f9")) return false;
    const struct { const char* name; int old; } tabs[] = {{"player_list", VK_F2}, {"skins", VK_F4}, {"vehicles", VK_F5}, {"anims", 'U'}};
    for (const auto& t : tabs)
        if (ini.GetInt("keys", t.name) == t.old) ini.SetInt("keys", t.name, 0);
    ini.SetInt("keys", "only_f9", 1);
    return true;
}

bool MoveSpawnerToFreeroam(Ini& ini) {
    const std::string none = "\x01";
    if (ini.Get("connect", "vehicle_spawner", none) == none) return false;
    if (ini.Get("connect", "freeroam", none) == none) ini.SetInt("connect", "freeroam", ini.GetBool("connect", "vehicle_spawner", false) ? 1 : 0);
    ini.RemoveKey("connect", "vehicle_spawner");
    return true;
}

}  // namespace coop::coopini
