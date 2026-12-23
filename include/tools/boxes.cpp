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
        const auto it = storage.find({world.name, cord(pos.x_int(), pos.y_int())});
        const std::vector<entry> list = (it == storage.end()) ? std::vector<entry>{} : it->second;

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
                for (const entry &e : list)
                    dialog.add_label_with_icon("small", std::format("{} x{} from `w{}``", id_to_item(e.item).raw_name, e.amount, username_of(e.uid)), e.item);
                if (!list.empty()) dialog.add_button("take", "Take all");
            }
            dialog.add_item_picker("donate_item", "`wDonate an item``", "Choose an item to donate!");
        }
        else
        {
            const bool readable = (item.type == type::BULLETIN) || manager;
            if (readable)
            {
                if (list.empty()) dialog.add_textbox("No messages yet.");
                for (const entry &e : list)
                {
                    const std::string text = std::format("`w{}``{}: `2{}``", username_of(e.uid), stamp(e.created), e.message);
                    if (manager) dialog.add_label_with_icon_button("small", text, letter_icon(item.id), std::format("del_{}", e.id));
                    else dialog.add_label_with_icon("small", text, letter_icon(item.id));
                }
                dialog.add_spacer("small");
            }
            if (manager)
            {
                dialog.add_label_with_icon("big", "`wOwner Options``", 242)
                    .add_smalltext("To remove an individual comment, press the icon to the left of it.");
                if (!list.empty()) dialog.add_button("clear", "Clear all");
            }
            dialog.add_text_input("message", item.type == type::BULLETIN ? "Add to conversation?" : "Leave a message:", std::string{}, 100);
        }
        send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("box", "Close", "OK") });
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

        if (button == "take" && manager)
        {
            std::vector<entry> left{};
            for (const entry &e : list)
            {
                if (pPeer->have_slot(::slot(e.item, 0)) + e.amount > 200) { left.push_back(e); continue; }
                modify_item_inventory(event, ::slot(e.item, e.amount));
            }
            list = std::move(left);
            persist(world->name, tile);
            pPeer->mysql_update_all();
            on::ConsoleMessage(event.peer, list.empty() ? "You took everything." : "Some items stayed because your backpack stack is full.");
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

    if (button.starts_with("del_") && manager)
    {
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
        on::ConsoleMessage(event.peer, "Cleared.");
        return;
    }

    const std::string message = clean(hPipe["message"]);
    if (message.empty()) return;
    if (list.size() >= MAX_ENTRIES) { on::ConsoleMessage(event.peer, "It's full."); return; }

    list.push_back({pPeer->user_id, 0, 0, message, std::time(nullptr), ++next_id});
    persist(world->name, tile);
    on::ConsoleMessage(event.peer, "Message sent.");
}
