#include "pch.hpp"

#include <algorithm>
#include <charconv>
#include <cctype>
#include <sstream>

#include "onVariant/ConsoleMessage.hpp"
#include "onVariant/SetBux.hpp"
#include "onVariant/CountryState.hpp"
#include "tools/display_name.hpp"
#include "tools/provider.hpp"
#include "tools/random.hpp"
#include "tools/time.hpp"
#include "database/trade.hpp"
#include "action/quit_to_exit.hpp"

#include "dev.hpp"

namespace
{
    constexpr long long MAX_GEMS = 2'000'000'000'000LL;

    void say(ENetEvent &event, const std::string &message) { on::ConsoleMessage(event.peer, message); }

    bool allowed(ENetEvent &event)
    {
        if (static_cast<::peer*>(event.peer->data)->role == role::DEVELOPER) return true;
        say(event, "`4Only Developers can use this command.``");
        return false;
    }

    std::vector<std::string> args_of(std::string_view text)
    {
        std::istringstream in{ std::string(text) };
        std::vector<std::string> args{};
        for (std::string word; in >> word; ) args.push_back(word);
        return args;
    }

    /* angka bulat >= 0, selain itu -1 */
    long long number(const std::string &text)
    {
        long long value{};
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (error != std::errc{} || end != text.data() + text.size() || value < 0) return -1;
        return value;
    }

