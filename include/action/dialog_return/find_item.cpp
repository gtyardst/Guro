#include "pch.hpp"

#include "onVariant/ConsoleMessage.hpp"

#include "find_item.hpp"

void find_item(ENetEvent& event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->role == role::PLAYER) return;

    const auto parts = readch(hPipe["buttonClicked"], '_'); // e.g. searchableItemListButton_2_0_-1
    if (parts.size() < 2 || parts[1].empty()) return;

    int item_id = 0;
    try
    {
        item_id = std::stoi(parts[1]);
    }
    catch (...)
    {
        return;
    }
    if (item_id < 1 || item_id >= static_cast<int>(items.size())) return;

    if (item_id == 112) return; // @note gems bukan item backpack

    const short id = static_cast<short>(item_id);
    const int add = 200 - static_cast<int>(pPeer->have_slot(::slot(id, 0)));
    if (add <= 0) return on::ConsoleMessage(event.peer, "`4That stack is already full.``");
    modify_item_inventory(event, ::slot(id, add));
    on::ConsoleMessage(event.peer, std::format("Added `w{} {}``.", add, id_to_item(id).raw_name));
}