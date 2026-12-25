#pragma once

/* nomor 29: /home /sethome /fav /rgo /stats /rules */
extern void sethome(ENetEvent& event, const std::string_view text);
extern void home(ENetEvent& event, const std::string_view text);
extern void fav(ENetEvent& event, const std::string_view text);
extern void rgo(ENetEvent& event, const std::string_view text);
extern void stats(ENetEvent& event, const std::string_view text);
extern void rules(ENetEvent& event, const std::string_view text);

extern void fav_dialog(ENetEvent& event, const ::hPipe &hPipe);
