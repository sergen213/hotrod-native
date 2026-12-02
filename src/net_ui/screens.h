// Multiplayer menu screens (docs/re/screens/multiplayer.md): setup 0x16 host / 0x17 join internet / 0x18 join LAN
// and the lobby 0x19, over hr_net. One NetSession, shared by the four screens, lives across lobby -> race -> lobby.
#pragma once

namespace hr::net_ui {

void registerScreens(); // ui::registerScreen for 0x16..0x19 (call before MenuSystem::build)

} // namespace hr::net_ui
