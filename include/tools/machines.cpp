#include "pch.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <map>

#include "onVariant/ConsoleMessage.hpp"
#include "onVariant/SetBux.hpp"
#include "tools/random.hpp"
#include "tools/time.hpp"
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

    bool is_heart(const ::item &item)       { return lower(item.raw_name) == "heart of gaia"; }
    bool is_manipulator(const ::item &item) { return lower(item.raw_name) == "tesseract manipulator"; }

    constexpr int MAX_FUEL = 1'000'000;
    constexpr long long HEART_DELAY = 1565;       // @note 2.300 gems per jam
    constexpr long long MANIPULATOR_DELAY = 1500; // @note 1 gem per 1,5 detik
    std::map<std::pair<std::string, int>, long long> next_action{}; // @note milidetik

    /* blok yang boleh dijadikan target Tesseract Manipulator */
    bool breakable_target(const ::item &item)
    {
        if (item.id == 0 || item.id == 18 || item.id == 32 || item.id == 112) return false;
        if (item.cloth_type != clothing::NONE || (item.cat & CAT_UNTRADEABLE)) return false;
        switch (item.type)
        {
            case type::LOCK: case type::MAIN_DOOR: case type::STRONG: case type::SEED: case type::CONSUMEABLE:
            case type::DOOR: case type::PORTAL: case type::SIGN: case type::PROVIDER:
            case type::MAILBOX: case type::BULLETIN: case type::DONATION_BOX:
                return false;
        }
        return !machines::is_sucker(item) && !machines::is_growscan(item) && !machines::is_auto(item);
    }

    /* hanya pemilik world, pemegang akses, atau staff. world public tidak cukup */
    bool trusted(const ::peer &peer, const ::world &world)
    {
        return peer.role != PLAYER || peer.user_id == world.owner ||
            std::ranges::find(world.access, peer.user_id) != world.access.end();
    }

    int capacity(const ::item &item) { return (is_gaia(item) || is_tesseract(item)) ? 1500 : 5000; }

    enum class status { NORMAL, NO_STOCK, LOW, FULL };

    status status_of(const ::item &box, const machine &m, const ::world &world)
    {
        if (machines::is_auto(box))
        {
            if (m.amount <= 0) return status::NO_STOCK;
            if (m.amount >= MAX_FUEL || world.objects.size() + 8 >= MAX_WORLD_OBJECTS) return status::FULL; // @note drop penuh
            return m.amount <= 100 ? status::LOW : status::NORMAL;
        }
        if (m.item == 0) return status::NORMAL; // @note belum dipakai
        if (m.amount <= 0) return status::NO_STOCK;
        if (m.amount >= capacity(box)) return status::FULL;
        return m.amount <= capacity(box) / 10 ? status::LOW : status::NORMAL;
    }

    std::string status_text(const ::item &box, const machine &m, const ::world &world)
    {
        switch (status_of(box, m, world))
        {
            case status::NO_STOCK: return "Status: `4NO STOCK``";
            case status::LOW:      return "Status: `9RUNNING LOW``";
            case status::FULL:     return "Status: `2FULL``";
            default:               return "Status: `wOK``";
        }
    }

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

    void open_auto(ENetEvent &event, ::world &world, const ::pos &pos, const ::item &item);
    void dialog_auto(ENetEvent &event, ::world &world, const ::pos &pos, const ::item &item, const ::hPipe &hPipe);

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
            .add_button("blocks", floating ? "World Blocks" : "`2World Blocks``") // @note di atas, tidak perlu scroll
            .add_button("floating", floating ? "`2Floating Items``" : "Floating Items")
            .add_spacer("small")
            .add_textbox(floating ? "`wFloating items:``" : "`wWorld blocks:``");
        if (list.empty()) dialog.add_textbox("Nothing found.");
        for (const auto &[id, amount] : list)
        {
            const std::string name = (id == 112) ? std::string{"Gems"} : id_to_item(id).raw_name;
            dialog.add_label_with_icon("small", std::format("`w{}`` : {}", name, amount), id);
        }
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

