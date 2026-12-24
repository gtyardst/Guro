#include "pch.hpp"

#include <map>

#include "database/trade.hpp"
#include "onVariant/ConsoleMessage.hpp"
#include "tools/create_dialog.hpp"
#include "tools/string.hpp"

#include "boxes.hpp"

namespace
{
    struct entry { int uid{}; int item{}; int amount{}; std::string message{}; long long created{}; int id{}; };
    int next_id{}; // @note penanda untuk tombol hapus per pesan

    constexpr std::size_t MAX_ENTRIES = 20;
    constexpr int MIN_GIFT_RARITY = 2;

    struct setting { bool public_add{true}; bool hide_names{false}; }; // @note bulletin board
    std::map<std::pair<std::string, int>, setting> settings{};

    void persist_setting(const std::string &world, int tile)
    {
        const setting &s = settings[{world, tile}];
        const int public_add = s.public_add, hide_names = s.hide_names;
        ::hStmt hStmt{ "REPLACE INTO box_setting (world, tile, public_add, hide_names) VALUES (?, ?, ?, ?)" };
        MYSQL_BIND params[4] = { make_bind_in(world), make_bind_in(tile), make_bind_in(public_add), make_bind_in(hide_names) };
        hStmt.bind_param(params);
        hStmt.execute();
    }
    std::map<std::pair<std::string, int>, std::vector<entry>> storage{}; // @note {world, tile}

    void persist(const std::string &world, int tile)
    {
        {
            ::hStmt hStmt{ "DELETE FROM box_entry WHERE world = ? AND tile = ?" };
            MYSQL_BIND params[2] = { make_bind_in(world), make_bind_in(tile) };
            hStmt.bind_param(params);
            hStmt.execute();
        }
        auto it = storage.find({world, tile});
        if (it == storage.end()) return;

        for (const entry &e : it->second)
        {
            ::hStmt hStmt{ "INSERT INTO box_entry (world, tile, uid, item_id, amount, message, created) VALUES (?, ?, ?, ?, ?, ?, ?)" };
            MYSQL_BIND params[7] = {
                make_bind_in(world), make_bind_in(tile), make_bind_in(e.uid),
                make_bind_in(e.item), make_bind_in(e.amount), make_bind_in(e.message),
                make_bind_in(e.created)
            };
            hStmt.bind_param(params);
            hStmt.execute();
        }
    }

    std::string clean(std::string text)
    {
        std::erase_if(text, [](char c) { return c == '|' || (unsigned char)c < 32; });
        return text.substr(0, 100);
    }

    bool is_manager(const ::world &world, const ::pos &pos, const ::peer &peer)
    {
        if (peer.role != role::PLAYER) return true;
        const int owner = world.tile_owner_id(pos);
        return owner == 0 /* tidak di-lock */ || owner == peer.user_id || world.has_access(peer.user_id, pos, 0);
    }

    int letter_icon(int fallback)
    {
        for (const char *name : { "Love Letter", "Letter", "Envelope" })
            for (const ::item &item : items)
                if (item.raw_name == name) return item.id;
        return fallback;
    }

    std::string stamp(long long created)
    {
        if (created <= 0) return "";
        const std::time_t t = static_cast<std::time_t>(created);
        const std::tm *tm = std::localtime(&t);
        return std::format(" ({:02}:{:02} on {}/{})", tm->tm_hour, tm->tm_min, tm->tm_mon + 1, tm->tm_mday);
    }

