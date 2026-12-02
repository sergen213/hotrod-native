#include "net/race_link.h"

#include <vector>

namespace hr::net {

void RaceLink::loaded() {
    if (sentLoaded_ || !net_) return;
    sentLoaded_ = true;
    net_->sendLoaded();
}

void RaceLink::tick(const physics::VehicleSim& player, double clock, double dt) {
    if (!net_) { peerLost_ = true; return; }
    net_->sendCar(captureCar(player, clock));
    net_->poll();
    std::vector<NetEvent> keep;
    NetEvent e;
    while (net_->nextEvent(e)) {
        using K = NetEvent::Kind;
        switch (e.kind) {
        case K::Loaded: sync_.remoteLoaded(); break;
        case K::Car: remote_.push(e.car); break;
        case K::Finish: sync_.remoteFinish(e.et); break;
        case K::PeerLeft:
        case K::Rejected:
        case K::Disconnected:
            peerLost_ = true;
            keep.push_back(std::move(e));
            break;
        default: keep.push_back(std::move(e)); break; // lobby state, chat, BecameHost: for the lobby
        }
    }
    for (auto& k : keep) net_->defer(std::move(k));
    remote_.advance(dt);
}

void RaceLink::localFinish(double et) {
    if (sync_.localET() > 0) return;
    if (net_) net_->sendFinish(sync_.localFinish(et));
}

void RaceLink::localDisqualified() {
    if (sync_.localET() > 0) return;
    if (net_) net_->sendFinish(sync_.localDisqualified());
}

} // namespace hr::net