bool machines::is_auto(const ::item &item)
{
    return item.type != type::SEED && (is_heart(item) || is_manipulator(item));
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
    if (is_auto(item)) return open_auto(event, world, pos, item);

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
        .add_textbox(status_text(item, m, world))
        .add_checkbox("active", "Collecting is ON", m.active)
        .add_spacer("small");
    if (m.amount > 0) dialog.add_button("retrieve", "`4Retrieve Items``");
    dialog.add_button("deposit", "`2Add Items From Backpack``");
    if (m.amount == 0) dialog.add_item_picker("choose", "`wChange Item``", std::format("Choose {} to collect!", what));
    if (!is_gaia(item) && !is_tesseract(item))
    {
        const ::peer *pPeer = static_cast<::peer*>(event.peer->data);
        dialog.add_spacer("small")
            .add_smalltext("Remote fills empty tiles in one row, in the direction you face.");
        if (pPeer->role == role::DEVELOPER)
            dialog.add_text_input("per_tap", "Blocks per tap (1-100)", pPeer->remote_per_tap, 3);
        else
            dialog.add_smalltext("Tiles per tap follow your tool (Rayman's Fist: 3, others: 1).");
        dialog.add_button("remote", "`9Get Remote``");
    }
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
    if (!is_sucker(item) && !is_growscan(item) && !is_auto(item)) return;
    /* world public tidak boleh membuat siapa pun bisa mengambil isi mesin */
    const ::tile_lock *area = world->tile_lock_covering(pos);
    const bool trusted = pPeer->role != role::PLAYER || (area
        ? area->owner == pPeer->user_id || std::ranges::find(area->access, pPeer->user_id) != area->access.end()
        : world->owner == pPeer->user_id || std::ranges::find(world->access, pPeer->user_id) != world->access.end());
    if (!trusted) return;

    const std::string button = hPipe["buttonClicked"];
    if (is_growscan(item))
    {
        if (button == "floating" || button == "blocks") growscan(event, *world, item, pos, button == "floating");
        return;
    }
    if (world->owner == 0) return;
    if (is_auto(item)) return dialog_auto(event, *world, pos, item, hPipe);

    if (const std::string per_tap = hPipe["per_tap"]; !per_tap.empty() && pPeer->role == role::DEVELOPER)
        pPeer->remote_per_tap = static_cast<short>(std::clamp(atoi(per_tap.c_str()), 1, 100));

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

int machines::stored(const ::world &world, int tile)
{
    const auto it = storage.find({world.name, tile});
    return it == storage.end() ? 0 : it->second.amount;
}

void machines::take(ENetEvent &event, ::world &world, int tile, int count)
{
    const auto it = storage.find({world.name, tile});
    if (it == storage.end() || it->second.amount <= 0 || count <= 0) return;

    it->second.amount -= std::min(count, it->second.amount);
    persist(world.name, tile);
    refresh(event, world, tile);
}

namespace
{
    void open_auto(ENetEvent &event, ::world &world, const ::pos &pos, const ::item &item)
    {
        ::peer *pPeer = static_cast<::peer*>(event.peer->data);
        const auto it = storage.find({world.name, cord(pos.x_int(), pos.y_int())});
        const machine m = (it == storage.end()) ? machine{} : it->second;

        ::create_dialog dialog{};
        dialog.set_default_color("`o")
            .add_label_with_icon("big", std::format("`w{}``", item.raw_name), item.id)
            .add_spacer("small")
            .embed_data("tilex", pos.x_int())
            .embed_data("tiley", pos.y_int())
            .add_textbox(is_heart(item) ?
                "Harvests grown trees, top-left first. Uses 1 Gem per tree." :
                "Breaks the chosen block, top-left first. Uses 1 Gem per block.");

        const char *problem = (world.owner == 0) ? "This machine only works in a `2World-Locked`` world." :
            !trusted(*pPeer, world) ? "Only the world owner and admins can use this machine." : nullptr;
        if (problem != nullptr)
        {
            dialog.add_textbox(problem);
            send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("machine", "Close", "") });
            return;
        }

        dialog.add_textbox(status_text(item, m, world));
        if (m.item != 0) dialog.add_label_with_icon("small", std::format("Target: `2{}``", id_to_item(m.item).raw_name), m.item);
        if (is_manipulator(item)) dialog.add_item_picker("target", "`wChoose Target Block``", "Choose the block to break!");
        else
        {
            dialog.add_item_picker("target", "`wChoose Target Seed``", "Choose the seed to harvest!");
            if (m.item != 0) dialog.add_button("alltrees", "Harvest All Trees");
            else dialog.add_smalltext("No seed chosen: all grown trees are harvested.");
        }
        dialog.add_textbox(std::format("Gems inside: `w{}``  (you have {})", m.amount, pPeer->gems))
            .add_checkbox("active", "Machine is ON", m.active)
            .add_text_input("gems", "Gems to add", 0, 7)
            .add_button("addgems", "`2Add Gems``");
        if (m.amount > 0 && (pPeer->user_id == world.owner || pPeer->role != PLAYER))
            dialog.add_button("takegems", "`4Take Back Gems``");
        send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("machine", "Close", "OK") });
    }

    void dialog_auto(ENetEvent &event, ::world &world, const ::pos &pos, const ::item &item, const ::hPipe &hPipe)
    {
        ::peer *pPeer = static_cast<::peer*>(event.peer->data);
        if (!trusted(*pPeer, world)) return;

        machine &m = storage[{world.name, cord(pos.x_int(), pos.y_int())}];
        const int tile = cord(pos.x_int(), pos.y_int());
        if (const std::string active = hPipe["active"]; !active.empty()) m.active = (active == "1");

        const std::string button = hPipe["buttonClicked"];
        const int target = atoi(hPipe["target"].c_str());
        if (target > 0 || button == "alltrees")
        {
            const bool valid = target > 0 && target < static_cast<int>(items.size()) &&
                (is_manipulator(item) ? breakable_target(id_to_item(target)) : id_to_item(target).type == type::SEED);
            if (button == "alltrees" && is_heart(item)) m.item = 0;
            else if (valid) m.item = target;
            else on::ConsoleMessage(event.peer, "`4This machine can't use that item.``");
            persist(world.name, tile);
            refresh(event, world, tile);
            open_auto(event, world, pos, item);
            return;
        }

        if (button == "addgems")
        {
            const long long wanted = std::atoll(hPipe["gems"].c_str());
            const long long give = std::min({wanted, static_cast<long long>(pPeer->gems), static_cast<long long>(MAX_FUEL - m.amount)});
            if (give <= 0) on::ConsoleMessage(event.peer, "`4Type how many Gems to add (and make sure you have them).``");
            else
            {
                pPeer->gems -= give;
                m.amount += static_cast<int>(give);
                pPeer->mysql_update("gems", pPeer->gems);
                on::SetBux(event);
                on::ConsoleMessage(event.peer, std::format("You added {} Gems to the {}.", give, item.raw_name));
            }
        }
        else if (button == "takegems" && (pPeer->user_id == world.owner || pPeer->role != PLAYER) && m.amount > 0)
        {
            pPeer->gems += m.amount;
            on::ConsoleMessage(event.peer, std::format("You took back {} Gems.", m.amount));
            m.amount = 0;
            pPeer->mysql_update("gems", pPeer->gems);
            on::SetBux(event);
        }
        persist(world.name, tile);
        refresh(event, world, tile);
    }

    /* kosongkan tile lalu kabari semua client */
    void clear_tile(ENetEvent &event, ::world &world, int index, bool foreground)
    {
        ::block &block = world.blocks[index];
        const ::pos pos{ index % 100, index / 100 };
        (foreground ? block.fg : block.bg) = 0;
        block.hits[0] = block.hits[1] = 0;
        block.state[2] &= S_TILE_LOCKED | S_PUBLIC;
        block.state[3] &= ~S_VANISH;
        std::erase_if(world.trees, [&pos](const ::tree &t) { return t.pos == pos; });
        world.mark_block_locked(pos, block);
        send_tile_update(event, ::gamePacket{ .id = block.fg, .punch = pos }, block, world);
    }

    /* satu pohon matang. hasilnya sama dengan dipukul */
    bool harvest_one(ENetEvent &event, ::world &world, int target)
    {
        for (int index = 0; index < static_cast<int>(world.blocks.size()); ++index)
        {
            const ::item &item = id_to_item(world.blocks[index].fg);
            if (item.id == 0 || item.type != type::SEED) continue;
            if (target != 0 && item.id != target) continue;

            const ::pos pos{ index % 100, index / 100 };
            const auto tree = std::ranges::find(world.trees, pos, &::tree::pos);
            if (tree == world.trees.end() || ticks() - tree->tick < static_cast<u_int>(item.tick)) continue;
            if (!world.can_break(world.owner, pos)) continue; // @note area lock milik orang lain

            const int fruit = tree->fruit;
            const short product = static_cast<short>(item.id - 1);
            clear_tile(event, world, index, true);
            add_drop(event, ::slot(product, RandomRange(1, fruit * 3)), pos.by_32(), world);
            return true;
        }
        return false;
    }

    /* satu blok target. gems, seed, dan blok jatuh dengan peluang seperti dipukul */
    bool break_one(ENetEvent &event, ::world &world, int target)
    {
        const ::item &item = id_to_item(target);
        if (!breakable_target(item)) return false;
        const bool foreground = item.type != type::BACKGROUND;

        for (int index = 0; index < static_cast<int>(world.blocks.size()); ++index)
        {
            const ::block &block = world.blocks[index];
            if (foreground ? block.fg != target : (block.bg != target || block.fg != 0)) continue;

            const ::pos pos{ index % 100, index / 100 };
            if (!world.can_break(world.owner, pos)) continue;

            clear_tile(event, world, index, foreground);
            if (item.cat & CAT_RETURN) add_drop(event, ::slot(item.id, 1), pos.by_32(), world);
            else
            {
                add_gems(event, gem_reward(item.rarity), pos.by_32(), world);
                if (item.property & 04) return true; // @note tidak pernah menjatuhkan seed
                const bool farmable = item.rarity >= 24;
                if (!RandomRange(0, farmable ? 2 : 4)) add_drop(event, ::slot(item.id + 1, 1), pos.by_32(), world);
                else if (!RandomRange(0, farmable ? 4 : 8)) add_drop(event, ::slot(item.id, 1), pos.by_32(), world);
            }
            return true;
        }
        return false;
    }
}

