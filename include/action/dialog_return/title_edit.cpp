#include "pch.hpp"

#include "tools/display_name.hpp"
#include "onVariant/CountryState.hpp"

#include "title_edit.hpp"

void title_edit(ENetEvent& event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    const std::string checked = hPipe["title125"];
    if (checked.empty() || pPeer->level[0] < 125) return;

    pPeer->title_125 = (checked == "1");
    pPeer->mysql_update_all();
    if (pPeer->netid == 0) return;

    on::CountryState(event);
    pPeer->display_growid = display_name(*pPeer, 'w');
    const std::string name = pPeer->display_growid;
    const int netid = pPeer->netid;
    peers(pPeer->recent_worlds.back(), PeerSearch::WORLD, [&name, netid](ENetPeer *viewer)
    {
        send_varlist(viewer, { "OnNameChanged", name }, netid);
    });
}