    void show(ENetEvent &event, ::world &world, const ::pos &pos, const ::item &item)
    {
        ::peer *pPeer = static_cast<::peer*>(event.peer->data);
        const bool manager = is_manager(world, pos, *pPeer);
        const std::pair<std::string, int> key{world.name, cord(pos.x_int(), pos.y_int())};
        const auto it = storage.find(key);
        const std::vector<entry> list = (it == storage.end()) ? std::vector<entry>{} : it->second;
        const bool full = list.size() >= MAX_ENTRIES;

        ::create_dialog dialog{};
        dialog.set_default_color("`o")
            .add_label_with_icon("big", std::format("`w{}``", item.raw_name), item.id)
            .add_spacer("small")
            .embed_data("tilex", pos.x_int())
            .embed_data("tiley", pos.y_int());

        if (item.type == type::DONATION_BOX)
        {
            if (manager)
            {
                if (list.empty()) dialog.add_textbox("The box is empty.");
                else
                {
                    dialog.add_textbox(std::format("You have {} gift{} waiting:", list.size(), list.size() == 1 ? "" : "s"));
                    for (const entry &e : list)
                        dialog.add_checkbox(std::format("gift_{}", e.id), std::format("`w{} ({})`` from `w{}``", id_to_item(e.item).raw_name, e.amount, username_of(e.uid)), false);
                    dialog.add_spacer("small")
                        .add_button("take_selected", "`4Retrieve Selected Gifts``")
                        .add_button("take_all", "`4Retrieve All Gifts``");
                }
                dialog.add_spacer("small");
            }
            dialog.add_item_picker("donate_item", std::format("`wGive Gift`` (Min rarity: `#{}``)", MIN_GIFT_RARITY), "Choose an item to give!");
            send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("box", "Cancel", "") });
            return;
        }

        if (item.type == type::MAILBOX)
        {
            if (manager)
            {
                if (list.empty()) dialog.add_textbox("Your mailbox is empty.");
                for (const entry &e : list)
                    dialog.add_label_with_icon_button("small", std::format("`#\"{}\"`` - `w{}``", e.message, username_of(e.uid)), letter_icon(item.id), std::format("del_{}", e.id));
                dialog.add_spacer("small");
                if (!list.empty())
                {
                    dialog.add_button("clear", "`4Empty Mailbox``");
                    dialog.add_smalltext("Tap a letter's icon to remove only that one.");
                }
            }
            if (full) dialog.add_textbox(std::format("This mailbox already has `w{}`` letters in it, can't add more until {} cleared.", MAX_ENTRIES, manager ? "you have them" : "they are"));
            else if (!manager)
            {
                dialog.add_textbox(std::format("This mailbox has `w{}`` letters.", list.size()))
                    .add_text_input("message", "Write a letter:", std::string{}, 100)
                    .add_button("add", "`2Send Letter``");
            }
            send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("box", "Cancel", "") });
            return;
        }

        /* bulletin board */
        const setting s = settings[key];
        if (list.empty()) dialog.add_textbox("No messages yet.");
        for (const entry &e : list)
        {
            if (s.hide_names) { dialog.add_smalltext(std::format("`2{}``", e.message)); continue; }
            const std::string text = std::format("`w{}``{}: `2{}``", username_of(e.uid), stamp(e.created), e.message);
            if (manager) dialog.add_label_with_icon_button("small", text, letter_icon(item.id), std::format("del_{}", e.id));
            else dialog.add_label_with_icon("small", text, letter_icon(item.id));
        }
        dialog.add_spacer("small");
        if (manager || s.public_add)
        {
            if (full) dialog.add_textbox("The board is full.");
            else dialog.add_text_input("message", "Add to conversation?", std::string{}, 100)
                .add_button("add", "`2Add``");
        }
        if (manager)
        {
            dialog.add_spacer("small")
                .add_label_with_icon("big", "`wOwner Options``", 242)
                .add_smalltext(s.hide_names ? "Uncheck `#Hide names`` to enable individual comment removal options."
                                            : "To remove an individual comment, press the icon to the left of it.");
            if (!list.empty()) dialog.add_button("clear", "`4Clear Board``");
            dialog.add_checkbox("public_add", "Public can add", s.public_add)
                .add_checkbox("hide_names", "Hide names", s.hide_names);
        }
        send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("box", "Cancel", manager ? "OK" : "") });
    }

    /* cek item yang mau disumbang. return jumlah yang dimiliki, 0 = tidak boleh */
    int donatable(ENetEvent &event, int item_id)
    {
        ::peer *pPeer = static_cast<::peer*>(event.peer->data);
        if (item_id <= 0 || item_id >= static_cast<int>(items.size())) return 0;

        const ::item &gift = id_to_item(item_id);
        if (gift.type == type::FIST || gift.type == type::WRENCH || (gift.cat & CAT_UNTRADEABLE))
        {
            on::ConsoleMessage(event.peer, "`4You can't donate that item.``");
            return 0;
        }
        if (gift.rarity < MIN_GIFT_RARITY)
        {
            on::ConsoleMessage(event.peer, std::format("`4That item's rarity is too low. Minimum rarity: {}.``", MIN_GIFT_RARITY));
            return 0;
        }
        return pPeer->have_slot(::slot(item_id, 0));
    }

    void ask_amount(ENetEvent &event, int item_id, int have, const ::pos &pos)
    {
        const ::item &gift = id_to_item(item_id);
        send_varlist(event.peer, { "OnDialogRequest", ::create_dialog()
            .set_default_color("`o")
            .add_label_with_icon("big", std::format("`wDonate {}``", gift.raw_name), gift.id)
            .add_text_input("amount", std::format("Amount (you have {}):", have), static_cast<short>(have), 3)
            .embed_data("donate_item", item_id)
            .embed_data("tilex", pos.x_int())
            .embed_data("tiley", pos.y_int())
            .end_dialog("box", "Cancel", "Donate") });
    }
}

