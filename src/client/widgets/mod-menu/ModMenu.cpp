// The Freeroam mode's Mod Menu (ModMenu.h): its pages are lists built each frame from the game's state, each row with
// what Enter does and what the arrows to the sides change. The rows of the host's world (weather, hour, global cheats) are
// a partner's to see, not to change: Enter there says so.
#include "widgets/mod-menu/ModMenu.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <string>
#include <vector>

#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "entities/freeroam/FreeroamRules.h"
#include "entities/freeroam/FreeroamState.h"
#include "entities/personal-car/PersonalCars.h"
#include "entities/session/Flow.h"
#include "features/cheats/Cheats.h"
#include "features/freeroam/Freeroam.h"
#include "features/teleport/Teleport.h"
#include "features/time-weather/World.h"
#include "features/weapon-gift/WeaponGift.h"
#include "shared/api/net-session/Session.h"
#include "shared/config/Config.h"
#include "shared/game/Game.h"
#include "shared/lib/core/Core.h"
#include "shared/ui/chat/Chat.h"
#include "shared/ui/renderer/Renderer.h"
#include "shared/ui/sa-menu/SaMenu.h"

namespace coop::ui {

namespace {
namespace fm = coop::freeroam;

enum PageId {
    P_ROOT, P_VEHICLES, P_MODELS, P_WORKSHOP, P_RAMPS, P_TELEPORT, P_PLACES, P_PLAYERS, P_PLAYER, P_ME, P_STATS, P_WEAPONS,
    P_WEAPON_GROUP, P_CAMERA, P_WORLD, P_CHEATS, P_ADJUST
};

struct Entry {
    std::string label, value;
    std::function<void()> enter;    // Enter
    std::function<void(int)> step;  // left -1, right 1
    bool enabled = true;
    bool header = false;  // a caption: the cursor passes it by
    bool opens = false;   // Enter goes to another page
    uint32_t valueColour = sa::kText;
    std::string hint;
};
using Entries = std::vector<Entry>;

struct Level {
    PageId page;
    int arg = 0;
    int sel = 0, top = 0;
};

bool g_open = false;
bool g_bindRamp = false;  // the ramps page waits for the key that puts a ramp
std::vector<Level> g_stack;
std::string g_notice;
uint32_t g_noticeColour = sa::kError;
uint64_t g_noticeUntil = 0;
// the choices a row keeps until Enter
int g_weather = 1, g_hour = 12, g_minute = 0, g_stars = 0, g_paint = 0, g_weaponMode = 0, g_weaponAmmo = 1;
bool g_hideHud = true;
bool g_bigStep = false;  // a part's adjustment: 5 cm, 15 degrees, 10 % at a time, else one
int g_partPick[fm::PART_GROUPS];
int g_tunedModel = -1;
constexpr int kAmmoSteps[] = {100, 500, fm::kMaxAmmo};

void Say(const std::string& text, bool good = false) {
    g_notice = text;
    g_noticeColour = good ? sa::kGood : sa::kError;
    g_noticeUntil = NowMs() + 3500;
}
// a function of features/freeroam: its reason when it says no
void Do(const std::function<bool(std::string&)>& f, const std::string& done = {}) {
    std::string error;
    if (f(error)) {
        if (!done.empty()) Say(done, true);
    } else if (!error.empty()) Say(error);
}

const char* YesNo(bool on) { return on ? TR("вкл.", "on") : TR("выкл.", "off"); }

std::string KeyLabel(int vk) {
    if (!vk) return TR("нет", "none");
    if (vk >= VK_F1 && vk <= VK_F24) return Format("F%d", vk - VK_F1 + 1);
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return std::string(1, (char)vk);
    wchar_t name[64] = {};
    UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    if (scan && GetKeyNameTextW((LONG)(scan << 16), name, 64) > 0) return Narrow(name);
    return Format("0x%02X", vk);
}

// ---------------------------------------------------------------- names

const char* PlaceName(int i) {
    switch (i) {
        case 0: return TR("Гроув-стрит", "Grove Street");
        case 1: return TR("Мэрия Лос-Сантоса", "Los Santos city hall");
        case 2: return TR("Аэропорт Лос-Сантоса", "Los Santos airport");
        case 3: return TR("Холм с надписью Vinewood", "The Vinewood sign's hill");
        case 4: return TR("Гора Чилиад", "Mount Chiliad");
        case 5: return TR("Аэропорт Сан-Фиерро", "San Fierro airport");
        case 6: return TR("Гараж в Доэрти", "Doherty's garage");
        case 7: return TR("Мост Гант", "The Gant Bridge");
        case 8: return TR("Стрип", "The Strip");
        case 9: return TR("Аэропорт Лас-Вентураса", "Las Venturas airport");
        case 10: return TR("Вердант-Медоуз", "Verdant Meadows");
        case 11: return TR("Ворота Зоны 69", "Area 69's gate");
        case 12: return TR("Ранчо Торено", "Toreno's ranch");
        case 13: return TR("Плотина в Тьерра-Робада", "Tierra Robada's dam");
        case 14: return TR("Дом CJ", "CJ's house");
        case 15: return TR("Дом Свита", "Sweet's house");
        case 16: return TR("Дом Райдера", "Ryder's house");
        case 17: return TR("Полиция Лос-Сантоса", "Los Santos police");
        case 18: return TR("Полиция Сан-Фиерро", "San Fierro police");
        case 19: return TR("Полиция Лас-Вентураса", "Las Venturas police");
        case 20: return TR("Ammu-Nation", "Ammu-Nation");
        case 21: return TR("Спортзал в Гантоне", "Ganton's gym");
        case 22: return TR("Клуб Alhambra", "The Alhambra club");
        case 23: return TR("Казино Калигулы", "Caligula's casino");
        case 24: return TR("Казино «Четыре дракона»", "The Four Dragons casino");
        case 25: return TR("Клуб Джиззи", "Jizzy's club");
        case 26: return TR("Мотель в Джефферсоне", "The Jefferson motel");
        case 27: return TR("Стадион Kickstart", "The Kickstart stadium");
        case 28: return TR("Стадион Blood Bowl", "The Blood Bowl stadium");
        case 29: return TR("Стадион 8-Track", "The 8-Track stadium");
        case 30: return TR("Автошкола", "The driving school");
        case 31: return TR("Крэк-дворец Биг Смоука", "Big Smoke's crack palace");
        case 32: return TR("Особняк Мэдд Догга", "Madd Dogg's mansion");
        case 33: return TR("Отдел планирования", "The planning department");
        case 34: return TR("Мясокомбинат", "The meat factory");
        case 35: return TR("Внутри плотины Шерман", "Inside the Sherman dam");
        case 36: return TR("Магазин Зеро", "Zero's RC shop");
        case 37: return TR("Поле боя Зеро", "Zero's RC battlefield");
        case 38: return TR("Дом для ограбления", "A burglary's house");
        case 39: return TR("Дом Burning Desire", "The Burning Desire house");
        case 40: return TR("Либерти-Сити", "Liberty City");
        case 41: return TR("Трюм «Андромеды»", "The Andromeda's hold");
        case 42: return TR("Салон «Шамала»", "The Shamal's cabin");
        case 43: return TR("Склад", "A warehouse");
        case 44: return TR("Другой склад", "Another warehouse");
        case 45: return TR("Большая явочная квартира", "The big safe house");
        case 46: return TR("Rusty Brown's Ring Donuts", "Rusty Brown's Ring Donuts");
        case 47: return TR("Ammu-Nation в два этажа", "The two-floor Ammu-Nation");
        case 48: return TR("Мотошкола", "The bike school");
        case 49: return TR("Бордель 1", "Brothel 1");
        case 50: return TR("Бордель 2", "Brothel 2");
        case 51: return TR("Бордель 3", "Brothel 3");
        case 52: return TR("Магазин 24/7 (1)", "A 24/7 (1)");
        case 53: return TR("Магазин 24/7 (2)", "A 24/7 (2)");
        case 54: return TR("Магазин 24/7 (3)", "A 24/7 (3)");
        case 55: return TR("Магазин 24/7 (4)", "A 24/7 (4)");
        case 56: return TR("Магазин 24/7 (5)", "A 24/7 (5)");
        case 57: return TR("Магазин 24/7 (6)", "A 24/7 (6)");
        case 58: return TR("Стадион сумо", "The sumo stadium");
        case 59: return TR("Стадион Dirt Track", "The dirt track stadium");
        case 60: return TR("Дом ОГ Лока", "OG Loc's house");
        case 61: return TR("Хранилище Калигулы", "Caligula's vault");
        case 62: return TR("Второе хранилище Калигулы", "Caligula's second vault");
        case 63: return TR("Дом Дениз", "Denise's house");
        case 64: return TR("Дом Кэти", "Katie's house");
        case 65: return TR("Дом Хелены", "Helena's house");
        case 66: return TR("Дом Мишель", "Michelle's house");
        case 67: return TR("Дом Барбары", "Barbara's house");
        case 68: return TR("Дом Милли", "Millie's house");
    }
    return "?";
}

const char* PlaceGroupName(int g) {
    switch (g) {
        case fm::PLACE_MAP: return TR("Места карты", "Places of the map");
        case fm::PLACE_INTERIOR: return TR("Интерьеры", "Interiors");
        case fm::PLACE_MISSION: return TR("Интерьеры миссий", "Missions' interiors");
        default: return TR("Неиспользованные сцены игры", "The game's unused scenes");
    }
}

const char* CheatName(int id) {
    switch (id) {
        case 0: return TR("Оружие, набор 1", "Weapons, set 1");
        case 1: return TR("Оружие, набор 2", "Weapons, set 2");
        case 2: return TR("Оружие, набор 3", "Weapons, set 3");
        case 3: return TR("Здоровье, броня и $250 000", "Health, armour and $250,000");
        case 11: return TR("Часы идут быстрее", "A faster clock");
        case 14: return TR("Прохожие дерутся друг с другом", "People fight each other");
        case 16: return TR("Все прохожие вооружены", "Everyone is armed");
        case 27: return TR("Невидимые машины", "Invisible cars");
        case 28: return TR("Идеальная управляемость", "Perfect handling");
        case 30: return TR("Всюду зелёный свет", "Green lights everywhere");
        case 31: return TR("Агрессивные водители", "Aggressive drivers");
        case 32: return TR("Розовые машины", "Pink traffic");
        case 33: return TR("Чёрные машины", "Black traffic");
        case 35: return TR("Лодки летают", "Boats fly");
        case 36: return TR("Максимум жира", "Full fat");
        case 37: return TR("Максимум мышц", "Full muscle");
        case 38: return TR("Худой CJ", "A skinny CJ");
        case 39: return TR("Всюду Элвисы", "Elvis everywhere");
        case 40: return TR("Прохожие нападают с ракетами", "People attack with rockets");
        case 41: return TR("Пляжная вечеринка", "Beach party");
        case 42: return TR("Всюду члены банд", "Gang members everywhere");
        case 43: return TR("Банды на всех улицах", "Gangs control the streets");
        case 44: return TR("Город ниндзя", "Ninja town");
        case 45: return TR("Девушки идут за CJ", "Women follow CJ");
        case 46: return TR("Дешёвые машины", "Cheap traffic");
        case 47: return TR("Быстрые машины", "Fast traffic");
        case 48: return TR("Машины летают", "Cars fly");
        case 49: return TR("Высокие прыжки на велосипеде", "Huge bunny hops");
        case 53: return TR("Нитро у всех машин", "Nitro in every car");
        case 54: return TR("Машины улетают от удара", "Cars float away when hit");
        case 55: return TR("Всегда полночь", "Always midnight");
        case 56: return TR("Оранжевое небо", "An orange sky");
        case 60: return TR("Мега-прыжок", "Mega jump");
        case 61: return TR("Бесконечное здоровье", "Infinite health");
        case 62: return TR("Бесконечный кислород", "Infinite oxygen");
        case 63: return TR("Парашют", "A parachute");
        case 64: return TR("Реактивный ранец", "A jetpack");
        case 65: return TR("Никогда не разыскивается", "Never wanted");
        case 67: return TR("Мега-удар", "Mega punch");
        case 68: return TR("Никогда не голоден", "Never hungry");
        case 69: return TR("Режим бунта", "Riot mode");
        case 70: return TR("Тема «Луна-парк»", "Funhouse theme");
        case 71: return TR("Адреналин", "Adrenaline");
        case 72: return TR("Бесконечные патроны", "Infinite ammo");
        case 73: return TR("Прицел из машины", "Full aim while driving");
        case 74: return TR("Мало машин", "Less traffic");
        case 75: return TR("Деревенские машины", "Country traffic");
        case 79: return TR("Максимум уважения", "Full respect");
        case 80: return TR("Максимум привлекательности", "Full sex appeal");
        case 83: return TR("Максимум навыков вождения", "Full vehicle skills");
    }
    return "?";
}

const char* GravityName(int i) {
    switch (i) {
        case 0: return TR("обычная", "normal");
        case 1: return TR("низкая", "low");
        case 2: return TR("лунная", "the moon's");
        default: return TR("высокая", "heavy");
    }
}

std::string WeatherName(int w) {
    const char* kind = "";
    switch (w) {
        case 0: case 6: case 11: case 13: case 17: kind = TR("Очень солнечно", "Very sunny"); break;
        case 1: case 5: case 10: case 14: case 18: kind = TR("Солнечно", "Sunny"); break;
        case 2: kind = TR("Очень солнечно, смог", "Very sunny, smog"); break;
        case 3: kind = TR("Солнечно, смог", "Sunny, smog"); break;
        case 4: case 7: case 12: case 15: kind = TR("Облачно", "Cloudy"); break;
        case 8: case 16: kind = TR("Дождь", "Rain"); break;
        case 9: kind = TR("Туман", "Fog"); break;
        case 19: kind = TR("Песчаная буря", "Sandstorm"); break;
        case 20: return TR("Под водой", "Underwater");
        case 21: return TR("Особые цвета 1", "Special colours 1");
        case 22: return TR("Особые цвета 2", "Special colours 2");
    }
    const char* where = w <= 4 ? TR("Лос-Сантос", "Los Santos") : w <= 9 ? TR("Сан-Фиерро", "San Fierro") : w <= 12 ? TR("Лас-Вентурас", "Las Venturas")
                      : w <= 16 ? TR("округ", "countryside") : TR("пустыня", "desert");
    return Format("%s (%s)", kind, where);
}

std::string StatName(const fm::Stat& s) {
    // the weapons' skills by the weapon's own name
    static const int kWeaponOf[] = {22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 34};  // stats 69..79
    if (!s.integer && s.id >= 69 && s.id <= 79) return weapon_gift::Name(kWeaponOf[s.id - 69]);
    switch (s.id) {
        case 21: return TR("Жир", "Fat");
        case 22: return TR("Выносливость", "Stamina");
        case 23: return TR("Мышцы", "Muscle");
        case 25: return TR("Привлекательность", "Sex appeal");
        case 68: return TR("Уважение", "Respect");
        case 81: return TR("Азартные игры", "Gambling");
        case 160: return TR("Вождение", "Driving");
        case 223: return TR("Пилотирование", "Flying");
        case 225: return TR("Объём лёгких", "Lung capacity");
        case 229: return TR("Мотоцикл", "Motorbike");
        case 230: return TR("Велосипед", "Cycling");
    }
    return Format("%d", s.id);
}

const char* StatGroupName(int g) {
    switch (g) {
        case 0: return TR("Тело", "Body");
        case 1: return TR("Транспорт", "Vehicles");
        case 2: return TR("Владение оружием", "Weapon skills");
        default: return TR("Другое", "Other");
    }
}

const char* PartGroupName(int g) {
    switch (g) {
        case fm::PART_SPOILER: return TR("Спойлер", "Spoiler");
        case fm::PART_HOOD: return TR("Капот", "Hood");
        case fm::PART_ROOF: return TR("Крыша", "Roof");
        case fm::PART_SKIRT: return TR("Пороги", "Side skirts");
        case fm::PART_LAMPS: return TR("Фары", "Lamps");
        case fm::PART_NITRO: return TR("Нитро", "Nitro");
        case fm::PART_EXHAUST: return TR("Выхлоп", "Exhaust");
        case fm::PART_WHEELS: return TR("Колёса", "Wheels");
        case fm::PART_STEREO: return TR("Сабвуфер", "Stereo");
        case fm::PART_HYDRAULICS: return TR("Гидравлика", "Hydraulics");
        case fm::PART_FRONT_BUMPER: return TR("Передний бампер", "Front bumper");
        case fm::PART_REAR_BUMPER: return TR("Задний бампер", "Rear bumper");
        case fm::PART_VENTS: return TR("Воздухозаборники", "Vents");
        default: return TR("Кенгурятник", "Bull bars");
    }
}

const char* WeaponGroupName(int i) {
    switch (i) {
        case 0: return TR("Холодное оружие", "Melee");
        case 1: return TR("Пистолеты", "Handguns");
        case 2: return TR("Дробовики", "Shotguns");
        case 3: return TR("Пистолеты-пулемёты", "Sub-machine guns");
        case 4: return TR("Автоматы", "Assault rifles");
        case 5: return TR("Винтовки", "Rifles");
        case 6: return TR("Тяжёлое оружие", "Heavy weapons");
        case 7: return TR("Метательное", "Thrown");
        case 8: return TR("Особое", "Special");
        case 9: return TR("Подарки", "Gifts");
        case 10: return TR("Очки и парашют", "Goggles and the parachute");
        default: return TR("Кастет", "Brass knuckles");
    }
}

const char* RampName(int i) {
    switch (i) {
        case 0: return TR("Большой трамплин", "A big jump");
        case 1: return TR("Трамплин", "A jump");
        case 2: return TR("Двойной трамплин", "A double jump");
        case 3: return TR("Земляной трамплин", "A dirt jump");
        case 4: return TR("Пандус", "A ramp");
        default: return TR("Низкий пандус", "A low ramp");
    }
}

const char* KindName(int kind) {
    switch (kind) {
        case cars::KIND_CAR: return TR("Машины", "Cars");
        case cars::KIND_BIKE: return TR("Мотоциклы и велосипеды", "Bikes and bicycles");
        case cars::KIND_BOAT: return TR("Лодки", "Boats");
        case cars::KIND_PLANE: return TR("Самолёты", "Planes");
        default: return TR("Вертолёты", "Helicopters");
    }
}

// The game's text for a key in UTF-8: the font's letters 0x80..0xAF are the accented ones of the European versions
// (spanish.gxt: "Aler\xA6n" for Alerón). Empty for a missing key or another code (a translation's own font).
std::string GameText(const char* key) {
    static const char* const kAccents[] = {"À", "Á", "Â", "Ä", "Æ", "Ç", "È", "É", "Ê", "Ë", "Ì", "Í", "Î", "Ï", "Ò", "Ó",
                                           "Ô", "Ö", "Ù", "Ú", "Û", "Ü", "ß", "à", "á", "â", "ä", "æ", "ç", "è", "é", "ê",
                                           "ë", "ì", "í", "î", "ï", "ò", "ó", "ô", "ö", "ù", "ú", "û", "ü", "Ñ", "ñ", "¿"};
    if (!key || !*key) return {};
    const char* text = game::CallMethod<0x6A0050, const char*>((void*)0xC1B340, key);  // CText::Get
    std::string s;
    for (const unsigned char* c = (const unsigned char*)text; c && *c; ++c)
        if (*c >= 32 && *c <= 126) s += (char)*c;
        else if (*c >= 0x80 && *c <= 0xAF) s += kAccents[*c - 0x80];
        else return {};
    return s;
}

// a part as the mod shops call it (FreeroamRules' kPartNames), else by its number
std::string PartLabel(int part) {
    const fm::PartName* n = fm::NameOfPart(part);
    std::string s = n ? GameText(n->key) : std::string();
    return s.empty() ? Format(TR("Деталь %d", "Part %d"), part) : s;
}

// the car a part was made for (several share a name: "Alien Exhaust"), empty for Transfender's own
std::string PartCar(int part) {
    const fm::PartName* n = fm::NameOfPart(part);
    if (n && n->car)
        for (const cars::Model& m : cars::Models())
            if (m.id == n->car) return m.name;
    return {};
}

const char* PageTitle(const Level& l) {
    switch (l.page) {
        case P_VEHICLES: return TR("Транспорт", "Vehicles");
        case P_MODELS: return KindName(l.arg);
        case P_WORKSHOP: return TR("Тюнинг", "Workshop");
        case P_RAMPS: return TR("Рампы", "Ramps");
        case P_TELEPORT: return TR("Телепорт", "Teleport");
        case P_PLACES: return PlaceGroupName(l.arg);
        case P_PLAYERS: return TR("Игроки", "Players");
        case P_PLAYER: return TR("Игрок", "Player");
        case P_ME: return TR("Мой игрок", "My player");
        case P_STATS: return TR("Навыки CJ", "CJ's stats");
        case P_WEAPONS: return TR("Оружие", "Weapons");
        case P_WEAPON_GROUP: return WeaponGroupName(l.arg);
        case P_CAMERA: return TR("Камера", "Camera");
        case P_WORLD: return TR("Мир и обстановка", "World and ambience");
        case P_CHEATS: return TR("Читы", "Cheats");
        case P_ADJUST: return PartGroupName(fm::GroupOf(l.arg));
        default: return TR("Мод-меню", "Mod Menu");
    }
}

// ---------------------------------------------------------------- the pages

Entry& Add(Entries& e, const std::string& label, const std::string& value = {}) {
    e.push_back({});
    e.back().label = label;
    e.back().value = value;
    return e.back();
}
void Header(Entries& e, const std::string& text) { Add(e, text).header = true; }
void Push(PageId page, int arg = 0) { g_stack.push_back({page, arg}); }
Entry& Opens(Entries& e, const std::string& label, PageId page, int arg = 0, const std::string& value = {}) {
    Entry& x = Add(e, label, value);
    x.opens = true;
    x.enter = [page, arg] { Push(page, arg); };
    return x;
}
const char* HostOnly() { return TR("Это меняет только хост.", "Only the host changes this."); }

std::string PlayerName(uint8_t id) {
    std::string name = id == Net().MyId() ? Cfg().nickname : Net().PeerName(id);
    if (id == Net().HostId()) name += TR(" (хост)", " (host)");
    if (id == Net().MyId()) name += TR(" (вы)", " (you)");
    return name;
}

void BuildRoot(Entries& e) {
    Opens(e, TR("Транспорт", "Vehicles"), P_VEHICLES);
    Opens(e, TR("Тюнинг", "Workshop"), P_WORKSHOP);
    Opens(e, TR("Рампы", "Ramps"), P_RAMPS, 0, Format("%d/%d", fr::OurRamps(), fm::kRampCap));
    Opens(e, TR("Телепорт", "Teleport"), P_TELEPORT);
    Opens(e, TR("Игроки", "Players"), P_PLAYERS, 0, Format("%d", (int)Net().Peers().size() + 1));
    Opens(e, TR("Мой игрок", "My player"), P_ME);
    Opens(e, TR("Камера", "Camera"), P_CAMERA);
    Opens(e, TR("Мир и обстановка", "World and ambience"), P_WORLD).enter = [] {
        g_weather = world::Weather(), g_hour = world::Hour(), g_minute = world::Minute();  // the choices start from the world's
        Push(P_WORLD);
    };
    Opens(e, TR("Читы", "Cheats"), P_CHEATS);
}

void BuildVehicles(Entries& e) {
    Add(e, TR("Починить", "Repair")).enter = [] { Do(fr::Repair, TR("Машина как новая.", "The vehicle is as good as new.")); };
    Add(e, TR("Поставить на колёса", "Flip upright")).enter = [] { Do(fr::Flip); };
    Header(e, TR("Вызвать транспорт", "Call a vehicle"));
    for (int k : {cars::KIND_CAR, cars::KIND_BIKE, cars::KIND_PLANE, cars::KIND_HELI, cars::KIND_BOAT}) {
        int n = 0;
        for (const cars::Model& m : cars::Models()) n += m.kind == k;
        Opens(e, KindName(k), P_MODELS, k, Format("%d", n)).hint =
            Format(TR("Не больше %d сразу: лишний пустой уходит первым.", "Up to %d at once: the oldest empty one goes first."), fm::kVehicleCap);
    }
}

void BuildModels(Entries& e, int kind) {
    for (const cars::Model& m : cars::Models()) {
        if (m.kind != kind) continue;
        int id = m.id;
        std::string name = m.name;
        Add(e, m.name, Format("%d", m.id)).enter = [id, name] {
            std::string error;
            bool quiet = false;
            if (cars::Spawn(id, error, quiet)) Say(Format(TR("В пути: %s.", "On its way: %s."), name.c_str()), true);
            else if (!quiet && !error.empty()) Say(error);
        };
    }
}

void BuildWorkshop(Entries& e) {
    std::string error;
    int model = -1;
    if (!fr::Tunable(error, &model)) {
        Add(e, error).enabled = false;
        g_tunedModel = -1;
        return;
    }
    if (model != g_tunedModel) {  // another car: the choices start from its own parts
        g_tunedModel = model;
        for (int g = 0; g < fm::PART_GROUPS; ++g) g_partPick[g] = fr::FittedPart(g);
        g_paint = fr::Paintjob();
    }
    for (int which = 0; which < 2; ++which) {
        Entry& c = Add(e, which ? TR("Цвет 2", "Colour 2") : TR("Цвет 1", "Colour 1"), Format("%d", fr::CarColour(which)));
        c.step = [which](int d) { Do([&](std::string& err) { return fr::SetCarColour(which, fm::StepColour(fr::CarColour(which), d), err); }); };
    }
    Entry& paint = Add(e, TR("Винил", "Paintjob"), g_paint < 0 ? TR("без винила", "no paintjob") : Format("%d", g_paint + 1));
    paint.valueColour = g_paint == fr::Paintjob() ? sa::kGood : sa::kText;  // as it is on the car
    paint.step = [](int d) { g_paint = fm::StepPaintjob(g_paint, d); };
    paint.enter = [] {
        if (g_paint < 0) Do([](std::string& err) { return fr::SetPaintjob(-1, err); }, TR("Винил снят.", "The paintjob is off."));
        else Do([](std::string& err) { return fr::SetPaintjob(g_paint, err); });
    };
    paint.hint = TR("Стрелки: выбрать, Enter: нанести (\"без винила\": снять). Есть не у всех машин.",
                    "Arrows: pick one, Enter: put it on (\"no paintjob\": take it off). Only some cars have them.");
    Entry& clean = Add(e, TR("Чистота", "Cleanliness"), Format("%d %%", fm::CleanPercent(fr::CarDirt())));
    clean.enabled = fr::DirtShows();
    clean.step = [](int d) { Do([d](std::string& err) { return fr::SetCarDirt(fr::CarDirt() - d, err); }); };
    clean.enter = [] { Do([](std::string& err) { return fr::SetCarDirt(0, err); }, TR("Машина чистая.", "The car is clean.")); };
    clean.hint = !clean.enabled ? TR("Краска этой машины не показывает грязь: так у машин с винилами.",
                                     "This car's paint shows no dirt: the ones that take a paintjob are like that.")
                                : TR("100 %: чистая. Enter: вымыть. В пути она снова пачкается.",
                                     "100 %: clean. Enter: wash it. It gets dirty again on the road.");
    Header(e, TR("Детали (* с другой машины)", "Parts (* from another car)"));
    for (const fm::PartList& list : fm::Parts()) {
        int g = list.group;
        int pick = g_partPick[g];
        std::string value = pick < 0 ? TR("нет", "none") : PartLabel(pick) + (fr::PartIsStandard(pick) ? "" : " *");
        Entry& x = Add(e, PartGroupName(g), value);
        x.valueColour = (pick < 0 ? fr::FittedPart(g) < 0 : fr::PartOn(pick)) ? sa::kGood : sa::kText;  // as it is on the car
        x.step = [g, ids = list.ids](int d) {
            int at = -1;  // -1: none, then the group's parts in order
            for (size_t i = 0; i < ids.size(); ++i)
                if (ids[i] == g_partPick[g]) at = (int)i;
            int n = (int)ids.size() + 1;
            at = ((at + 1 + d) % n + n) % n - 1;
            g_partPick[g] = at < 0 ? -1 : ids[at];
        };
        x.enter = [g] {
            int want = g_partPick[g];
            if (want < 0) Do([g](std::string& err) { return fr::RemovePart(g, err); }, TR("Деталь снята.", "The part is off."));
            else Do([want](std::string& err) { return fr::FitPart(want, err); }, TR("Деталь поставлена.", "The part is on."));
            // the choice stays where it was: the next part of the list is one arrow away
        };
        std::string car = pick < 0 ? std::string() : PartCar(pick);
        x.hint = car.empty() ? TR("Стрелки: выбрать деталь, Enter: поставить (\"нет\": снять).", "Arrows: pick a part, Enter: put it on (\"none\": take it off).")
                             : Format(TR("Для %s. Стрелки: выбрать, Enter: поставить.", "Made for the %s. Arrows: pick, Enter: put it on."), car.c_str());
    }
    // at the end, so that a part put on or taken off moves no row above. Not what has no
    // model on it (nitro, hydraulics, the stereo)
    std::vector<int> parts = fr::AdjustableParts();
    Header(e, TR("Подогнать деталь", "Adjust a part"));
    if (parts.empty()) {
        Entry& none = Add(e, TR("Нечего подгонять", "Nothing to adjust yet"));
        none.enabled = false;
        none.hint = TR("Поставьте деталь. Нитро, гидравлика и сабвуфер не видны снаружи.", "Put on a part. Nitro, hydraulics and the stereo have nothing to see.");
    }
    for (int part : parts) {
        bool moved = !fr::PartAdjust(part).None();
        Entry& x = Opens(e, PartGroupName(fm::GroupOf(part)), P_ADJUST, part, moved ? TR("подогнана", "adjusted") : "");
        x.valueColour = sa::kGood;
        x.hint = TR("Сдвинуть, повернуть и растянуть.", "Move it, turn it and stretch it.");
    }
}

// a part of our car moved, turned and resized: each row a value, Enter puts it back
void BuildAdjust(Entries& e, int part) {
    namespace cp = coop::carparts;
    std::vector<int> parts = fr::AdjustableParts();
    if (std::find(parts.begin(), parts.end(), part) == parts.end()) {
        Add(e, TR("Этой детали на машине нет.", "The car has no such part.")).enabled = false;
        return;
    }
    cp::Adjust now = fr::PartAdjust(part);
    int out = fr::PartOutwards(part);
    bool wheels = fm::GroupOf(part) == fm::PART_WHEELS;
    Entry& big = Add(e, TR("Шаг", "Step"), g_bigStep ? TR("крупный", "big") : TR("мелкий", "small"));
    big.step = [](int) { g_bigStep = !g_bigStep; };
    big.hint = TR("Мелкий: 1 см, 1° и 1 %. Крупный: 5 см, 15° и 10 %.", "Small: 1 cm, 1° and 1 %. Big: 5 cm, 15° and 10 %.");
    std::string hint = wheels ? TR("Стрелки: изменить, Enter: как было. Все четыре колеса сразу.", "Arrows: change, Enter: as it was. All four wheels at once.")
                       : out ? TR("Стрелки: изменить, Enter: как было. Вторая половина повторяет.", "Arrows: change, Enter: as it was. The other half follows.")
                           : TR("Стрелки: изменить, Enter: как было.", "Arrows: change, Enter: as it was.");
    // sign: which way the right arrow goes; a pair's sideways is outwards and its turns are its left half's
    auto row = [&](const char* label, cp::Value v, const char* unit, int sign) {
        int shown = cp::Shown(now, v), own = cp::Shown({}, v);
        Entry& x = Add(e, label, v >= cp::SIZE_X || shown == 0 ? Format("%d%s", shown, unit) : Format("%+d%s", shown * sign, unit));
        x.valueColour = shown == own ? sa::kText : sa::kGood;
        x.step = [part, v, sign](int d) {
            Do([&](std::string& err) { return fr::AdjustPart(part, cp::Stepped(fr::PartAdjust(part), v, d * sign, g_bigStep), err); });
        };
        x.enter = [part, v, own] {
            Do([&](std::string& err) { return fr::AdjustPart(part, cp::With(fr::PartAdjust(part), v, own), err); });
        };
        x.hint = hint;
    };
    row(TR("Вперёд / назад", "Forward / back"), cp::MOVE_Y, TR(" см", " cm"), 1);
    row(TR("Выше / ниже", "Up / down"), cp::MOVE_Z, TR(" см", " cm"), 1);
    row(out ? TR("Наружу / внутрь", "Outwards / inwards") : TR("Вправо / влево", "Right / left"), cp::MOVE_X, TR(" см", " cm"), out ? out : 1);
    if (!wheels) row(TR("Наклон вперёд / назад", "Tilt forward / back"), cp::TURN_X, "°", 1);  // a wheel rolls that way by itself
    row(TR("Наклон вбок", "Tilt sideways"), cp::TURN_Y, "°", out ? out : 1);
    row(TR("Поворот", "Turn"), cp::TURN_Z, "°", out ? out : 1);
    row(TR("Ширина", "Width"), cp::SIZE_X, " %", 1);
    row(TR("Длина", "Length"), cp::SIZE_Y, " %", 1);
    row(TR("Высота", "Height"), cp::SIZE_Z, " %", 1);
    int wide = cp::Shown(now, cp::SIZE_X), along = cp::Shown(now, cp::SIZE_Y), high = cp::Shown(now, cp::SIZE_Z);
    bool even = wide == along && along == high;
    Entry& size = Add(e, TR("Размер целиком", "Whole size"), even ? Format("%d %%", wide) : TR("растянута", "stretched"));
    size.valueColour = even && wide == 100 ? sa::kText : sa::kGood;
    size.step = [part](int d) {
        Do([&](std::string& err) { return fr::AdjustPart(part, cp::Resized(fr::PartAdjust(part), d, g_bigStep), err); });
    };
    size.enter = [part] {
        cp::Adjust a = fr::PartAdjust(part);
        std::fill(std::begin(a.size), std::end(a.size), 1.0f);
        Do([&](std::string& err) { return fr::AdjustPart(part, a, err); });
    };
    size.hint = hint;
    Entry& reset = Add(e, TR("Вернуть всё как было", "Put it all back"));
    reset.enabled = !now.None();
    reset.enter = [part] { Do([part](std::string& err) { return fr::AdjustPart(part, {}, err); }, TR("Деталь на своём месте.", "The part is where it was.")); };
}

void BuildRamps(Entries& e) {
    auto& cfg = Cfg();
    Entry& put = Add(e, TR("Поставить рампу", "Put a ramp"));
    put.enter = [] { Do(fr::Ramp); };
    put.hint = Format(TR("Перед машиной, дальше на скорости. Клавиша: %s.", "Ahead of the vehicle, farther at speed. Its key: %s."),
                      cfg.rampKeyOn ? KeyLabel(Cfg().rampKey).c_str() : TR("выключена", "off"));
    Entry& on = Add(e, TR("Клавиша рампы", "Ramp key"), YesNo(cfg.rampKeyOn));
    on.step = [](int) {
        Cfg().rampKeyOn = !Cfg().rampKeyOn;
        g_bindRamp = false;
        flow::SaveConnectSettings();
    };
    on.hint = TR("Включает и выключает клавишу: пункт «Поставить рампу» работает всегда.", "Turns the key on and off: \"Put a ramp\" here always works.");
    Entry& key = Add(e, TR("Назначить клавишу", "Ramp key: set"), g_bindRamp ? TR("нажмите клавишу...", "press a key...") : KeyLabel(cfg.rampKey));
    key.valueColour = g_bindRamp ? sa::kGold : sa::kText;
    key.enter = [] { g_bindRamp = !g_bindRamp; };
    key.hint = TR("Enter, затем клавиша. Esc: отмена, Backspace: без клавиши.", "Enter, then a key. Esc: cancel, Backspace: no key.");
    Entry& m = Add(e, TR("Модель", "Model"), RampName(std::clamp(cfg.rampModel, 0, fm::kRampModels - 1)));
    m.step = [](int d) {
        Cfg().rampModel = ((Cfg().rampModel + d) % fm::kRampModels + fm::kRampModels) % fm::kRampModels;
        flow::SaveConnectSettings();
    };
    Entry& wait = Add(e, TR("Пауза между рампами", "Wait between ramps"), Format(TR("%d с", "%d s"), cfg.rampCooldown));
    wait.step = [](int d) {
        Cfg().rampCooldown = std::clamp(Cfg().rampCooldown + d, fm::kRampCooldownMin, fm::kRampCooldownMax);
        flow::SaveConnectSettings();
    };
    Entry& life = Add(e, TR("Рампа стоит", "A ramp stays"), Format(TR("%d с", "%d s"), cfg.rampLifetime));
    life.step = [](int d) {
        Cfg().rampLifetime = std::clamp(Cfg().rampLifetime + d * 10, fm::kRampLifeMin, fm::kRampLifeMax);
        flow::SaveConnectSettings();
    };
    Add(e, TR("Мои рампы", "My ramps"), Format("%d/%d", fr::OurRamps(), fm::kRampCap)).enabled = false;
    Add(e, TR("Убрать мои рампы", "Take my ramps away")).enter = [] { fr::ClearOurRamps(); };
}

void BuildTeleport(Entries& e) {
    for (int g = 0; g < fm::PLACE_GROUPS; ++g) {
        int n = 0;
        for (const fm::Place& p : fm::kPlaces) n += p.group == g;
        Opens(e, PlaceGroupName(g), P_PLACES, g, Format("%d", n));
    }
    Opens(e, TR("К игроку", "To a player"), P_PLAYERS);
}

void BuildPlaces(Entries& e, int group) {
    for (int i = 0; i < fm::kPlaceCount; ++i) {
        if (fm::kPlaces[i].group != group) continue;
        Entry& x = Add(e, PlaceName(i), fm::kPlaces[i].area ? Format(TR("инт. %d", "int. %d"), fm::kPlaces[i].area) : std::string());
        x.enter = [i] { Do([i](std::string& err) { return fr::GoToPlace(i, err); }); };
        x.hint = TR("Без надёжной земли вы вернётесь туда, где стояли.", "With no safe ground there you come back where you stood.");
    }
}

void BuildPlayers(Entries& e) {
    Opens(e, PlayerName(Net().MyId()), P_PLAYER, Net().MyId());
    for (auto& [id, peer] : Net().Peers()) Opens(e, PlayerName(id), P_PLAYER, id);
}

void AddHealAndStars(Entries& e, uint8_t id) {
    bool mine = id == Net().MyId(), may = mine || Net().IsHost();
    Entry& heal = Add(e, TR("Вылечить", "Heal"));
    heal.enabled = may;
    heal.enter = [id] { Do([id](std::string& err) { return fr::Heal(id, false, err); }, TR("Готово.", "Done.")); };
    Entry& armour = Add(e, TR("Вылечить и дать броню", "Heal and give armour"));
    armour.enabled = may;
    armour.enter = [id] { Do([id](std::string& err) { return fr::Heal(id, true, err); }, TR("Готово.", "Done.")); };
    if (mine) {
        Entry& stars = Add(e, TR("Розыск", "Wanted level"), Format("%d", fr::Stars()));
        stars.step = [id](int d) { Do([&](std::string& err) { return fr::SetStars(id, fm::StepStars(fr::Stars(), d), err); }); };
    } else {
        Entry& stars = Add(e, TR("Розыск", "Wanted level"), Format("%d", g_stars));
        stars.enabled = may;
        stars.step = [](int d) { g_stars = fm::StepStars(g_stars, d); };
        stars.enter = [id] { Do([id](std::string& err) { return fr::SetStars(id, g_stars, err); }, TR("Готово.", "Done.")); };
        stars.hint = TR("Стрелки: сколько звёзд, Enter: выставить.", "Arrows: how many stars, Enter: set them.");
    }
    if (!may) heal.hint = armour.hint = TR("Других игроков лечит только хост.", "Only the host heals other players.");
}

void BuildPlayer(Entries& e, uint8_t id) {
    bool mine = id == Net().MyId();
    Header(e, PlayerName(id));
    if (!mine) {
        Add(e, TR("Переместиться к нему", "Go over to this player")).enter = [id] { teleport::Command("tp", {std::to_string(id)}); };
        Entry& bring = Add(e, TR("Переместить его к себе", "Bring this player over"));
        bring.enabled = Net().IsHost();
        bring.enter = [id] { teleport::Command("tphere", {std::to_string(id)}); };
        if (!Net().IsHost()) bring.hint = TR("Это может только хост.", "Only the host can do that.");
        bool watching = fr::Spectating() == id;
        Add(e, watching ? TR("Перестать смотреть", "Stop watching") : TR("Смотреть его камерой", "Watch through this player's camera")).enter = [id, watching] {
            if (watching) fr::StopSpectating();
            else Do([id](std::string& err) { return fr::Spectate(id, err); });
        };
    }
    AddHealAndStars(e, id);
}

void BuildMe(Entries& e) {
    AddHealAndStars(e, Net().MyId());
    Opens(e, TR("Навыки CJ", "CJ's stats"), P_STATS);
    Opens(e, TR("Оружие", "Weapons"), P_WEAPONS);
}

void BuildStats(Entries& e) {
    for (int g = 0; g < 4; ++g) {
        Header(e, StatGroupName(g));
        for (const fm::Stat& s : fm::kStats) {
            if (s.group != g) continue;
            Entry& x = Add(e, StatName(s), Format("%d", (int)fr::StatValue(s)));
            x.step = [s](int d) { Do([&](std::string& err) { return fr::SetStat(s, fm::StepStat(fr::StatValue(s), d), err); }); };
        }
    }
}

void BuildWeapons(Entries& e) {
    Add(e, TR("Пополнить патроны", "Refill the rounds")).enter = [] { Do(fr::RefillWeapons, TR("Готово.", "Done.")); };
    Add(e, TR("Убрать всё оружие", "Take every weapon away")).enter = [] { fr::RemoveAllWeapons(); };
    Header(e, TR("По типам", "By type"));
    for (int i = 0; i < fm::kWeaponGroupCount; ++i) {
        std::string have;
        for (int t = 0; t < fm::kWeaponGroups[i].count; ++t)
            if (fr::HasWeapon(fm::kWeaponGroups[i].types[t])) have = weapon_gift::Name(fm::kWeaponGroups[i].types[t]);
        Opens(e, WeaponGroupName(i), P_WEAPON_GROUP, i, have);
    }
}

void BuildWeaponGroup(Entries& e, int gi) {
    if (gi < 0 || gi >= fm::kWeaponGroupCount) return;
    Entry& mode = Add(e, TR("Enter", "Enter"), g_weaponMode ? TR("убрать", "take away") : TR("дать", "give"));
    mode.step = [](int) { g_weaponMode ^= 1; };
    Entry& ammo = Add(e, TR("Патронов", "Rounds"), Format("%d", kAmmoSteps[g_weaponAmmo]));
    ammo.step = [](int d) { g_weaponAmmo = std::clamp(g_weaponAmmo + d, 0, 2); };
    Header(e, WeaponGroupName(gi));
    const fm::WeaponGroup& wg = fm::kWeaponGroups[gi];
    for (int t = 0; t < wg.count; ++t) {
        int type = wg.types[t], have = 0;
        bool owned = fr::HasWeapon(type, &have);
        Entry& x = Add(e, weapon_gift::Name(type), owned ? (fm::WholeWeapon(type) ? std::string(TR("есть", "yours")) : Format("%d", have)) : std::string());
        x.valueColour = sa::kGood;
        x.enter = [type] {
            if (g_weaponMode) Do([type](std::string& err) { return fr::RemoveWeapon(type, err); });
            else Do([type](std::string& err) { return fr::GiveWeapon(type, kAmmoSteps[g_weaponAmmo], err); });
        };
    }
}

void BuildCamera(Entries& e) {
    Entry& free = Add(e, TR("Свободная камера", "Free camera"), YesNo(fr::FreeCamOn()));
    free.enter = [] {
        if (fr::FreeCamOn()) return fr::StopFreeCam();
        std::string error;
        if (!fr::StartFreeCam(g_hideHud, error)) return Say(error);
        g_open = false;  // the keys are the camera's now
        TheChat().AddSystem(Format(TR("Свободная камера: WASD, Q/E вниз и вверх, стрелки поворачивают, Shift быстрее. Выключить: %s, «Камера».",
                                      "Free camera: WASD, Q/E down and up, the arrows turn, Shift goes faster. To leave it: %s, Camera."),
                                   KeyLabel(Cfg().modMenuKey).c_str()));
    };
    free.hint = Format(TR("Не дальше %d м от вашего игрока.", "No farther than %d m from your player."), (int)fm::kFreeCamRange);
    Entry& hud = Add(e, TR("Скрывать интерфейс с ней", "Hide the HUD with it"), YesNo(g_hideHud));
    hud.step = [](int) { g_hideHud = !g_hideHud; };
    hud.enter = [] { g_hideHud = !g_hideHud; };
    Opens(e, TR("Смотреть камерой игрока", "Watch through a player's camera"), P_PLAYERS);
    Entry& stop = Add(e, TR("Перестать смотреть", "Stop watching"));
    stop.enabled = fr::Spectating() != 0xFF;
    stop.enter = [] { fr::StopSpectating(); };
}

void BuildWorld(Entries& e) {
    bool host = fm::MayChangeWorld(Net().IsHost());
    if (!host) Header(e, TR("Погоду и время меняет хост", "The host sets the weather and the hour"));
    Entry& w = Add(e, TR("Погода", "Weather"), WeatherName(host ? g_weather : world::Weather()));
    if (host) {
        w.step = [](int d) { g_weather = ((g_weather + d) % fm::kWeathers + fm::kWeathers) % fm::kWeathers; };
        w.enter = [] { Do([](std::string& err) { return world::SetWeather(g_weather) || (err = HostOnly(), false); }, TR("Погода у всех.", "The weather is everyone's now.")); };
        w.hint = TR("Стрелки: выбрать, Enter: у всех игроков.", "Arrows: pick, Enter: for every player.");
    } else w.enter = [] { Say(HostOnly()); };
    Entry& h = Add(e, TR("Час", "Hour"), Format("%02d", host ? g_hour : world::Hour()));
    Entry& m = Add(e, TR("Минуты", "Minutes"), Format("%02d", host ? g_minute : world::Minute()));
    if (host) {
        h.step = [](int d) { g_hour = (g_hour + d + 24) % 24; };
        m.step = [](int d) { g_minute = (g_minute + d * 5 + 60) % 60; };
        h.enter = m.enter = [] { Do([](std::string& err) { return world::SetClock(g_hour, g_minute) || (err = HostOnly(), false); }, TR("Время у всех.", "The hour is everyone's now.")); };
    } else h.enter = m.enter = [] { Say(HostOnly()); };
    Entry& p = Add(e, TR("Остановить часы", "Stop the clock"), YesNo(fm::ClockPaused()));
    p.enter = [host] {
        if (!host) return Say(HostOnly());
        cheats::SetClockPaused(!fm::ClockPaused());
    };
    if (host) {
        Entry& r = Add(e, TR("Погода сама по себе", "Let the weather change by itself"));
        r.enabled = world::WeatherForced();
        r.enter = [] { world::ReleaseWeather(); };
    }
    Header(e, TR("Только в вашей игре", "In your game alone"));
    Entry& cars = Add(e, TR("Машин на дорогах", "Traffic"), Format("%d%%", fr::CarPercent()));
    cars.step = [](int d) { fr::SetCarPercent(fm::NextDensity(fr::CarPercent(), d)); };
    Entry& peds = Add(e, TR("Прохожих", "People"), Format("%d%%", fr::PedPercent()));
    peds.step = [](int d) { fr::SetPedPercent(fm::NextDensity(fr::PedPercent(), d)); };
    cars.hint = peds.hint = TR("От обычного числа игры или её миссии.", "Of what the game or its mission has.");
}

void BuildCheats(Entries& e) {
    bool host = Net().IsHost();
    Header(e, TR("Личные (только у вас)", "Personal (yours alone)"));
    for (uint8_t id : fm::kPersonalToggles) {
        Entry& x = Add(e, CheatName(id), YesNo(cheats::Active(id)));
        x.valueColour = cheats::Active(id) ? sa::kGood : sa::kQuiet;
        x.enter = [id] { cheats::ApplyPersonal(id); };
    }
    for (uint8_t id : fm::kPersonalOnce) Add(e, CheatName(id)).enter = [id] {
        if (cheats::ApplyPersonal(id)) Say(TR("Готово.", "Done."), true);
    };
    Header(e, host ? TR("Общие (у всех игроков)", "Global (every player's)") : TR("Общие: включает хост", "Global: the host switches them"));
    int gi = 0;
    for (int i = 0; i < (int)std::size(fm::kGravities); ++i)
        if (std::fabs(cheats::Gravity() - fm::kGravities[i]) < 1e-5f) gi = i;
    Entry& grav = Add(e, TR("Гравитация", "Gravity"), GravityName(gi));
    if (host) grav.step = [gi](int d) { cheats::SetGravity(fm::kGravities[std::clamp(gi + d, 0, (int)std::size(fm::kGravities) - 1)]); };
    else grav.enter = [] { Say(TR("Общие читы включает и выключает хост.", "The host switches the global cheats.")); };
    for (uint8_t id : fm::kGlobalCheats) {
        bool on = cheats::Active(id);
        Entry& x = Add(e, CheatName(id), YesNo(on));
        x.valueColour = on ? sa::kGood : sa::kQuiet;
        if (host) x.enter = [id, on] { cheats::SetGlobal(id, !on); };
        else x.enter = [] { Say(TR("Общие читы включает и выключает хост.", "The host switches the global cheats.")); };
    }
}

Entries Build(const Level& l) {
    Entries e;
    switch (l.page) {
        case P_ROOT: BuildRoot(e); break;
        case P_VEHICLES: BuildVehicles(e); break;
        case P_MODELS: BuildModels(e, l.arg); break;
        case P_WORKSHOP: BuildWorkshop(e); break;
        case P_RAMPS: BuildRamps(e); break;
        case P_TELEPORT: BuildTeleport(e); break;
        case P_PLACES: BuildPlaces(e, l.arg); break;
        case P_PLAYERS: BuildPlayers(e); break;
        case P_PLAYER: BuildPlayer(e, (uint8_t)l.arg); break;
        case P_ME: BuildMe(e); break;
        case P_STATS: BuildStats(e); break;
        case P_WEAPONS: BuildWeapons(e); break;
        case P_WEAPON_GROUP: BuildWeaponGroup(e, l.arg); break;
        case P_CAMERA: BuildCamera(e); break;
        case P_WORLD: BuildWorld(e); break;
        case P_CHEATS: BuildCheats(e); break;
        case P_ADJUST: BuildAdjust(e, l.arg); break;
    }
    return e;
}

// ---------------------------------------------------------------- opening, keys

fm::Access Access() {
    fm::GameNow g;
    g.online = Net().Online();
    g.freeroam = Net().Freeroam();
    g.playerReady = core::IsPlayerReady();
    g.pauseMenu = game::MenuActive();
    g.cutscene = game::Ref<uint8_t>(0xB5F851) != 0;
    g.onMission = core::IsOnMission();
    return fm::MenuAccess(g);
}

bool Refused(fm::Access a) {
    switch (a) {
        case fm::Access::Open: return false;
        case fm::Access::Offline: TheChat().AddError(TR("Мод-меню работает в игре по сети с режимом Freeroam.", "The Mod Menu works in an online game with Freeroam mode on.")); break;
        case fm::Access::NeedFreeroam:
            TheChat().AddError(Net().IsHost() ? TR("Режим Freeroam выключен: включите его в F9, «Игроки».", "Freeroam mode is off: turn it on in F9, Players.")
                                              : TR("Режим Freeroam выключен: его должен включить хост.", "Freeroam mode is off: the host has to turn it on."));
            break;
        case fm::Access::NotNow: break;  // a scene, the pause menu: the key does nothing now
    }
    return true;
}

void Move(Entries& e, Level& l, int d) {
    int n = (int)e.size();
    if (!n) return;
    for (int i = 0; i < n; ++i) {
        l.sel = ((l.sel + d) % n + n) % n;
        if (!e[l.sel].header) return;
    }
}

void Back() {
    if (g_stack.size() > 1) g_stack.pop_back();
    else g_open = false;
}
}  // namespace

bool ModMenuOpen() { return g_open; }
void CloseModMenu() { g_open = false; }

bool ModMenuKey(int vk, bool repeat, bool busy) {
    auto& cfg = Cfg();
    if (g_bindRamp) {  // the ramps page waits for the ramp's key: this one is it (a modifier alone is not)
        if (!g_open) return g_bindRamp = false, false;
        if (repeat || vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LSHIFT || vk == VK_RSHIFT ||
            vk == VK_LCONTROL || vk == VK_LMENU)
            return true;
        g_bindRamp = false;
        if (vk == VK_ESCAPE) return true;
        if (vk == VK_BACK) cfg.rampKey = 0;
        else if (vk == cfg.modMenuKey) return Say(TR("Эта клавиша открывает Mod Menu.", "That key opens the Mod Menu.")), true;
        else cfg.rampKey = vk;
        flow::SaveConnectSettings();
        return true;
    }
    if (!repeat && !busy && vk == cfg.modMenuKey) {
        if (g_open) return g_open = false, true;
        if (Refused(Access())) return Net().Online();  // offline the key is the game's
        g_open = true;
        if (g_stack.empty()) Push(P_ROOT);
        return true;
    }
    if (!repeat && !busy && cfg.rampKeyOn && cfg.rampKey && vk == cfg.rampKey && !g_open) {
        if (!Net().Online()) return false;
        if (!Net().Freeroam() || Access() != fm::Access::Open) return Refused(Access()), false;
        std::string error;
        if (!fr::Ramp(error) && !error.empty()) TheChat().AddError(error);
        return true;
    }
    if (!g_open) return fr::FreeCamKey(vk);
    if (Access() != fm::Access::Open) {
        g_open = false;
        return false;
    }
    Level& l = g_stack.back();
    Entries e = Build(l);
    Entry* at = l.sel >= 0 && l.sel < (int)e.size() ? &e[l.sel] : nullptr;
    switch (vk) {
        case VK_UP: Move(e, l, -1); return true;
        case VK_DOWN: Move(e, l, 1); return true;
        case VK_PRIOR: for (int i = 0; i < 8; ++i) Move(e, l, -1); return true;
        case VK_NEXT: for (int i = 0; i < 8; ++i) Move(e, l, 1); return true;
        case VK_LEFT: case VK_RIGHT:
            if (at && at->enabled && at->step) at->step(vk == VK_RIGHT ? 1 : -1);
            return true;
        case VK_RETURN:
            if (repeat || !at) return true;
            if (!at->enabled) {
                if (!at->hint.empty()) Say(at->hint);
            } else if (at->enter) at->enter();
            else if (at->step) at->step(1);
            return true;
        case VK_BACK: case VK_ESCAPE:
            if (!repeat) Back();
            return true;
    }
    return false;
}

void RenderModMenu() {
    fr::MenuTakesKeys(g_open);
    if (!g_open) return;
    if (Access() != fm::Access::Open) {  // the host turned the mode off, a scene began, the game paused
        if (!Net().Freeroam()) g_open = false, g_stack.clear();
        return;
    }
    // a player's page whose player left: back to the list
    while (g_stack.size() > 1 && g_stack.back().page == P_PLAYER && g_stack.back().arg != Net().MyId() &&
           !Net().Peers().count((uint8_t)g_stack.back().arg))
        g_stack.pop_back();
    if (g_stack.back().page == P_ADJUST) {  // out of the car, or the part is off it: back to the workshop
        std::vector<int> parts = fr::AdjustableParts();
        if (std::find(parts.begin(), parts.end(), g_stack.back().arg) == parts.end()) g_stack.pop_back();
    }
    auto& g = Gfx();
    float s = g.Scale(), H = g.Height();
    // between the chat (its lines end at about a third of the screen) and the radar (from three quarters down)
    float x = 24 * s, w = std::min(440 * s, g.Width() * 0.34f), top = 0.33f * H, bottom = 0.75f * H;
    Level& l = g_stack.back();
    Entries e = Build(l);
    if (l.sel >= (int)e.size()) l.sel = std::max(0, (int)e.size() - 1);
    if (!e.empty() && e[l.sel].header) Move(e, l, 1);
    g.Rect(x, top, w, bottom - top, WithAlpha(sa::kSheet, 0.86f));
    g.Rect(x, top, 3 * s, bottom - top, sa::kLine);
    float pad = 14 * s, cy = top + 8 * s;
    // the title: the page and where it is
    std::string title = PageTitle(l);
    FontId tf = FONT_MENU;
    title = sa::Fit(title, w - 2 * pad - 60 * s, tf);  // before Text: it may change the font
    g.Text(tf, x + pad, cy, title, sa::kLit);
    g.Text(FONT_MENU_SMALL, x + w - pad, cy + 6 * s, TR("Freeroam", "Freeroam"), sa::kGold, TEXT_SHADOW | TEXT_RIGHT);
    cy += g.LineHeight(FONT_MENU) + 6 * s;
    g.Rect(x + pad, cy, w - 2 * pad, 1 * s, sa::kLine);
    cy += 6 * s;
    float rowH = g.LineHeight(FONT_SMALL) + 9 * s;
    float footH = g.LineHeight(FONT_SMALL) * 2 + g.LineHeight(FONT_MENU_SMALL) + 18 * s;
    int rows = std::max(3, (int)((bottom - footH - cy) / rowH));
    if (l.sel < l.top) l.top = l.sel;
    if (l.sel >= l.top + rows) l.top = l.sel - rows + 1;
    l.top = std::clamp(l.top, 0, std::max(0, (int)e.size() - rows));
    for (int i = l.top; i < (int)e.size() && i < l.top + rows; ++i) {
        const Entry& r = e[i];
        bool sel = i == l.sel;
        float ty = cy + (rowH - g.LineHeight(FONT_SMALL)) / 2;
        if (r.header) {
            FontId f = FONT_MENU_SMALL;
            std::string text = sa::Fit(r.label, w - 2 * pad, f);
            g.Text(f, x + pad, ty + 3 * s, text, sa::kQuiet);
            cy += rowH;
            continue;
        }
        if (sel) {
            g.Rect(x + 6 * s, cy, w - 12 * s, rowH, 0x30ACCBF1);
            g.Rect(x + 6 * s, cy, 3 * s, rowH, sa::kLit);
        }
        uint32_t lc = !r.enabled ? sa::kOff : sel ? sa::kLit : sa::kItem;
        std::string value = r.value;
        if (r.opens) value += value.empty() ? ">" : "  >";
        else if (r.step && r.enabled && sel) value = "< " + value + " >";
        float vw = value.empty() ? 0 : g.TextWidth(FONT_SMALL, value) + 12 * s;
        vw = std::min(vw, w * 0.55f);
        FontId lf = FONT_SMALL, vf = FONT_SMALL;
        g.Text(lf, x + pad + 4 * s, ty, sa::Fit(r.label, w - 2 * pad - vw - 4 * s, lf), lc);
        if (!value.empty())
            g.Text(vf, x + w - pad, ty, sa::Fit(value, vw, vf), r.enabled ? (sel && r.valueColour == sa::kText ? sa::kText : r.valueColour) : sa::kOff,
                   TEXT_SHADOW | TEXT_RIGHT);
        cy += rowH;
    }
    // scrolled: where the list is
    if ((int)e.size() > rows) {
        float listTop = top + g.LineHeight(FONT_MENU) + 20 * s, listH = rows * rowH;
        float barH = std::max(16 * s, listH * rows / (float)e.size());
        float barY = listTop + (listH - barH) * l.top / (float)std::max(1, (int)e.size() - rows);
        g.Rect(x + w - 5 * s, barY, 3 * s, barH, sa::kItem);
    }
    // the bottom: what the row does, or the last answer, and the keys
    float fy = bottom - footH + 6 * s;
    g.Rect(x + pad, fy - 4 * s, w - 2 * pad, 1 * s, sa::kLine);
    std::string line;
    uint32_t colour = sa::kName;
    if (!g_notice.empty() && NowMs() < g_noticeUntil) line = g_notice, colour = g_noticeColour;
    else if (l.sel < (int)e.size()) line = e[l.sel].hint;
    std::vector<std::wstring> lines = g.Wrap(FONT_SMALL, Widen(line), w - 2 * pad);
    if (lines.size() > 2) lines[1] += L"...", lines.resize(2);
    for (size_t i = 0; i < lines.size(); ++i) g.TextW(FONT_SMALL, x + pad, fy + i * g.LineHeight(FONT_SMALL), lines[i], colour);
    FontId kf = FONT_MENU_SMALL;
    std::string keys = Format(TR("Стрелки, Enter, Backspace: назад. %s: закрыть", "Arrows, Enter, Backspace: back. %s: close"), KeyLabel(Cfg().modMenuKey).c_str());
    keys = sa::Fit(keys, w - 2 * pad, kf);
    g.Text(kf, x + pad, bottom - g.LineHeight(kf) - 6 * s, keys, sa::kQuiet);
}

}  // namespace coop::ui
