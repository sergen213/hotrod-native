#include "game/career.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include "physics/stats.h"

namespace hr::game {

namespace {

// MSVC _ftol: truncation toward zero.
int ftol(double v) { return static_cast<int>(v); }

bool isSlot(const Slot& s, std::string_view id) { return s.id == id; }

constexpr int kEventTable[5][4] = {
    {50, 300, 150, 100}, {100, 600, 300, 200}, {200, 1500, 750, 500}, {300, 2550, 1275, 850}, {500, 5000, 2275, 1250}};
// cpGameStats::startDrag (0x4184e0) stack table (race.md §9): stage targets per bracket.
constexpr double kDragTargets[5][3] = {{21.0, 20.0, 19.5}, {17.5, 16.0, 14.5}, {13.0, 12.0, 11.5}, {11.0, 9.8, 9.0}, {9.1, 8.8, 8.5}};
// Race_ResultEvent (0x4229d0) qualify window (min, max).
constexpr double kQualify[5][2] = {{20.0, 22.0}, {15.0, 20.0}, {12.0, 15.0}, {0.0, 12.0}, {0.0, 10.0}};

} // namespace

// ---------------------------------------------------------------- formulas

int newPartPrice(const PartDef& p) { return p.cost; }

int usedPartPrice(const PartDef& p)
{
    double v = static_cast<double>(p.cost) * 0.55;
    return ftol(v < 5.0 ? 5.0 : v);
}

int partSellValue(const PartDef& p, std::uint32_t cur)
{
    double v = static_cast<double>(p.cost); // cur >= max -> full cost (still clamped to >= 5)
    if (cur < p.dura) v = static_cast<double>(cur) / static_cast<double>(p.dura) * (static_cast<double>(p.cost) * 0.75);
    return ftol(v < 5.0 ? 5.0 : v);
}

int installedPartValue(const PartDef& p, std::uint32_t cur)
{
    if (cur >= p.dura) return p.acv;
    return ftol(static_cast<double>(p.acv) * static_cast<double>(cur) / static_cast<double>(p.dura));
}

int carValue(const GameData& d, const Car& c)
{
    int sum = 0;
    for (const auto& p : c.parts)
        if (const auto* pd = p.info(d)) sum += installedPartValue(*pd, p.cur);
    return c.baseValue + sum;
}

int lotPrice(const GameData& d, const Car& c)
{
    int sum = 0;
    for (const auto& p : c.parts)
        if (const auto* pd = p.info(d)) sum += pd->acv;
    return c.baseValue + sum;
}

int eventTable(int bracket, int col)
{
    bracket = std::clamp(bracket, 0, 4);
    if (col < 0) col = 0;
    if (col > 3) return 0;
    return kEventTable[bracket][col];
}

const char* eventTitle(int idx)
{
    static constexpr const char* t[] = {"Hot Rod American Drag Race Tour", "Mighty Motor Mayhem", "War of the Fuel Beasts",
                                        "American Muscle Off", "Top Dog Dash", "Tournament of Torque", "Clash of the Titans",
                                        "Speed Scramble", "Super Drag Saturday", "Power Blast Raceday", "Speedin' Showcase",
                                        "HorsePower Heaven", "Quarter Mile Showdown", "Street Rod Spectacular"};
    return t[(idx < 0 || idx > 13) ? 0 : idx];
}

const char* bracketLabel(int b)
{
    static constexpr const char* t[] = {"20-22 sec.", "15-20 sec.", "12-15 sec.", "sub 12 sec.", "sub 10 sec."};
    return t[std::clamp(b, 0, 4)];
}

const char* handlingLabel(double r)
{
    if (r > 0.9) return "Excellent";
    if (r > 0.7) return "Good";
    if (r > 0.3) return "Fair";
    return "Poor";
}

int respectLevelFor(int t)
{
    if (t < 20) return 0;
    if (t < 35) return 1;
    if (t < 55) return 2;
    if (t < 70) return 3;
    return 4;
}

int dragPlacement(int cur, const std::array<int, 4>& w)
{
    if (cur == 0) return 1; // qualifying not run yet: 1st, before the qualified check (dragstrip reference)
    if (!w[0]) return -1;
    const bool s1 = w[1] != 0, s2 = w[2] != 0, s3 = w[3] != 0;
    switch (cur) {
    case 1: return 1;
    case 2: return s1 ? 1 : 3;
    case 3: return (s1 && s2) ? 1 : ((s1 || s2) ? 3 : 5);
    case 4: return (s1 && s2) ? (s3 ? 1 : 2) : ((s1 || s2) ? 4 - s3 : 6 - s3);
    default: return 0;
    }
}

bool qualifies(int bracket, double et)
{
    const auto& q = kQualify[std::clamp(bracket, 0, 4)];
    return !(et > q[1] || et < q[0]);
}

Calendar calendarOf(std::uint32_t h)
{
    Calendar c;
    c.week = h / 36;
    std::uint32_t r = h % 36;
    if (r < 8) c.day = 0, c.hour = r;
    else if (r < 28) c.day = (r - 8) / 4 + 1, c.hour = (r - 8) % 4;
    else c.day = 6, c.hour = r - 28;
    return c;
}

const char* statusName(Status s)
{
    switch (s) {
    case Status::Ok: return "ok";
    case Status::NoMoney: return "no_money";
    case Status::NoCar: return "no_car";
    case Status::BadIndex: return "bad_index";
    case Status::AlreadySold: return "already_sold";
    case Status::NotAllowed: return "not_allowed";
    case Status::NeedCustomPaint: return "need_custom_paint";
    case Status::NoEvent: return "no_event";
    }
    return "?";
}

// ---------------------------------------------------------------- profile

void Career::resetCarStats(Car& c)
{
    c.bestET = 100.0;
    c.bestMPH = 0.0;
    c.gloss = 0;
    c.decal = 0;
    const float k = 0.1f;
    c.rgb[0] = static_cast<float>(static_cast<float>(rng_.rand() % 11) * k);
    c.rgb[1] = static_cast<float>(static_cast<float>(rng_.rand() % 11) * k);
    int b = rng_.rand();
    c.tweak = {0.0, 0.0, 0.0};
    c.rgb[2] = static_cast<float>(static_cast<float>(b % 11) * k);
    c.baseValue = rng_.rand() % 2001;
}

void Career::constructCar(Car& c)
{
    c = Car{};
    resetCarStats(c);
    // Name-clear loop after cpCarStats::resetStats (0x406070) zeroes +0x0c..+0x5b: ini, name, +0x48, +0x4c, bestET, bestMPH (save.md).
    c.ini.fill('\0');
    c.name.fill('\0');
    c.hoursWorked = 0;
    c.unknown4c = 0;
    c.bestET = 0.0;
    c.bestMPH = 0.0;
    setStr(c.name, "Default Car Name");
}

int Career::pickPart(int slot, int level)
{
    if (slot < 0) return -1;
    const auto& list = d_.slots[static_cast<std::size_t>(slot)].parts;
    std::size_t n = list.size();
    if (level <= 0) level = 0x29a;
    n = std::min<std::size_t>(n, static_cast<std::size_t>(level));
    if (n == 0) return -1;
    return list[static_cast<std::uint32_t>(rng_.rand()) % n];
}

int Career::pickSlot(Category cat)
{
    const auto n = static_cast<std::uint32_t>(d_.slots.size());
    for (;;) {
        const auto s = static_cast<std::uint32_t>(rng_.rand()) % n;
        const Slot& sl = d_.slots[s];
        if (isSlot(sl, "BODY_00") || isSlot(sl, "BODY_04")) continue;
        if (sl.category == cat) return static_cast<int>(s);
    }
}

void Career::addPart(Car& c, const Part& part) { c.addPart(d_, part); }

void Career::buildRandomParts(Car& c, int level)
{
    if (level < 0) level = 0;
    c.parts.clear();
    for (int s = 0; s < static_cast<int>(d_.slots.size()); ++s) {
        const Slot& sl = d_.slots[static_cast<std::size_t>(s)];
        if (isSlot(sl, "BODY_00") || isSlot(sl, "BODY_04")) continue;
        if (sl.needed == 0) {
            if (sl.category != Category::Body) continue;
            if (rng_.rand() % 4 == 0) continue;
        }
        int def = pickPart(s, level);
        if (def < 0) continue;
        Part p = Part::make(d_, def);
        p.cur = static_cast<std::uint32_t>(rng_.rand()) % d_.parts[static_cast<std::size_t>(def)].dura + 1; // Part_RandomizeDurability (0x45e150)
        addPart(c, p);
    }
}

void Career::newProfile(std::string_view name)
{
    // Profile_Create (0x45e530) (the lot car objects are reused, as in the original)
    setStr(p_.playerName, name);
    p_.respectLevel = 1;
    p_.money = 10000;
    p_.bestET = 100.0f;
    p_.earnedRespect = 0;
    p_.raceWins = p_.raceLosses = 0;
    p_.currentCarIndex = -1;
    p_.hours = 0;
    p_.lifetimeEarnings = 0;
    p_.placeCounts = {};
    p_.covers = 0;
    p_.respectMilestone = 0;
    p_.voiceTipPlayed = {};
    p_.cars.clear();
    p_.shelf.clear();
    p_.events.clear();
    weeklyRefresh();
    generateEvent();
    p_.racerWins = {};
    p_.penaltyTier = 1;
    std::string up(name.substr(0, std::min<std::size_t>(name.size(), 255)));
    for (auto& ch : up) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    // shortcut: the "_%i" suffix for an existing covers dir is applied by hr::save::ProfileManager (filesystem).
    p_.coversDir.fill('\0');
    setStr(p_.coversDir, "covers\\" + up);

    // ProfileMenu_CommitName (0x44c400)
    p_.money = 5000;
    p_.earnedRespect = 0;
    auto bonus = [&](const char* nm, const char* ini) {
        Car c;
        constructCar(c);
        setStr(c.name, nm);
        buildRandomParts(c, 1);
        c.bestET = 100.0;
        setStr(c.ini, ini);
        p_.cars.push_back(c); // Career_AddCar (0x460620)
        p_.currentCarIndex = static_cast<int>(p_.cars.size()) - 1;
    };
    const std::string n(name);
    if (std::strncmp(n.c_str(), "MOISDNE", 8) == 0) {
        p_.earnedRespect = 80;
        p_.money = 200000;
        for (std::size_t i = 0; i < d_.cars.size(); ++i) {
            Car c;
            constructCar(c);
            char buf[32];
            if (i < 26) std::snprintf(buf, sizeof buf, "Cheat Car %c", static_cast<char>('A' + i));
            else std::snprintf(buf, sizeof buf, "Cheat Car %c%c", static_cast<char>(i + 0x27), static_cast<char>(i + 0x27));
            setStr(c.name, buf);
            buildRandomParts(c, 1);
            c.bestET = 100.0;
            setStr(c.ini, d_.cars[i].ini);
            if (d_.cars[i].ini == "CarS.ini" || d_.cars[i].ini == "CarR.ini") continue;
            p_.cars.push_back(c);
            p_.currentCarIndex = static_cast<int>(p_.cars.size()) - 1;
        }
    } else if (std::strncmp(n.c_str(), "SheBeast", 8) == 0) {
        bonus("She-mobile", "CarS.ini");
    } else if (std::strncmp(n.c_str(), "Reptomicus", 10) == 0) {
        bonus("Reptomicar", "CarR.ini");
    } else if (std::strncmp(n.c_str(), "Invader", 7) == 0) {
        bonus("Invadester", "CarI.ini");
    } else if (std::strncmp(n.c_str(), "Brain", 5) == 0) {
        bonus("Super Brain", "CarB.ini");
    } else if (std::strncmp(n.c_str(), "Unlocked", 8) == 0) { // port cheat: every map location, $1,000,000
        p_.money = 1000000;
        p_.earnedRespect = 100;
        p_.respectMilestone = 4; // Profile_AddRespect (0x463e90) tier for total respect > 80
        updateRespectLevel();
    }
}

void Career::afterLoad()
{
    if (p_.penaltyTier > p_.respectLevel) p_.penaltyTier = p_.respectLevel;
}

// ---------------------------------------------------------------- calendar

void Career::advanceTime(std::uint32_t dh)
{
    const std::uint32_t old = p_.hours;
    p_.hours = old + (dh & 0xffffu);
    const std::uint32_t w0 = old / 36, w1 = p_.hours / 36;
    if (w0 == w1) return;
    weeklyRefresh();
    for (std::uint32_t i = w0; i < w1; ++i) generateEvent();
}

void Career::weeklyRefresh()
{
    p_.lotSold = {};
    p_.usedSold = {};
    const auto n = static_cast<std::uint32_t>(d_.cars.size());
    for (int i = 0; i < kLotCars; ++i) {
        Car& car = p_.lot[static_cast<std::size_t>(i)];
        p_.lotImage[static_cast<std::size_t>(i)] = static_cast<std::uint16_t>(rng_.rand() % 17);
        std::uint32_t g = static_cast<std::uint32_t>(rng_.rand()) % n;
        if (!p_.currentCar() && n >= 10) {
            while (d_.isSpecialCar(static_cast<int>(g))) g = static_cast<std::uint32_t>(rng_.rand()) % n;
            for (int j = 0; j < i; ++j)
                if (g == p_.lot[static_cast<std::size_t>(j)].gencar) g = static_cast<std::uint32_t>(rng_.rand()) % n;
        }
        car.gencar = g;
        setStr(car.ini, d_.cars[g].ini);
        buildRandomParts(car, 1);
        resetCarStats(car);
    }
    p_.usedParts.clear();
    for (int round = 0; round < 5; ++round) {
        for (Category cat : {Category::Body, Category::Chassis, Category::Engine}) {
            int def = pickPart(pickSlot(cat), 0);
            for (const auto& existing : p_.usedParts)
                if (def >= 0 && existing.def >= 0 && d_.parts[static_cast<std::size_t>(def)].id == d_.parts[static_cast<std::size_t>(existing.def)].id)
                    def = pickPart(pickSlot(cat), 0);
            Part p = Part::make(d_, def);
            p.cur = static_cast<std::uint32_t>(rng_.rand()) % d_.parts[static_cast<std::size_t>(def)].dura + 1;
            p_.usedParts.push_back(p);
        }
    }
}

void Career::pruneEvents()
{
    std::size_t i = 1;
    while (i < p_.events.size()) {
        if (p_.events[i - 1].week < p_.events[i].week) {
            ++i;
        } else {
            p_.events.erase(p_.events.begin() + static_cast<std::ptrdiff_t>(i));
            i = 1;
        }
    }
}

void Career::generateEvent()
{
    const std::uint32_t cur = calendarOf(p_.hours).week;
    pruneEvents();
    const std::uint32_t last = p_.events.empty() ? cur : p_.events.back().week;
    if (last > cur + 10) return;
    Event e;
    const std::uint32_t u = last % 48;
    if (u < 20 && u > 12) {
        e.week = last - u + 20;
        e.title = 0;
    } else {
        e.week = static_cast<std::uint32_t>(rng_.rand() % 3 + 1) + last;
        e.title = static_cast<std::uint16_t>(rng_.rand() % 13 + 1);
    }
    p_.events.push_back(e);
}

int Career::eventIndexForWeek(std::uint32_t week) const
{
    for (std::size_t i = 0; i < p_.events.size(); ++i)
        if (p_.events[i].week == week) return static_cast<int>(i);
    return -1;
}

bool Career::isRaceDay() const
{
    if (eventIndexForWeek(calendarOf(p_.hours).week) < 0) return false;
    const std::uint32_t r = p_.hours % 36;
    return r == 28 || r == 29;
}

bool Career::skipToRaceDay()
{
    pruneEvents();
    const std::uint32_t h = p_.hours;
    std::uint32_t w = calendarOf(h + 4).week;
    auto firstFrom = [&](std::uint32_t from, std::uint32_t fallback) {
        for (const auto& e : p_.events)
            if (from <= e.week) return e.week;
        return fallback;
    };
    std::uint32_t target = firstFrom(w, w + 1);
    int t = static_cast<int>(target * 36 + 28);
    if (t < static_cast<int>(h)) return false;
    if (t - static_cast<int>(h) < 1) {
        t = static_cast<int>(firstFrom(w + 1, target) * 36 + 28);
        if (t < static_cast<int>(h)) return false;
    }
    advanceTime(static_cast<std::uint32_t>(t - static_cast<int>(h)));
    return true;
}

// ---------------------------------------------------------------- money / respect

void Career::addMoney(int delta)
{
    if (delta > 0) p_.lifetimeEarnings += delta;
    p_.money += delta;
}

bool Career::addRespect(int add)
{
    if (add < 0) return false;
    p_.earnedRespect += add;
    const int t = p_.totalRespect(d_);
    auto& m = p_.respectMilestone;
    if (t > 80 && m < 4) return m = 4, true;
    if (t > 60 && m < 3) return m = 3, true;
    if (t > 40 && m < 2) return m = 2, true;
    if (t > 20 && m == 0) return m = 1, true;
    return false;
}

int Career::updateRespectLevel() { return p_.respectLevel = respectLevelFor(p_.totalRespect(d_)); }

// ---------------------------------------------------------------- shops / garage

namespace {
// Career_BuyPart (0x460f40) / Career_BuyLotCar (0x4609d0) core: fail when money < price or price < 0.
bool spend(Profile& p, int price)
{
    if (p.money < price || price < 0) return false;
    p.money -= price;
    return true;
}
} // namespace

Status Career::buyPart(int def)
{
    if (def < 0 || def >= static_cast<int>(d_.parts.size())) return Status::BadIndex;
    if (!spend(p_, newPartPrice(d_.parts[static_cast<std::size_t>(def)]))) return Status::NoMoney;
    shelfPush(Part::make(d_, def));
    return Status::Ok;
}

Status Career::buyUsedPart(int i)
{
    if (i < 0 || i >= static_cast<int>(p_.usedParts.size()) || i >= kUsedParts) return Status::BadIndex;
    if (p_.usedSold[static_cast<std::size_t>(i)]) return Status::AlreadySold;
    const Part& part = p_.usedParts[static_cast<std::size_t>(i)];
    const PartDef* pd = part.info(d_);
    if (!pd) return Status::BadIndex;
    const int price = usedPartPrice(*pd);
    if (static_cast<std::uint32_t>(price) > static_cast<std::uint32_t>(p_.money)) return Status::NoMoney; // UI check
    if (spend(p_, price)) shelfPush(part);
    p_.usedSold[static_cast<std::size_t>(i)] = 1; // 0x44f7d2: set regardless of Career_BuyPart (0x460f40)'s result
    return Status::Ok;
}

Status Career::sellShelfPart(int i)
{
    if (i < 0 || i >= static_cast<int>(p_.shelf.size())) return Status::BadIndex;
    const Part& part = p_.shelf[static_cast<std::size_t>(i)];
    if (const auto* pd = part.info(d_)) p_.money += partSellValue(*pd, part.cur);
    p_.shelf.erase(p_.shelf.begin() + i);
    return Status::Ok;
}

Status Career::installShelfPart(int i)
{
    if (i < 0 || i >= static_cast<int>(p_.shelf.size())) return Status::BadIndex;
    if (!p_.currentCar()) return Status::NoCar;
    const Part part = p_.shelf[static_cast<std::size_t>(i)];
    const PartDef* pd = part.info(d_);
    const int hrs = pd ? ftol(pd->install) : 0;
    advanceTime(static_cast<std::uint32_t>(hrs));
    Car& car = *p_.currentCar();
    car.hoursWorked += static_cast<std::uint32_t>(hrs);
    std::optional<Part> old;
    if (pd) {
        int k = car.findSlotPart(d_, pd->slot);
        if (k >= 0) {
            old = car.parts[static_cast<std::size_t>(k)];
            car.parts.erase(car.parts.begin() + k);
        }
    }
    car.parts.push_back(part);
    p_.shelf.erase(p_.shelf.begin() + i);
    if (old && old->idStr() != "NONE") shelfPush(*old);
    return Status::Ok;
}

Status Career::uninstallSlot(int slot)
{
    if (slot < 0 || slot >= static_cast<int>(d_.slots.size())) return Status::BadIndex;
    Car* car = p_.currentCar();
    if (!car) return Status::NoCar;
    const Slot& sl = d_.slots[static_cast<std::size_t>(slot)];
    if (isSlot(sl, "BODY_00") || isSlot(sl, "BODY_04")) return Status::NotAllowed;
    int k = car->findSlotPart(d_, slot);
    if (k < 0) return Status::BadIndex;
    Part old = car->parts[static_cast<std::size_t>(k)];
    car->parts.erase(car->parts.begin() + k);
    if (old.idStr() != "NONE") shelfPush(old);
    return Status::Ok;
}

Status Career::buyLotCar(int i, std::string_view name)
{
    if (i < 0 || i >= kLotCars) return Status::BadIndex;
    if (p_.lotSold[static_cast<std::size_t>(i)]) return Status::AlreadySold;
    Car& lot = p_.lot[static_cast<std::size_t>(i)];
    if (static_cast<std::uint32_t>(lotPrice(d_, lot)) > static_cast<std::uint32_t>(p_.money)) return Status::NoMoney; // Shopper_OnClickCarLot+0x3c2 0x44ddb2
    setStr(lot.name, name.empty() ? std::string_view("Default Car Name") : name);
    lot.bestET = 100.0;
    const int price = lotPrice(d_, lot);
    if (spend(p_, price)) p_.cars.push_back(lot); // Career_BuyLotCar (0x4609d0) does not select the car
    p_.lotSold[static_cast<std::size_t>(i)] = 1;
    return Status::Ok;
}

Status Career::sellCurrentCar()
{
    if (p_.currentCarIndex < 0 || p_.cars.empty()) return Status::NoCar;
    const auto idx = static_cast<std::size_t>(p_.currentCarIndex);
    if (idx >= p_.cars.size()) return Status::NoCar;
    p_.money += carValue(d_, p_.cars[idx]);
    p_.cars.erase(p_.cars.begin() + static_cast<std::ptrdiff_t>(idx));
    if (p_.cars.size() <= static_cast<std::uint32_t>(p_.currentCarIndex)) --p_.currentCarIndex;
    return Status::Ok;
}

void Career::loseCurrentCar()
{
    if (p_.currentCarIndex < 0 || p_.cars.empty()) return;
    const auto idx = static_cast<std::size_t>(p_.currentCarIndex);
    if (idx >= p_.cars.size()) return;
    p_.cars.erase(p_.cars.begin() + static_cast<std::ptrdiff_t>(idx));
    if (p_.cars.size() <= static_cast<std::uint32_t>(p_.currentCarIndex)) --p_.currentCarIndex;
}

void Career::nextCar()
{
    const auto n = static_cast<std::uint32_t>(p_.cars.size());
    const auto next = static_cast<std::uint32_t>(p_.currentCarIndex + 1);
    if (next < n) p_.currentCarIndex = static_cast<int>(next);
    else if (n) p_.currentCarIndex = 0;
}

void Career::prevCar()
{
    if (p_.currentCarIndex > 0) --p_.currentCarIndex;
    else if (!p_.cars.empty()) p_.currentCarIndex = static_cast<int>(p_.cars.size()) - 1;
}

void Career::enterGarage()
{
    if (!p_.cars.empty() && p_.currentCarIndex < 0) p_.currentCarIndex = 0;
}

bool Career::raceable(const Car& c) const
{
    if (d_.slots.empty()) return false;
    for (int s = 0; s < static_cast<int>(d_.slots.size()); ++s) {
        const int k = c.findSlotPart(d_, s);
        const bool needed = d_.slots[static_cast<std::size_t>(s)].needed != 0;
        if (k < 0) {
            if (needed) return false;
        } else if (needed && c.parts[static_cast<std::size_t>(k)].cur == 0) {
            return false;
        }
    }
    return true;
}

Status Career::paintCar(int gloss, bool decal, std::string_view decalName, std::array<float, 3> rgb)
{
    if (gloss < 1 || gloss > 3) return Status::BadIndex;
    if (!p_.currentCar()) return Status::NoCar;
    static constexpr const char* paints[] = {"B_Paint_00", "B_Paint_01", "B_Paint_02"};
    const int paintDef = d_.findPart(paints[gloss - 1]);
    const int decalDef = d_.findPart("B_Decal_00");
    if (paintDef < 0 || (decal && decalDef < 0)) return Status::BadIndex;
    const auto& pp = d_.parts[static_cast<std::size_t>(paintDef)];
    int cost = pp.cost, hours = ftol(pp.install);
    if (decal) {
        cost += d_.parts[static_cast<std::size_t>(decalDef)].cost;
        hours += ftol(d_.parts[static_cast<std::size_t>(decalDef)].install);
    }
    if (static_cast<std::uint32_t>(p_.money) < static_cast<std::uint32_t>(cost)) return Status::NoMoney;
    p_.money -= cost;
    advanceTime(static_cast<std::uint32_t>(hours));
    Car& c = *p_.currentCar();
    c.rgb = rgb;
    c.gloss = static_cast<std::uint16_t>(gloss);
    c.decal = decal ? 1u : 0u;
    char buf[160];
    std::snprintf(buf, sizeof buf, "%s", decal ? std::string(decalName).c_str() : "NONE");
    for (std::size_t i = 0; buf[i] && i < c.decalName.size(); ++i) c.decalName[i] = buf[i]; // sprintf: tail bytes stale
    c.decalName[std::min(std::strlen(buf), c.decalName.size() - 1)] = '\0';
    addPart(c, Part::make(d_, paintDef));
    if (decal) addPart(c, Part::make(d_, decalDef));
    return Status::Ok;
}

// ---------------------------------------------------------------- drag events

Status Career::registerEvent(int ev, int bracket)
{
    if (ev < 0 || ev >= static_cast<int>(p_.events.size())) return Status::NoEvent;
    if (bracket < 0 || bracket > 4) return Status::BadIndex;
    Event& e = p_.events[static_cast<std::size_t>(ev)];
    if (e.registered) return Status::NotAllowed;
    if (bracket == 4) { // Shopper_OnHoverTourRegister (0x451160): Hot Rod Tour needs Custom/Deluxe paint
        const Car* c = p_.currentCar();
        if (!c) return Status::NoCar;
        if (c->gloss < 2) return Status::NeedCustomPaint;
    }
    const int fee = eventTable(bracket, 0);
    const Calendar cal = calendarOf(p_.hours);
    const int check = (e.week == cal.week && cal.day > 5) ? 2 * fee : fee;
    if (p_.money < check) return Status::NoMoney;
    p_.money -= fee; // late registration needs double the cash but costs the normal fee
    e.registered = 1;
    e.bracket = static_cast<std::uint32_t>(bracket);
    return Status::Ok;
}

void Career::startDrag(int bracket)
{
    drag_ = Drag{};
    drag_.bracket = std::clamp(bracket, 0, 4);
    rng_.rand(); // two discarded rand() calls cpGameStats::startDrag+0x45 @0x418525
    rng_.rand();
    for (int i = 0; i < 3; ++i) drag_.target[static_cast<std::size_t>(i + 1)] = kDragTargets[drag_.bracket][i];
}

RandomCar Career::randomCar(float time)
{
    RandomCar c;
    const auto n = static_cast<std::uint32_t>(d_.cars.size());
    std::uint32_t g = static_cast<std::uint32_t>(rng_.rand()) % n;
    while (d_.isSpecialCar(static_cast<int>(g))) g = static_cast<std::uint32_t>(rng_.rand()) % n;
    c.gencar = static_cast<int>(g);
    c.ini = d_.cars[g].ini;
    c.tires = rng_.rand() & 7;
    for (auto& ch : c.rgb) ch = static_cast<float>(static_cast<double>(rng_.rand() % 101) * static_cast<double>(0.01f));
    c.gloss = static_cast<std::uint16_t>(rng_.rand() % 3 + 1);
    c.decal = rng_.rand() & 1;
    if (c.decal) {
        const auto* list = d_.decalsFor(d_.cars[g].cmx);
        if (!list || list->empty()) {
            c.decal = 0;
        } else {
            // shortcut: list order = case-insensitive name order; the exe walks its hashmap chain [INFERENCE].
            c.decalName = (*list)[static_cast<std::uint32_t>(rng_.rand()) % list->size()];
        }
    }
    c.time = time;
    c.mod = physics::modValue(time); // Race_SetCarRecordTimeAndMods (0x418fb0)
    return c;
}

RandomCar Career::dragOpponent()
{
    const int stage = drag_.cur;
    const float target = static_cast<float>(drag_.target[static_cast<std::size_t>(stage == 0 ? 1 : std::min(stage, 3))]);
    raceType_ = stage == 0 ? RaceType::DragQualify : RaceType::DragStage;
    const float a = static_cast<float>(static_cast<double>(target) + static_cast<double>(0.1f));
    const int k = rng_.rand() % 50;
    const float t = static_cast<float>(static_cast<double>(a) - static_cast<double>(k) * static_cast<double>(0.01f));
    int nitro = rng_.rand() & 1;
    if (t < 16.0f) nitro = 1;
    RandomCar c = randomCar(t);
    c.nitro = nitro;
    return c;
}

void Career::applyDragResult(const RaceResult& r)
{
    if (drag_.cur >= 4) return;
    const auto cur = static_cast<std::size_t>(drag_.cur);
    const bool won = r.outcome == Outcome::Win;
    drag_.et[cur] = r.playerET;
    if (raceType_ == RaceType::DragQualify) {
        if (won) {
            drag_.won[cur] = 1;
            ++drag_.cur;
        } else {
            drag_.cur = 4;
        }
    } else {
        drag_.won[cur] = won ? 1 : 0;
        ++drag_.cur;
    }
    const Car* c = p_.currentCar();
    if (!c || !raceable(*c)) drag_.cur = 4;
}

int Career::finishDrag(int ev)
{
    const int place = dragPlace();
    if (place > 0 && ev >= 0 && ev < static_cast<int>(p_.events.size())) {
        Event& e = p_.events[static_cast<std::size_t>(ev)];
        e.place = static_cast<std::uint16_t>(place);
        if (place <= 3) ++p_.placeCounts[static_cast<std::size_t>(place - 1)];
        addMoney(eventTable(static_cast<int>(e.bracket), place));
    }
    advanceTime(8); // Career_AdvanceTime8hToGarage (0x43a980)
    raceType_ = RaceType::None;
    return place;
}

// ---------------------------------------------------------------- street racing

int Career::stakeFor(int racer) const
{
    const auto& r = d_.racers.at(static_cast<std::size_t>(racer));
    return p_.racerWins[static_cast<std::size_t>(racer)] > 9 ? r.lowbet : r.bet;
}

int Career::junkPartPick(int limit, Part& out)
{
    const auto n = static_cast<std::uint32_t>(d_.parts.size());
    if (n == 0) return -1;
    if (limit == 0) limit = 0xa2c2a;
    auto excluded = [&](const PartDef& p) {
        static constexpr std::string_view ex[] = {"BODY_00", "BODY_04", "BODY_05", "BODY_06", "ENGINE_00", "ENGINE_03", "ENGINE_17"};
        return std::ranges::find(ex, p.slotId) != std::end(ex) || (limit > 800 && static_cast<std::uint32_t>(p.cost) <= 199);
    };
    int def = static_cast<int>(static_cast<std::uint32_t>(rng_.rand()) % n);
    while (excluded(d_.parts[static_cast<std::size_t>(def)])) def = static_cast<int>(static_cast<std::uint32_t>(rng_.rand()) % n);
    const auto& pd = d_.parts[static_cast<std::size_t>(def)];
    const int q = static_cast<int>((static_cast<std::uint32_t>(pd.cost) * 3u) >> 2);
    int m = static_cast<int>(pd.dura);
    if (limit < q) {
        m = static_cast<int>(pd.dura) * limit / q;
        if (m < 2) m = 2;
    }
    out = Part::make(d_, def);
    out.cur = static_cast<std::uint32_t>(rng_.rand() % (m - 1) + 1);
    return def;
}

RacersScreen Career::openRacers(int location)
{
    RacersScreen s;
    s.unknown394 = rng_.rand() % 10;
    s.location = std::clamp(location, 0, 4);
    std::vector<int> list{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
    for (auto& slot : s.slots) {
        const auto k = static_cast<std::size_t>(rng_.rand()) % list.size();
        slot = list[k];
        list.erase(list.begin() + static_cast<std::ptrdiff_t>(k));
    }
    s.partBetSlot = rng_.rand() % 6;
    junkPartPick(2 * stakeFor(s.racerIndex(s.partBetSlot)), s.partBet);
    return s;
}

Status Career::startStreetRace(const RacersScreen& screen, int sel, bool pinkSlip)
{
    if (sel < 0 || sel > 5) return Status::BadIndex;
    if (!p_.currentCar()) return Status::NoCar;
    const int idx = screen.racerIndex(sel);
    const int stake = stakeFor(idx);
    if (!pinkSlip && p_.money < stake) return Status::NoMoney; // UI guard
    street_ = Street{};
    street_.racer = idx;
    street_.stake = stake;
    street_.pinkSlip = pinkSlip;
    if (!pinkSlip) p_.money -= stake;
    if (sel == screen.partBetSlot) {
        street_.partBetActive = true;
        street_.wagered = screen.partBet;
    }
    raceType_ = RaceType::Street;
    advanceTime(2); // LastMinute_StartRace (0x440280) for race types other than 6/7
    return Status::Ok;
}

void Career::applyStreetResult(const RaceResult& r)
{
    if (street_.racer < 0) return;
    const auto idx = static_cast<std::size_t>(street_.racer);
    const int stake = stakeFor(street_.racer); // before this race's win is counted
    street_.delta = 0;
    switch (r.outcome) {
    case Outcome::Win:
        if (!street_.pinkSlip) p_.money += stake;
        if (!street_.partBetActive) addMoney(stake);
        else shelfPush(street_.wagered);
        street_.partBetActive = false;
        street_.delta = stake;
        addRespect(p_.racerWins[idx] == 0 ? 2 : 0);
        ++p_.raceWins;
        ++p_.racerWins[idx];
        break;
    case Outcome::Lose:
    case Outcome::Breakdown:
    case Outcome::Foul: // Race_ProcessResults (0x423160) type 2 rewrites state 4 (jump start / lane) and 0 (quit) to 2 before the stats
    case Outcome::None:
        if (!street_.pinkSlip) {
            street_.delta = -stake;
            ++p_.raceLosses;
        } else {
            loseCurrentCar();
        }
        break;
    case Outcome::Collision: {
        static constexpr int pen[] = {-40, -90, -150, -300, -900};
        street_.delta = (p_.penaltyTier >= 1 && p_.penaltyTier <= 4) ? pen[p_.penaltyTier] : pen[0];
        p_.money += stake + street_.delta;
        break;
    }
    }
    street_.racer = -1;
}

// ---------------------------------------------------------------- race helpers

QuickRaceSetup Career::quickRace()
{
    QuickRaceSetup q;
    q.location = rng_.rand() % 6;
    q.time = static_cast<float>(rng_.rand() % 5 + 12.5);
    q.player = randomCar(q.time);
    q.player.nitro = 1;
    q.opponent = randomCar(q.time);
    q.opponent.nitro = 1;
    raceType_ = RaceType::QuickRace;
    return q;
}

bool Career::wearTick(Car& c)
{
    const double tire = c.tweak[0], mix = c.tweak[1], shock = c.tweak[2];
    for (int s = 0; s < static_cast<int>(d_.slots.size()); ++s) {
        const Slot& sl = d_.slots[static_cast<std::size_t>(s)];
        int n = 100, a = 1;
        if (sl.category == Category::Body) continue;
        if (sl.category == Category::Engine) {
            if (isSlot(sl, "ENGINE_00") || isSlot(sl, "ENGINE_01") || isSlot(sl, "ENGINE_02")) {
                n = 100 - ftol(mix * 60.0);
                a = 1 - ftol(mix * -5.0);
            }
        } else {
            if (isSlot(sl, "CHASSIS_03")) n = 100 - ftol(tire * 30.0);
            n += ftol(shock * -30.0);
        }
        if (rng_.rand() % n != 1) continue;
        const int k = c.findSlotPart(d_, s);
        if (k < 0) return false; // needed slot without a part asserts in the original
        auto& part = c.parts[static_cast<std::size_t>(k)];
        const std::uint32_t amount = static_cast<std::uint32_t>((rng_.rand() & 1) + a) & 0xffffu;
        if (amount < part.cur) {
            part.cur -= amount;
            return false;
        }
        part.cur = 0;
        return true;
    }
    return false;
}

bool Career::heartbeat(Car& c, double now)
{
    if (!(c.bestET <= 90.0)) return false;
    const double delta = now - c.wearLastTime;
    c.wearLastTime = now;
    c.wearAcc += delta;
    if (c.wearAcc < 1.0) return false;
    c.wearAcc = 0.0;
    return wearTick(c);
}

void Career::recordCarTime(Car& c, double et)
{
    if (!(et > 0.0)) return;
    if (et < c.bestET) c.bestET = et;
    if (c.bestET < 6.0) c.bestET = 90.0;
}

void Career::recordCarMph(Car& c, double mph)
{
    if (c.bestMPH < mph) c.bestMPH = mph;
}

bool Career::recordProfileTime(float et)
{
    if (et < p_.bestET) {
        p_.bestET = et;
        return true;
    }
    return false;
}

bool Career::awardCover()
{
    if (p_.covers >= 10) return false;
    ++p_.covers;
    return true;
}

void Career::applyRaceResult(const RaceResult& r)
{
    // Race_ResultEvent (0x4229d0) ev 1 (player crossed FINISH): profile best (not quick race; asserts ET > 6) and car time.
    if (r.playerET > 6.0 && r.outcome != Outcome::Foul && r.outcome != Outcome::Collision && raceType_ != RaceType::QuickRace) {
        recordProfileTime(static_cast<float>(r.playerET));
        if (Car* c = p_.currentCar()) recordCarTime(*c, r.playerET);
    }
    switch (raceType_) {
    case RaceType::Street: applyStreetResult(r); raceType_ = RaceType::None; break;
    case RaceType::DragQualify:
    case RaceType::DragStage: applyDragResult(r); break;
    default: raceType_ = RaceType::None; break;
    }
}

} // namespace hr::game
