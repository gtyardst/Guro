#include "pch.hpp"

#include "tools/terminal.hpp"

#include <fstream>

#include "database.hpp"

::mysql_gateway db;

void mysql_gateway::create_table_if_not_exist()
{
    int error;
    mysql_query(mysql, "CREATE TABLE IF NOT EXISTS report (id INT AUTO_INCREMENT PRIMARY KEY, reporter VARCHAR(18) NOT NULL, target VARCHAR(18) NOT NULL, world VARCHAR(24) NOT NULL, reason VARCHAR(128) NOT NULL, created BIGINT NOT NULL)");
    mysql_query(mysql, "CREATE TABLE IF NOT EXISTS punishment (id INT AUTO_INCREMENT PRIMARY KEY, target VARCHAR(45) NOT NULL, actor VARCHAR(18) NOT NULL, action VARCHAR(16) NOT NULL, reason VARCHAR(128) NOT NULL, created BIGINT NOT NULL)");
    mysql_query(mysql, "CREATE TABLE IF NOT EXISTS peer_home (uid INT NOT NULL PRIMARY KEY, world VARCHAR(24) NOT NULL)");
    mysql_query(mysql, "CREATE TABLE IF NOT EXISTS peer_fav (uid INT NOT NULL, world VARCHAR(24) NOT NULL, PRIMARY KEY (uid, world))");
    mysql_query(mysql, "CREATE TABLE IF NOT EXISTS banned_ip (ip VARCHAR(45) NOT NULL PRIMARY KEY)");
    mysql_query(mysql, "CREATE TABLE IF NOT EXISTS box_entry (world VARCHAR(24) NOT NULL, tile INT NOT NULL, uid INT NOT NULL, item_id INT NOT NULL, amount INT NOT NULL, message VARCHAR(128), created BIGINT DEFAULT 0)");
    mysql_query(mysql, "CREATE TABLE IF NOT EXISTS box_setting (world VARCHAR(24) NOT NULL, tile INT NOT NULL, public_add TINYINT NOT NULL DEFAULT 1, hide_names TINYINT NOT NULL DEFAULT 0, PRIMARY KEY (world, tile))");
    mysql_query(mysql, "CREATE TABLE IF NOT EXISTS vending (world VARCHAR(24) NOT NULL, tile INT NOT NULL, item INT NOT NULL, stock INT NOT NULL, price INT NOT NULL, earned INT NOT NULL, PRIMARY KEY (world, tile))");
    mysql_query(mysql, "CREATE TABLE IF NOT EXISTS mute (uid INT NOT NULL PRIMARY KEY, until_time BIGINT NOT NULL)");
    mysql_query(mysql, "CREATE TABLE IF NOT EXISTS machine (world VARCHAR(24) NOT NULL, tile INT NOT NULL, item INT NOT NULL, amount INT NOT NULL, active TINYINT NOT NULL DEFAULT 1, PRIMARY KEY (world, tile))");
    mysql_query(mysql, "CREATE TABLE IF NOT EXISTS provider_time (world VARCHAR(24) NOT NULL, tile INT NOT NULL, tick BIGINT NOT NULL, PRIMARY KEY (world, tile))");
    error = mysql_query(mysql,
        "CREATE TABLE IF NOT EXISTS peer ("
        "uid INT AUTO_INCREMENT PRIMARY KEY,"
        "growid VARCHAR(18) UNIQUE,"
        "password VARCHAR(128),"
        "created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
        "inventory BLOB,"
        "gems BIGINT DEFAULT 0,"
        "wl_storage INT DEFAULT 0,"
        "level INT DEFAULT 1,"
        "xp INT DEFAULT 0,"
        "skin_color INT UNSIGNED DEFAULT 2527912447"
    ")");
    error = mysql_query(mysql, 
        "CREATE TABLE IF NOT EXISTS world ("
        "name VARCHAR(24) NOT NULL PRIMARY KEY,"
        "owner INT DEFAULT 0,"
        "blocks BLOB,"
        "objects BLOB,"
        "is_public TINYINT DEFAULT 0,"
        "lock_state TINYINT UNSIGNED DEFAULT 0,"
        "minimum_entry_level INT DEFAULT 1,"
        "tempo INT DEFAULT 100,"
        "world_timer INT DEFAULT 0,"
        "access_list BLOB,"
        "access_offers BLOB,"
        "tile_locks BLOB,"
        "weather INT DEFAULT 0"
    ")");
    if (error) print(mysql_error(mysql));
    error = mysql_query(mysql,
        "CREATE TABLE IF NOT EXISTS friend_relation ("
        "uid_a INT NOT NULL,"
        "uid_b INT NOT NULL,"
        "status TINYINT NOT NULL DEFAULT 0,"
        "requester_uid INT NOT NULL,"
        "created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
        "PRIMARY KEY (uid_a, uid_b)"
    ")");
    if (error) print(mysql_error(mysql));
    error = mysql_query(mysql,
        "CREATE TABLE IF NOT EXISTS peer_ignore ("
        "uid INT NOT NULL,"
        "target_uid INT NOT NULL,"
        "created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,"
        "PRIMARY KEY (uid, target_uid)"
    ")");
    if (error) print(mysql_error(mysql));
}