bool boxes::is_box(u_char t) { return t == type::MAILBOX || t == type::BULLETIN || t == type::DONATION_BOX; }

void boxes::load()
{
    if (mysql_query(db.mysql, "SELECT world, tile, uid, item_id, amount, message, created FROM box_entry")) return;

    MYSQL_RES *res = mysql_store_result(db.mysql);
    if (res == nullptr) return;

    for (MYSQL_ROW row; (row = mysql_fetch_row(res)) != nullptr; )
        storage[{row[0], std::atoi(row[1])}].push_back({std::atoi(row[2]), std::atoi(row[3]), std::atoi(row[4]), row[5] ? row[5] : "", row[6] ? std::atoll(row[6]) : 0, ++next_id});

    mysql_free_result(res);

    if (mysql_query(db.mysql, "SELECT world, tile, public_add, hide_names FROM box_setting")) return;
    res = mysql_store_result(db.mysql);
    if (res == nullptr) return;

    for (MYSQL_ROW row; (row = mysql_fetch_row(res)) != nullptr; )
        settings[{row[0], std::atoi(row[1])}] = {std::atoi(row[2]) != 0, std::atoi(row[3]) != 0};

    mysql_free_result(res);
}

void boxes::forget(const std::string &world, int tile)
{
    if (settings.erase({world, tile}) == 0) return;

    ::hStmt hStmt{ "DELETE FROM box_setting WHERE world = ? AND tile = ?" };
    MYSQL_BIND params[2] = { make_bind_in(world), make_bind_in(tile) };
    hStmt.bind_param(params);
    hStmt.execute();
}

bool boxes::empty(const std::string &world, int tile)
{
    auto it = storage.find({world, tile});
    return it == storage.end() || it->second.empty();
}

void boxes::clear_world(const std::string &world)
{
    std::erase_if(storage, [&world](const auto &box) { return box.first.first == world; });

    ::hStmt hStmt{ "DELETE FROM box_entry WHERE world = ?" };
    MYSQL_BIND params[1] = { make_bind_in(world) };
    hStmt.bind_param(params);
    hStmt.execute();

    std::erase_if(settings, [&world](const auto &box) { return box.first.first == world; });
    ::hStmt hSetting{ "DELETE FROM box_setting WHERE world = ?" };
    hSetting.bind_param(params);
    hSetting.execute();
}

void boxes::open(ENetEvent &event, ::world &world, const ::pos &pos, const ::item &item)
{
    show(event, world, pos, item);
}

void boxes::offer(ENetEvent &event, ::world &world, const ::pos &pos, int item_id)
{
    if (const int have = donatable(event, item_id); have > 0) ask_amount(event, item_id, have, pos);
}

