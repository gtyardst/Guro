#include "pch.hpp"

#include <algorithm>
#include <cctype>
#include <map>
#include <sstream>

#include "action/join_request.hpp"
#include "action/quit_to_exit.hpp"
#include "action/respawn.hpp"
#include "database/trade.hpp"
#include "onVariant/ConsoleMessage.hpp"
#include "tools/ban.hpp"
#include "tools/create_dialog.hpp"

#include "extra.hpp"
#include "moderation.hpp"

namespace
{
    std::map<int, std::time_t> mutes{}; // @note uid -> waktu habis

    ::peer &data(ENetPeer *peer) { return *static_cast<::peer*>(peer->data); }

    void say(ENetEvent &event, const std::string &message) { on::ConsoleMessage(event.peer, message); }

    std::string lower(std::string text)
    {
        for (char &c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return text;
    }

    std::vector<std::string> args_of(std::string_view text)
    {
        std::istringstream in{ std::string(text) };
        std::vector<std::string> args{};
        for (std::string word; in >> word; ) args.push_back(word);
        return args;
    }

    bool staff(ENetEvent &event)
    {
        if (data(event.peer).role != role::PLAYER) return true;
        say(event, "`4Only Developers and Moderators can use this command.``");
        return false;
    }

    /* nama persis, atau awalan minimal 3 huruf yang hanya cocok dengan satu pemain */
    ENetPeer *find_player(ENetEvent &event, const std::string &name, bool world_only)
    {
        const std::string wanted = lower(name);
        ENetPeer *exact{};
        std::vector<ENetPeer*> partial{};
        const std::string here = data(event.peer).recent_worlds.back();
        peers("", PeerSearch::EVERYONE, [&](ENetPeer *p)
        {
            ::peer &other = data(p);
            if (!other.logged_in || other.displaced) return;
            if (world_only && (other.netid == 0 || other.recent_worlds.back() != here)) return;
            const std::string growid = lower(other.growid);
            if (growid == wanted) exact = p;
            else if (wanted.size() >= 3 && growid.starts_with(wanted)) partial.emplace_back(p);
        });
        if (exact) return exact;
        if (partial.size() == 1) return partial.front();
        say(event, partial.empty() ? std::format("`4Player `w{}`` not found{}.``", name, world_only ? " in this world" : "")
                                   : std::string("`4More than one player matches, type more of the name.``"));
        return nullptr;
    }

    /* staff tidak bisa ditindak oleh yang rolenya sama atau lebih rendah */
    bool protected_from(const ::peer &actor, const ::peer &target)
    {
        return target.role != role::PLAYER && target.role >= actor.role;
    }

    void world_message(const std::string &world, const std::string &message)
    {
        peers(world, PeerSearch::WORLD, [&message](ENetPeer *p) { on::ConsoleMessage(p, message); });
    }

    void set_pos(ENetPeer *peer, const ::pos &pos)
    {
        ::peer &p = data(peer);
        p.pos = pos;
        send_varlist(peer, { "OnSetPos", CL_Vec2f{pos.x, pos.y} }, p.netid);
    }

    void move_to(ENetPeer *peer, const std::string &world, const ::pos &pos)
    {
        ::peer &p = data(peer);
        if (p.netid == 0 || p.recent_worlds.back() != world)
        {
            ENetEvent target{};
            target.peer = peer;
            action::quit_to_exit(target, "", true);
            action::join_request(target, "", world);
        }
        if (p.netid != 0 && p.recent_worlds.back() == world) set_pos(peer, pos);
    }

    void set_mute(int user_id, std::time_t until)
    {
        if (until == 0) mutes.erase(user_id);
        else mutes[user_id] = until;

        const std::string query = (until == 0)
            ? std::format("DELETE FROM mute WHERE uid = {}", user_id)
            : std::format("REPLACE INTO mute (uid, until_time) VALUES ({}, {})", user_id, static_cast<long long>(until));
        mysql_query(db.mysql, query.c_str());
    }

    void apply_mute(ENetEvent &event, ENetPeer *target, int minutes, const std::string &reason = "")
    {
        ::peer &actor = data(event.peer), &other = data(target);
        if (&actor == &other || protected_from(actor, other)) return say(event, "`4You can't mute that player.``");

        set_mute(other.user_id, std::time(nullptr) + minutes * 60);
        records::punishment(other.growid, actor.growid, "mute", reason.empty() ? std::format("{} minutes", minutes) : std::format("{} minutes: {}", minutes, reason));
        on::ConsoleMessage(target, std::format("`4You have been muted for {} minutes.``{}", minutes, reason.empty() ? "" : " Reason: " + reason));
        say(event, std::format("`w{}`` muted for {} minutes.", other.growid, minutes));
    }

    void command_on_player(ENetEvent &event, std::string_view text, const std::string &action)
    {
        const auto args = args_of(text);
        if (args.size() < 2) return say(event, std::format("Usage: `w/{} <name>``", action));
        if (data(event.peer).netid == 0) return;
        if (ENetPeer *target = find_player(event, args[1], true)) moderation::act(event, action, target, records::rest(text, 2));
    }
}

void moderation::load()
{
    if (mysql_query(db.mysql, "SELECT uid, until_time FROM mute")) return;

    MYSQL_RES *res = mysql_store_result(db.mysql);
    if (res == nullptr) return;

    for (MYSQL_ROW row; (row = mysql_fetch_row(res)) != nullptr; )
        mutes[std::atoi(row[0])] = static_cast<std::time_t>(std::atoll(row[1]));

    mysql_free_result(res);
}

bool moderation::is_muted(int user_id)
{
    const auto it = mutes.find(user_id);
    return it != mutes.end() && std::time(nullptr) < it->second;
}

bool moderation::blocked_if_muted(ENetEvent &event)
{
    if (!is_muted(data(event.peer).user_id)) return false;
    say(event, "`4You are muted.``");
    return true;
}

bool moderation::has_world_rights(const ::world &world, int user_id, int role)
{
    if (role != role::PLAYER) return true;
    return world.owner != 0 && (world.owner == user_id || std::ranges::find(world.access, user_id) != world.access.end());
}

ENetPeer *moderation::by_netid(ENetEvent &event, int netid)
{
    ENetPeer *found{};
    if (data(event.peer).netid == 0 || netid <= 0) return found;
    peers(data(event.peer).recent_worlds.back(), PeerSearch::WORLD, [&found, netid](ENetPeer *p)
    {
        if (data(p).netid == netid) found = p;
    });
    return found;
}

bool moderation::act(ENetEvent &event, const std::string &action, ENetPeer *target, const std::string &reason)
{
    ::peer &actor = data(event.peer), &other = data(target);
    if (actor.netid == 0 || other.netid == 0 || other.recent_worlds.back() != actor.recent_worlds.back()) return false;

    auto world = std::ranges::find(worlds, actor.recent_worlds.back(), &::world::name);
    if (world == worlds.end()) return false;

    if (&actor == &other)
    {
        say(event, "`4You can't do that to yourself.``");
        return false;
    }

    bool allowed = has_world_rights(*world, actor.user_id, actor.role);
    if (!allowed && action != "ban") // @note pemilik area lock boleh kick/pull orang di areanya
    {
        const ::tile_lock *lock = world->tile_lock_covering(other.pos.by_32(true));
        allowed = lock && (lock->owner == actor.user_id || std::ranges::find(lock->access, actor.user_id) != lock->access.end());
    }
    if (!allowed || protected_from(actor, other) || (actor.role == role::PLAYER && other.user_id == world->owner))
    {
        say(event, std::format("`4You can't {} that player here.``", action));
        return false;
    }

    ENetEvent target_event{};
    target_event.peer = target;
    const std::string name = world->name;

    if (action == "kick")
    {
        world_message(name, std::format("`w{}`` `4kicks`` `w{}``!", actor.growid, other.growid));
        action::respawn(target_event, "");
        other.pos = other.rest_pos;
    }
    else if (action == "pull")
    {
        trade::cancel(target);
        set_pos(target, actor.pos);
        world_message(name, std::format("`w{}`` `5pulls`` `w{}``!", actor.growid, other.growid));
    }
    else if (action == "ban")
    {
        ban::add_world(name, other.user_id);
        records::punishment(other.growid, actor.growid, "world ban", reason.empty() ? name : std::format("{}: {}", name, reason));
        if (!reason.empty()) on::ConsoleMessage(target, "`4Reason:`` " + reason);
        world_message(name, std::format("`w{}`` `4bans`` `w{}`` for 1 hour. (`w/uba`` to unban)", actor.growid, other.growid));
        action::quit_to_exit(target_event, "", false);
    }
    return true;
}

void kick(ENetEvent& event, const std::string_view text) { command_on_player(event, text, "kick"); }
void pull(ENetEvent& event, const std::string_view text) { command_on_player(event, text, "pull"); }
void world_ban(ENetEvent& event, const std::string_view text) { command_on_player(event, text, "ban"); }

void uba(ENetEvent& event, const std::string_view)
{
    ::peer &actor = data(event.peer);
    if (actor.netid == 0) return;
    auto world = std::ranges::find(worlds, actor.recent_worlds.back(), &::world::name);
    if (world == worlds.end()) return;
    if (!moderation::has_world_rights(*world, actor.user_id, actor.role))
        return say(event, "`4You don't have access to this world.``");

    ban::clear_world(world->name);
    say(event, "You've unbanned everybody from this world.");
}

void mute(ENetEvent& event, const std::string_view text)
{
    if (!staff(event)) return;
    const auto args = args_of(text);
    if (args.size() < 2) return say(event, "Usage: `w/mute <name> [minutes]``");
    const bool timed = args.size() > 2 && std::ranges::all_of(args[2], [](unsigned char c) { return std::isdigit(c); });
    const int minutes = std::clamp(timed ? std::atoi(args[2].c_str()) : 10, 1, 1440);
    if (ENetPeer *target = find_player(event, args[1], false)) apply_mute(event, target, minutes, records::rest(text, timed ? 3 : 2));
}

void unmute(ENetEvent& event, const std::string_view text)
{
    if (!staff(event)) return;
    const auto args = args_of(text);
    if (args.size() < 2) return say(event, "Usage: `w/unmute <name>``");
    ENetPeer *target = find_player(event, args[1], false);
    if (!target) return;
    set_mute(data(target).user_id, 0);
    on::ConsoleMessage(target, "`2You can talk again.``");
    say(event, std::format("`w{}`` unmuted.", data(target).growid));
}

void summon(ENetEvent& event, const std::string_view text)
{
    if (!staff(event)) return;
    const auto args = args_of(text);
    ::peer &actor = data(event.peer);
    if (args.size() < 2) return say(event, "Usage: `w/summon <name>``");
    if (actor.netid == 0) return;
    ENetPeer *target = find_player(event, args[1], false);
    if (!target || target == event.peer) return;
    if (protected_from(actor, data(target))) return say(event, "`4You can't summon that player.``");

    const std::string world = actor.recent_worlds.back();
    const ::pos pos = actor.pos;
    trade::cancel(target);
    on::ConsoleMessage(target, std::format("`5You were summoned by `w{}``.``", actor.growid));
    move_to(target, world, pos);
}

void warpto(ENetEvent& event, const std::string_view text)
{
    if (!staff(event)) return;
    const auto args = args_of(text);
    if (args.size() < 2) return say(event, "Usage: `w/warpto <name>``");
    ENetPeer *target = find_player(event, args[1], false);
    if (!target || target == event.peer) return;
    ::peer &other = data(target);
    if (other.netid == 0) return say(event, "`4That player isn't in a world.``");

    const std::string world = other.recent_worlds.back();
    const ::pos pos = other.pos;
    move_to(event.peer, world, pos);
}

void punish(ENetEvent& event, const std::string_view text)
{
    if (!staff(event)) return;
    const auto args = args_of(text);
    if (args.size() < 2) return say(event, "Usage: `w/punish <name>``");
    ENetPeer *target = find_player(event, args[1], false);
    if (!target) return;

    ::peer &other = data(target);
    send_varlist(event.peer, { "OnDialogRequest",
        ::create_dialog().set_default_color("`o")
            .add_label_with_icon("big", std::format("`wPunish {}``", other.growid), 18)
            .add_textbox(std::format("World: `w{}``   Muted: `w{}``", other.netid ? other.recent_worlds.back() : std::string("-"), moderation::is_muted(other.user_id) ? "yes" : "no"))
            .embed_data("uid", other.user_id)
            .add_button("mute10", "Mute 10 minutes")
            .add_button("mute60", "Mute 1 hour")
            .add_button("unmute", "Unmute")
            .add_button("kick", "Kick (respawn)")
            .add_button("ban", "Ban from their world (1 hour)")
            .add_button("summon", "Summon")
            .add_button("warpto", "Warp to player")
            .end_dialog("punish", "Close", "") });
}

void moderation::punish_dialog(ENetEvent &event, const ::hPipe &hPipe)
{
    if (!staff(event)) return;
    const int uid = atoi(hPipe["uid"].c_str());
    ENetPeer *target{};
    peers("", PeerSearch::EVERYONE, [&target, uid](ENetPeer *p)
    {
        if (data(p).user_id == uid && data(p).logged_in && !data(p).displaced) target = p;
    });
    if (!target) return say(event, "`4That player is offline.``");

    ::peer &actor = data(event.peer), &other = data(target);
    const std::string button = hPipe["buttonClicked"];
    const std::string name = "/x " + other.growid;

    if (button == "mute10") apply_mute(event, target, 10);
    else if (button == "mute60") apply_mute(event, target, 60);
    else if (button == "unmute") unmute(event, name);
    else if (button == "summon") summon(event, name);
    else if (button == "warpto") warpto(event, name);
    else if ((button == "kick" || button == "ban") && other.netid != 0 && !protected_from(actor, other) && target != event.peer)
    {
        ENetEvent target_event{};
        target_event.peer = target;
        const std::string world = other.recent_worlds.back();
        if (button == "kick") action::respawn(target_event, ""), other.pos = other.rest_pos;
        else
        {
            ban::add_world(world, other.user_id);
            records::punishment(other.growid, actor.growid, "world ban", world);
            action::quit_to_exit(target_event, "", false);
        }
        say(event, std::format("Done: {} `w{}``.", button, other.growid));
    }
}
