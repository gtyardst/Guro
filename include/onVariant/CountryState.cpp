#include "pch.hpp"

#include "tools/display_name.hpp"

#include "CountryState.hpp"

void on::CountryState(ENetEvent& event) 
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    
    const std::string state = std::format("{}{}", pPeer->country, has_title_125(*pPeer) ? "|maxLevel" : "");
    const int netid = pPeer->netid;
    if (netid == 0) return;
    peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&state, netid](ENetPeer *viewer)
    {
        /* @todo add |showGuild when we add guild system */
        send_varlist(viewer, { "OnCountryState", state }, netid);
    });
}
