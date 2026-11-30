#include "legacy_json_migration.hpp"

#include "file_storage.hpp"

#include <cctype>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <vector>

namespace {

constexpr const char* kLegacyJsonMigrationKey = "legacy_json_products_v1";

bool isWhitespaceOnlyFile(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input.is_open()) {
        throw std::runtime_error("Cannot open legacy JSON file: " + path.string());
    }

    const std::string contents(
        (std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
    if (input.bad()) {
        throw std::runtime_error("Cannot read legacy JSON file: " + path.string());
    }

    for (const unsigned char character : contents) {
        if (!std::isspace(character)) {
            return false;
        }
    }
    return true;
}

} // namespace

LegacyJsonMigrator::LegacyJsonMigrator(
    Database& database,
    ProductRepository& products,
    std::filesystem::path legacyJsonPath)
    : legacyJsonPath_(std::move(legacyJsonPath)), database_(database), products_(products) {}

LegacyJsonMigrationResult LegacyJsonMigrator::migrateIfNeeded() {
    if (products_.metadata(kLegacyJsonMigrationKey).has_value()) {
        return {
            LegacyJsonMigrationResult::Status::AlreadyCompleted,
            0,
            "Legacy JSON migration already completed."
        };
    }

    const bool sourceExists = std::filesystem::exists(legacyJsonPath_);
    if (!sourceExists) {
        return {
            LegacyJsonMigrationResult::Status::NoSource,
            0,
            "Legacy JSON migration skipped: no products.json file was found."
        };
    }

    std::vector<Product> legacyProducts;
    const bool sourceIsEmpty = isWhitespaceOnlyFile(legacyJsonPath_);

    if (!sourceIsEmpty) {
        try {
            FileStorage storage(legacyJsonPath_.string());
            legacyProducts = storage.load();
        } catch (const std::exception& error) {
            throw std::runtime_error(
                "Legacy JSON migration failed; the database was not changed: " +
                std::string(error.what()));
        }
    }

    Transaction transaction(database_);
    if (products_.metadata(kLegacyJsonMigrationKey).has_value()) {
        transaction.rollback();
        return {
            LegacyJsonMigrationResult::Status::AlreadyCompleted,
            0,
            "Legacy JSON migration already completed."
        };
    }

    if (!legacyProducts.empty() && products_.count() != 0) {
        throw std::runtime_error(
            "Legacy JSON migration refused because SQLite already contains products.");
    }

    for (const Product& product : legacyProducts) {
        if (!products_.create(product)) {
            throw std::runtime_error(
                "Legacy JSON migration rejected product ID " + std::to_string(product.id) +
                "; the transaction was rolled back.");
        }
    }

    products_.setMetadata(kLegacyJsonMigrationKey, "completed");
    transaction.commit();

    return {
        LegacyJsonMigrationResult::Status::Imported,
        legacyProducts.size(),
        "Legacy JSON migration completed: imported " +
            std::to_string(legacyProducts.size()) + " product(s)."
    };
}
