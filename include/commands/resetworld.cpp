#include "pch.hpp"

#include "database/world.hpp"

#include "resetworld.hpp"

void resetworld(ENetEvent& event, const std::string_view text)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    if (pPeer->role == PLAYER)
    {
        send_gameMessage(event.peer, {.message = "action|log\nmsg|`4You don't have permission to use this command.``"});
        return;
    }

    auto world = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
    if (world == worlds.end()) return;

    blast::thermonuclear(*world);

    for (std::size_t index = 0ull; index < world->blocks.size(); ++index)
    {
        ::block &block = world->blocks[index];
        broadcast_tile_update(*world, ::gamePacket{
            .id = block.fg,
            .punch = {static_cast<int>(index % 100), static_cast<int>(index / 100)}
        }, block);
    }

    world->save();

    send_gameMessage(event.peer, {.message = "action|log\nmsg|`2World has been reset.``"});
}