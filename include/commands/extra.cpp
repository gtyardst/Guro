#include "pch.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <ctime>
#include <map>
#include <sstream>

#include "onVariant/ConsoleMessage.hpp"
#include "onVariant/CountryState.hpp"
#include "onVariant/SetBux.hpp"
#include "tools/create_dialog.hpp"
#include "tools/display_name.hpp"
#include "tools/password.hpp"

#include "extra.hpp"

namespace
{
    constexpr long long MAX_GEMS = 2'000'000'000'000LL;

    ::peer &data(ENetEvent &event) { return *static_cast<::peer*>(event.peer->data); }

    void say(ENetEvent &event, const std::string &message) { on::ConsoleMessage(event.peer, message); }

    bool staff(ENetEvent &event)
    {
        if (data(event).role != role::PLAYER) return true;
        say(event, "`4Only Developers and Moderators can use this command.``");
        return false;
    }

    std::vector<std::string> args_of(std::string_view text)
    {
        std::istringstream in{ std::string(text) };
        std::vector<std::string> args{};
        for (std::string word; in >> word; ) args.push_back(word);
        return args;
    }

    std::string lower(std::string text)
    {
        for (char &c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return text;
    }

    bool is_name(const std::string &text)
    {
        return !text.empty() && text.size() <= 18 &&
            std::ranges::all_of(text, [](unsigned char c) { return std::isalnum(c); });
    }

    ENetPeer *online(const std::string &growid)
    {
        ENetPeer *found{};
        const std::string wanted = lower(growid);
        peers("", PeerSearch::EVERYONE, [&found, &wanted](ENetPeer *p)
        {
            const ::peer *other = static_cast<::peer*>(p->data);
            if (other && other->logged_in && !other->displaced && lower(other->growid) == wanted) found = p;
        });
        return found;
    }

    bool account_exists(const std::string &growid)
    {
        ::peer offline{};
        return offline.exists(growid);
    }

    std::vector<std::vector<std::string>> rows(const std::string &query)
    {
        std::vector<std::vector<std::string>> out{};
        if (mysql_query(db.mysql, query.c_str())) { print(mysql_error(db.mysql)); return out; }

        MYSQL_RES *res = mysql_store_result(db.mysql);
        if (res == nullptr) return out;
        const unsigned fields = mysql_num_fields(res);
        for (MYSQL_ROW row; (row = mysql_fetch_row(res)) != nullptr; )
        {
            auto &line = out.emplace_back();
            for (unsigned i = 0; i < fields; ++i) line.emplace_back(row[i] ? row[i] : "");
        }
        mysql_free_result(res);
        return out;
    }

    std::string when(const std::string &seconds)
    {
        const long long ago = std::max<long long>(0, std::time(nullptr) - std::atoll(seconds.c_str()));
        if (ago < 3600) return std::format("{} min ago", ago / 60);
        if (ago < 86400) return std::format("{} hours ago", ago / 3600);
        return std::format("{} days ago", ago / 86400);
    }

    /* kirim nama baru ke semua orang di world */
    void show_name(ENetEvent &event)
    {
        ::peer &p = data(event);
        if (p.netid == 0) return;

        char color = 'w';
        auto world = std::ranges::find(worlds, p.recent_worlds.back(), &::world::name);
        if (world != worlds.end())
        {
            if (p.user_id == world->owner) color = '2';
            else if (std::ranges::find(world->access, p.user_id) != world->access.end()) color = '^';
        }
        p.display_growid = display_name(p, color);
        const std::string name = p.display_growid;
        const int netid = p.netid;
        peers(p.recent_worlds.back(), PeerSearch::WORLD, [&name, netid](ENetPeer *viewer)
        {
            send_varlist(viewer, { "OnNameChanged", name }, netid);
        });
    }

    std::map<int, std::time_t> report_wait{};
    std::map<int, std::pair<int, std::time_t>> wrong_password{}; // @note uid -> {salah, tunggu sampai}
}

std::string records::rest(std::string_view text, int skip)
{
    std::istringstream in{ std::string(text) };
    for (std::string word; skip > 0 && in >> word; ) --skip;

    std::string out{};
    for (std::string word; in >> word; ) out += (out.empty() ? "" : " ") + word;
    std::erase_if(out, [](char c) { return c == '`' || c == '|' || static_cast<unsigned char>(c) < 32; });
    if (out.size() > 80) out.resize(80);
    return out;
}

void records::punishment(const std::string &target, const std::string &actor, const std::string &action, const std::string &reason)
{
    const std::string cut = reason.substr(0, 128);
    const long long now = std::time(nullptr);
    ::hStmt hStmt{ "INSERT INTO punishment (target, actor, action, reason, created) VALUES (?, ?, ?, ?, ?)" };
    MYSQL_BIND params[5] = { make_bind_in(target), make_bind_in(actor), make_bind_in(action), make_bind_in(cut), make_bind_in(now) };
    hStmt.bind_param(params);
    hStmt.execute();
}

void pay(ENetEvent& event, const std::string_view text)
{
    const auto args = args_of(text);
    ::peer &p = data(event);
    if (args.size() != 3) return say(event, "Usage: `w/pay <growid> <gems>``");

    long long amount{};
    const auto [end, error] = std::from_chars(args[2].data(), args[2].data() + args[2].size(), amount);
    if (error != std::errc{} || end != args[2].data() + args[2].size() || amount <= 0)
        return say(event, "`4Gems must be a number above 0.``");
    if (!is_name(args[1]) || !account_exists(args[1])) return say(event, "`4Player not found.``");
    if (lower(args[1]) == lower(p.growid)) return say(event, "`4You can't pay yourself.``");
    if (amount > p.gems) return say(event, "`4You don't have that many gems.``");

    ENetPeer *target = online(args[1]);
    if (target != nullptr)
    {
        ::peer &other = *static_cast<::peer*>(target->data);
        if (other.gems > MAX_GEMS - amount) return say(event, "`4That player can't hold more gems.``");

        p.gems -= amount;
        other.gems += amount;
        p.mysql_update_all();
        other.mysql_update_all();

        ENetEvent target_event{};
        target_event.peer = target;
        on::SetBux(target_event);
        on::ConsoleMessage(target, std::format("`2{}`` sent you `w{}`` gems.", p.growid, amount));
    }
    else
    {
        const long long limit = MAX_GEMS - amount;
        ::hStmt hStmt{ "UPDATE peer SET gems = gems + ? WHERE growid = ? AND gems <= ?" };
        MYSQL_BIND params[3] = { make_bind_in(amount), make_bind_in(args[1]), make_bind_in(limit) };
        hStmt.bind_param(params);
        hStmt.execute();
        if (mysql_stmt_affected_rows(hStmt.pStmt) != 1) return say(event, "`4Payment failed, nothing was taken.``");

        p.gems -= amount;
        p.mysql_update_all();
    }
    on::SetBux(event);
    say(event, std::format("You sent `w{}`` gems to `w{}``.", amount, args[1]));
}

void changepass(ENetEvent& event, const std::string_view text)
{
    /* lewat dialog supaya password tidak tertulis di chat */
    send_varlist(event.peer, { "OnDialogRequest",
        ::create_dialog().set_default_color("`o")
            .add_label_with_icon("big", "`wChange Password``", 242)
            .add_smalltext("6 to 18 characters, without spaces, | or &.")
            .add_text_input("old", "Old password:", "", 18)
            .add_text_input("new", "New password:", "", 18)
            .add_text_input("confirm", "Repeat new:", "", 18)
            .end_dialog("changepass", "Cancel", "Change") });
}

void changepass_dialog(ENetEvent& event, const ::hPipe &hPipe)
{
    ::peer &p = data(event);
    const std::string old = hPipe["old"], fresh = hPipe["new"];
    if (old.empty() && fresh.empty()) return;

    auto &[wrong, until] = wrong_password[p.user_id];
    if (std::time(nullptr) < until) return say(event, "`4Too many wrong attempts, try again in a minute.``");

    if (fresh.size() < 6 || fresh.size() > 18 ||
        std::ranges::any_of(fresh, [](unsigned char c) { return c <= 32 || c > 126 || c == '|' || c == '&'; }))
        return say(event, "`4New password must be 6 to 18 characters, without spaces, | or &.``");
    if (fresh != hPipe["confirm"]) return say(event, "`4The new passwords don't match.``");

    if (!password::verify(old, p.mysql_select<std::string>("password", "", true)))
    {
        if (++wrong >= 5) { wrong = 0; until = std::time(nullptr) + 60; }
        return say(event, "`4Old password is wrong.``");
    }
    const std::string hashed = password::hash(fresh);
    if (hashed.empty()) return say(event, "`4Failed to change password.``");

    p.mysql_update("password", hashed);
    p.password = hashed;
    wrong = 0;
    say(event, "`2Password changed.`` Use the new one next time you log in.");
}

void report(ENetEvent& event, const std::string_view text)
{
    const auto args = args_of(text);
    ::peer &p = data(event);
    const std::string reason = records::rest(text, 2);
    if (args.size() < 3 || reason.empty()) return say(event, "Usage: `w/report <growid> <reason>``");
    if (!is_name(args[1]) || !account_exists(args[1])) return say(event, "`4Player not found.``");
    if (std::time(nullptr) < report_wait[p.user_id]) return say(event, "`4Please wait 30 seconds between reports.``");
    report_wait[p.user_id] = std::time(nullptr) + 30;

    const std::string world = p.netid ? p.recent_worlds.back() : "-";
    const long long now = std::time(nullptr);
    ::hStmt hStmt{ "INSERT INTO report (reporter, target, world, reason, created) VALUES (?, ?, ?, ?, ?)" };
    MYSQL_BIND params[5] = { make_bind_in(p.growid), make_bind_in(args[1]), make_bind_in(world), make_bind_in(reason), make_bind_in(now) };
    hStmt.bind_param(params);
    hStmt.execute();

    peers("", PeerSearch::EVERYONE, [&](ENetPeer *peer)
    {
        const ::peer *other = static_cast<::peer*>(peer->data);
        if (other && other->logged_in && other->role != role::PLAYER)
            on::ConsoleMessage(peer, std::format("`4[REPORT]`` `w{}`` reported `w{}`` in {}: {}", p.growid, args[1], world, reason));
    });
    say(event, "`2Report sent to staff.``");
}

void reports(ENetEvent& event, const std::string_view text)
{
    if (!staff(event)) return;

    ::create_dialog dialog{};
    dialog.set_default_color("`o").add_label_with_icon("big", "`wReports``", 18).add_spacer("small");
    const auto list = rows("SELECT reporter, target, world, reason, created FROM report ORDER BY id DESC LIMIT 15");
    if (list.empty()) dialog.add_textbox("No reports.");
    for (const auto &r : list)
        dialog.add_textbox(std::format("`w{}`` -> `4{}`` ({}, {}): {}", r[0], r[1], r[2], when(r[4]), r[3]));
    if (!list.empty()) dialog.add_button("clear", "`4Clear all reports``");

    send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("reports", "Close", "") });
}