bool mysql_gateway::column_found(const std::string &table, const std::string &column)
{
    mysql_query(mysql, std::format(
        "SHOW COLUMNS FROM {} WHERE Field = '{}'", 
        table, column).c_str()
    );
    MYSQL_RES *res = mysql_store_result(mysql);

    my_ulonglong rows = mysql_num_rows(res);
    mysql_free_result(res);
    return (rows > 0);
}

int mysql_gateway::alter_table(const std::string &table, const std::string &column)
{
    return mysql_query(mysql, std::format("ALTER TABLE {} ADD COLUMN {}", table, column).c_str());
}

/* @note i use this for new columns. this could be removed once i 100% copy rgt. */
void mysql_gateway::integrity()
{
    /* hash password butuh kolom lebih lebar; kalau gagal, berhenti supaya hash tidak terpotong */
    if (mysql_query(mysql, "ALTER TABLE peer MODIFY password VARCHAR(128)"))
    {
        print(mysql_error(mysql));
        print("gagal memperlebar kolom password, server dihentikan");
        std::exit(EXIT_FAILURE);
    }
    if (!column_found("peer", "inventory")) alter_table("peer", "inventory BLOB");
    if (!column_found("peer", "gems"))  alter_table("peer", "gems BIGINT DEFAULT 0");
    if (!column_found("peer", "level")) alter_table("peer", "level INT DEFAULT 1");
    if (!column_found("peer", "xp"))    alter_table("peer", "xp INT DEFAULT 0");
    if (!column_found("peer", "wl_storage")) alter_table("peer", "wl_storage INT DEFAULT 0");
    if (!column_found("peer", "skin_color")) alter_table("peer", "skin_color INT UNSIGNED DEFAULT 2527912447");
    if (!column_found("peer", "hair_color")) alter_table("peer", "hair_color INT UNSIGNED DEFAULT 4294967040");
    if (!column_found("box_entry", "created")) alter_table("box_entry", "created BIGINT DEFAULT 0");
    if (!column_found("peer", "role")) alter_table("peer", "role TINYINT UNSIGNED DEFAULT 0");
    if (!column_found("peer", "nick"))  alter_table("peer", "nick VARCHAR(18) NOT NULL DEFAULT ''");
    if (!column_found("peer", "flag"))  alter_table("peer", "flag VARCHAR(4) NOT NULL DEFAULT ''");
    if (!column_found("peer", "radio")) alter_table("peer", "radio TINYINT NOT NULL DEFAULT 1");
    if (!column_found("peer", "title125")) alter_table("peer", "title125 TINYINT DEFAULT 1");
    if (!column_found("world", "nuked")) alter_table("world", "nuked TINYINT DEFAULT 0");

    if (!column_found("world", "is_public")) alter_table("world", "is_public TINYINT DEFAULT 0");
    if (!column_found("world", "lock_state")) alter_table("world", "lock_state TINYINT UNSIGNED DEFAULT 0");
    if (!column_found("world", "minimum_entry_level")) alter_table("world", "minimum_entry_level INT DEFAULT 1");
    if (!column_found("world", "tempo")) alter_table("world", "tempo INT DEFAULT 100");
    if (!column_found("world", "world_timer")) alter_table("world", "world_timer INT DEFAULT 0");
    if (!column_found("world", "access_list")) alter_table("world", "access_list BLOB");
    if (!column_found("world", "access_offers")) alter_table("world", "access_offers BLOB");
    if (!column_found("world", "tile_locks")) alter_table("world", "tile_locks BLOB");
    if (!column_found("world", "weather")) alter_table("world", "weather INT DEFAULT 0");
}

void mysql_gateway::mysql_connect()
{
    if (!mysql_real_connect(mysql, this->host.c_str(), this->user.c_str(), this->passwd.c_str(), NULL, 3306u, NULL, 0ul)) 
    {
        print(mysql_error(mysql));
    }
    else print(std::format("connected to MariaDB server on {}:{}", mysql->host, mysql->port).c_str());

    mysql_query(mysql, "CREATE DATABASE IF NOT EXISTS gurotopia");
    mysql_select_db(mysql, "gurotopia");

    create_table_if_not_exist();
    integrity();
}

