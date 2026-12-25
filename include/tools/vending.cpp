#include "pch.hpp"

#include <algorithm>
#include <map>

#include "database/trade.hpp"
#include "onVariant/ConsoleMessage.hpp"
#include "tools/create_dialog.hpp"

#include "vending.hpp"

namespace
{
    constexpr int WL = 242, DL = 1796, BGL = 7188;
    constexpr int MAX_STOCK = 100'000, MAX_PRICE = 200'000;

    /* price > 0: sekian WL per item. price < 0: sekian item per 1 WL. 0: belum dijual */
    struct shop { int item{}; int stock{}; int price{}; int earned{}; };
    std::map<std::pair<std::string, int>, shop> shops{};

    void persist(const std::string &world, int tile)
    {
        const shop &s = shops[{world, tile}];
        ::hStmt hStmt{ "REPLACE INTO vending (world, tile, item, stock, price, earned) VALUES (?, ?, ?, ?, ?, ?)" };
        MYSQL_BIND params[6] = { make_bind_in(world), make_bind_in(tile), make_bind_in(s.item), make_bind_in(s.stock), make_bind_in(s.price), make_bind_in(s.earned) };
        hStmt.bind_param(params);
        hStmt.execute();
    }

    /* bukan can_place: world public meloloskan siapa pun */
    bool owns(const ::world &world, const ::pos &pos, const ::peer &peer)
    {
        return peer.role == role::DEVELOPER || world.tile_owner_id(pos) == peer.user_id;
    }

    bool sellable(const ::item &item)
    {
        if (item.id == 0 || item.id == 18 || item.id == 32 || item.id == 112) return false;
        if (item.id == WL || item.id == DL || item.id == BGL) return false;
        return !(item.cat & CAT_UNTRADEABLE);
    }

    std::string price_text(int price)
    {
        if (price > 0) return std::format("`w{}`` World Lock per item", price);
        if (price < 0) return std::format("`w{}`` items per World Lock", -price);
        return "`4not for sale``";
    }

    std::string stock_status_text(int stock)
    {
        if (stock <= 0)  return "`4OUT OF STOCK``";
        if (stock <= 10) return "`9RUNNING LOW``";
        return "`2IN STOCK``";
    }

    /* 0 = jumlah tidak sah */
    long long cost_of(int price, int amount)
    {
        if (amount <= 0 || price == 0) return 0;
        if (price > 0) return static_cast<long long>(price) * amount;
        return (amount % -price == 0) ? amount / -price : 0;
    }

    void refresh(ENetEvent &event, ::world &world, int tile)
    {
        ::gamePacket packet{};
        packet.punch = ::pos{ tile % 100, tile / 100 };
        send_tile_update(event, std::move(packet), world.blocks[tile], world);
    }

    /* bayar pakai WL, DL/BGL dipecah kalau WL kurang */
    bool pay(ENetEvent &event, long long cost)
    {
        ::peer *pPeer = static_cast<::peer*>(event.peer->data);
        const int had_wl = pPeer->have_slot(::slot(WL, 0)), had_dl = pPeer->have_slot(::slot(DL, 0)), had_bgl = pPeer->have_slot(::slot(BGL, 0));
        if (had_wl + 100ll * had_dl + 10000ll * had_bgl < cost) return false;

        long long wl = had_wl - cost, dl = had_dl, bgl = had_bgl;
        while (wl < 0)
        {
            if (dl == 0) --bgl, dl += 100;
            --dl, wl += 100;
        }
        if (bgl != had_bgl) modify_item_inventory(event, ::slot(BGL, static_cast<short>(bgl - had_bgl)));
        if (dl != had_dl) modify_item_inventory(event, ::slot(DL, static_cast<short>(dl - had_dl)));
        if (wl != had_wl) modify_item_inventory(event, ::slot(WL, static_cast<short>(wl - had_wl)));
        return true;
    }

    void collect(ENetEvent &event, shop &s)
    {
        ::peer *pPeer = static_cast<::peer*>(event.peer->data);
        const int before = s.earned;
        for (const auto &[id, value] : { std::pair{BGL, 10000}, std::pair{DL, 100}, std::pair{WL, 1} })
        {
            const int give = std::min<int>(s.earned / value, 200 - pPeer->have_slot(::slot(id, 0)));
            if (give <= 0) continue;
            s.earned -= give * value;
            modify_item_inventory(event, ::slot(id, give));
        }
        on::ConsoleMessage(event.peer, std::format("You collected {} World Locks worth.{}", before - s.earned, s.earned ? " `4Backpack full, the rest stays inside.``" : ""));
    }
}

