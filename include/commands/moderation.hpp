#pragma once

/* /kick /pull /ban /uba /mute /unmute /summon /warpto /punish */
namespace moderation
{
    extern void load();
    extern bool is_muted(int user_id);
    extern bool blocked_if_muted(ENetEvent &event); // @note true + pesan kalau pemain sedang di-mute
    extern bool has_world_rights(const ::world &world, int user_id, int role);
    extern bool act(ENetEvent &event, const std::string &action, ENetPeer *target, const std::string &reason = ""); // @note kick, pull, ban
    extern ENetPeer *by_netid(ENetEvent &event, int netid);
    extern void punish_dialog(ENetEvent &event, const ::hPipe &hPipe);
}

extern void kick(ENetEvent& event, const std::string_view text);
extern void pull(ENetEvent& event, const std::string_view text);
extern void world_ban(ENetEvent& event, const std::string_view text);
extern void uba(ENetEvent& event, const std::string_view text);
extern void mute(ENetEvent& event, const std::string_view text);
extern void unmute(ENetEvent& event, const std::string_view text);
extern void summon(ENetEvent& event, const std::string_view text);
extern void warpto(ENetEvent& event, const std::string_view text);
extern void punish(ENetEvent& event, const std::string_view text);
