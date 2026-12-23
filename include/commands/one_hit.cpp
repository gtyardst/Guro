#include "pch.hpp"

#include "one_hit.hpp"

void one_hit(ENetEvent& event, const std::string_view text)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    if (pPeer->role == PLAYER)
    {
        send_gameMessage(event.peer, {.message = "action|log\nmsg|`4You don't have permission to use this command.``"});
        return;
    }

    pPeer->one_hit_break = !pPeer->one_hit_break;
    send_gameMessage(event.peer, {.message = std::format(
        "action|log\nmsg|1-Hit Break: `{}``", 
        pPeer->one_hit_break ? "2ON" : "4OFF"
    )});
}