void boxes::dialog(ENetEvent &event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->netid == 0) return;

    const int tilex = atoi(hPipe["tilex"].c_str()), tiley = atoi(hPipe["tiley"].c_str());
    if (tilex < 0 || tilex >= 100 || tiley < 0 || tiley >= 60) return;

    auto world = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
    if (world == worlds.end()) return;

    const int tile = cord(tilex, tiley);
    const ::pos pos{tilex, tiley};
    const ::item &item = id_to_item(world->blocks[tile].fg);
    if (!boxes::is_box(item.type)) return;

    const bool manager = is_manager(*world, pos, *pPeer);
    const std::string button = hPipe["buttonClicked"];
    std::vector<entry> &list = storage[{world->name, tile}];

    if (item.type == type::DONATION_BOX)
    {
        if (trade::is_trading(pPeer->user_id)) return;

        if ((button == "take_all" || button == "take_selected") && manager)
        {
            const bool all = (button == "take_all");
            std::vector<entry> left{};
            int taken{}, blocked{};
            for (const entry &e : list)
            {
                if (!all && hPipe[std::format("gift_{}", e.id)] != "1") { left.push_back(e); continue; }
                if (pPeer->have_slot(::slot(e.item, 0)) + e.amount > 200) { left.push_back(e); ++blocked; continue; }
                modify_item_inventory(event, ::slot(e.item, e.amount));
                ++taken;
            }
            list = std::move(left);
            persist(world->name, tile);
            pPeer->mysql_update_all();
            if (blocked) on::ConsoleMessage(event.peer, "`4Some gifts stayed because your backpack stack is full.``");
            else on::ConsoleMessage(event.peer, taken ? std::format("You retrieved {} gift(s).", taken) : "Select a gift first.");
            return;
        }

        const int item_id = atoi(hPipe["donate_item"].c_str());
        const int have = donatable(event, item_id);
        if (have <= 0) return;

        const ::item &gift = id_to_item(item_id);
        const int amount = atoi(hPipe["amount"].c_str());
        if (amount <= 0) return ask_amount(event, item_id, have, pos);
        if (amount > have) return;
        if (list.size() >= MAX_ENTRIES) { on::ConsoleMessage(event.peer, "The box is full."); return; }

        modify_item_inventory(event, ::slot(item_id, -amount));
        list.push_back({pPeer->user_id, item_id, amount, "", std::time(nullptr), ++next_id});
        persist(world->name, tile);
        pPeer->mysql_update_all();
        on::ConsoleMessage(event.peer, std::format("You donated {} {}.", amount, gift.raw_name));
        return;
    }

    const bool board = (item.type == type::BULLETIN);
    setting &s = settings[{world->name, tile}];

    if (button.starts_with("del_") && manager)
    {
        if (board && s.hide_names) return;
        const int id = atoi(button.c_str() + 4);
        std::erase_if(list, [id](const entry &e) { return e.id == id; });
        persist(world->name, tile);
        show(event, *world, pos, item);
        return;
    }

    if (button == "clear" && manager)
    {
        list.clear();
        persist(world->name, tile);
        on::ConsoleMessage(event.peer, board ? "Board cleared." : "Mailbox emptied.");
        return;
    }

    /* simpan centang Owner Options (ikut terkirim saat Add maupun OK) */
    bool changed{};
    if (board && manager)
    {
        const std::string public_add = hPipe["public_add"], hide_names = hPipe["hide_names"];
        if (!public_add.empty() && s.public_add != (public_add == "1")) s.public_add = (public_add == "1"), changed = true;
        if (!hide_names.empty() && s.hide_names != (hide_names == "1")) s.hide_names = (hide_names == "1"), changed = true;
        if (changed) persist_setting(world->name, tile);
    }

    const std::string message = clean(hPipe["message"]);
    if (message.empty())
    {
        if (changed) on::ConsoleMessage(event.peer, "Settings saved.");
        return;
    }
    if (board && !manager && !s.public_add) return;
    if (list.size() >= MAX_ENTRIES) { on::ConsoleMessage(event.peer, "It's full."); return; }

    list.push_back({pPeer->user_id, 0, 0, message, std::time(nullptr), ++next_id});
    persist(world->name, tile);
    on::ConsoleMessage(event.peer, board ? "Message added." : "Letter sent.");
}

void boxes::swap_world(const std::string &a, const std::string &b)
{
    {
        decltype(storage) moved{};
        for (auto &[key, value] : storage)
            moved[{key.first == a ? b : key.first == b ? a : key.first, key.second}] = value;
        storage.swap(moved);
    }
    {
        decltype(settings) moved{};
        for (auto &[key, value] : settings)
            moved[{key.first == a ? b : key.first == b ? a : key.first, key.second}] = value;
        settings.swap(moved);
    }
}
