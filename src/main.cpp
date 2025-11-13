#include <iostream>
#include <fstream>
#include <vector>
#include <mutex>
#include <chrono>
#include <atomic>
#include "cxxopts.hpp"
#include "toml++/toml.hpp"
#include "csv_parser.h"
#include "mysql_connection.h"
#include "mysql_connection_pool.h"
#include "thread_pool.h"

struct Config {
    std::string file;
    std::string host = "localhost";
    int port = 3306;
    std::string user;
    std::string password;
    std::string db;
    std::string table;
    std::string mode = "stream";
    int workers = 4;
    int batch_size = 10000;
    char delimiter = ',';
    bool no_header = false;
    std::string temp_dir = "/tmp";
    int max_queue_size = 100;
    std::string error_log;
    bool benchmark = false;
};

struct Metrics {
    std::atomic<long long> total_rows = 0;
    std::atomic<long long> total_batches = 0;
    std::chrono::steady_clock::time_point start_time;
    std::chrono::steady_clock::time_point end_time;
};

std::mutex error_log_mutex;

void write_error_log(const std::string& error_log_path, const std::vector<std::vector<std::string>>& batch) {
    std::lock_guard<std::mutex> lock(error_log_mutex);
    std::ofstream error_log(error_log_path, std::ios_base::app);
    if (error_log.is_open()) {
        for (const auto& row : batch) {
            for (size_t i = 0; i < row.size(); ++i) {
                error_log << row[i];
                if (i < row.size() - 1) {
                    error_log << ",";
                }
            }
            error_log << std::endl;
        }
    }
}

void insert_batch(MySQLConnectionPool& pool, const std::string& table_name, const std::vector<std::vector<std::string>>& batch, const std::string& error_log_path, Metrics& metrics) {
    if (batch.empty()) {
        return;
    }

    auto conn = pool.get_connection();
    if (conn) {
        auto batch_start_time = std::chrono::steady_clock::now();
        mysql_query(conn->get_connection(), "START TRANSACTION");

        std::string query = "INSERT INTO " + table_name + " VALUES (";
        for (size_t i = 0; i < batch[0].size(); ++i) {
            query += "?";
            if (i < batch[0].size() - 1) {
                query += ",";
            }
        }
        query += ")";

        MYSQL_STMT* stmt = mysql_stmt_init(conn->get_connection());
        if (!stmt) {
            std::cerr << "mysql_stmt_init failed" << std::endl;
            mysql_query(conn->get_connection(), "ROLLBACK");
            pool.return_connection(conn);
            return;
        }

        if (mysql_stmt_prepare(stmt, query.c_str(), query.length())) {
            std::cerr << "mysql_stmt_prepare failed: " << mysql_stmt_error(stmt) << std::endl;
            mysql_stmt_close(stmt);
            mysql_query(conn->get_connection(), "ROLLBACK");
            pool.return_connection(conn);
            return;
        }

        std::vector<MYSQL_BIND> binds(batch[0].size());
        for (const auto& row : batch) {
            for (size_t i = 0; i < row.size(); ++i) {
                binds[i] = {};
                binds[i].buffer_type = MYSQL_TYPE_STRING;
                binds[i].buffer = (char*)row[i].c_str();
                binds[i].buffer_length = row[i].length();
            }

            if (mysql_stmt_bind_param(stmt, binds.data())) {
                std::cerr << "mysql_stmt_bind_param failed: " << mysql_stmt_error(stmt) << std::endl;
                mysql_stmt_close(stmt);
                mysql_query(conn->get_connection(), "ROLLBACK");
                pool.return_connection(conn);
                return;
            }

            if (mysql_stmt_execute(stmt)) {
                std::cerr << "mysql_stmt_execute failed: " << mysql_stmt_error(stmt) << std::endl;
                mysql_stmt_close(stmt);
                mysql_query(conn->get_connection(), "ROLLBACK");
                if (!error_log_path.empty()) {
                    write_error_log(error_log_path, {row});
                }
                pool.return_connection(conn);
                return;
            }
        }

        mysql_stmt_close(stmt);
        mysql_query(conn->get_connection(), "COMMIT");
        pool.return_connection(conn);

        auto batch_end_time = std::chrono::steady_clock::now();
        metrics.total_rows += batch.size();
        metrics.total_batches++;
    }
}

