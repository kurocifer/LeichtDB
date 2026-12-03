cmake_minimum_required(VERSION 3.14)

set(CMAKE_CXX_STANDARD  17)
set(CMAKE_CXX_STANDARD_REQUIRED  ON)

project(LeichtDB
        VERSION 0.0.1
        DESCRIPTION "A simple basic Relational Database Management System (Educational) @ "
        LANGUAGES C CXX
)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

add_library(leichtdb_lib
    src/storage/disk/disk_manager.cpp
        src/storage/disk/disk_schedular.cpp
)
target_include_directories(leichtdb_lib PUBLIC src/include)

add_executable(leichtdb
        src/main.cpp
        src/include/storage/disk/disk_schedular.h
        src/include/common/channel.h
        src/include/buffer/arc_replacer.h
        src/buffer/arc_replacer.cpp
        src/include/buffer/buffer_pool_manager.h
        src/include/storage/page/page_guard.h
        src/storage/page/page_guard.cpp
        src/buffer/buffer_pool_manager.cpp
        src/include/common/macros.h
        src/include/storage/table/rid.h
        src/include/storage/table/tuple.h
        src/include/storage/table/table_page.h
        src/storage/table/table_page.cpp
        src/include/storage/table/table_heap.h
        src/storage/table/table_heap.cpp
        src/include/storage/table/table_iterator.h
        src/include/type/value.h
        src/include/catalog/schema.h
        src/include/catalog/catalog.h
        src/include/execution/expressions.h
        src/include/execution/execution.h
        src/include/sql/lexer.h
        src/include/sql/ast.h
        src/include/sql/parser.h
        src/include/sql/sql_engine.h
)
target_link_libraries(leichtdb PRIVATE leichtdb_lib)


enable_testing()

include(FetchContent)
FetchContent_Declare(googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.18.0.tar.gz
)
FetchContent_MakeAvailable(googletest)

add_executable(tests
        test/storage/disk/disk_manager_test.cpp
        test/storage/disk/disk_schedular_test.cpp
)

target_link_libraries(tests PRIVATE leichtdb_lib GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(tests)