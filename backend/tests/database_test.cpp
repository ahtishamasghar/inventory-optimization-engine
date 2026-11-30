#include "../database/database.hpp"
#include "../database/migrations.hpp"
#include "../repositories/product_repository.hpp"
#include "test_support.hpp"

#include <cmath>
#include <stdexcept>

int main() {
    TestWorkspace workspace("database");
    const std::filesystem::path databasePath = workspace.path("stockroom.db");

    {
        Database database(databasePath);
        database.open();
        database.open();

        SchemaMigrator migrator;
        migrator.apply(database);
        migrator.apply(database);

        Statement schema = database.prepare(
            "SELECT name FROM sqlite_master WHERE type = 'table' AND name = 'products';");
        require(schema.step(), "The products table was not created.");

        ProductRepository products(database);
        require(products.count() == 0, "A new database must be empty.");

        const Product keyboard{7, "Keyboard", "Electronics", 12.34, 20, 5};
        require(products.create(keyboard), "Product insertion failed.");
        require(!products.create(keyboard), "Duplicate product IDs must be rejected.");
        require(!products.create({8, "", "Electronics", 9.99, 1, 1}),
            "Products with empty names must be rejected.");
        require(!products.create({9, "Fraction", "Electronics", 9.999, 1, 1}),
            "Prices that lose precision in minor units must be rejected.");

        const auto storedKeyboard = products.findById(7);
        require(storedKeyboard.has_value(), "Inserted product could not be retrieved.");
        require(std::fabs(storedKeyboard->price - 12.34) < 0.0000001,
            "Price was not converted back from minor units accurately.");

        Statement price = database.prepare(
            "SELECT price_minor_units FROM products WHERE id = ?;");
        price.bindInt(1, 7);
        require(price.step() && price.columnInt64(0) == 1234,
            "Prepared-statement binding did not persist cents.");

        {
            Transaction transaction(database);
            require(products.create({10, "Rollback", "Test", 4.50, 1, 0}),
                "Insert inside a transaction failed.");
        }
        require(!products.findById(10).has_value(),
            "Uncommitted transaction changes were not rolled back.");

        {
            Transaction transaction(database);
            require(products.create({11, "Committed", "Test", 4.50, 1, 0}),
                "Insert inside a committed transaction failed.");
            transaction.commit();
        }
        require(products.findById(11).has_value(),
            "Committed transaction changes were not retained.");
    }

    {
        Database reopened(databasePath);
        reopened.open();
        SchemaMigrator migrator;
        migrator.apply(reopened);
        ProductRepository products(reopened);
        require(products.findById(7).has_value(),
            "Product data did not persist after reopening the database.");
    }

    return 0;
}