void vending::load()
{
    if (mysql_query(db.mysql, "SELECT world, tile, item, stock, price, earned FROM vending")) return;

    MYSQL_RES *res = mysql_store_result(db.mysql);
    if (res == nullptr) return;

    for (MYSQL_ROW row; (row = mysql_fetch_row(res)) != nullptr; )
        shops[{row[0], std::atoi(row[1])}] = {std::atoi(row[2]), std::atoi(row[3]), std::atoi(row[4]), std::atoi(row[5])};

    mysql_free_result(res);
}

bool vending::empty(const std::string &world, int tile)
{
    const auto it = shops.find({world, tile});
    return it == shops.end() || (it->second.stock <= 0 && it->second.earned <= 0);
}

void vending::erase(const std::string &world, int tile)
{
    if (shops.erase({world, tile}) == 0) return;

    ::hStmt hStmt{ "DELETE FROM vending WHERE world = ? AND tile = ?" };
    MYSQL_BIND params[2] = { make_bind_in(world), make_bind_in(tile) };
    hStmt.bind_param(params);
    hStmt.execute();
}

void vending::clear_world(const std::string &world)
{
    std::erase_if(shops, [&world](const auto &entry) { return entry.first.first == world; });

    ::hStmt hStmt{ "DELETE FROM vending WHERE world = ?" };
    MYSQL_BIND params[1] = { make_bind_in(world) };
    hStmt.bind_param(params);
    hStmt.execute();
}

void vending::swap_world(const std::string &a, const std::string &b)
{
    decltype(shops) moved{};
    for (auto &[key, value] : shops)
        moved[{key.first == a ? b : key.first == b ? a : key.first, key.second}] = value;
    shops.swap(moved);
}

void vending::write_extra(const std::string &world, int tile, ::blob &blob)
{
    const auto it = shops.find({world, tile});
    const shop s = (it == shops.end()) ? shop{} : it->second;
    blob.u32(s.stock > 0 ? s.item : 0);
    blob.i32(s.price);
}

void vending::open(ENetEvent &event, ::world &world, const ::pos &pos, const ::item &item)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    const auto it = shops.find({world.name, cord(pos.x_int(), pos.y_int())});
    const shop s = (it == shops.end()) ? shop{} : it->second;

    ::create_dialog dialog{};
    dialog.set_default_color("`o")
        .add_label_with_icon("big", std::format("`w{}``", item.raw_name), item.id)
        .add_spacer("small")
        .embed_data("tilex", pos.x_int())
        .embed_data("tiley", pos.y_int());

    if (world.owner == 0)
    {
        dialog.add_textbox("`4This machine only works in a `` `2World-Locked`` `4world.``");
        send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("vending", "Close", "") });
        return;
    }

    const bool manager = owns(world, pos, *pPeer);
    if (s.item != 0)
        dialog.add_label_with_icon("small", std::format("`2{}``", id_to_item(s.item).raw_name), s.item)
            .add_smalltext(std::format("Stock: `w{}`` ({})  -  Price: {}", s.stock, stock_status_text(s.stock), price_text(s.price)))
            .add_spacer("small");

    if (manager)
    {
        if (s.item == 0 || s.stock == 0)
            dialog.add_item_picker("stockitem", "`wPut an item in``", "Choose an item to put in the machine!");
        if (s.item != 0)
        {
            dialog.add_text_input("price", "`wSet price:``", std::to_string(std::abs(s.price)), 6)
                .add_checkbox("perlock", "Items per World Lock (off: World Locks per item)", s.price < 0)
                .add_spacer("small")
                .add_button("addstock", "`2+ Add Stock From Backpack``");
            if (s.stock > 0) dialog.add_button("pullstock", "`4x Take Out Items``");
        }
        dialog.add_spacer("small")
            .add_smalltext(std::format("Earnings so far: `w{}`` World Locks", s.earned));
        if (s.earned > 0) dialog.add_button("collect", "`2$ Collect World Locks``");
        send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("vending", "Close", "OK") });
        return;
    }

    if (s.item == 0 || s.stock <= 0 || s.price == 0)
    {
        dialog.add_textbox("`4This machine is currently out of order.``");
        send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("vending", "Close", "") });
        return;
    }
    dialog.add_text_input("amount", "`wHow many to buy:``", std::to_string(s.price < 0 ? -s.price : 1), 3)
        .add_spacer("small")
        .add_button("buy", "`2Buy``");
    send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("vending", "Close", "") });
}

