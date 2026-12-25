#include "pch.hpp"

#include "onVariant/ConsoleMessage.hpp"
#include "onVariant/WorldLockStorageResponse.hpp"
#include "onVariant/EventButtonDataSet.hpp"
#include "tools/conversions.hpp"

#include "worldlock_storage_getpage.hpp"
#include "worldlock_storage_modify_amount.hpp"

#include <algorithm>
#include <charconv>

namespace
{
    constexpr long long MAX_STORAGE = 2'000'000'000LL;

    /* isi layar client disamakan lagi dengan saldo di server */
    void refresh(ENetEvent &event)
    {
        on::EventButtonDataSet(event, true);
        on::EventButtonDataSet(event, false);
        send_varlist(event.peer, { "OnActiveAuctionUpdate", "{\"Active\":false}" });
        on::WorldLockStorageResponse(event.peer);
    }

    void reject(ENetEvent &event, const std::string &message)
    {
        on::ConsoleMessage(event.peer, message);
        refresh(event);
    }

    struct locks { long long wl{}, dl{}, bgl{}; };
}

void action::worldlock_storage_modify_amount(ENetEvent& event, const std::string& header)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    const ::hPipe hPipe{header};

    /* jumlah dan arah dikirim client, jadi semuanya dicek di sini */
    const std::string text = hPipe["amount"];
    long long amount{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), amount);
    if (error != std::errc{} || end != text.data() + text.size() || amount <= 0 || amount > MAX_STORAGE) return;

    const std::string type = hPipe["type"];
    if (type != "1" && type != "-1") return;

    const locks have{ pPeer->have_slot({ 242, 0 }), pPeer->have_slot({ 1796, 0 }), pPeer->have_slot({ 7188, 0 }) };
    locks use{};

    if (type == "1") // @note setor: lock di backpack harus pas menutup jumlahnya
    {
        if (pPeer->wl_storage + amount > MAX_STORAGE) return reject(event, "`4Your World Lock Storage is full.``");

        long long left = amount;
        use.bgl = std::min(left / BLUE_GEM_LOCK_VALUE, have.bgl); left -= use.bgl * BLUE_GEM_LOCK_VALUE;
        use.dl  = std::min(left / DIAMOND_LOCK_VALUE, have.dl);   left -= use.dl * DIAMOND_LOCK_VALUE;
        use.wl  = std::min(left, have.wl);                        left -= use.wl;
        if (left > 0) return reject(event, "`4You don't have that exact amount in locks. Convert your Diamond or Blue Gem Locks first.``");
    }
    else // @note tarik: saldo harus cukup dan semua lock harus muat di backpack
    {
        if (amount > pPeer->wl_storage) return reject(event, "`4You don't have that many World Locks in storage.``");

        use.bgl = amount / BLUE_GEM_LOCK_VALUE;
        use.dl  = (amount % BLUE_GEM_LOCK_VALUE) / DIAMOND_LOCK_VALUE;
        use.wl  = amount % DIAMOND_LOCK_VALUE;
        if (have.bgl + use.bgl > 200 || have.dl + use.dl > 200 || have.wl + use.wl > 200)
            return reject(event, "`4Your backpack can't hold that many locks (200 per stack).``");

        long long used = std::ranges::count_if(pPeer->slots, [](const ::slot &slot) { return slot.count > 0; });
        used += (use.bgl > 0 && have.bgl == 0) + (use.dl > 0 && have.dl == 0) + (use.wl > 0 && have.wl == 0);
        if (used > pPeer->slot_size) return reject(event, "`4Your backpack is full.``");
    }

    const int direction = (type == "1") ? 1 : -1;
    pPeer->wl_storage += static_cast<int>(direction * amount);

    if (use.bgl > 0) modify_item_inventory(event, ::slot(7188, static_cast<short>(-direction * use.bgl)));
    if (use.dl  > 0) modify_item_inventory(event, ::slot(1796, static_cast<short>(-direction * use.dl)));
    if (use.wl  > 0) modify_item_inventory(event, ::slot(242,  static_cast<short>(-direction * use.wl)));
    pPeer->mysql_update_all(); // @note saldo dan backpack disimpan bersamaan

    if (direction == -1)
    {
        const std::string message = std::format("You collected {} `2Blue Gem Lock``, {} `2Diamond Lock``, {} `2World Lock``.", use.bgl, use.dl, use.wl);
        send_varlist(event.peer, { "OnTalkBubble", pPeer->netid, message, 0u, 1u });
        on::ConsoleMessage(event.peer, message);
    }
    refresh(event);
}