void mysql_gateway::load_login()
{
    std::ifstream istrm("mysql_login.txt");
    if (!istrm.is_open())
    {
        std::ofstream ostrm("mysql_login.txt");
        ostrm << 
            std::format(
                "host|{}\n"
                "user|{}\n"
                "password|{}",
                this->host, this->user, this->passwd
            );
    } // @note close ostrm
    else
    {
        for (std::string line; std::getline(istrm, line); ) 
        {
            ::hPipe hPipe{ line };

            if (!hPipe["host"].empty()) this->host = hPipe["host"];
            else if (!hPipe["user"].empty()) this->user = hPipe["user"];
            else if (!hPipe["password"].empty()) this->passwd = hPipe["password"];
        }
    } // @note delete pipes
}


hStmt::hStmt(const std::string &query)
{
    this->pStmt = mysql_stmt_init(db.mysql);
    if (!pStmt) 
    {
        log_stmt_error();
    }
    if (mysql_stmt_prepare(pStmt, query.c_str(), (u_long)query.size()))
    {
        log_stmt_error();
    }
}
hStmt::~hStmt() 
{
    if (mysql_stmt_close(pStmt))
    {
        log_stmt_error();
    }
}

void hStmt::bind_param(MYSQL_BIND *param)
{
    if (mysql_stmt_bind_param(pStmt, param)) log_stmt_error();
}
void hStmt::execute()
{
    if (mysql_stmt_execute(pStmt)) log_stmt_error();
}
void hStmt::fetch()
{
    int value = mysql_stmt_fetch(pStmt);
    if (value == 1 || value == MYSQL_DATA_TRUNCATED) log_stmt_error();
    else if (value == 0 || value == MYSQL_NO_DATA) /*@todo do something later...*/; // @note success
}
void hStmt::log_stmt_error() 
{
    print(mysql_stmt_error(pStmt));
}
/* ~ hStmt ~ */



MYSQL_BIND make_bind_in(const signed &buffer)
{
    return { .buffer = (void*)&buffer, .buffer_type = MYSQL_TYPE_LONG };
}
MYSQL_BIND make_bind_in(const unsigned &buffer)
{
    return { .buffer = (void*)&buffer, .buffer_type = MYSQL_TYPE_LONG, .is_unsigned = true };
}
MYSQL_BIND make_bind_in(const long &buffer)
{
    return { .buffer = (void*)&buffer, .buffer_type = MYSQL_TYPE_LONG };
}
MYSQL_BIND make_bind_in(const long long &buffer)
{
    return { .buffer = (void*)&buffer, .buffer_type = MYSQL_TYPE_LONGLONG };
}
MYSQL_BIND make_bind_in(const float &buffer)
{
    return { .buffer = (void*)&buffer, .buffer_type = MYSQL_TYPE_FLOAT };
}
MYSQL_BIND make_bind_in(const std::string &buffer)
{
    return { .buffer = (void*)buffer.c_str(), .buffer_length = (u_long)buffer.size(), .buffer_type = MYSQL_TYPE_STRING };
}
MYSQL_BIND make_bind_in(const std::vector<u_char> &buffer)
{
    return { .buffer = (void*)buffer.data(), .buffer_length = (u_long)buffer.size(), .buffer_type = MYSQL_TYPE_BLOB };
}
MYSQL_BIND make_bind_in(const ::blob &buffer)
{
    return { .buffer = (void*)buffer.data().data(), .buffer_length = (u_long)buffer.size(), .buffer_type = MYSQL_TYPE_BLOB };
}

MYSQL_BIND make_bind_out(signed &buffer)
{
    return { .buffer = &buffer, .buffer_type = MYSQL_TYPE_LONG };
}
MYSQL_BIND make_bind_out(unsigned &buffer)
{
    return { .buffer = &buffer, .buffer_type = MYSQL_TYPE_LONG, .is_unsigned = true };
}
MYSQL_BIND make_bind_out(long &buffer)
{
    return { .buffer = &buffer, .buffer_type = MYSQL_TYPE_LONG };
}
MYSQL_BIND make_bind_out(long long &buffer)
{
    return { .buffer = &buffer, .buffer_type = MYSQL_TYPE_LONGLONG };
}
MYSQL_BIND make_bind_out(float &buffer)
{
    return { .buffer = &buffer, .buffer_type = MYSQL_TYPE_FLOAT };
}
MYSQL_BIND make_bind_out(std::string &buffer)
{
    buffer.resize(1024, '\0');

    return { .buffer = buffer.data(), .buffer_length = (u_long)buffer.size(), .buffer_type = MYSQL_TYPE_STRING };
}
MYSQL_BIND make_bind_out(std::vector<u_char> &buffer)
{
    buffer.resize(cord(0, 60)* sizeof(::block));

    return { .buffer = buffer.data(), .buffer_length = (u_long)buffer.size(), .buffer_type = MYSQL_TYPE_BLOB };
}
MYSQL_BIND make_bind_out(::blob &buffer)
{
    buffer.resize(cord(0, 60)* sizeof(::block));

    return { .buffer = buffer.data().data(), .buffer_length = (u_long)buffer.size(), .buffer_type = MYSQL_TYPE_BLOB };
}