void reports_dialog(ENetEvent& event, const ::hPipe &hPipe)
{
    if (hPipe["buttonClicked"] != "clear" || !staff(event)) return;
    if (!mysql_query(db.mysql, "DELETE FROM report")) say(event, "Reports cleared.");
}

void warn(ENetEvent& event, const std::string_view text)
{
    if (!staff(event)) return;
    const auto args = args_of(text);
    const std::string reason = records::rest(text, 2);
    if (args.size() < 3 || reason.empty()) return say(event, "Usage: `w/warn <growid> <reason>``");
    if (!is_name(args[1]) || !account_exists(args[1])) return say(event, "`4Player not found.``");

    ENetPeer *target = online(args[1]);
    if (target != nullptr)
    {
        const ::peer &other = *static_cast<::peer*>(target->data);
        if (other.role != role::PLAYER && other.role >= data(event).role) return say(event, "`4You can't warn that player.``");
        on::ConsoleMessage(target, std::format("`4Warning from staff:`` {}", reason));
    }
    records::punishment(args[1], data(event).growid, "warn", reason);
    say(event, std::format("`w{}`` warned.", args[1]));
}

void warnings(ENetEvent& event, const std::string_view text)
{
    if (!staff(event)) return;
    const auto args = args_of(text);
    if (args.size() < 2 || !is_name(args[1])) return say(event, "Usage: `w/warnings <growid>``");

    ::create_dialog dialog{};
    dialog.set_default_color("`o").add_label_with_icon("big", std::format("`wHistory of {}``", args[1]), 18).add_spacer("small");
    const auto list = rows(std::format("SELECT action, actor, reason, created FROM punishment WHERE target = '{}' ORDER BY id DESC LIMIT 15", args[1]));
    if (list.empty()) dialog.add_textbox("Nothing recorded.");
    for (const auto &r : list)
        dialog.add_textbox(std::format("`4{}`` by `w{}`` ({}): {}", r[0], r[1], when(r[3]), r[2].empty() ? "-" : r[2]));

    send_varlist(event.peer, { "OnDialogRequest", dialog.end_dialog("warnings", "Close", "") });
}

