#include "pch.hpp"

#include <algorithm>
#include <cctype>
#include <map>

#include "onVariant/ConsoleMessage.hpp"
#include "tools/create_dialog.hpp"
#include "tools/string.hpp"

#include "machines.hpp"

namespace
{
    struct machine { int item{}; int amount{}; bool active{true}; };
    std::map<std::pair<std::string, int>, machine> storage{}; // @note {world, tile}

    std::string lower(std::string text)
    {
        for (char &c : text) c = static_cast<char>(std::tolower(static_cast<u_char>(c)));
        return text;
    }

    bool is_gaia(const ::item &item)      { return lower(item.raw_name) == "gaia's beacon"; }
    bool is_tesseract(const ::item &item) { return lower(item.raw_name) == "unstable tesseract"; }

    int capacity(const ::item &item) { return (is_gaia(item) || is_tesseract(item)) ? 1500 : 5000; }

    /* boleh ditampung mesin ini? */
    bool accepts(const ::item &box, const ::item &content)
    {
        if (content.id == 0 || content.id == 112 || content.id == 18 || content.id == 32) return false;
        if (content.cat & CAT_UNTRADEABLE) return false;
        if (is_gaia(box)) return content.type == type::SEED;
        if (is_tesseract(box)) return content.type != type::SEED && content.type != type::CONSUMEABLE && content.cloth_type == clothing::NONE;
        return true;
    }

    int find_remote_id()
    {
        for (const ::item &item : items)
            if (machines::is_remote(item)) return item.id;
        return 0;
    }

    void persist(const std::string &world, int tile)
    {
        const machine &m = storage[{world, tile}];
        const int active = m.active;
        ::hStmt hStmt{ "REPLACE INTO machine (world, tile, item, amount, active) VALUES (?, ?, ?, ?, ?)" };
        MYSQL_BIND params[5] = { make_bind_in(world), make_bind_in(tile), make_bind_in(m.item), make_bind_in(m.amount), make_bind_in(active) };
        hStmt.bind_param(params);
        hStmt.execute();
    }

    /* perbarui tampilan mesin untuk semua orang di world */
    void refresh(ENetEvent &event, ::world &world, int tile)
    {
        ::gamePacket packet{};
        packet.punch = ::pos{ tile % 100, tile / 100 };
        send_tile_update(event, std::move(packet), world.blocks[tile], world);
    }

    void growscan(ENetEvent &event, ::world &world, const ::item &item, const ::pos &pos, bool floating)
    {
        std::map<int, int> count{};
        if (floating)
            for (const ::object &object : world.objects) count[object.id] += object.count;
        else
            for (const ::block &block : world.blocks)
            {
                if (block.fg) ++count[block.fg];
                if (block.bg) ++count[block.bg];
            }

        std::vector<std::pair<int, int>> list(count.begin(), count.end());
        std::ranges::sort(list, [](const auto &a, const auto &b) { return a.second > b.second; });

        ::create_dialog dialog{};
        dialog.set_default_color("`o")
            .add_label_with_icon("big", std::format("`w{}``", item.raw_name), item.id)
            .add_spacer("small")
            .embed_data("tilex", pos.x_int())
            .embed_data("tiley", pos.y_int())
            .add_textbox(floating ? "`wFloating items:``" : "`wWorld blocks:``");
        if (list.empty()) dialog.add_textbox("Nothing found.");
        for (const auto &[id, amount] : list)
        {
            const std::string name = (id == 112) ? std::string{"Gems"} : id_to_item(id).raw_name;
            dialog.add_label_with_icon("small", std::format("`w{}`` : {}", name, amount), id);
        }
        dialog.add_spacer("small")
            .add_button(floating ? "blocks" : "floating", floating ? "World Blocks" : "Floating Items");
        send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("machine", "Close", "") });
    }
}

bool machines::is_sucker(const ::item &item)
{
    return item.type == type::MAGPLANT || lower(item.raw_name) == "magplant 5000" || is_gaia(item) || is_tesseract(item);
}

bool machines::is_growscan(const ::item &item)
{
    return item.type != type::SEED && (item.type == type::GROWSCAN || lower(item.raw_name).starts_with("growscan"));
}

