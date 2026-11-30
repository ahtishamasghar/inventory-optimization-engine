cmake_minimum_required(VERSION 3.16)

project(InventoryOptimization LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Threads REQUIRED)
find_package(SQLite3 REQUIRED)

add_library(stockroom_core STATIC
    database/database.cpp
    database/migrations.cpp
    repositories/product_repository.cpp
    services/inventory_service.cpp
    storage/legacy_json_migration.cpp
)

target_include_directories(stockroom_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/crow/include
)

target_link_libraries(stockroom_core PUBLIC
    SQLite3::SQLite3
)

target_compile_definitions(stockroom_core PRIVATE
    STOCKROOM_MIGRATIONS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/migrations"
)

add_executable(inventory_server main.cpp)

target_link_libraries(inventory_server PRIVATE
    stockroom_core
    Threads::Threads
)

target_compile_definitions(inventory_server PRIVATE
    STOCKROOM_DEFAULT_DATABASE_PATH="${CMAKE_CURRENT_SOURCE_DIR}/data/stockroom.db"
    STOCKROOM_DEFAULT_LEGACY_JSON_PATH="${CMAKE_CURRENT_SOURCE_DIR}/storage/products.json"
)

include(CTest)
if(BUILD_TESTING)
    function(add_backend_test target source)
        add_executable(${target} ${source})
        target_link_libraries(${target} PRIVATE stockroom_core Threads::Threads)
        add_test(NAME ${target} COMMAND ${target})
        set_tests_properties(${target} PROPERTIES
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        )
    endfunction()

    add_backend_test(bst_sort_test tests/bst_sort_test.cpp)
    add_backend_test(bst_test tests/bst_test.cpp)
    add_backend_test(bst_update_test tests/bst_update_test.cpp)
    add_backend_test(file_storage_duplicate_test tests/file_storage_duplicate_test.cpp)
    add_backend_test(file_storage_invalid_test tests/file_storage_invalid_test.cpp)
    add_backend_test(file_storage_load_test tests/file_storage_load_test.cpp)
    add_backend_test(file_storage_test tests/file_storage_test.cpp)
    add_backend_test(hash_table_test tests/hash_table_test.cpp)
    add_backend_test(inventory_engine_test tests/inventory_engine_test.cpp)
    add_backend_test(inventory_sort_test tests/inventory_sort_test.cpp)
    add_backend_test(merge_sort_test tests/merge_sort_test.cpp)
    add_backend_test(min_heap_remove_test tests/min_heap_remove_test.cpp)
    add_backend_test(min_heap_test tests/min_heap_test.cpp)
    add_backend_test(min_heap_update_test tests/min_heap_update_test.cpp)
    add_backend_test(name_search_test tests/name_search_test.cpp)

    add_backend_test(database_test tests/database_test.cpp)
    add_backend_test(legacy_json_migration_test tests/legacy_json_migration_test.cpp)
    add_backend_test(inventory_persistence_test tests/inventory_persistence_test.cpp)
endif()
