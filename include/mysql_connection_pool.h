#pragma once

#include "mysql_connection.h"
#include <vector>
#include <mutex>
#include <condition_variable>

class MySQLConnectionPool {
public:
    MySQLConnectionPool(int pool_size, const std::string& host, int port, const std::string& user, const std::string& password, const std::string& db);
    ~MySQLConnectionPool();

    std::shared_ptr<MySQLConnection> get_connection();
    void return_connection(std::shared_ptr<MySQLConnection> connection);

private:
    int pool_size_;
    std::string host_;
    int port_;
    std::string user_;
    std::string password_;
    std::string db_;

    std::vector<std::shared_ptr<MySQLConnection>> pool_;
    std::mutex mutex_;
    std::condition_variable condition_;
};
