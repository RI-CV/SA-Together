// Side activities as contests of 2 to 8 players (Contest.h).
//  * A run: this player plays a contest's activity in its own game, from its start to its end: a thread (BBCHAL, a
//    casino table's while its table is in use, DANCE), a side mission (POOL2, KICKSTA, BLOOD, CPRACE, TRIA) or the
//    lowrider meet's contest (LOWGAME in LOWR). Its result is the game's own: basketball's points ($7696), the dance's
//    ($21184), the lowrider contest's ($4072), Kickstart's ($33048), the money a table game won or lost, the time a
//    race, a triathlon or Blood Ring took to its end and the place there. main.scm's globals are read by byte offset, a
//    mission's locals in CTheScripts::LocalVariablesForCurrentMission (wiped at its launch).
//  * The challenge (G_CONTEST) is made in a run's first 20 s and binds it. Its caller owns the contest: each yes that
//    comes within the 20 s (and 3 s more) joins it, up to 8 players, and the caller tells all who joined (OP_JOINED).
//    A yes binds that player's run of the same activity (and race): the one it plays now, or the next one it starts
//    within 3 minutes. Each joined game sends its run's state to all, every game keeps those of its own contest (the
//    caller's id in each message), and with all done each game ranks them. A table game left with no bet made does not
//    count. One who leaves, or calls its part off, drops out; the others play on, and with none left it is off.
#include "features/story/contest/Contest.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <vector>

#include "common/api/protocol/Protocol.h"
#include "common/lib/log/Log.h"
#include "common/lib/util/Util.h"
#include "entities/mission/Mission.h"
#include "entities/player/Players.h"
#include "entities/session/Flow.h"
#include "features/story/missions/Missions.h"
#include "features/story/pool/Pool.h"
#include "shared/api/net-session/Session.h"
#include "shared/config/Config.h"
#include "shared/game/Game.h"
#include "shared/lib/core/Core.h"
#include "shared/ui/chat/Chat.h"
#include "shared/ui/input/Input.h"