void vending::dialog(ENetEvent &event, const ::hPipe &hPipe)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->netid == 0 || trade::is_trading(pPeer->user_id)) return;

    auto world = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
    if (world == worlds.end() || world->owner == 0) return;

    const int x = atoi(hPipe["tilex"].c_str()), y = atoi(hPipe["tiley"].c_str());
    if (x < 0 || x >= 100 || y < 0 || y >= 60) return;
    const int tile = cord(x, y);
    const ::pos pos{x, y};
    const ::item &machine = id_to_item(world->blocks[tile].fg);
    if (machine.type != type::VENDING_MACHINE) return;

    const std::string button = hPipe["buttonClicked"];
    const bool manager = owns(*world, pos, *pPeer);
    shop &s = shops[{world->name, tile}];

    if (button == "buy" || button == "confirm")
    {
        const int amount = atoi(hPipe["amount"].c_str());
        const long long cost = cost_of(s.price, amount);
        if (s.item == 0 || amount > s.stock || cost <= 0)
        {
            on::ConsoleMessage(event.peer, s.price < 0 ? std::format("`4Buy a multiple of {}, up to the stock.``", -s.price) : std::string("`4Not enough stock.``"));
            return;
        }
        if (pPeer->have_slot(::slot(s.item, 0)) + amount > 200)
        {
            on::ConsoleMessage(event.peer, "`4Your backpack can't hold that many.``");
            return;
        }
        if (button == "buy")
        {
            ::create_dialog confirm{};
            confirm.set_default_color("`o")
                .add_label_with_icon("big", "`wConfirm Purchase``", s.item)
                .add_textbox(std::format("Buy `w{} {}`` for `w{}`` World Locks?", amount, id_to_item(s.item).raw_name, cost))
                .embed_data("tilex", x).embed_data("tiley", y)
                .embed_data("amount", amount).embed_data("item", s.item).embed_data("price", s.price)
                .add_button("confirm", "`2Yes, buy it``");
            send_varlist(event.peer, { "OnDialogRequest", confirm.end_dialog("vending", "Cancel", "") });
            return;
        }
        /* harga atau isi bisa berubah sejak dialog dibuka */
        if (atoi(hPipe["item"].c_str()) != s.item || atoi(hPipe["price"].c_str()) != s.price)
        {
            on::ConsoleMessage(event.peer, "`4The machine changed, nothing was bought.``");
            return;
        }
        if (static_cast<long long>(s.earned) + cost > 1'000'000'000) return;
        if (!pay(event, cost))
        {
            on::ConsoleMessage(event.peer, "`4You don't have enough World Locks.``");
            return;
        }
        s.stock -= amount;
        s.earned += static_cast<int>(cost);
        modify_item_inventory(event, ::slot(s.item, amount));
        on::ConsoleMessage(event.peer, std::format("You bought {} {} for {} World Locks.", amount, id_to_item(s.item).raw_name, cost));
        persist(world->name, tile);
        refresh(event, *world, tile);
        pPeer->mysql_update_all(); // @note cegah barang ganda kalau server mati mendadak
        return;
    }

    if (!manager) return;

    if (const int chosen = atoi(hPipe["stockitem"].c_str()); chosen > 0)
    {
        if (s.stock > 0 || chosen >= static_cast<int>(items.size())) return;
        if (!sellable(id_to_item(chosen)))
        {
            on::ConsoleMessage(event.peer, "`4You can't sell that.``");
            return;
        }
        const int have = pPeer->have_slot(::slot(chosen, 0));
        if (have <= 0) return;
        s.item = chosen, s.stock = have, s.price = 0;
        modify_item_inventory(event, ::slot(chosen, -have));
    }
    else
    {
        if (s.item != 0 && hPipe.contains("price"))
        {
            const int price = std::clamp(atoi(hPipe["price"].c_str()), 0, MAX_PRICE);
            s.price = (hPipe["perlock"] == "1") ? -std::min(price, 200) : price;
        }
        if (button == "addstock" && s.item != 0)
        {
            const int give = std::min<int>(pPeer->have_slot(::slot(s.item, 0)), MAX_STOCK - s.stock);
            if (give <= 0) on::ConsoleMessage(event.peer, "`4Nothing to add.``");
            else s.stock += give, modify_item_inventory(event, ::slot(s.item, -give));
        }
        else if (button == "pullstock" && s.stock > 0)
        {
            const int take = std::min<int>(s.stock, 200 - pPeer->have_slot(::slot(s.item, 0)));
            if (take <= 0) on::ConsoleMessage(event.peer, "`4Your backpack stack is full.``");
            else s.stock -= take, modify_item_inventory(event, ::slot(s.item, take));
        }
        else if (button == "collect" && s.earned > 0) collect(event, s);
    }

    persist(world->name, tile);
    refresh(event, *world, tile);
    pPeer->mysql_update_all();
    if (!button.empty() || hPipe.contains("stockitem")) vending::open(event, *world, pos, machine);
}
