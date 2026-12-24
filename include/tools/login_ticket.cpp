#include <ctime>
#include <map>
#include <random>

#include "login_ticket.hpp"

namespace
{
    struct ticket { int token{}; std::string ip{}; long long issued{}; };
    std::map<int, ticket> tickets{};
}

int login_ticket::issue(int user_id, const std::string &ip)
{
    static std::random_device device{};
    const int token = static_cast<int>(device() % 2000000000u) + 1;
    tickets[user_id] = { token, ip, static_cast<long long>(std::time(nullptr)) };
    return token;
}

bool login_ticket::valid(int user_id, int token, const std::string &ip)
{
    const auto it = tickets.find(user_id);
    if (it == tickets.end() || it->second.ip != ip) return false;

    const long long age = static_cast<long long>(std::time(nullptr)) - it->second.issued;
    if (age <= 60) return true; // @note sambungan ulang langsung setelah OnSendToServer
    return token == it->second.token && age <= 86400;
}
