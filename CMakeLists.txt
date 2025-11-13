cmake_minimum_required(VERSION 3.10)
project(csv_to_mysql CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(MYSQLCLIENT REQUIRED mysqlclient)

add_executable(csv_to_mysql src/main.cpp src/csv_parser.cpp src/mysql_connection.cpp src/mysql_connection_pool.cpp src/thread_pool.cpp)

target_include_directories(csv_to_mysql PUBLIC include ${MYSQLCLIENT_INCLUDE_DIRS})
target_link_libraries(csv_to_mysql PUBLIC ${MYSQLCLIENT_LIBRARIES} -lpthread)