void nick(ENetEvent& event, const std::string_view text)
{
    if (!staff(event)) return;
    const auto args = args_of(text);
    ::peer &p = data(event);
    if (args.size() != 2) return say(event, "Usage: `w/nick <name>`` or `w/nick off``");

    if (lower(args[1]) == "off") p.nick.clear();
    else
    {
        if (!is_name(args[1]) || args[1].size() < 3) return say(event, "`4Nick must be 3 to 18 letters or numbers.``");
        const bool own = lower(args[1]) == lower(p.growid);
        if (!own && (account_exists(args[1]) ||
            !rows(std::format("SELECT 1 FROM peer WHERE nick = '{}' AND uid != {} LIMIT 1", args[1], p.user_id)).empty()))
            return say(event, "`4That name belongs to another player.``");
        p.nick = args[1];
    }
    p.mysql_update_all();
    show_name(event);
    say(event, p.nick.empty() ? "Nick removed." : std::format("Your nick is now `w{}``.", p.nick));
}

void flag(ENetEvent& event, const std::string_view text)
{
    const auto args = args_of(text);
    ::peer &p = data(event);
    if (args.size() != 2) return say(event, "Usage: `w/flag <2 letter country code>`` (id, us, jp) or `w/flag off``");

    const std::string code = lower(args[1]);
    if (code == "off")
    {
        p.flag.clear();
        p.country = p.client_info["country"];
    }
    else
    {
        if (code.size() != 2 || !std::ranges::all_of(code, [](unsigned char c) { return std::isalpha(c); }))
            return say(event, "`4Use a 2 letter country code, for example id.``");
        p.flag = p.country = code;
    }
    p.mysql_update_all();
    if (p.netid != 0) on::CountryState(event);
    say(event, "Flag changed. Re-enter the world if you don't see it.");
}

void radio(ENetEvent& event, const std::string_view text)
{
    ::peer &p = data(event);
    p.radio = !p.radio;
    p.mysql_update_all();
    say(event, p.radio ? "Radio `2ON``: you will receive broadcasts." : "Radio `4OFF``: broadcasts are hidden.");
}
