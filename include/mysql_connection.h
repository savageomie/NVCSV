#pragma once

#include <mysql/mysql.h>
#include <string>
#include <memory>

class MySQLConnection {
public:
    MySQLConnection(const std::string& host, int port, const std::string& user, const std::string& password, const std::string& db);
    ~MySQLConnection();

    bool connect();
    void disconnect();
    bool is_connected() const;

    MYSQL* get_connection() const;

    void enable_local_infile();
    bool load_data_infile(const std::string& file_path, const std::string& table_name, char delimiter, bool skip_header);

private:
    std::string host_;
    int port_;
    std::string user_;
    std::string password_;
    std::string db_;
    MYSQL* connection_ = nullptr;
};
