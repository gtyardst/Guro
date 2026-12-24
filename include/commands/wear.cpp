#include "pch.hpp"

#include "onVariant/ConsoleMessage.hpp"

#include "wear.hpp"

/* daftar pakaian yang sedang dipakai, untuk melacak bug tampilan */
void wear(ENetEvent& event, const std::string_view text)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    static constexpr const char *slot_name[] { "hat/hair", "shirt", "pants", "feet", "face", "hand", "back", "mask/hair", "neck", "ances" };

    bool any{};
    for (std::size_t i = 0; i < pPeer->clothing.size(); ++i)
    {
        const int id = static_cast<int>(pPeer->clothing[i]);
        if (id == 0) continue;
        any = true;
        const ::item &item = id_to_item(id);
        on::ConsoleMessage(event.peer, std::format("slot {} ({}): `w{}`` id {}", i, slot_name[i], item.raw_name, id));
    }
    if (!any) on::ConsoleMessage(event.peer, "You're not wearing anything.");
    on::ConsoleMessage(event.peer, std::format("hair color: {:08x}", pPeer->hair_color));
}
