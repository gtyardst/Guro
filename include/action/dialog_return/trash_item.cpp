#include "pch.hpp"

#include "database/trade.hpp"
#include "onVariant/ConsoleMessage.hpp"

#include "onVariant/SetBux.hpp"
#include "tools/random.hpp"

#include "trash_item.hpp"

#include <algorithm>

int recycle_max(const ::item &item)
{
    if (item.cat & CAT_UNTRADEABLE) return 0;
    if (item.id == 242/*World Lock*/) return 200;
    if (item.id == 1796/*Diamond Lock*/) return 20000;
    if (item.rarity <= 0 || item.rarity >= 999) return 0;
    return std::clamp(item.rarity / 8, 1, 15);
}

/* kunci bernilai tetap, lainnya acak 0..max */
int recycle_gems(const ::item &item)
{
    const int max = recycle_max(item);
    if (max == 0 || item.id == 242 || item.id == 1796) return max;
    return RandomRange(0, max + 1);
}

void trash_item(ENetEvent& event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (trade::is_trading(pPeer->user_id)) return;

    const short itemID = atoi(hPipe["itemID"].c_str());

    const ::item &item = id_to_item(itemID);
    if (item.type == type::FIST || item.type == type::WRENCH) return;

    auto slot = std::ranges::find(pPeer->slots, itemID, &::slot::id);
    if (slot == pPeer->slots.end()) return; // @note you can only recycle what you have
    const short count = static_cast<short>(std::clamp(atoi(hPipe["count"].c_str()), 0, static_cast<int>(slot->count)));
    if (count == 0) return;

    modify_item_inventory(event, ::slot(itemID, -count));

    long long earned{};
    for (int i = 0; i < count; ++i) earned += recycle_gems(item);
    if (earned > 0)
    {
        pPeer->gems += earned;
        pPeer->dirty = true;
        on::SetBux(event);
    }
    on::ConsoleMessage(event.peer, std::format("{} `w{}`` recycled, `w{}`` gems earned.", count, item.raw_name, earned));
}