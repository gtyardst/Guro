#include "pch.hpp"

#include "action/quit_to_exit.hpp"
#include "onVariant/ConsoleMessage.hpp"
#include "tools/ban.hpp"

#include "banall.hpp"

void banall(ENetEvent& event, const std::string_view text)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->netid == 0) return;

    const std::string name = pPeer->recent_worlds.back();
    auto world = std::ranges::find(worlds, name, &::world::name);
    if (world == worlds.end()) return;

    /* player biasa hanya di world miliknya sendiri */
    if (pPeer->role == role::PLAYER && world->owner != pPeer->user_id)
    {
        on::ConsoleMessage(event.peer, "`4Kamu hanya bisa /banall di world yang kamu lock sendiri.``");
        return;
    }

    std::vector<ENetPeer*> targets{};
    peers(name, PeerSearch::WORLD, [&](ENetPeer *peer)
    {
        const ::peer *pOthers = static_cast<::peer*>(peer->data);
        if (pOthers->user_id == pPeer->user_id) return;
        if (pOthers->role != role::PLAYER && pOthers->role >= pPeer->role) return; // @note staff kebal
        targets.emplace_back(peer);
    });

    for (ENetPeer *peer : targets)
    {
        ban::add_world(name, static_cast<::peer*>(peer->data)->user_id);
        on::ConsoleMessage(peer, std::format("`4You have been banned from `w{}`` for 1 hour.``", name));

        ENetEvent target{};
        target.peer = peer;
        action::quit_to_exit(target, "", false);
    }
    const std::size_t count = targets.size();
    on::ConsoleMessage(event.peer,
        count == 0  ? std::string("No Players") :
        count <= 10 ? std::format("`2{} Players``", count) :
                      std::format("`4{} Players``", count));
}
