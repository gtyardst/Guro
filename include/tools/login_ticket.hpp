#pragma once

#include <string>

/* bukti bahwa uid ini baru saja lolos cek password di action::protocol */
namespace login_ticket
{
    extern int issue(int user_id, const std::string &ip);
    extern bool valid(int user_id, int token, const std::string &ip);
}
