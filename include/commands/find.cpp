#include "pch.hpp"
#include "tools/return_msg.hpp"

#include "find.hpp"

void find(ENetEvent& event, const std::string_view text)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->role == role::PLAYER) return unknown_command(event);

    /* /find <nama> langsung mengisi kotak pencarian */
    std::string query{ text.size() > 6 ? text.substr(6) : std::string_view{} };
    std::erase_if(query, [](char c) { return c == '|' || (unsigned char)c < 32; });
    if (query.size() > 26) query.resize(26);

    send_varlist(event.peer, {
        "OnDialogRequest", 
        std::format(
            "set_default_color|`o\n"
            "add_label|big|`wFind Item``|left\n"
            "add_smalltext|Tap an item to fill its stack to 200.|left\n"
            "add_text_input|n|Search: |{}|26|\n"
            "add_searchable_item_list||sourceType:allItems;listType:iconWithCustomLabel;resultLimit:30|n|\n"
            "add_quick_exit|\n"
            "end_dialog|find_item|Close||\n", query)
    });
}
