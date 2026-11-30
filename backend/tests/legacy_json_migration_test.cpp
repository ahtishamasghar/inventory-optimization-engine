#include "../database/database.hpp"
#include "../database/migrations.hpp"
#include "../repositories/product_repository.hpp"
#include "../storage/legacy_json_migration.hpp"
#include "test_support.hpp"

#include <cmath>
#include <fstream>

namespace {

void writeFile(const std::filesystem::path& path, const std::string& contents) {
    std::ofstream output(path);
    require(output.is_open(), "Could not create JSON test fixture.");
    output << contents;
    require(output.good(), "Could not write JSON test fixture.");
}

void initialize(Database& database) {
    database.open();
    SchemaMigrator migrator;
    migrator.apply(database);
}

} // namespace

int main() {
    {
        TestWorkspace workspace("legacy-success");
        const auto jsonPath = workspace.path("products.json");
        writeFile(jsonPath, R"({
            "products": [
                {"id": 1, "name": "Mouse", "category": "Electronics",
                 "price": 19.95, "quantity": 4, "minStock": 2},
                {"id": 2, "name": "Tea", "category": "Groceries",
                 "price": 4.50, "quantity": 9, "minStock": 3}
            ]
        })");

        Database database(workspace.path("stockroom.db"));
        initialize(database);
        ProductRepository products(database);
        LegacyJsonMigrator migrator(database, products, jsonPath);

        const auto firstRun = migrator.migrateIfNeeded();
        require(firstRun.status == LegacyJsonMigrationResult::Status::Imported &&
                firstRun.importedProducts == 2,
            "Valid legacy JSON was not imported.");
        require(products.count() == 2, "Imported product count is incorrect.");
        const auto mouse = products.findById(1);
        require(mouse.has_value() && std::fabs(mouse->price - 19.95) < 0.0000001,
            "The imported price was not preserved.");

        const auto secondRun = migrator.migrateIfNeeded();
        require(secondRun.status == LegacyJsonMigrationResult::Status::AlreadyCompleted,
            "Legacy JSON must not be imported twice.");
        require(products.count() == 2, "Second migration run changed products.");
    }

    {
        TestWorkspace workspace("legacy-malformed");
        const auto jsonPath = workspace.path("products.json");
        writeFile(jsonPath, R"({"products":[{"id":1})");

        Database database(workspace.path("stockroom.db"));
        initialize(database);
        ProductRepository products(database);
        LegacyJsonMigrator migrator(database, products, jsonPath);

        bool rejected = false;
        try {
            migrator.migrateIfNeeded();
        } catch (const std::exception&) {
            rejected = true;
        }
        require(rejected, "Malformed JSON should fail migration.");
        require(products.count() == 0,
            "Malformed JSON migration must not change the database.");
    }

    {
        TestWorkspace workspace("legacy-existing-data");
        const auto jsonPath = workspace.path("products.json");
        writeFile(jsonPath, R"({"products":[
            {"id":2,"name":"JSON Product","category":"Test",
             "price":1.00,"quantity":1,"minStock":0}
        ]})");

        Database database(workspace.path("stockroom.db"));
        initialize(database);
        ProductRepository products(database);
        require(products.create({1, "Existing", "Test", 1.00, 1, 0}),
            "Could not create existing SQLite product.");

        LegacyJsonMigrator migrator(database, products, jsonPath);
        bool rejected = false;
        try {
            migrator.migrateIfNeeded();
        } catch (const std::exception&) {
            rejected = true;
        }
        require(rejected, "Migration must refuse to overwrite existing SQLite data.");
        require(products.count() == 1 && products.findById(1).has_value(),
            "Existing SQLite data changed during refused migration.");
    }

    {
        TestWorkspace workspace("legacy-missing");
        Database database(workspace.path("stockroom.db"));
        initialize(database);
        ProductRepository products(database);
        LegacyJsonMigrator migrator(
            database, products, workspace.path("does-not-exist.json"));

        const auto result = migrator.migrateIfNeeded();
        require(result.status == LegacyJsonMigrationResult::Status::NoSource,
            "A missing legacy JSON file should be handled without failure.");
        require(products.count() == 0,
            "A missing legacy JSON file should not create products.");

        writeFile(workspace.path("does-not-exist.json"), R"({"products":[
            {"id":3,"name":"Appeared Later","category":"Test",
             "price":2.00,"quantity":1,"minStock":0}
        ]})");
        const auto retry = migrator.migrateIfNeeded();
        require(retry.status == LegacyJsonMigrationResult::Status::Imported &&
                products.findById(3).has_value(),
            "A later JSON source should still be eligible for migration.");
    }

    return 0;
}
