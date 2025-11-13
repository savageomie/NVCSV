#include "mysql_connection.h"
#include <iostream>

MySQLConnection::MySQLConnection(const std::string& host, int port, const std::string& user, const std::string& password, const std::string& db)
    : host_(host), port_(port), user_(user), password_(password), db_(db) {}

MySQLConnection::~MySQLConnection() {
    disconnect();
}

bool MySQLConnection::connect() {
    connection_ = mysql_init(nullptr);
    if (!connection_) {
        std::cerr << "mysql_init failed" << std::endl;
        return false;
    }

    mysql_options(connection_, MYSQL_OPT_LOCAL_INFILE, 0);

    if (!mysql_real_connect(connection_, host_.c_str(), user_.c_str(), password_.c_str(), db_.c_str(), port_, nullptr, CLIENT_LOCAL_FILES)) {
        std::cerr << "mysql_real_connect failed: " << mysql_error(connection_) << std::endl;
        mysql_close(connection_);
        connection_ = nullptr;
        return false;
    }

    return true;
}

void MySQLConnection::disconnect() {
    if (connection_) {
        mysql_close(connection_);
        connection_ = nullptr;
    }
}

bool MySQLConnection::is_connected() const {
    return connection_ != nullptr;
}

MYSQL* MySQLConnection::get_connection() const {
    return connection_;
}

void MySQLConnection::enable_local_infile() {
    mysql_set_local_infile_default(connection_);
}

bool MySQLConnection::load_data_infile(const std::string& file_path, const std::string& table_name, char delimiter, bool skip_header) {
    if (!connection_) {
        return false;
    }

    std::string query = "LOAD DATA LOCAL INFILE '" + file_path + "' INTO TABLE " + table_name +
                        " FIELDS TERMINATED BY '" + delimiter + "' ENCLOSED BY '\"'" +
                        " LINES TERMINATED BY '\\n'";
    if (skip_header) {
        query += " IGNORE 1 ROWS";
    }

    if (mysql_query(connection_, query.c_str())) {
        std::cerr << "mysql_query failed: " << mysql_error(connection_) << std::endl;
        return false;
    }

    return true;
}