/* kedip warna pada mesin: merah = No Stock, kuning = mau habis, hijau = Full. tidak disimpan */
static void blink(long long now)
{
    static long long due{};
    static bool lit{};
    if (now < due) return;
    due = now + 900;
    lit = !lit;

    for (::world &world : worlds)
    {
        bool inside{};
        peers(world.name, PeerSearch::WORLD, [&inside](ENetPeer *) { inside = true; });
        if (!inside || world.blocks.empty()) continue;

        for (auto it = storage.lower_bound({world.name, 0}); it != storage.end() && it->first.first == world.name; ++it)
        {
            const int tile = it->first.second;
            if (tile < 0 || tile >= static_cast<int>(world.blocks.size())) continue;
            ::block &block = world.blocks[tile];
            const ::item &box = id_to_item(block.fg);
            if (!machines::is_sucker(box) && !machines::is_auto(box)) continue;

            const status state = status_of(box, it->second, world);
            if (state == status::NORMAL) continue;

            const u_char original = block.state[3];
            const bool dirty = world.dirty;
            if (lit)
                block.state[3] = (original & ~S_VANISH) |
                    (state == status::NO_STOCK ? S_RED : state == status::LOW ? S_YELLOW : S_GREEN);
            broadcast_tile_update(world, ::gamePacket{ .id = block.fg, .punch = ::pos{ tile % 100, tile / 100 } }, block);
            block.state[3] = original;
            world.dirty = dirty;
        }
    }
}

