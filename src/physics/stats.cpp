#include "physics/stats.h"

#include <algorithm>
#include <charconv>
#include <vector>

namespace hr::physics {

namespace {
float clamp01(double v) { return static_cast<float>(std::clamp(v, 0.0, 1.0)); }

// getModValue (0x419170) table (time s, mod level), times descending.
constexpr std::array<std::array<double, 2>, 12> kModTable{{{21.95, 0.0}, {20.16, 0.1}, {18.06, 0.2}, {16.31, 0.3},
    {14.49, 0.4}, {13.53, 0.5}, {12.65, 0.6}, {11.84, 0.7}, {10.99, 0.8}, {10.42, 0.9}, {10.0, 0.95}, {9.1, 1.0}}};
constexpr std::array<double, 5> kCarStatsTimes{17.0, 15.0, 13.0, 10.0, 7.0}; // 0x46c5d1..0x46c5ed
} // namespace

Mods Mods::clamped() const
{
    return {clamp01(maxSpd), clamp01(hp), clamp01(gearLo), clamp01(gearHi), clamp01(wTrac), clamp01(sTrac),
        clamp01(clutch)};
}

Mods modsFromParts(std::span<const PartStats> parts, const Tweaks& tweaks, bool engineComplete)
{
    double s[7]{};
    for (const auto& p : parts) {
        const float v[7]{p.maxSpd, p.hp, p.gearLo, p.gearHi, p.wTrac, p.sTrac, p.clutch};
        for (int i = 0; i < 7; ++i) s[i] += v[i];
    }
    s[1] = engineComplete ? s[1] * (1.0 + 0.1 * tweaks.mix) : 0.0;
    s[4] *= 1.0 + 0.1 * tweaks.tire;
    s[5] *= 1.0 + 0.1 * tweaks.shock;
    return {clamp01(s[0]), clamp01(s[1]), clamp01(s[2]), clamp01(s[3]), clamp01(s[4]), clamp01(s[5]), clamp01(s[6])};
}

float modValue(float tf)
{
    const double t = tf;
    if (t >= 21.95) return 0.0f;
    if (t <= 9.1) return 1.0f;
    for (std::size_t i = 1; i < kModTable.size(); ++i) {
        const auto [t1, m1] = kModTable[i];
        if (t1 < t) {
            const auto [t0, m0] = kModTable[i - 1];
            return static_cast<float>(m1 - (m1 - m0) * ((t - t1) / (t0 - t1)));
        }
    }
    return 1.0f;
}

bool parseCarStats(std::string_view ini, CarStatsTable& out)
{
    int row = 0;
    while (!ini.empty() && row < 5) {
        const auto nl = ini.find('\n');
        std::string_view line = ini.substr(0, nl);
        ini = nl == std::string_view::npos ? std::string_view{} : ini.substr(nl + 1);
        if (const auto c = line.find("//"); c != std::string_view::npos) line = line.substr(0, c);
        std::vector<std::string_view> tok;
        for (std::size_t p = 0; p < line.size();) {
            p = line.find_first_not_of(" \t\r", p);
            if (p == std::string_view::npos) break;
            const auto e = std::min(line.find_first_of(" \t\r", p), line.size());
            tok.push_back(line.substr(p, e - p));
            p = e;
        }
        if (tok.size() < 12 || !tok[0].starts_with("CLASS_")) continue;
        // Columns 1,3,5,7,9,11 = Gear0..Gear5 accel; 2,4,..,10 = spd1..5 (overwritten by Car_LoadAccelTable (0x4698b0), unused).
        for (int g = 0; g < 6; ++g) {
            const auto t = tok[1 + 2 * g];
            double v = 0;
            if (std::from_chars(t.data(), t.data() + t.size(), v).ec != std::errc{}) return false;
            out.accel[row][g] = static_cast<float>(v);
        }
        ++row;
    }
    return row == 5;
}

std::array<float, 6> grabCarStats(const CarStatsTable& table, float tf)
{
    const double t = std::clamp(static_cast<double>(tf), 7.0, 17.0);
    std::size_t i = 0;
    while (i < 5 && kCarStatsTimes[i] > t) ++i;
    if (i == 0) return table.accel[0];
    const double f = (kCarStatsTimes[i - 1] - t) / (kCarStatsTimes[i - 1] - kCarStatsTimes[i]);
    std::array<float, 6> r{};
    for (int g = 0; g < 6; ++g) {
        const double a = table.accel[i - 1][g], b = table.accel[i][g];
        r[g] = static_cast<float>(a + (b - a) * f);
    }
    return r;
}

} // namespace hr::physics
