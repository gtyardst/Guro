#include "pch.hpp"

#include "tools/string.hpp"

#include "setrole.hpp"

void setrole(ENetEvent& event, const std::string_view text)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);

    if (pPeer->role < role::DEVELOPER)
    {
        send_gameMessage(event.peer, {.message = "action|log\nmsg|`4You don't have permission to use this command.``"});
        return;
    }

    std::vector<std::string> args = readch(std::string(text), ' ');
    if (args.size() < 3ull)
    {
        send_gameMessage(event.peer, {.message = "action|log\nmsg|Usage: /setrole <growid> <player|moderator|developer>"});
        return;
    }

    const std::string &target_growid = args[1ull];
    std::string role_str = args[2ull];
    for (char &c : role_str) c = (char)std::tolower((unsigned char)c);

    int role_value;
    if (role_str == "player") role_value = role::PLAYER;
    else if (role_str == "moderator") role_value = role::MODERATOR;
    else if (role_str == "developer") role_value = role::DEVELOPER;
    else
    {
        send_gameMessage(event.peer, {.message = "action|log\nmsg|Invalid role. Use: player, moderator, or developer"});
        return;
    }

    ::hStmt hStmt{ "UPDATE peer SET role = ? WHERE growid = ?" };
    MYSQL_BIND params[2] = {
        make_bind_in(role_value),
        make_bind_in(target_growid)
    };
    hStmt.bind_param(params);
    hStmt.execute();

    send_gameMessage(event.peer, {.message = std::format("action|log\nmsg|Set `w{}``'s role to `w{}``.", target_growid, role_str)});
}