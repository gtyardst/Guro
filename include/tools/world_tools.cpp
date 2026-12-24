#include "pch.hpp"

#include <algorithm>
#include <cctype>

#include "action/quit_to_exit.hpp"
#include "onVariant/ConsoleMessage.hpp"
#include "tools/boxes.hpp"
#include "tools/create_dialog.hpp"
#include "tools/machines.hpp"
#include "tools/provider.hpp"
#include "tools/vending.hpp"

#include "world_tools.hpp"

namespace
{
    constexpr int CHANGE_OF_ADDRESS = 2580;

    /* pemilik world menurut database, tanpa memuat world. -1 = tidak ada */
    int stored_owner(const std::string &name)
    {
        ::hStmt hStmt{ "SELECT owner FROM world WHERE name = ? LIMIT 1" };
        MYSQL_BIND param = make_bind_in(name);
        hStmt.bind_param(&param);
        int owner{ -1 };
        MYSQL_BIND result = make_bind_out(owner);
        mysql_stmt_bind_result(hStmt.pStmt, &result);
        hStmt.execute();
        if (mysql_stmt_fetch(hStmt.pStmt) != 0) return -1;
        return owner;
    }

    void say(ENetEvent &event, const std::string &message) { on::ConsoleMessage(event.peer, message); }

    /* keluarkan semua orang lalu lepas world dari memori (tersimpan dulu) */
    void unload(const std::string &name)
    {
        std::vector<ENetPeer*> inside{};
        peers(name, PeerSearch::WORLD, [&inside](ENetPeer *p) { inside.emplace_back(p); });
        for (ENetPeer *p : inside)
        {
            on::ConsoleMessage(p, "`5This world is changing its name...``");
            ENetEvent target{};
            target.peer = p;
            action::quit_to_exit(target, "", false);
        }
        auto world = std::ranges::find(worlds, name, &::world::name);
        if (world != worlds.end())
        {
            world->save();
            worlds.erase(world);
        }
    }
}

bool world_tools::move_world_lock(ENetEvent &event, ::world &world)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (world.owner == 0 || (world.owner != pPeer->user_id && pPeer->role != role::DEVELOPER))
    {
        say(event, "`4Only the world owner can move the lock.``");
        return false;
    }
    const int from = world.world_lock_index();
    if (from < 0) return false;

    const ::pos me = pPeer->pos.by_32(true);
    const int x = me.x_int() + (pPeer->facing_left ? -1 : 1), y = me.y_int();
    if (x < 0 || x >= 100 || y < 0 || y >= 60 || cord(x, y) == 0 || world.blocks[cord(x, y)].fg != 0)
    {
        say(event, "`4Stand facing an empty space, the lock moves there.``");
        return false;
    }
    const int to = cord(x, y);
    ::block &old_block = world.blocks[from], &new_block = world.blocks[to];

    new_block.fg = old_block.fg;
    new_block.state[2] = static_cast<u_char>((new_block.state[2] & S_TILE_LOCKED) | (old_block.state[2] & ~S_TILE_LOCKED));
    old_block.fg = 0;
    old_block.state[2] &= S_TILE_LOCKED;
    old_block.hits[0] = 0;
    world.dirty = true;

    for (int index : { from, to })
    {
        ::gamePacket packet{};
        packet.id = world.blocks[index].fg;
        packet.punch = ::pos{ index % 100, index / 100 };
        send_tile_update(event, std::move(packet), world.blocks[index], world);
    }
    world.save();
    say(event, "`2World Lock moved.``");
    return true;
}

void world_tools::swap_dialog_open(ENetEvent &event)
{
    send_varlist(event.peer, { "OnDialogRequest",
        ::create_dialog().set_default_color("`o")
            .add_label_with_icon("big", "`wSwap World Names``", CHANGE_OF_ADDRESS)
            .add_smalltext("This swaps the name of the world you are standing in with another world `4permanently``. You must own both worlds, with a World Lock in place. Your Change of Address is consumed.")
            .add_text_input("other", "Other world name:", "", 24)
            .end_dialog("world_swap", "Cancel", "Swap 'Em!") });
}

void world_tools::swap_dialog(ENetEvent &event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->netid == 0 || pPeer->have_slot(::slot(CHANGE_OF_ADDRESS, 0)) == 0) return;

    const std::string here = pPeer->recent_worlds.back();
    std::string other = hPipe["other"];
    while (!other.empty() && std::isspace(static_cast<unsigned char>(other.back()))) other.pop_back();
    if (other.empty() || other.size() > 24 || !isalnum(other)) return say(event, "`4That is not a valid world name.``");
    for (char &c : other) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (other == here) return say(event, "`4You are already standing in that world.``");

    for (const std::string &name : { here, other })
    {
        auto loaded = std::ranges::find(worlds, name, &::world::name);
        const int owner = (loaded != worlds.end()) ? loaded->owner : stored_owner(name);
        if (owner != pPeer->user_id) return say(event, "`4World swap failed - you don't own both worlds!``");
    }

    modify_item_inventory(event, ::slot(CHANGE_OF_ADDRESS, -1));
    unload(here);
    unload(other);

    /* nama sudah dipastikan alfanumerik; "~SWAP" tidak mungkin dipakai pemain */
    for (const char *table : { "world", "box_entry", "box_setting", "machine", "provider_time", "vending" })
    {
        const char *column = std::string_view(table) == "world" ? "name" : "world";
        for (const auto &[from, to] : { std::pair<std::string, std::string>{here, "~SWAP"}, {other, here}, {"~SWAP", other} })
        {
            const std::string query = std::format("UPDATE {} SET {} = '{}' WHERE {} = '{}'", table, column, to, column, from);
            mysql_query(db.mysql, query.c_str());
        }
    }
    boxes::swap_world(here, other);
    machines::swap_world(here, other);
    provider::swap_world(here, other);
    vending::swap_world(here, other);

    peers("", PeerSearch::EVERYONE, [&here, &other](ENetPeer *p)
    {
        for (std::string &name : static_cast<::peer*>(p->data)->my_worlds)
            if (name == here) name = other;
            else if (name == other) name = here;
    });
    say(event, std::format("`2Swapped the names of `w{}`` and `w{}``.``", here, other));
}
