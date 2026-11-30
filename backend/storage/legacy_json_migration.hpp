#ifndef STOCKROOM_STORAGE_LEGACY_JSON_MIGRATION_HPP
#define STOCKROOM_STORAGE_LEGACY_JSON_MIGRATION_HPP

#include "../database/database.hpp"
#include "../repositories/product_repository.hpp"

#include <filesystem>
#include <string>

struct LegacyJsonMigrationResult {
    enum class Status {
        Imported,
        AlreadyCompleted,
        NoSource
    };

    Status status;
    std::size_t importedProducts;
    std::string message;
};

class LegacyJsonMigrator {
public:
    LegacyJsonMigrator(
        Database& database,
        ProductRepository& products,
        std::filesystem::path legacyJsonPath);

    LegacyJsonMigrationResult migrateIfNeeded();

private:
    std::filesystem::path legacyJsonPath_;
    Database& database_;
    ProductRepository& products_;
};

#endif
