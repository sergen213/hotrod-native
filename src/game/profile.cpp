#include "game/profile.h"

#include "game/data.h"

namespace hr::game {

const PartDef* Part::info(const GameData& d) const
{
    return def >= 0 && def < static_cast<int>(d.parts.size()) ? &d.parts[static_cast<std::size_t>(def)] : nullptr;
}

Part Part::make(const GameData& d, int def)
{
    Part p;
    p.def = def;
    const auto& pd = d.parts.at(static_cast<std::size_t>(def));
    setStr(p.id, pd.id);
    p.cur = pd.dura; // the loader sets the DB copy to cur = max
    return p;
}

Car::Car() { setStr(name, "Default Car Name"); }

int Car::findSlotPart(const GameData& d, int slot) const
{
    for (std::size_t i = 0; i < parts.size(); ++i)
        if (const auto* pd = parts[i].info(d); pd && pd->slot == slot) return static_cast<int>(i);
    return -1;
}

void Car::addPart(const GameData& d, const Part& part)
{
    if (const auto* pd = part.info(d)) {
        int i = findSlotPart(d, pd->slot);
        if (i >= 0) parts.erase(parts.begin() + i);
    }
    parts.push_back(part);
}

Car* Profile::currentCar()
{
    if (cars.empty() || currentCarIndex < 0) return nullptr;
    if (static_cast<std::size_t>(currentCarIndex) >= cars.size()) currentCarIndex = 0;
    return &cars[static_cast<std::size_t>(currentCarIndex)];
}

const Car* Profile::currentCar() const
{
    if (cars.empty() || currentCarIndex < 0) return nullptr;
    return static_cast<std::size_t>(currentCarIndex) >= cars.size() ? &cars[0] : &cars[static_cast<std::size_t>(currentCarIndex)];
}

int Profile::carRespect(const GameData& d) const
{
    const Car* c = currentCar();
    if (!c) return 0;
    double sum = 0.0;
    for (const auto& p : c->parts)
        if (const auto* pd = p.info(d)) sum += pd->respect;
    return static_cast<int>(sum); // _ftol truncates toward zero
}

int Profile::totalRespect(const GameData& d) const { return earnedRespect + carRespect(d); }

} // namespace hr::game
