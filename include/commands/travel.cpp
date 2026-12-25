#include "pch.hpp"

#include <algorithm>
#include <ctime>
#include <fstream>

#include "database/social.hpp"
#include "onVariant/ConsoleMessage.hpp"
#include "tools/create_dialog.hpp"
#include "warp.hpp"

#include "travel.hpp"

namespace
{
    constexpr std::size_t MAX_FAV = 20;

    ::peer &data(ENetEvent &event) { return *static_cast<::peer*>(event.peer->data); }

    void say(ENetEvent &event, const std::string &message) { on::ConsoleMessage(event.peer, message); }

    /* nama world sudah lolos isalnum di join_request, jadi aman dimasukkan ke query */
    bool run(const std::string &query)
    {
        if (!mysql_query(db.mysql, query.c_str())) return true;
        print(mysql_error(db.mysql));
        return false;
    }

    std::vector<std::string> column(const std::string &query)
    {
        std::vector<std::string> out{};
        if (!run(query)) return out;

        MYSQL_RES *res = mysql_store_result(db.mysql);
        if (res == nullptr) return out;
        for (MYSQL_ROW row; (row = mysql_fetch_row(res)) != nullptr; )
            if (row[0] != nullptr) out.emplace_back(row[0]);
        mysql_free_result(res);
        return out;
    }

    std::string home_of(int uid)
    {
        const auto rows = column(std::format("SELECT world FROM peer_home WHERE uid = {}", uid));
        return rows.empty() ? std::string{} : rows.front();
    }

    std::vector<std::string> favs_of(int uid)
    {
        return column(std::format("SELECT world FROM peer_fav WHERE uid = {} ORDER BY world", uid));
    }

    void go(ENetEvent &event, const std::string &world)
    {
        ::peer &p = data(event);
        if (p.netid == 0) return;
        if (p.recent_worlds.back() == world) return say(event, std::format("You are already in `w{}``.", world));
        warp(event, "/warp " + world); // @note ban, nuke, dan level minimum tetap dicek join_request
    }

    void show_fav(ENetEvent &event)
    {
        ::peer &p = data(event);
        const std::string here = p.recent_worlds.back();
        const auto list = favs_of(p.user_id);
        const std::string home = home_of(p.user_id);

        ::create_dialog dialog{};
        dialog.set_default_color("`o")
            .add_label_with_icon("big", "`wFavorite Worlds``", 3802)
            .add_smalltext(std::format("{} / {} worlds saved.", list.size(), MAX_FAV));

        if (!home.empty()) dialog.add_button("home", std::format("`2Home: {}``", home));
        dialog.add_spacer("small");

        if (list.empty()) dialog.add_textbox("No favorite worlds yet.");
        for (const std::string &name : list) dialog.add_button("go_" + name, "`w" + name + "``");
        dialog.add_spacer("small");

        if (std::ranges::find(list, here) != list.end())
            dialog.add_button("remove", std::format("`4Remove {} from favorites``", here));
        else if (list.size() < MAX_FAV)
            dialog.add_button("add", std::format("`2Add {} to favorites``", here));

        for (const std::string &name : list)
            if (name != here) dialog.add_checkbox("del_" + name, "Remove " + name, false);
        if (!list.empty()) dialog.add_button("remove_checked", "Remove checked worlds");

        send_varlist(event.peer, {
            "OnDialogRequest",
            dialog.embed_data("world", here).end_dialog("fav", "Close", "")
        });
    }
}

void sethome(ENetEvent& event, const std::string_view text)
{
    ::peer &p = data(event);
    if (p.netid == 0) return;

    if (text.ends_with(" off"))
    {
        if (run(std::format("DELETE FROM peer_home WHERE uid = {}", p.user_id))) say(event, "Home world removed.");
        return;
    }
    const std::string here = p.recent_worlds.back();
    if (run(std::format("REPLACE INTO peer_home (uid, world) VALUES ({}, '{}')", p.user_id, here)))
        say(event, std::format("`2`w{}`` is now your home world. Type `w/home`` to go there.``", here));
    else say(event, "`4Failed to save home world.``");
}

void home(ENetEvent& event, const std::string_view text)
{
    const std::string world = home_of(data(event).user_id);
    if (world.empty()) return say(event, "You have no home world. Go to a world and type `w/sethome``.");
    go(event, world);
}

void fav(ENetEvent& event, const std::string_view text)
{
    if (data(event).netid != 0) show_fav(event);
}

