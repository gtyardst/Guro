#pragma once

/* command khusus role Developer */
extern void tumbuh(ENetEvent& event, const std::string_view text);
extern void setgems(ENetEvent& event, const std::string_view text);
extern void setlevels(ENetEvent& event, const std::string_view text);
extern void setxp(ENetEvent& event, const std::string_view text);
extern void nuke(ENetEvent& event, const std::string_view text);
extern void give(ENetEvent& event, const std::string_view text);
extern void drop_cmd(ENetEvent& event, const std::string_view text);
