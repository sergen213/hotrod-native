#include "ui/registry.h"

namespace hr::ui {

namespace {
std::map<int, ScreenFactory>& factories()
{
    static std::map<int, ScreenFactory> m;
    return m;
}
} // namespace

void registerScreen(int id, ScreenFactory factory) { factories()[id] = std::move(factory); }

const ScreenFactory* findScreenFactory(int id)
{
    auto it = factories().find(id);
    return it == factories().end() ? nullptr : &it->second;
}

std::vector<int> registeredScreens()
{
    std::vector<int> ids;
    for (const auto& [id, f] : factories()) ids.push_back(id);
    return ids;
}

} // namespace hr::ui
