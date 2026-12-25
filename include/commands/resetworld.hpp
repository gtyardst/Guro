#pragma once

extern void resetworld(ENetEvent& event, const std::string_view text); // @note hanya menampilkan konfirmasi
extern void resetworld_confirm(ENetEvent& event, const ::hPipe &hPipe);