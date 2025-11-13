#include "mysql_connection_pool.h"

MySQLConnectionPool::MySQLConnectionPool(int pool_size, const std::string& host, int port, const std::string& user, const std::string& password, const std::string& db)
    : pool_size_(pool_size), host_(host), port_(port), user_(user), password_(password), db_(db) {
    for (int i = 0; i < pool_size_; ++i) {
        auto conn = std::make_shared<MySQLConnection>(host_, port_, user_, password_, db_);
        if (conn->connect()) {
            pool_.push_back(conn);
        }
    }
}

MySQLConnectionPool::~MySQLConnectionPool() {
    std::unique_lock<std::mutex> lock(mutex_);
    for (auto& conn : pool_) {
        conn->disconnect();
    }
}

std::shared_ptr<MySQLConnection> MySQLConnectionPool::get_connection() {
    std::unique_lock<std::mutex> lock(mutex_);
    condition_.wait(lock, [this] { return !pool_.empty(); });
    auto conn = pool_.back();
    pool_.pop_back();
    return conn;
}

void MySQLConnectionPool::return_connection(std::shared_ptr<MySQLConnection> connection) {
    std::unique_lock<std::mutex> lock(mutex_);
    pool_.push_back(connection);
    condition_.notify_one();
}