void fav_dialog(ENetEvent& event, const ::hPipe &hPipe)
{
    ::peer &p = data(event);
    if (p.netid == 0) return;

    const std::string button = hPipe["buttonClicked"];
    const auto list = favs_of(p.user_id);
    const auto saved = [&list](const std::string &name) { return std::ranges::find(list, name) != list.end(); };
    const auto remove = [&p](const std::string &name)
    {
        run(std::format("DELETE FROM peer_fav WHERE uid = {} AND world = '{}'", p.user_id, name));
    };

    if (button == "home") return home(event, "/home");
    if (button.starts_with("go_"))
    {
        const std::string name = button.substr(3);
        if (saved(name)) go(event, name); // @note hanya nama dari daftar sendiri, paket dialog bisa dipalsukan
        return;
    }
    if (button == "add" || button == "remove")
    {
        const std::string here = p.recent_worlds.back();
        if (hPipe["world"] != here) return say(event, "`4You changed worlds, open /fav again.``");

        if (button == "remove") remove(here);
        else if (!saved(here) && list.size() < MAX_FAV)
            run(std::format("REPLACE INTO peer_fav (uid, world) VALUES ({}, '{}')", p.user_id, here));
        return show_fav(event);
    }
    if (button == "remove_checked")
    {
        for (const std::string &name : list)
            if (hPipe["del_" + name] == "1") remove(name);
        return show_fav(event);
    }
}

void rgo(ENetEvent& event, const std::string_view text)
{
    ::peer &p = data(event);
    if (p.netid == 0) return;
    if (p.reply_uid == 0) return say(event, "Nobody has sent you a `w/msg`` yet.");

    ENetPeer *target = social::find_online_peer_by_uid(p.reply_uid);
    if (target == nullptr) return say(event, "That player is not online anymore.");

    const ::peer &other = *static_cast<::peer*>(target->data);
    if (other.netid == 0) return say(event, std::format("`w{}`` is not in a world right now.", other.growid));
    if (social::is_ignoring(other.user_id, p.user_id)) return say(event, "`4That player is ignoring you.``");
    go(event, other.recent_worlds.back());
}

void stats(ENetEvent& event, const std::string_view text)
{
    ::peer &p = data(event);

    int online{};
    peers("", PeerSearch::EVERYONE, [&online](ENetPeer *peer)
    {
        const ::peer *other = static_cast<::peer*>(peer->data);
        if (other != nullptr && other->logged_in && !other->displaced) ++online;
    });

    const u_int lvl = p.level[0];
    const std::string home = home_of(p.user_id);
    const std::string age = (p.created_at > 0)
        ? std::format("{} days", (std::time(nullptr) - p.created_at) / 86400)
        : std::string("new");

    send_varlist(event.peer, {
        "OnDialogRequest",
        ::create_dialog()
            .set_default_color("`o")
            .add_label_with_icon("big", std::format("`w{}'s Stats``", p.growid), 18)
            .add_textbox(std::format("Role: `w{}``", p.role == role::DEVELOPER ? "Developer" : p.role == role::MODERATOR ? "Moderator" : "Player"))
            .add_textbox(std::format("Level: `w{}``  XP: `w{} / {}``", lvl, p.level[1], 50 * (lvl * lvl + 2)))
            .add_textbox(std::format("Gems: `w{}``", p.gems))
            .add_textbox(std::format("Backpack slots: `w{}``", p.slot_size))
            .add_textbox(std::format("World Locks in storage: `w{}``", p.wl_storage))
            .add_textbox(std::format("World Locks in backpack: `w{}`` (WL {}, DL {}, BGL {})",
                p.have_slot({ 242, 0 }) + p.have_slot({ 1796, 0 }) * 100 + p.have_slot({ 7188, 0 }) * 10000,
                p.have_slot({ 242, 0 }), p.have_slot({ 1796, 0 }), p.have_slot({ 7188, 0 })))
            .add_textbox(std::format("Total World Locks: `w{}``",
                static_cast<long long>(p.wl_storage) + p.have_slot({ 242, 0 }) + p.have_slot({ 1796, 0 }) * 100 + p.have_slot({ 7188, 0 }) * 10000))
            .add_textbox(std::format("Account age: `w{}``", age))
            .add_spacer("small")
            .add_textbox(std::format("Current world: `w{}``", p.netid ? p.recent_worlds.back() : std::string("-")))
            .add_textbox(std::format("Home world: `w{}``", home.empty() ? std::string("-") : home))
            .add_textbox(std::format("Favorite worlds: `w{}``", favs_of(p.user_id).size()))
            .add_textbox(std::format("Players online: `w{}``", online))
            .end_dialog("stats", "Close", "")
    });
}

void rules(ENetEvent& event, const std::string_view text)
{
    std::vector<std::string> lines{};
    std::ifstream file("rules.txt"); // @note di folder main.exe, boleh tidak ada
    for (std::string line; lines.size() < 30 && std::getline(file, line); )
    {
        std::erase(line, '\r');
        std::ranges::replace(line, '|', '/'); // @note '|' merusak format dialog
        if (!line.empty()) lines.emplace_back(line);
    }
    if (lines.empty())
        lines = {
            "1. No scamming.",
            "2. No hacks, bots, or bug abuse.",
            "3. Be respectful. No spam or insults.",
            "4. Never share your password.",
            "5. Follow Moderator and Developer instructions."
        };

    ::create_dialog dialog{};
    dialog.set_default_color("`o").add_label_with_icon("big", "`wServer Rules``", 18).add_spacer("small");
    for (const std::string &line : lines) dialog.add_textbox(line);

    send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("rules", "Close", "") });
}