namespace coop::contest {

namespace {
using namespace game;

enum : uint8_t { OP_CALL = 1, OP_ACCEPT = 2, OP_DECLINE = 3, OP_STATE = 4, OP_CANCEL = 5, OP_JOINED = 6 };
enum : uint8_t { BASKET = 1, POOL, BLACKJACK, ROULETTE, WHEEL, DANCE, LOWRIDER, KICKSTART, BLOODRING, RACE, TRIATHLON, KINDS };
enum : uint8_t { WAITING = 0, PLAYING = 1, DONE = 2 };
// WHY_TOGETHER: the activity is played together instead (Drop), nothing to tell the player. WHY_FULL: the yes came after
// the caller's 20 s, or with every player in it already (pool: 2)
enum : uint8_t { WHY_NO = 0, WHY_BUSY = 1, WHY_LATE = 2, WHY_MISSION = 3, WHY_TAKEN = 4, WHY_TOGETHER = 5, WHY_FULL = 6 };
enum class Metric { POINTS, MONEY, TIME };

constexpr uint64_t kCallMs = 20000, kAnswerMs = 20000, kStartMs = 180000, kResultMs = 10000;
constexpr uintptr_t kActiveScripts = 0xA8B42C;  // CTheScripts::pActiveScripts
constexpr uintptr_t kMissionLocals = 0xA48960;  // CTheScripts::LocalVariablesForCurrentMission
constexpr uint32_t kBasketPoints = 7696, kDancePoints = 21184, kLowPoints = 4072, kKickPoints = 33048;
// the casino tables' scripts run near their tables (object brains): each says when its game is on
constexpr uint32_t kBlackjackTable = 36868, kWheelTable = 37760, kRoulettePlays = 13956;
// CPRACE: the race ($1408), its clock ($27840: when it started, the time itself against the clock), its stage 49@ (13
// on: over the line), the racers 256@ (1: against the clock), the place 450@. TRIA: which one ($7248), its start 767@
// (game ms), the place 942@. BLOOD: 91@ (1 won, 2 lost).
constexpr uint32_t kRaceIndex = 1408, kRaceClock = 27840, kTriathlonIndex = 7248;

int32_t Global(uint32_t off) { return Ref<int32_t>(addr::ScriptSpace + off); }
int32_t Local(int n) { return Ref<int32_t>(kMissionLocals + (uintptr_t)n * 4); }
uint32_t GameMs() { return Ref<uint32_t>(addr::TimeInMs); }
bool Named(void* script, const char* name) { return !_strnicmp(Field<char[8]>(script, 0x08), name, 8); }

Metric MetricOf(uint8_t kind) {
    switch (kind) {
        case POOL: case BLACKJACK: case ROULETTE: case WHEEL: return Metric::MONEY;
        case BLOODRING: case RACE: case TRIATHLON: return Metric::TIME;
        default: return Metric::POINTS;
    }
}

// what the texts call it ("Соревнование: бильярд"), picked when shown: the language can be switched in the menu
std::string KindName(uint8_t kind, int32_t variant) {
    switch (kind) {
        case BASKET: return TR("баскетбол", "basketball");
        case POOL: return TR("бильярд", "pool");
        case BLACKJACK: return TR("блэкджек", "blackjack");
        case ROULETTE: return TR("рулетка", "roulette");
        case WHEEL: return TR("колесо фортуны", "wheel of fortune");
        case DANCE: return TR("танцы", "dancing");
        case LOWRIDER: return TR("лоурайдеры", "lowriders");
        case KICKSTART: return "Kickstart";
        case BLOODRING: return "Blood Ring";
        case RACE: return variant == 25 ? "8-Track" : variant == 26 ? "Dirt Track" : TR("гонка", "race");
        case TRIATHLON:
            return variant == 2 ? TR("Beat the Cock! в Ред-Каунти", "Beat the Cock! in Red County")
                                : TR("Beat the Cock! в Лос-Сантосе", "Beat the Cock! in Los Santos");
    }
    return "?";
}

// what the one who said yes is to do
std::string HowTo(uint8_t kind, const std::string& caller) {
    switch (kind) {
        // BBALL starts BBCHAL by PED_LOOKBEHIND with the ball in hand (BB_09, script button 19): the partner played
        // free throws for 3 minutes and the contest was called off (01.11). Pressed for it now (Answer).
        case BASKET:
            return TR("Возьмите мяч на баскетбольной площадке: испытание на очки начнётся само.",
                      "Take the ball on a basketball court: the points challenge starts by itself.");
        case POOL: return TR("Сыграйте партию на деньги за другим столом.", "Play a game for money at another table.");
        case BLACKJACK: case ROULETTE: case WHEEL:
            return TR("Сядьте за такой же стол в казино: считается выигрыш или проигрыш за столом.",
                      "Sit at the same kind of casino table: what you win or lose there counts.");
        case DANCE: return TR("Потанцуйте в любом клубе: считаются очки.", "Dance in any club: the points count.");
        case LOWRIDER: return TR("Сыграйте конкурс на встрече лоурайдеров: считаются очки.", "Play the contest at the lowrider meet: the points count.");
        case KICKSTART: return TR("Пройдите Kickstart на стадионе: считаются очки.", "Play Kickstart at the stadium: the points count.");
        case BLOODRING: return TR("Пройдите Blood Ring на стадионе: считается время до победы.", "Play Blood Ring at the stadium: the time to win counts.");
        case RACE:
            return Format(TR("Начните ту же гонку с того же старта, что и игрок %s: считается время.",
                             "Start the same race from the same start as %s: the time counts."),
                          caller.c_str());
        case TRIATHLON: return TR("Начните тот же триатлон: считается время.", "Start the same triathlon: the time counts.");
    }
    return "";
}

struct Result {
    uint8_t state = WAITING;
    bool ok = false;      // TIME: over the line (Blood Ring: won)
    int32_t value = 0;    // points, money won (lost: below 0), ms
    int32_t place = 0;    // a race's
};

// ---------------------------------------------------------------- this player's run
struct Run {
    uint8_t kind = 0;
    int32_t variant = 0;
    uint32_t gameStart = 0;   // GameMs at its start; Blood Ring's GO (its clock shown) when seen
    bool clockSeen = false;
    int32_t moneyStart = 0;
    bool moneyMoved = false;  // a table game with no bet made does not count
    bool finished = false;    // TIME: over the line
    int32_t value = 0, place = 0;
    uint64_t callUntil = 0;   // its challenge can be made until then
    bool bound = false;       // the contest's
} g_run;
struct TestPlay {
    uint8_t kind = 0;
    int32_t value = 0;
} g_test;  // TestRun

// ---------------------------------------------------------------- the contest
enum class Phase { OFF, CALLING, CALLED, ON };
struct Contest {
    Phase phase = Phase::OFF;
    uint8_t owner = 0xFF;     // its caller (ourselves when we called it): the contest's name in every message
    uint8_t kind = 0;
    int32_t variant = 0;
    uint64_t until = 0;       // CALLING, CALLED: the answer's time; ON: our run's start's
    uint64_t joinUntil = 0;   // the owner: a yes is taken till then
    bool joined = false;      // the owner took our yes (the owner: always): only then our state goes to the others
    int declines = 0;         // CALLING: the other players who said no
    Result me;
    std::map<uint8_t, Result> others;  // the other players in it, by id (1 to 3)
    uint64_t sentMs = 0;
    int32_t sentValue = INT32_MIN;
    uint8_t sentState = 0xFF;
} g_c;
BoardView g_result;  // the result on top of the screen till then
uint64_t g_resultUntil = 0;

// a story mission runs: the host's own, or the host's in the partner's game (its dance and lowriders are the story's,
// and the partner's dance there ends a moment after the host's mission)
bool StoryRuns() {
    if (!Net().IsHost()) return HostMissionRecent(5000);
    void* m = RunningMission();
    return m && StoryMission(m);
}

std::string Who(uint8_t id) { return Net().PeerName(id); }
// "игрока %s" with one other player, "других игроков" with more
std::string Others() {
    if (Net().Peers().size() == 1) return Format(TR("игрока %s", "%s"), Who(Net().Peers().begin()->first).c_str());
    return TR("других игроков", "the other players");
}

void Send(uint8_t op, uint8_t to, uint8_t why = WHY_NO) {
    Writer w(proto::G_CONTEST);
    w.U8(op);
    w.U8(to);
    w.U8(g_c.kind);
    w.I32(g_c.variant);
    w.U8(g_c.me.state);
    w.U8(g_c.me.ok);
    w.I32(g_c.me.value);
    w.I32(g_c.me.place);
    w.U8(why);
    w.U8(g_c.owner);
    Net().Send(proto::CH_RELIABLE, w);
}
// an answer about a contest that is not ours (busy, or one we no longer take): its own fields, ours left empty
void SendAbout(uint8_t op, uint8_t to, uint8_t kind, int32_t variant, uint8_t why, uint8_t owner) {
    Writer w(proto::G_CONTEST);
    w.U8(op), w.U8(to), w.U8(kind), w.I32(variant), w.U8(0), w.U8(0), w.I32(0), w.I32(0), w.U8(why), w.U8(owner);
    Net().Send(proto::CH_RELIABLE, w);
}
// the only other player in it (pool for two, the texts of a contest of two)
uint8_t Other() { return g_c.others.empty() ? g_c.owner : g_c.others.begin()->first; }
size_t Count() { return g_c.others.size() + 1; }
size_t MaxPlayers() { return g_c.kind == POOL ? 2 : (size_t)proto::kMaxPlayers; }

// The activity this game plays now (0: none) and its variant (the race, the triathlon): its own, never a story's, and
// none while it takes part in another's joint activity (its game runs nothing of it)
uint8_t Playing(int32_t& variant) {
    variant = 0;
    if (StoryRuns() || SideLeader() != 0xFF) return 0;
    void* mission = RunningMission();
    if (mission) {
        if (Named(mission, "pool2")) return POOL;
        if (Named(mission, "kicksta")) return KICKSTART;
        if (Named(mission, "blood")) return BLOODRING;
        if (Named(mission, "cprace")) return variant = Global(kRaceIndex), RACE;
        if (Named(mission, "tria")) return variant = Global(kTriathlonIndex), TRIATHLON;
    }
    bool meet = mission && Named(mission, "lowr");
    for (void* s = Ref<void*>(kActiveScripts); s; s = Field<void*>(s, 0x00)) {
        if (Named(s, "bbchal")) return BASKET;
        if (meet && Named(s, "lowgame")) return LOWRIDER;
        if (!mission && Named(s, "dance")) return DANCE;
        if (Named(s, "blackj") && Global(kBlackjackTable)) return BLACKJACK;
        if (Named(s, "roulete") && Global(kRoulettePlays)) return ROULETTE;
        if (Named(s, "wof") && Global(kWheelTable)) return WHEEL;
    }
    return 0;
}

// the run's result so far (the last points seen stay when its thread is gone)
Result RunResult(uint8_t state) {
    Result r;
    r.state = state;
    r.ok = MetricOf(g_run.kind) != Metric::TIME || g_run.finished;
    r.value = g_run.value;
    r.place = g_run.place;
    return r;
}

std::string ValueText(uint8_t kind, const Result& r) {
    switch (MetricOf(kind)) {
        case Metric::MONEY: return r.value >= 0 ? Format("+$%d", r.value) : Format("-$%d", -r.value);
        case Metric::TIME: {
            if (!r.ok) return TR("без результата", "no result");
            int t = r.value / 100;  // tenths
            std::string s = Format("%d:%02d.%d", t / 600, t / 10 % 60, t % 10);
            if (r.place > 0) s += Format(TR(" (%d-е место)", " (place %d)"), r.place);
            return s;
        }
        default: return std::to_string(r.value);
    }
}

// > 0: a is better
int Compare(uint8_t kind, const Result& a, const Result& b) {
    if (MetricOf(kind) == Metric::TIME) {
        if (a.ok != b.ok) return a.ok ? 1 : -1;
        if (!a.ok) return 0;
        return a.value < b.value ? 1 : a.value > b.value ? -1 : 0;
    }
    return a.value > b.value ? 1 : a.value < b.value ? -1 : 0;
}

void Reset() {
    if (g_run.bound) g_run.bound = false;
    // a pool contest's game for two that has not begun is off with it: the owner's bet within the next minute started
    // it all the same, and the one who had called the contest off was taken to the table
    if (g_c.kind == POOL) pool::Forget();
    g_c = {};
}

// All the players in it, ranked: by the activity's measure (the most points or money, the shortest time, a time with no
// result last), and the same result the same place (1, 1, 3). Ours first among equals
struct Ranked {
    uint8_t id;  // 0xFF: our player
    Result r;
    int place = 0;
};
std::vector<Ranked> Ranking() {
    std::vector<Ranked> all{{0xFF, g_c.me}};
    for (auto& [id, r] : g_c.others) all.push_back({id, r});
    std::stable_sort(all.begin(), all.end(), [](const Ranked& a, const Ranked& b) { return Compare(g_c.kind, a.r, b.r) > 0; });
    for (Ranked& x : all) {
        x.place = 1;
        for (const Ranked& y : all) x.place += Compare(g_c.kind, y.r, x.r) > 0;
    }
    return all;
}
std::string RowName(uint8_t id) { return id == 0xFF ? std::string(TR("Вы", "You")) : Who(id); }

bool AllDone() {
    if (g_c.phase != Phase::ON || !g_c.joined || g_c.others.empty() || g_c.me.state != DONE) return false;
    return std::all_of(g_c.others.begin(), g_c.others.end(), [](const auto& o) { return o.second.state == DONE; });
}

void Settle() {
    std::string kind = KindName(g_c.kind, g_c.variant);
    std::vector<Ranked> all = Ranking();
    int mine = 0, firsts = 0;
    for (const Ranked& x : all) {
        if (x.id == 0xFF) mine = x.place;
        firsts += x.place == 1;
    }
    int n = (int)all.size();
    std::string verdict;
    if (n == 2) {  // as a contest of two always said it
        uint8_t other = all[0].id == 0xFF ? all[1].id : all[0].id;
        verdict = firsts == 2 ? std::string(TR("ничья", "a draw"))
                  : mine == 1 ? std::string(TR("побеждаете вы", "you win"))
                              : Format(TR("побеждает %s", "%s wins"), Who(other).c_str());
    } else {
        verdict = mine == 1 ? std::string(firsts > 1 ? TR("вы делите первое место", "you share the first place") : TR("побеждаете вы", "you win"))
                            : Format(TR("вы на %d-м месте из %d", "you are placed %d of %d"), mine, n);
    }
    std::string scores;  // "1. Ana: 120 · 2. You: 95 · 3. Leo: 80"
    for (const Ranked& x : all)
        scores += Format("%s%d. %s: %s", scores.empty() ? "" : " · ", x.place, RowName(x.id).c_str(), ValueText(g_c.kind, x.r).c_str());
    ui::TheChat().AddSystem(Format(TR("Соревнование (%s): %s. %s", "Contest (%s): %s. %s"), kind.c_str(), verdict.c_str(), scores.c_str()));
    g_result = {};
    g_result.title = kind;
    g_result.verdict = mine != 1 ? -1 : firsts > 1 ? 2 : 1;
    g_result.place = mine, g_result.of = n;
    for (const Ranked& x : all)
        g_result.rows.push_back({Format("%d. %s", x.place, RowName(x.id).c_str()), ValueText(g_c.kind, x.r), x.place == 1, x.id == 0xFF, x.place});
    g_resultUntil = NowMs() + kResultMs;
    LOGI("Contest %u of %d players over: ours %d (%d), our place %d", g_c.kind, n, g_c.me.value, g_c.me.ok, mine);
    for (const Ranked& x : all)
        if (x.id != 0xFF) LOGI("  %s: %d (%d), place %d", Who(x.id).c_str(), x.r.value, x.r.ok, x.place);
    Reset();
}

// That player is out of our contest (left, its game restarted, it called its part off): the others play on; with none
// left it is off. `line`: what a contest of two said then (empty: nothing to say)
void DropOut(uint8_t id, const std::string& line) {
    if (!g_c.others.erase(id)) return;
    LOGI("Contest %u: %s is out, %u other players stay", g_c.kind, Who(id).c_str(), (unsigned)g_c.others.size());
    if (g_c.others.empty()) {
        if (!line.empty()) ui::TheChat().AddSystem(line);
        return Reset();
    }
    if (!line.empty())
        ui::TheChat().AddSystem(Format(TR("%s выбывает из соревнования, остальные продолжают.", "%s is out of the contest; the others play on."),
                                       Who(id).c_str()));
    if (AllDone()) Settle();
}

// our run's state to the others, on a change and twice a second while it goes on (their lines show our points). To all:
// each game keeps the states of its own contest
void SendState(bool force) {
    if (g_c.phase != Phase::ON || !g_c.joined) return;
    uint64_t now = NowMs();
    bool changed = g_c.me.state != g_c.sentState || (g_c.me.value != g_c.sentValue && now - g_c.sentMs >= 500);
    if (!force && !changed) return;
    g_c.sentState = g_c.me.state, g_c.sentValue = g_c.me.value, g_c.sentMs = now;
    Send(OP_STATE, 0xFF);
    if (AllDone()) Settle();
}

void Cancel(uint8_t why, const std::string& line) {
    if (g_c.phase == Phase::ON) Send(OP_CANCEL, 0xFF, why);  // all in it: each drops us
    else if (g_c.phase == Phase::CALLED) Send(OP_DECLINE, g_c.owner, why);
    if (!line.empty()) ui::TheChat().AddSystem(line);
    LOGI("Contest %u called off (%u)", g_c.kind, why);
    Reset();
}

// ---- a run starts, goes on, ends
void StartRun(uint8_t kind, int32_t variant) {
    g_run = {};
    g_run.kind = kind, g_run.variant = variant;
    g_run.gameStart = GameMs();
    g_run.moneyStart = PlayerInfos()[0].money;
    g_run.callUntil = g_c.phase == Phase::OFF && !Net().Peers().empty() ? NowMs() + kCallMs : 0;
    LOGI("Contest activity %u (%d) started", kind, variant);
    if (g_c.phase != Phase::ON || g_c.kind != kind || g_c.me.state != WAITING) return;
    if (variant != g_c.variant) {  // another race than the contest's
        ui::TheChat().AddSystem(Format(kind == RACE ? TR("Это другая гонка. Нужна та же, что и у игрока %s.",
                                                         "This is another race. The contest is the same one as %s's.")
                                                    : TR("Это другой триатлон. Нужен тот же, что и у игрока %s.",
                                                         "This is another triathlon. The contest is the same one as %s's."),
                                       Who(g_c.owner).c_str()));
        return;
    }
    g_run.bound = true;
    g_c.me = RunResult(PLAYING);
    SendState(true);
}

void UpdateRun() {
    int32_t money = PlayerInfos()[0].money;
    if (money != g_run.moneyStart) g_run.moneyMoved = true;
    switch (g_run.kind) {
        case BASKET: g_run.value = Global(kBasketPoints); break;
        case DANCE: g_run.value = Global(kDancePoints); break;
        case LOWRIDER: g_run.value = Global(kLowPoints); break;
        case KICKSTART: g_run.value = Global(kKickPoints); break;
        case POOL: case BLACKJACK: case ROULETTE: case WHEEL: g_run.value = money - g_run.moneyStart; break;
        case RACE:
            if (!g_run.finished && Local(49) >= 13) {
                g_run.finished = true;
                g_run.place = Local(450);
                g_run.value = Local(256) == 1 ? Global(kRaceClock) : (int32_t)(GameMs() - (uint32_t)Global(kRaceClock));
                LOGI("Contest race %d: over the line in %d ms, place %d", g_run.variant, g_run.value, g_run.place);
            }
            break;
        case BLOODRING:
            if (!g_run.finished && Local(91) == 1) {
                g_run.finished = true;
                g_run.value = (int32_t)(GameMs() - g_run.gameStart);  // from its GO (its clock shown), else its start
                LOGI("Contest Blood Ring won in %d ms", g_run.value);
            }
            break;
        default: break;  // the triathlon's line: AfterCommand
    }
    if (g_test.kind && g_run.kind == g_test.kind) g_run.value = g_test.value, g_run.finished = true, g_run.moneyMoved = true;
    if (g_run.bound) {
        g_c.me = RunResult(PLAYING);
        SendState(false);
    }
}

void EndRun() {
    LOGI("Contest activity %u ended: %d", g_run.kind, g_run.value);
    if (g_run.bound && g_c.phase != Phase::OFF) {
        if (MetricOf(g_run.kind) == Metric::MONEY && !g_run.moneyMoved) {  // left with no bet made: the next one counts
            g_c.me = {};
            g_c.until = NowMs() + kStartMs;
            if (g_c.phase == Phase::ON) {
                SendState(true);
                ui::TheChat().AddSystem(TR("Эта игра не считается: ставок не было.", "This game does not count: no bets were made."));
            }
        } else {
            g_c.me = RunResult(DONE);
            SendState(true);
        }
    }
    g_run = {};
}

void Track() {
    int32_t variant = 0;
    uint8_t kind = core::IsPlayerReady() && flow::InSharedWorld() ? (g_test.kind ? g_test.kind : Playing(variant)) : 0;
    if (g_run.kind && (kind != g_run.kind || variant != g_run.variant)) EndRun();
    if (kind && !g_run.kind) StartRun(kind, variant);
    if (g_run.kind) UpdateRun();
}

// ---- the challenge and its answer
void Call() {
    g_c = {};
    g_c.phase = Phase::CALLING;
    g_c.owner = Net().MyId(), g_c.joined = true;
    g_c.kind = g_run.kind, g_c.variant = g_run.variant;
    g_c.until = NowMs() + kAnswerMs;
    g_c.joinUntil = g_c.until + 3000;  // the others' own 20 s end a moment later
    g_c.me = RunResult(PLAYING);
    g_run.bound = true;
    g_run.callUntil = 0;
    SideCallWithdraw();  // the run is not one to play together now
    Send(OP_CALL, 0xFF);
    LOGI("Contest %u (%d) offered", g_c.kind, g_c.variant);
}

void Answer(bool yes) {
    uint8_t from = g_c.owner;
    std::string name = Who(from), kind = KindName(g_c.kind, g_c.variant);
    if (!yes) {
        Send(OP_DECLINE, from, WHY_NO);
        LOGI("Contest of %s declined", name.c_str());
        Reset();
        return;
    }
    g_c.phase = Phase::ON;  // our state goes out once the caller took our yes (OP_JOINED)
    g_c.until = NowMs() + kStartMs;
    g_c.me = {};
    Send(OP_ACCEPT, from);
    // the one who said yes comes over (27.10: "the partner does not come as the second one next to me"): onto the
    // caller's dance spot, where the club starts our own dance as we stand on its marker (the other one dances at our
    // right hand, Players' DanceSide), or beside it at its court
    std::string how = HowTo(g_c.kind, name);
    // not one at that court already: the partner taken over with the ball in hand dropped out of the court's script
    // (01.11)
    const RemotePlayer* caller = Players::Instance().Get(from);
    CPlayerPed* me = FindPlayerPed(0);
    bool there = caller && caller->ped && me && game::PlayerArea(me) == caller->ped->AreaCode() &&
                 (me->GetPosition() - caller->ped->GetPosition()).Length() < 25.0f;
    if ((g_c.kind == DANCE || g_c.kind == BASKET) && g_run.kind != g_c.kind && !there)
        if (const RemotePlayer* rp = caller; rp && rp->ped && rp->hasState) {
            float h = rp->ped->CurrentRotation(), side = g_c.kind == DANCE ? 0.0f : 1.5f;
            Players::Instance().GoTo(*rp, rp->state.pos + CVector{std::cos(h) * side, std::sin(h) * side, 0.0f}, true);
            how = g_c.kind == DANCE ? Format(TR("Вы на танцполе рядом с игроком %s: постойте на маркере, и начнётся танец. Считаются очки.",
                                                "You are on the dance floor next to %s: stand on the marker and the dance starts. The points count."),
                                             name.c_str())
                                    : Format(TR("Вы на площадке рядом с игроком %s. Возьмите мяч: испытание на очки начнётся само.",
                                                "You are on the court next to %s. Take the ball: the points challenge starts by itself."),
                                             name.c_str());
            LOGI("Over to %s for the contest", name.c_str());
        }
    if (g_c.kind == POOL) {  // a game for two at the caller's table once its bet is made (Pool.cpp); if not, OP_FAIL says
        how = Format(TR("Партия вдвоём за столом игрока %s начнётся, когда он сделает ставку.",
                        "A game for two at %s's table starts once they make the bet."),
                     name.c_str());
        pool::Expect(g_c.owner);  // no game of our own at our table meanwhile
    }
    ui::TheChat().AddSystem(Format(TR("Вы приняли вызов: %s. %s На начало игры есть 3 минуты.",
                                      "You took the challenge: %s. %s You have 3 minutes to start."),
                                   kind.c_str(), how.c_str()));
    LOGI("Contest %u of %s accepted", g_c.kind, name.c_str());
    if (g_run.kind == g_c.kind && g_run.variant == g_c.variant && !g_run.bound) {  // playing it now: this run counts
        g_run.bound = true;
        g_c.me = RunResult(PLAYING);
    }
    SendState(true);
}

void Handle(uint8_t from, Reader& r) {
    uint8_t op = r.U8(), to = r.U8(), kind = r.U8();
    int32_t variant = r.I32();
    Result res;
    res.state = r.U8();
    res.ok = r.U8() != 0;
    res.value = r.I32();
    res.place = r.I32();
    uint8_t why = r.U8();
    // the contest's caller, sent since contests of 2 to 4 players (12.09); an older game names none: its call and its yes
    // are its own, its other messages count from one already in our contest
    uint8_t owner = r.Remaining() ? r.U8() : (op == OP_CALL || op == OP_ACCEPT ? from : 0xFF);
    if (!r.Ok() || (to != 0xFF && to != Net().MyId()) || from == Net().MyId() || !kind || kind >= KINDS || res.state > DONE) return;
    std::string name = Who(from);
    bool ours = g_c.phase != Phase::OFF && kind == g_c.kind && (owner == g_c.owner || (owner == 0xFF && g_c.others.count(from)));
    if (op == OP_CALL) {
        bool busy = g_c.phase != Phase::OFF || !core::IsPlayerReady() || !flow::InSharedWorld() || StoryRuns() || SideLeader() != 0xFF ||
                    pool::Playing();  // at the table with another player: the call took us out of the game
        if (busy) {
            SendAbout(OP_DECLINE, from, kind, variant, WHY_BUSY, from);  // our own contest's fields are not this one's
            LOGI("Contest %u of %s declined: busy", kind, name.c_str());
            return;
        }
        g_c = {};
        g_c.phase = Phase::CALLED;
        g_c.owner = from, g_c.kind = kind, g_c.variant = variant;
        g_c.until = NowMs() + kAnswerMs;
        g_c.others[from] = res;
        LOGI("Contest %u (%d) offered by %s", kind, variant, name.c_str());
    } else if (op == OP_ACCEPT) {
        // ours to take: called by us, within its 20 s (and the others' 3 s more), with room in it
        bool mine = (g_c.phase == Phase::CALLING || g_c.phase == Phase::ON) && g_c.owner == Net().MyId() && kind == g_c.kind;
        if (!mine || NowMs() > g_c.joinUntil || Count() >= MaxPlayers() || g_c.others.count(from)) {
            SendAbout(OP_CANCEL, from, kind, variant, !mine ? WHY_NO : WHY_FULL, owner);
            LOGI("Contest %u: the yes of %s not taken (%u players in it)", kind, name.c_str(), (unsigned)Count());
            return;
        }
        if (g_c.phase == Phase::CALLING) g_c.phase = Phase::ON, g_c.until = NowMs() + kStartMs;
        g_c.others[from] = res;
        ui::TheChat().AddSystem(Format(TR("%s принимает вызов: %s.", "%s takes the challenge: %s."), name.c_str(),
                                       KindName(kind, variant).c_str()));
        LOGI("Contest %u accepted by %s: %u players", kind, name.c_str(), (unsigned)Count());
        Send(OP_JOINED, 0xFF, from);  // to all: those in it send it their state, it starts sending its own
        SendState(true);
        if (kind == POOL) pool::Ask(from);  // our table for two, while its bet screen is up (Pool.cpp)
    } else if (op == OP_JOINED) {
        // the caller took a yes (`why`: whose). Ours: we are in it. Another's: one more player in our contest
        if (!ours || from != g_c.owner || g_c.phase != Phase::ON) return;
        if (why == Net().MyId()) {
            g_c.joined = true;
            LOGI("Contest %u of %s: our yes is taken", g_c.kind, name.c_str());
        } else if (g_c.joined && !g_c.others.count(why) && Count() < MaxPlayers()) {
            g_c.others[why] = {};
            ui::TheChat().AddSystem(Format(TR("%s тоже участвует в соревновании.", "%s joins the contest too."), Who(why).c_str()));
        }
        SendState(true);  // the one who joined gets ours, and we get its own
    } else if (op == OP_DECLINE) {
        if (g_c.phase == Phase::OFF || g_c.owner != Net().MyId() || kind != g_c.kind) return;
        if (g_c.phase == Phase::CALLING)
            ui::TheChat().AddSystem(Format(why == WHY_BUSY   ? TR("%s сейчас не может соревноваться.", "%s cannot play a contest now.")
                                           : why == WHY_LATE ? TR("Нет ответа на вызов от игрока %s.", "No answer to the challenge from %s.")
                                                             : TR("%s отказывается от соревнования.", "%s declines the contest."),
                                           name.c_str()));
        if (g_c.phase == Phase::CALLING && ++g_c.declines >= (int)Net().Peers().size()) Reset();
    } else if (op == OP_STATE) {
        // from one in our contest: one we know, or (we joined after it) one more we had not heard of
        if (!ours || g_c.phase != Phase::ON || !g_c.joined) return;
        bool fresh = !g_c.others.count(from);
        if (fresh && Count() >= MaxPlayers()) return;
        g_c.others[from] = res;
        if (fresh) SendState(true);  // it learns of ours the same way
        if (AllDone()) Settle();
    } else if (op == OP_CANCEL) {
        if (g_c.phase != Phase::ON && g_c.phase != Phase::CALLED) return;
        bool aboutUs = to == Net().MyId() && from == g_c.owner && !g_c.joined;  // the caller did not take our yes
        if (!aboutUs && (!ours || !g_c.others.count(from))) return;
        if (why == WHY_TOGETHER) {  // its game goes on with another player in it: out of ours, nothing to say
            LOGI("Contest %u: %s plays together instead", g_c.kind, name.c_str());
            if (g_c.phase == Phase::CALLED || aboutUs) return Reset();
            return DropOut(from, "");
        }
        // no verb in the past after a nick: it does not tell who plays behind it
        const char* line = why == WHY_LATE      ? TR("Соревнование отменено: за 3 минуты игра у игрока %s не началась.",
                                                     "The contest is off: %s did not start playing in 3 minutes.")
                           : why == WHY_MISSION ? TR("Соревнование отменено: у игрока %s началась миссия.",
                                                     "The contest is off: %s is on a mission now.")
                           : why == WHY_TAKEN   ? TR("Игрок %s уже участвует в другом соревновании.", "%s is in another contest already.")
                           : why == WHY_FULL    ? TR("Соревнование игрока %s уже началось или набрано.", "%s's contest has started or is full.")
                                                : TR("Игрок %s отменяет соревнование.", "%s calls the contest off.");
        LOGI("Contest %u called off by %s (%u)", g_c.kind, name.c_str(), why);
        if (g_c.phase == Phase::CALLED || aboutUs) {
            ui::TheChat().AddSystem(Format(line, name.c_str()));
            return Reset();
        }
        DropOut(from, Format(line, name.c_str()));
    }
}

void Update() {
    Track();
    uint64_t now = NowMs();
    if (g_c.phase == Phase::CALLED && now > g_c.until) {
        Cancel(WHY_LATE, "");
    } else if (g_c.phase == Phase::CALLING && now > g_c.joinUntil) {  // the others' own 20 s end a moment later
        ui::TheChat().AddSystem(Format(TR("Нет ответа на вызов от %s.", "No answer to the challenge from %s."), Others().c_str()));
        Reset();
    } else if (g_c.phase == Phase::ON && g_c.me.state == WAITING) {
        if (StoryRuns())
            Cancel(WHY_MISSION, TR("Соревнование отменено: началась миссия.", "The contest is off: a mission started."));
        else if (now > g_c.until)
            Cancel(WHY_LATE, TR("Соревнование отменено: игра не началась за 3 минуты.", "The contest is off: you did not start playing in 3 minutes."));
    }
}

class ContestModule : public Module {
public:
    const char* Name() const override { return "Contest"; }
    void OnInstallHooks() override { Net().SetHandler(proto::G_CONTEST, &Handle); }
    void OnPostProcess() override {
        if (!Net().Online()) return;
        Update();
    }
    // One who leaves drops out, the others play on (the caller too: the contest keeps its name). A call not answered
    // yet, or a yes not yet taken, from a caller who left is off
    void OnPeerLeave(uint8_t id) override {
        if (g_c.phase == Phase::OFF) return;
        if ((g_c.phase == Phase::CALLED || !g_c.joined) && g_c.owner == id) return Reset();
        if (g_c.phase == Phase::CALLING && Net().Peers().empty()) return Reset();
        if (g_c.phase == Phase::ON)
            DropOut(id, Format(TR("Соревнование отменено: игрока %s больше нет в игре.", "The contest is off: %s left."), Who(id).c_str()));
    }
    void OnPeerResync(uint8_t id) override {
        if (g_c.phase == Phase::ON && g_c.others.count(id))
            DropOut(id, Format(TR("Соревнование отменено: игра игрока %s перезапустилась.", "The contest is off: %s's game restarted."),
                               Who(id).c_str()));
    }
    void OnSessionEnd() override { g_run = {}, g_c = {}, g_resultUntil = 0; }
    void OnGameStarted() override { g_run = {}, g_c = {}, g_resultUntil = 0; }
};
ContestModule g_module;
struct Reg {
    Reg() { core::RegisterModule(&g_module); }
} g_reg;
}  // namespace

std::string Text(std::string& hint) {
    hint.clear();
    if (!Net().Online()) return "";
    if (g_c.phase == Phase::CALLED) {
        hint = ui::AnswerHint(TR("принять", "accept"), TR("отказаться", "decline"));
        return Format(TR("%s вызывает вас на соревнование: %s", "%s challenges you: %s"), Who(g_c.owner).c_str(),
                      KindName(g_c.kind, g_c.variant).c_str());
    }
    // pool: the bet screen takes the other player as its second player once our bet is made (Pool.cpp), a bet made
    // before the answer starts the game alone
    if (g_c.phase == Phase::CALLING)
        return Format(g_c.kind == POOL ? TR("Ждём ответа %s. Ставку сделайте после ответа: партия будет вдвоём.",
                                            "Waiting for %s to answer. Bet after the answer: the game is for two.")
                                       : TR("Ждём ответа %s", "Waiting for %s to answer"),
                      Others().c_str());
    if (g_c.phase == Phase::ON && g_c.kind == POOL && pool::Betting())
        return Format(TR("%s принимает вызов. Сделайте ставку: проигравший отдаст её победителю.",
                         "%s takes the challenge. Make your bet: the loser gives it to the winner."),
                      Who(Other()).c_str());
    if (CanCall() && !SideCallOpen()) {  // with a call to play together it is in that box
        hint = TR("U - вызвать", "U: challenge");
        if (g_run.kind == POOL)
            return Format(TR("Бильярд вдвоём за этим столом: вызвать %s?", "Pool for two at this table: challenge %s?"), Others().c_str());
        return Format(TR("Соревнование: %s. Вызвать %s?", "Contest: %s. Challenge %s?"), KindName(g_run.kind, g_run.variant).c_str(),
                      Others().c_str());
    }
    return "";
}

bool Key(int vk) {
    if (!Net().Online()) return false;
    if (g_c.phase == Phase::CALLED && (vk == 'Y' || vk == 'N')) {
        Answer(vk == 'Y');
        return true;
    }
    if (vk == 'U' && CanCall()) {
        Call();
        return true;
    }
    return false;
}

bool Board(BoardView& out) {
    if (!Net().Online()) return false;
    if (NowMs() < g_resultUntil) return out = g_result, true;
    if (g_c.phase != Phase::ON) return false;
    auto shown = [](const Result& r, bool me) -> std::string {
        if (r.state == DONE) return ValueText(g_c.kind, r);
        if (r.state == WAITING) return TR("не начата", "not started");
        if (MetricOf(g_c.kind) == Metric::TIME && !r.ok) return me ? TR("играете", "playing") : TR("играет", "playing");
        return ValueText(g_c.kind, r);  // the points so far, or the time at the line
    };
    out = {};
    out.title = KindName(g_c.kind, g_c.variant);
    out.rows.push_back({TR("Вы", "You"), shown(g_c.me, true), false, true});
    for (auto& [id, r] : g_c.others) out.rows.push_back({Who(id), shown(r, false)});
    // ahead: all playing (a time only once all are over the line), and one better than each other one
    bool all = g_c.me.state != WAITING && (MetricOf(g_c.kind) != Metric::TIME || g_c.me.ok);
    for (auto& [id, r] : g_c.others) all = all && r.state != WAITING && (MetricOf(g_c.kind) != Metric::TIME || r.ok);
    if (all) {
        std::vector<Ranked> ranked = Ranking();
        if (ranked.size() > 1 && ranked[1].place > 1) {
            size_t at = 0;  // its row: ours first, then the others in the map's order
            if (ranked[0].id != 0xFF) at = 1 + (size_t)std::distance(g_c.others.begin(), g_c.others.find(ranked[0].id));
            out.rows[at].leads = true;
        }
    }
    if (g_c.me.state == WAITING) {  // the 3 minutes to start our game, and how (it was in the chat only)
        uint64_t left = g_c.until > NowMs() ? (g_c.until - NowMs()) / 1000 : 0;
        out.wait = Format(TR("Начните свою игру: осталось %d:%02d", "Start your game: %d:%02d left"), (int)(left / 60), (int)(left % 60));
        out.how = HowTo(g_c.kind, Who(g_c.owner));
    }
    return true;
}

void Preview(int step, int kind) {
    if (Net().Peers().empty() || step < 1 || step > 4) return;
    if (kind <= 0 || kind >= KINDS) kind = BASKET;
    bool time = MetricOf((uint8_t)kind) == Metric::TIME;
    int32_t unit = time ? 10000 : 1;  // a time in ms
    g_resultUntil = 0;
    g_c = {};
    g_c.phase = Phase::ON, g_c.owner = Net().MyId(), g_c.joined = true, g_c.kind = (uint8_t)kind, g_c.variant = 1;
    g_c.until = NowMs() + kStartMs - 19000;
    int32_t v = 12;
    for (auto& [id, peer] : Net().Peers())  // all the others, a point (or ten seconds) apart
        if (Count() < MaxPlayers()) g_c.others[id] = {PLAYING, !time, (v--) * unit, 0};
    if (step >= 2) g_c.me = {PLAYING, !time, 18 * unit, 0};
    if (step >= 3) {  // 3: we win (the best result), 4: we come last
        for (auto& [id, r] : g_c.others) r.state = DONE, r.ok = true;
        int32_t best = time ? 1 : 30, worst = time ? 30 : 1;
        g_c.me = {DONE, true, (step == 3 ? best : worst) * unit, 0};
        Settle();
    }
}

void TestRun(int kind, int32_t value) {
    g_test.kind = kind > 0 && kind < KINDS ? (uint8_t)kind : 0;
    g_test.value = value;
}

bool CanCall() {
    return Net().Online() && g_run.kind && !g_run.bound && g_c.phase == Phase::OFF && NowMs() < g_run.callUntil &&
           !Net().Peers().empty() && !SideLeading();
}

void JointCalled() { g_run.callUntil = 0; }

// The other one is told: left in the contest alone with its run going or done, it kept its board for good, took no
// other challenge, and the host's world never loaded for it (a contest holds the load). So it was with a pool challenge
// taken by one playing its own game, and with a contest's player who joined a third one's activity.
void Drop() {
    if (g_c.phase == Phase::OFF) return;
    LOGI("Contest %u played together instead", g_c.kind);
    Cancel(WHY_TOGETHER, "");
}

// A basketball court's script (BBALL, near its player):
//  * It makes its ball only while the ball's spot is off the screen (NOT IS_POINT_ON_SCREEN), not to show it pop up. A
//    player watching the other one play at the same hoop had no ball until he looked away (03.11: "мяча нету",
//    20 s). In a session the spot counts as off the screen.
//  * Who took a basketball challenge starts the points challenge as soon as the ball is in his hands (the user's word,
//    03.11: the partner did not know he had to press Look Behind). BBALL asks for Look Behind then (IS_BUTTON_PRESSED 0
//    19, its BB_09) and starts BBCHAL; our run of it binds the contest.
int Answer(void* script, uint16_t op) {
    if ((op != 0x00C2 && op != 0x00E1) || Field<uint8_t>(script, 0xDC) || !Named(script, "bball")) return -1;
    if (op == 0x00C2) return 0;
    const auto* p = (const int32_t*)0xA43C78;  // CTheScripts::ScriptParams, as the command read them
    bool start = g_c.phase == Phase::ON && g_c.kind == BASKET && g_c.me.state == WAITING && !g_run.kind && NowMs() < g_c.until;
    if (p[0] != 0 || p[1] != 19 || !start) return -1;
    static uint64_t toldMs = 0;
    if (NowMs() - toldMs > 5000) toldMs = NowMs(), LOGI("Contest: the ball in hand, the points challenge starts by itself");
    return 1;
}

void AfterCommand(void* script, uint16_t op, const uint8_t* ip) {
    if (op != 0x0394 && op != 0x00BC && op != 0x014E) return;  // PLAY_MISSION_PASSED_TUNE, PRINT_NOW, DISPLAY_ONSCREEN_TIMER
    if (!g_run.kind || g_run.finished || !script || !Field<uint8_t>(script, 0xDC)) return;  // our side mission's
    if (op == 0x014E) {  // Blood Ring's clock shown at its GO: its time counts from there
        if (g_run.kind == BLOODRING && !g_run.clockSeen && Named(script, "blood")) g_run.gameStart = GameMs(), g_run.clockSeen = true;
        return;
    }
    if (g_run.kind != TRIATHLON || !Named(script, "tria")) return;
    // its winner's tune, or "Loser!" (RACES_8) at the line: both only when our racer is over it
    if (op == 0x00BC && !(ip && ip[2] == 0x09 && !strncmp((const char*)ip + 3, "RACES_8", 8))) return;
    g_run.finished = true;
    g_run.place = Local(942);
    g_run.value = (int32_t)(GameMs() - (uint32_t)Local(767));
    LOGI("Contest triathlon %d: over the line in %d ms, place %d", g_run.variant, g_run.value, g_run.place);
}

}  // namespace coop::contest

namespace coop {
bool ContestActivity() { return contest::g_run.kind != 0 || contest::g_c.phase != contest::Phase::OFF || pool::Playing(); }
}  // namespace coop
