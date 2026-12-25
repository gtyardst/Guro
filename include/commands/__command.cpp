#include "pch.hpp"

#include "onVariant/Action.hpp"

#include "check.hpp"
#include "banip.hpp"
#include "banall.hpp"
#include "resetworld.hpp"
#include "one_hit.hpp"
#include "msg.hpp"
#include "friend.hpp"
#include "ignore.hpp"
#include "sb.hpp"
#include "time.hpp"
#include "who.hpp"
#include "me.hpp"
#include "find.hpp"
#include "warp.hpp"
#include "punch.hpp"
#include "skin.hpp"
#include "setrole.hpp"
#include "news.hpp"
#include "weather.hpp"
#include "ghost.hpp"
#include "wear.hpp"
#include "dev.hpp"
#include "moderation.hpp"
#include "travel.hpp"
#include "extra.hpp"

#include "__command.hpp"

#include <set>

/* if you plan to use this outside of this file, please include in __command.hpp (^-^) - and just make it a void. */
void help_return(ENetEvent& event, const std::string_view text)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    const std::set<std::string_view> staff_only{ "/1hit", "/mute", "/unmute", "/summon", "/warpto", "/punish", "/banip", "/check", "/find", "/resetworld", "/unbanip", "/nick", "/reports", "/warn", "/warnings" };
    const std::set<std::string_view> developer_only{ "/setrole", "/tumbuh", "/setgems", "/setlevels", "/setxp", "/nuke", "/give", "/drop" };

    std::set<std::string_view> normal{}, staff{}; // @note std::set = otomatis urut A-Z
    for (const auto &[name, fn] : cmd_pool)
    {
        if (developer_only.contains(name)) { if (pPeer->role == role::DEVELOPER) staff.emplace(name); }
        else if (staff_only.contains(name)) { if (pPeer->role != role::PLAYER) staff.emplace(name); }
        else normal.emplace(name);
    }

    auto line = [](const std::set<std::string_view> &names)
    {
        std::string out{};
        for (std::string_view name : names) out.append(name).append(" ");
        return out;
    };
    send_gameMessage(event.peer, {.message = std::format("action|log\nmsg|>> Commands: {}", line(normal))});
    if (!staff.empty())
        send_gameMessage(event.peer, {.message = std::format("action|log\nmsg|>> `#Staff Commands:`` {}", line(staff))});
}

const std::unordered_map<std::string_view, void(*)(ENetEvent&, std::string_view)> cmd_pool
{
    {"/help", help_return},
    {"/?", help_return},
    {"/msg", msg},
    {"/friend", command::friend_cmd},
    {"/ignore", command::ignore},
    {"/unignore", command::unignore},
    {"/sb", sb},
    {"/time", command::time}, // @note namespace is to prevent mismatching C time
    {"/who", who},
    {"/me", me},
    {"/find", find},
    {"/warp", warp},
    {"/punch", punch},
    {"/1hit", one_hit},
    {"/skin", skin},
    {"/setrole", setrole},
    {"/resetworld", resetworld},
    {"/check", check},
    {"/banip", banip},
    {"/unbanip", unbanip},
    {"/banall", banall},
    {"/news", news},
    {"/weather", weather},
    {"/ghost", ghost},
    {"/kick", kick}, {"/pull", pull}, {"/ban", world_ban}, {"/uba", uba},
    {"/mute", mute}, {"/unmute", unmute}, {"/summon", summon}, {"/warpto", warpto}, {"/punish", punish},
    {"/wear", wear},
    {"/pay", pay}, {"/changepass", changepass}, {"/report", report}, {"/reports", reports},
    {"/warn", warn}, {"/warnings", warnings}, {"/nick", nick}, {"/flag", flag}, {"/radio", radio},
    {"/sethome", sethome}, {"/home", home}, {"/fav", fav}, {"/rgo", rgo}, {"/stats", stats}, {"/rules", rules},
    {"/tumbuh", tumbuh}, {"/setgems", setgems}, {"/setlevels", setlevels}, {"/setxp", setxp},
    {"/nuke", nuke}, {"/give", give}, {"/drop", drop_cmd},
    {"/wave", on::Action}, {"/dance", on::Action}, {"/love", on::Action}, {"/sleep", on::Action}, {"/facepalm", on::Action}, {"/fp", on::Action}, 
    {"/smh", on::Action}, {"/yes", on::Action}, {"/no", on::Action}, {"/omg", on::Action}, {"/idk", on::Action}, {"/shrug", on::Action}, 
    {"/furious", on::Action}, {"/rolleyes", on::Action}, {"/foldarms", on::Action}, {"/fa", on::Action}, {"/stubborn", on::Action}, {"/fold", on::Action}, 
    {"/dab", on::Action}, {"/sassy", on::Action}, {"/dance2", on::Action}, {"/march", on::Action}, {"/grumpy", on::Action}, {"/shy", on::Action}
};
