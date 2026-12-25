#include "pch.hpp"

#include <chrono>

#include "tools/display_name.hpp"

#include "effects.hpp"

void effects::tick()
{
    using namespace std::chrono;
    static long long due{};
    static std::size_t step{};

    const long long now = duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    if (now < due) return;
    due = now + 400;
    ++step;

    peers("", PeerSearch::EVERYONE, [](ENetPeer *peer)
    {
        ::peer *pPeer = static_cast<::peer*>(peer->data);
        if (!pPeer || !pPeer->logged_in || pPeer->netid == 0 || !has_title_125(*pPeer)) return;

        const std::string name = title_name(*pPeer, step);
        const int netid = pPeer->netid;
        peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&name, netid](ENetPeer *viewer)
        {
            send_varlist(viewer, { "OnNameChanged", name }, netid);
        });
    });
}