bool machines::is_remote(const ::item &item)
{
    return item.type == type::MAGPLANT_REMOTE || lower(item.raw_name) == "magplant 5000 remote";
}

void machines::load()
{
    if (mysql_query(db.mysql, "SELECT world, tile, item, amount, active FROM machine")) return;

    MYSQL_RES *res = mysql_store_result(db.mysql);
    if (res == nullptr) return;

    for (MYSQL_ROW row; (row = mysql_fetch_row(res)) != nullptr; )
        storage[{row[0], std::atoi(row[1])}] = {std::atoi(row[2]), std::atoi(row[3]), std::atoi(row[4]) != 0};

    mysql_free_result(res);
}

bool machines::empty(const std::string &world, int tile)
{
    const auto it = storage.find({world, tile});
    return it == storage.end() || it->second.amount <= 0;
}

void machines::erase(const std::string &world, int tile)
{
    if (storage.erase({world, tile}) == 0) return;

    ::hStmt hStmt{ "DELETE FROM machine WHERE world = ? AND tile = ?" };
    MYSQL_BIND params[2] = { make_bind_in(world), make_bind_in(tile) };
    hStmt.bind_param(params);
    hStmt.execute();
}

void machines::clear_world(const std::string &world)
{
    std::erase_if(storage, [&world](const auto &entry) { return entry.first.first == world; });

    ::hStmt hStmt{ "DELETE FROM machine WHERE world = ?" };
    MYSQL_BIND params[1] = { make_bind_in(world) };
    hStmt.bind_param(params);
    hStmt.execute();
}

void machines::write_extra(const ::item &box, const std::string &world, int tile, ::blob &blob)
{
    const auto it = storage.find({world, tile});
    const machine m = (it == storage.end()) ? machine{} : it->second;
    blob.u32(m.item);
    blob.u32(m.amount);
    blob.i16(0);
    blob.u32(capacity(box)); // @note batas tampung
}

short machines::collect(ENetEvent &event, ::world &world, ::slot slot)
{
    if (world.owner == 0 || slot.id == 112) return slot.count; // @note hanya di world yang di-lock

    for (auto &[key, m] : storage)
    {
        if (slot.count <= 0) break;
        if (key.first != world.name || !m.active || m.item != slot.id) continue;

        const ::item &box = id_to_item(world.blocks[key.second].fg);
        if (!is_sucker(box)) continue;

        const int add = std::min<int>(slot.count, capacity(box) - m.amount);
        if (add <= 0) continue;

        m.amount += add;
        slot.count -= static_cast<short>(add);
        persist(world.name, key.second);
        refresh(event, world, key.second);
    }
    return slot.count;
}

void machines::open(ENetEvent &event, ::world &world, const ::pos &pos, const ::item &item)
{
    if (is_growscan(item)) return growscan(event, world, item, pos, false);

    const int tile = cord(pos.x_int(), pos.y_int());
    const auto it = storage.find({world.name, tile});
    const machine m = (it == storage.end()) ? machine{} : it->second;

    ::create_dialog dialog{};
    dialog.set_default_color("`o")
        .add_label_with_icon("big", std::format("`w{}``", item.raw_name), item.id)
        .add_spacer("small")
        .embed_data("tilex", pos.x_int())
        .embed_data("tiley", pos.y_int());

    if (world.owner == 0)
    {
        dialog.add_textbox("This machine only works in a `2World-Locked`` world.");
        send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("machine", "Close", "") });
        return;
    }

    const char *what = is_gaia(item) ? "a seed" : is_tesseract(item) ? "a block" : "an item";
    if (m.item == 0)
    {
        dialog.add_textbox(std::format("The machine is empty. Choose {} to collect.", what))
            .add_item_picker("choose", "`wChoose Item``", std::format("Choose {} to collect!", what));
        send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("machine", "Close", "") });
        return;
    }

    dialog.add_label_with_icon("small", std::format("`2{}``", id_to_item(m.item).raw_name), m.item)
        .add_textbox(std::format("Stored: `w{}`` / {}", m.amount, capacity(item)))
        .add_checkbox("active", "Collecting is ON", m.active)
        .add_spacer("small");
    if (m.amount > 0) dialog.add_button("retrieve", "`4Retrieve Items``");
    dialog.add_button("deposit", "`2Add Items From Backpack``");
    if (m.amount == 0) dialog.add_item_picker("choose", "`wChange Item``", std::format("Choose {} to collect!", what));
    if (!is_gaia(item) && !is_tesseract(item)) dialog.add_button("remote", "`9Get Remote``");
    send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("machine", "Close", "OK") });
}