int main(int argc, char** argv) {
    cxxopts::Options options("csv_to_mysql", "A CSV to MySQL data importer");

    options.add_options()
        ("c,config", "Configuration file path", cxxopts::value<std::string>())
        ("f,file", "CSV file path", cxxopts::value<std::string>())
        ("h,host", "Database host", cxxopts::value<std::string>())
        ("P,port", "Database port", cxxopts::value<int>())
        ("u,user", "Database user", cxxopts::value<std::string>())
        ("p,password", "Database password", cxxopts::value<std::string>())
        ("d,db", "Database name", cxxopts::value<std::string>())
        ("t,table", "Table name", cxxopts::value<std::string>())
        ("m,mode", "Ingestion mode (file/stream)", cxxopts::value<std::string>())
        ("w,workers", "Number of worker threads", cxxopts::value<int>())
        ("b,batch-size", "Rows per batch", cxxopts::value<int>())
        ("delimiter", "CSV delimiter", cxxopts::value<char>())
        ("no-header", "CSV has no header", cxxopts::value<bool>())
        ("temp-dir", "Temporary directory for file mode", cxxopts::value<std::string>())
        ("max-queue-size", "Max queue size for backpressure", cxxopts::value<int>())
        ("e,error-log", "Error log file path", cxxopts::value<std::string>())
        ("benchmark", "Enable benchmark mode", cxxopts::value<bool>()->default_value("false"));

    auto result = options.parse(argc, argv);

    Config config;

    if (result.count("config")) {
        try {
            toml::table tbl = toml::parse_file(result["config"].as<std::string>());
            if (tbl.contains("file")) { config.file = tbl["file"].value_or(""); }
            if (tbl.contains("host")) { config.host = tbl["host"].value_or("localhost"); }
            if (tbl.contains("port")) { config.port = tbl["port"].value_or(3306); }
            if (tbl.contains("user")) { config.user = tbl["user"].value_or(""); }
            if (tbl.contains("password")) { config.password = tbl["password"].value_or(""); }
            if (tbl.contains("db")) { config.db = tbl["db"].value_or(""); }
            if (tbl.contains("table")) { config.table = tbl["table"].value_or(""); }
            if (tbl.contains("mode")) { config.mode = tbl["mode"].value_or("stream"); }
            if (tbl.contains("workers")) { config.workers = tbl["workers"].value_or(4); }
            if (tbl.contains("batch_size")) { config.batch_size = tbl["batch_size"].value_or(10000); }
            if (tbl.contains("delimiter")) {
                std::string delimiter_str = tbl["delimiter"].value_or(",");
                if (!delimiter_str.empty()) {
                    config.delimiter = delimiter_str[0];
                }
            }
            if (tbl.contains("no_header")) { config.no_header = tbl["no_header"].value_or(false); }
            if (tbl.contains("temp_dir")) { config.temp_dir = tbl["temp_dir"].value_or("/tmp"); }
            if (tbl.contains("max_queue_size")) { config.max_queue_size = tbl["max_queue_size"].value_or(100); }
            if (tbl.contains("error_log")) { config.error_log = tbl["error_log"].value_or(""); }
            if (tbl.contains("benchmark")) { config.benchmark = tbl["benchmark"].value_or(false); }
        } catch (const toml::parse_error& err) {
            std::cerr << "Error parsing config file: " << err << std::endl;
            return 1;
        }
    }

    if (result.count("file")) { config.file = result["file"].as<std::string>(); }
    if (result.count("host")) { config.host = result["host"].as<std::string>(); }
    if (result.count("port")) { config.port = result["port"].as<int>(); }
    if (result.count("user")) { config.user = result["user"].as<std::string>(); }
    if (result.count("password")) { config.password = result["password"].as<std::string>(); }
    if (result.count("db")) { config.db = result["db"].as<std::string>(); }
    if (result.count("table")) { config.table = result["table"].as<std::string>(); }
    if (result.count("mode")) { config.mode = result["mode"].as<std::string>(); }
    if (result.count("workers")) { config.workers = result["workers"].as<int>(); }
    if (result.count("batch-size")) { config.batch_size = result["batch-size"].as<int>(); }
    if (result.count("delimiter")) { config.delimiter = result["delimiter"].as<char>(); }
    if (result.count("no-header")) { config.no_header = result["no-header"].as<bool>(); }
    if (result.count("temp-dir")) { config.temp_dir = result["temp-dir"].as<std::string>(); }
    if (result.count("max-queue-size")) { config.max_queue_size = result["max-queue-size"].as<int>(); }
    if (result.count("error-log")) { config.error_log = result["error-log"].as<std::string>(); }
    if (result.count("benchmark")) { config.benchmark = result["benchmark"].as<bool>(); }

    if (config.file.empty()) {
        std::cerr << "CSV file path is required." << std::endl;
        std::cerr << options.help() << std::endl;
        return 1;
    }

    std::cout << "CSV to MySQL Importer" << std::endl;

    Metrics metrics;
    metrics.start_time = std::chrono::steady_clock::now();

    if (config.mode == "file") {
        MySQLConnection conn(config.host, config.port, config.user, config.password, config.db);
        if (conn.connect()) {
            conn.enable_local_infile();
            if (conn.load_data_infile(config.file, config.table, config.delimiter, !config.no_header)) {
                std::cout << "Data loaded successfully." << std::endl;
            } else {
                std::cerr << "Data loading failed." << std::endl;
            }
        } else {
            std::cerr << "Database connection failed." << std::endl;
        }
    } else if (config.mode == "stream") {
        std::ifstream file(config.file);
        if (!file.is_open()) {
            std::cerr << "Error opening file: " << config.file << std::endl;
            return 1;
        }

        CsvParser parser(file, config.delimiter);
        ThreadPool pool(config.workers, config.max_queue_size);
        MySQLConnectionPool conn_pool(config.workers, config.host, config.port, config.user, config.password, config.db);

        std::vector<std::vector<std::string>> batch;
        while (parser.has_next()) {
            batch.push_back(parser.next());
            if (batch.size() >= config.batch_size) {
                pool.enqueue([&conn_pool, table_name = config.table, batch, error_log_path = config.error_log, &metrics]() {
                    insert_batch(conn_pool, table_name, batch, error_log_path, metrics);
                });
                batch.clear();
            }
        }

        if (!batch.empty()) {
            pool.enqueue([&conn_pool, table_name = config.table, batch, error_log_path = config.error_log, &metrics]() {
                insert_batch(conn_pool, table_name, batch, error_log_path, metrics);
            });
        }
    }

    metrics.end_time = std::chrono::steady_clock::now();

    if (config.benchmark) {
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(metrics.end_time - metrics.start_time).count();
        double seconds = duration / 1000.0;
        double rows_per_second = metrics.total_rows / seconds;
        double avg_batch_latency = duration / (double)metrics.total_batches;

        std::cout << "--- Benchmark Results ---" << std::endl;
        std::cout << "Total rows inserted: " << metrics.total_rows << std::endl;
        std::cout << "Total time: " << seconds << "s" << std::endl;
        std::cout << "Rows per second: " << rows_per_second << std::endl;
        std::cout << "Average batch latency: " << avg_batch_latency << "ms" << std::endl;
    }

    return 0;
}
