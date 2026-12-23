#include "pch.hpp"

#include "tools/create_dialog.hpp"
#include "tools/string.hpp"
#include "tools/ban.hpp"

#include "check.hpp"

void check(ENetEvent& event, const std::string_view text)
{
    ::peer *pPeer = static_cast<::peer*>(event.peer->data);
    auto log = [&event](const std::string &message)
    {
        send_gameMessage(event.peer, {.message = "action|log\nmsg|" + message});
    };

    if (pPeer->role < role::MODERATOR) return log("`4You don't have permission to use this command.``");

    std::vector<std::string> args = readch(std::string(text), ' ');
    if (args.size() < 2ull) return log("Usage: /check <growid>");

    auto lower = [](std::string s)
    {
        for (char &c : s) c = (char)std::tolower((unsigned char)c);
        return s;
    };
    const std::string wanted = lower(args[1ull]);

    ENetPeer *found = nullptr;
    peers("", PeerSearch::EVERYONE, [&](ENetPeer *peer)
    {
        const ::peer *pOthers = static_cast<::peer*>(peer->data);
        if (pOthers != nullptr && lower(pOthers->growid) == wanted) found = peer;
    });
    if (found == nullptr) return log("Player tidak online.");

    ::peer *pTarget = static_cast<::peer*>(found->data);
    if (pTarget->role > pPeer->role) return log("`4Ditolak:`` role player itu lebih tinggi dari kamu.");

    const std::string ip = ban::ip_of(found);
    const char *role_name = pTarget->role == role::DEVELOPER ? "Developer" : pTarget->role == role::MODERATOR ? "Moderator" : "Player";
    auto info = [pTarget](const std::string &key) -> std::string
    {
        auto it = pTarget->client_info.find(key);
        return (it == pTarget->client_info.end() || it->second.empty()) ? "-" : it->second;
    };

    ::create_dialog dialog{};
    dialog.set_default_color("`o")
        .add_label_with_icon("big", std::format("`wProfile: {}``", pTarget->growid), 18)
        .add_spacer("small")
        .add_label_with_icon("small", "`2Account :``", 242)
        .add_smalltext(std::format("GrowID: `w{}``", pTarget->growid))
        .add_smalltext(std::format("UID: `w{}``", pTarget->user_id))
        .add_smalltext(std::format("Role: `w{}``", role_name))
        .add_smalltext(std::format("Level: `w{}``   Gems: `w{}``", pTarget->level.front(), pTarget->gems))
        .add_smalltext(std::format("World: `w{}``", pTarget->netid == 0 ? std::string("-") : pTarget->recent_worlds.back()))
        .add_spacer("small")
        .add_label_with_icon("small", "`1Network :``", 6)
        .add_smalltext(std::format("IP: `w{}``", ip))
        .add_smalltext(std::format("Ping: `w{} ms``", found->roundTripTime))
        .add_smalltext(std::format("Country: `w{}``", info("country")))
        .add_spacer("small")
        .add_label_with_icon("small", "`9Software :``", 32)
        .add_smalltext(std::format("Versi game: `w{}``", info("game_version")))
        .add_smalltext(std::format("Platform ID: `w{}``", info("platformID")))
        .add_smalltext(std::format("Versi device/OS: `w{}``", info("deviceVersion")))
        .add_spacer("small")
        .add_label_with_icon("small", "`#Hardware :``", 8);

    for (const char *key : { "mac", "rid", "wk", "hash", "hash2", "fhash", "zf", "meta", "player_age" })
        dialog.add_smalltext(std::format("{}: `w{}``", key, info(key)));

    dialog.add_spacer("small")
        .add_textbox(std::format("`4Ban:`` /banip {}", pTarget->growid))
        .add_quick_exit();

    send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("check_profile", "Close", "") });
}