void machines::tick()
{
    using namespace std::chrono;
    const long long now = duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    blink(now);

    for (::world &world : worlds) // @note hanya world yang sedang dihuni
    {
        if (world.owner == 0 || world.blocks.empty()) continue;

        ENetPeer *viewer{};
        peers(world.name, PeerSearch::WORLD, [&viewer](ENetPeer *peer) { viewer = peer; });
        if (viewer == nullptr) continue;
        ENetEvent event{};
        event.peer = viewer;

        for (auto it = storage.lower_bound({world.name, 0}); it != storage.end() && it->first.first == world.name; ++it)
        {
            const int tile = it->first.second;
            machine &m = it->second;
            if (!m.active || m.amount <= 0 || tile < 0 || tile >= static_cast<int>(world.blocks.size())) continue;

            const ::item &box = id_to_item(world.blocks[tile].fg);
            if (!is_auto(box)) continue;

            long long &due = next_action[it->first];
            if (now < due) continue;
            due = now + (is_heart(box) ? HEART_DELAY : MANIPULATOR_DELAY);
            if (world.objects.size() + 8 >= MAX_WORLD_OBJECTS) continue; // @note drop penuh: tunggu, gems tidak terbuang

            if (is_heart(box) ? harvest_one(event, world, m.item) : break_one(event, world, m.item))
            {
                --m.amount;
                persist(world.name, tile);
            }
        }
    }
}

void machines::swap_world(const std::string &a, const std::string &b)
{
    {
        decltype(storage) moved{};
        for (auto &[key, value] : storage)
            moved[{key.first == a ? b : key.first == b ? a : key.first, key.second}] = value;
        storage.swap(moved);
    }
}