void machines::dialog(ENetEvent &event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->netid == 0) return;

    auto world = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
    if (world == worlds.end()) return;

    const int x = atoi(hPipe["tilex"].c_str()), y = atoi(hPipe["tiley"].c_str());
    if (x < 0 || x >= 100 || y < 0 || y >= 60) return;
    const int tile = cord(x, y);
    const ::pos pos{x, y};
    const ::item &item = id_to_item(world->blocks[tile].fg);
    if (!is_sucker(item) && !is_growscan(item)) return;
    if (!world->can_place(pPeer->user_id, pos, pPeer->role)) return;

    const std::string button = hPipe["buttonClicked"];
    if (is_growscan(item))
    {
        if (button == "floating" || button == "blocks") growscan(event, *world, item, pos, button == "floating");
        return;
    }
    if (world->owner == 0) return;

    machine &m = storage[{world->name, tile}];

    const int choose = atoi(hPipe["choose"].c_str());
    if (choose > 0)
    {
        if (m.amount > 0 || choose >= static_cast<int>(items.size())) return;
        if (!accepts(item, id_to_item(choose)))
        {
            on::ConsoleMessage(event.peer, "`4This machine can't collect that item.``");
            return;
        }
        m.item = choose;
        persist(world->name, tile);
        refresh(event, *world, tile);
        open(event, *world, pos, item);
        return;
    }
    if (m.item == 0) return;

    if (const std::string active = hPipe["active"]; !active.empty()) m.active = (active == "1");

    if (button == "retrieve")
    {
        const int take = std::min<int>(m.amount, 200 - pPeer->have_slot(::slot(m.item, 0)));
        if (take <= 0) on::ConsoleMessage(event.peer, "`4Your backpack stack is full.``");
        else
        {
            m.amount -= take;
            modify_item_inventory(event, ::slot(m.item, take));
            on::ConsoleMessage(event.peer, std::format("You retrieved {} {}.", take, id_to_item(m.item).raw_name));
        }
    }
    else if (button == "deposit")
    {
        const int give = std::min<int>(pPeer->have_slot(::slot(m.item, 0)), capacity(item) - m.amount);
        if (give <= 0) on::ConsoleMessage(event.peer, "`4Nothing to add, or the machine is full.``");
        else
        {
            m.amount += give;
            modify_item_inventory(event, ::slot(m.item, -give));
            on::ConsoleMessage(event.peer, std::format("You added {} {}.", give, id_to_item(m.item).raw_name));
        }
    }
    else if (button == "remote" && !is_gaia(item) && !is_tesseract(item))
    {
        const int remote = find_remote_id();
        if (remote == 0) on::ConsoleMessage(event.peer, "`4No Magplant remote item in items.dat.``");
        else
        {
            pPeer->remote_world = world->name;
            pPeer->remote_tile = tile;
            if (pPeer->have_slot(::slot(remote, 0)) == 0) modify_item_inventory(event, ::slot(remote, 1));
            on::ConsoleMessage(event.peer, "`2Remote linked to this Magplant.``");
        }
    }
    persist(world->name, tile);
    refresh(event, *world, tile);
}

int machines::remote_item(const ::world &world, int tile)
{
    const auto it = storage.find({world.name, tile});
    if (it == storage.end() || it->second.amount <= 0 || world.owner == 0) return 0;
    if (!is_sucker(id_to_item(world.blocks[tile].fg))) return 0;
    return it->second.item;
}

void machines::take_one(ENetEvent &event, ::world &world, int tile)
{
    const auto it = storage.find({world.name, tile});
    if (it == storage.end() || it->second.amount <= 0) return;

    --it->second.amount;
    persist(world.name, tile);
    refresh(event, world, tile);
}