    bool same_name(const std::string &a, const std::string &b)
    {
        return std::ranges::equal(a, b, [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
    }

    bool valid_item(long long id)
    {
        return id > 0 && id < static_cast<long long>(items.size()) && id != 18 && id != 32 && id != 112;
    }

    /* jalankan fn pada pemain: yang online langsung, yang offline lewat database */
    template <typename Fn>
    bool with_target(ENetEvent &event, const std::string &growid, Fn &&fn)
    {
        ENetPeer *online{};
        peers("", PeerSearch::EVERYONE, [&online, &growid](ENetPeer *p)
        {
            ::peer *other = static_cast<::peer*>(p->data);
            if (other && other->logged_in && !other->displaced && same_name(other->growid, growid)) online = p;
        });
        if (online != nullptr)
        {
            ENetEvent target{};
            target.peer = online;
            ::peer &peer = *static_cast<::peer*>(online->data);
            fn(peer, &target);
            peer.mysql_update_all();
            return true;
        }
        ::peer offline{};
        if (!offline.exists(growid))
        {
            say(event, std::format("`4Player `w{}`` not found.``", growid));
            return false;
        }
        offline.growid = growid;
        offline.mysql_select_all(false);
        fn(offline, static_cast<ENetEvent*>(nullptr));
        offline.mysql_update_all();
        return true;
    }

    /* kabari level baru ke dirinya dan seisi world */
    void show_level(ENetEvent &target)
    {
        ::peer &peer = *static_cast<::peer*>(target.peer->data);
        send_varlist(target.peer, { "OnPlayerLeveledUp", (unsigned)peer.level[0] });
        if (peer.netid == 0) return;

        on::CountryState(target);
        peer.display_growid = display_name(peer);
        const std::string name = peer.display_growid;
        const int netid = peer.netid;
        peers(peer.recent_worlds.back(), PeerSearch::WORLD, [&name, netid](ENetPeer *viewer)
        {
            send_varlist(viewer, { "OnNameChanged", name }, netid);
        });
    }

    /* @return jumlah yang masuk backpack (maksimal 200 per stack) */
    int give_item(::peer &peer, ENetEvent *online, short id, int count)
    {
        const int add = std::min(count, 200 - static_cast<int>(peer.have_slot(::slot(id, 0))));
        if (add <= 0) return 0;
        if (online != nullptr) modify_item_inventory(*online, ::slot(id, add));
        else peer.emplace(::slot(id, add));
        return add;
    }
}

void tumbuh(ENetEvent& event, const std::string_view text)
{
    if (!allowed(event)) return;
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->netid == 0) return;
    auto world = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
    if (world == worlds.end()) return;

    const auto args = args_of(text);
    long long filter = 0;
    if (args.size() > 1)
    {
        filter = number(args[1]);
        if (!valid_item(filter)) return say(event, "Usage: /tumbuh or /tumbuh <item id>");
    }

    int trees{}, providers{};
    for (int index = 0; index < static_cast<int>(world->blocks.size()); ++index)
    {
        ::block &block = world->blocks[index];
        if (block.fg == 0) continue;
        const ::item &item = id_to_item(block.fg);
        const ::pos pos{ index % 100, index / 100 };

        if (item.type == type::SEED)
        {
            /* boleh pakai id seed atau id bloknya (seed - 1) */
            if (filter != 0 && filter != item.id && filter != item.id - 1) continue;
            auto tree = std::ranges::find(world->trees, pos, &::tree::pos);
            if (tree == world->trees.end())
            {
                world->trees.emplace_back(0, RandomRange(1, 3), pos);
                tree = std::prev(world->trees.end());
            }
            if (ticks() - tree->tick >= static_cast<u_int>(item.tick)) continue; // @note sudah matang
            tree->tick = ticks() - static_cast<u_int>(item.tick);
            ++trees;
        }
        else if (item.type == type::PROVIDER)
        {
            if (filter != 0 && filter != item.id) continue;
            if (provider::ready(world->name, index, item.tick)) continue;
            provider::erase(world->name, index); // @note tanpa catatan waktu = siap panen
            ++providers;
        }
        else continue;

        send_tile_update(event, ::gamePacket{ .id = block.fg, .punch = pos }, block, *world);
    }
    world->save();
    say(event, std::format("`2Grown {} tree(s) and {} provider(s).``", trees, providers));
}

void setgems(ENetEvent& event, const std::string_view text)
{
    if (!allowed(event)) return;
    const auto args = args_of(text);
    const long long amount = args.size() == 3 ? number(args[2]) : -1;
    if (amount < 0 || amount > MAX_GEMS) return say(event, "Usage: /setgems <growid> <gems to add>");

    with_target(event, args[1], [&](::peer &peer, ENetEvent *online)
    {
        peer.gems = std::min(peer.gems + amount, MAX_GEMS);
        if (online) on::SetBux(*online);
        say(event, std::format("`2Added {} Gems to {}. Total: {}``", amount, peer.growid, peer.gems));
    });
}

void setlevels(ENetEvent& event, const std::string_view text)
{
    if (!allowed(event)) return;
    const auto args = args_of(text);
    const long long level = args.size() == 3 ? number(args[2]) : -1;
    if (level < 1 || level > 125) return say(event, "Usage: /setlevels <growid> <1-125>");

    with_target(event, args[1], [&](::peer &peer, ENetEvent *online)
    {
        peer.level = { static_cast<u_int>(level), 0u };
        if (online) show_level(*online);
        say(event, std::format("`2{} is now level {}.``", peer.growid, level));
    });
}

void setxp(ENetEvent& event, const std::string_view text)
{
    if (!allowed(event)) return;
    const auto args = args_of(text);
    const long long amount = args.size() == 3 ? number(args[2]) : -1;
    if (amount < 0 || amount > 1'000'000'000) return say(event, "Usage: /setxp <growid> <xp to add>");

    with_target(event, args[1], [&](::peer &peer, ENetEvent *online)
    {
        u_int level = peer.level[0];
        long long xp = static_cast<long long>(peer.level[1]) + amount;
        while (level < 125 && xp >= 50ll * (level * level + 2ll))
        {
            xp -= 50ll * (level * level + 2ll);
            ++level;
        }
        if (level >= 125) xp = std::min(xp, 50ll * (125 * 125 + 2) - 1);
        const bool leveled = level != peer.level[0];
        peer.level = { level, static_cast<u_int>(xp) };
        if (online && leveled) show_level(*online);
        say(event, std::format("`2Added {} XP to {}. Level {}, XP {}.``", amount, peer.growid, level, xp));
    });
}

void nuke(ENetEvent& event, const std::string_view text)
{
    if (!allowed(event)) return;
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->netid == 0) return;
    const std::string name = pPeer->recent_worlds.back();
    auto world = std::ranges::find(worlds, name, &::world::name);
    if (world == worlds.end()) return;

    world->nuked = !world->nuked;
    world->save();
    if (!world->nuked) return say(event, std::format("`2{} is open again.``", name));

    std::vector<ENetPeer*> players{};
    peers(name, PeerSearch::WORLD, [&players](ENetPeer *p)
    {
        if (static_cast<::peer*>(p->data)->role == role::PLAYER) players.push_back(p);
    });
    for (ENetPeer *p : players)
    {
        ENetEvent target{};
        target.peer = p;
        on::ConsoleMessage(p, "`4This world has been nuked!``");
        action::quit_to_exit(target, "", false);
    }
    say(event, std::format("`4{} has been nuked.`` Use /nuke again to reopen it.", name));
}

void give(ENetEvent& event, const std::string_view text)
{
    if (!allowed(event)) return;
    const auto args = args_of(text);
    const long long id = args.size() == 4 ? number(args[2]) : -1;
    const long long count = args.size() == 4 ? number(args[3]) : -1;
    if (!valid_item(id) || count < 1 || count > 200) return say(event, "Usage: /give <growid> <item id> <1-200>");

    with_target(event, args[1], [&](::peer &peer, ENetEvent *online)
    {
        const int added = give_item(peer, online, static_cast<short>(id), static_cast<int>(count));
        const std::string &item = id_to_item(id).raw_name;
        say(event, std::format("`2Gave {} {} to {}.``{}", added, item, peer.growid,
            added < count ? " `4The rest doesn't fit (200 per item).``" : ""));
        if (online && added > 0) on::ConsoleMessage(online->peer, std::format("You received `w{} {}``.", added, item));
    });
}

void drop_cmd(ENetEvent& event, const std::string_view text)
{
    if (!allowed(event)) return;
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    if (pPeer->netid == 0 || trade::is_trading(pPeer->user_id)) return;
    auto world = std::ranges::find(worlds, pPeer->recent_worlds.back(), &::world::name);
    if (world == worlds.end()) return;

    const auto args = args_of(text);
    const long long id = args.size() == 3 ? number(args[1]) : -1;
    const long long count = args.size() == 3 ? number(args[2]) : -1;
    if (!valid_item(id) || count < 1 || count > 200) return say(event, "Usage: /drop <item id> <1-200>");
    if (id_to_item(id).cat & CAT_UNTRADEABLE) return say(event, "`4That item can't be dropped.``");

    const short item = static_cast<short>(id);
    const int owned = pPeer->have_slot(::slot(item, 0));
    const int from_inventory = std::min<int>(owned, count);
    const int shortfall = static_cast<int>(count) - from_inventory;

    if (from_inventory > 0)
    {
        if (world->objects.size() >= MAX_WORLD_OBJECTS) return say(event, "`4This world has too many dropped items!``");
        const ::pos at{ pPeer->pos.x + (pPeer->facing_left ? -32.0f : 32.0f), pPeer->pos.y };
        modify_item_inventory(event, ::slot(item, -from_inventory));
        add_object(event, ::slot(item, from_inventory), at, *world);
    }
    if (shortfall > 0) // @note kekurangannya diberikan seperti /give
        give_item(*pPeer, &event, item, shortfall);

    pPeer->mysql_update_all();
    say(event, std::format("`2Dropped {} and gave {} {}.``", from_inventory, shortfall, id_to_item(item).raw_name));
}
