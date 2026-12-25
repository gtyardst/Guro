#pragma once

/* /pay /changepass /report /reports /warn /warnings /nick /flag /radio */
namespace records
{
    extern std::string rest(std::string_view text, int skip); // @note sisa teks setelah <skip> kata, sudah dibersihkan
    extern void punishment(const std::string &target, const std::string &actor, const std::string &action, const std::string &reason);
}

extern void pay(ENetEvent& event, const std::string_view text);
extern void changepass(ENetEvent& event, const std::string_view text);
extern void report(ENetEvent& event, const std::string_view text);
extern void reports(ENetEvent& event, const std::string_view text);
extern void warn(ENetEvent& event, const std::string_view text);
extern void warnings(ENetEvent& event, const std::string_view text);
extern void nick(ENetEvent& event, const std::string_view text);
extern void flag(ENetEvent& event, const std::string_view text);
extern void radio(ENetEvent& event, const std::string_view text);

extern void changepass_dialog(ENetEvent& event, const ::hPipe &hPipe);
extern void reports_dialog(ENetEvent& event, const ::hPipe &hPipe);
