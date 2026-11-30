#include "../database/database.hpp"
#include "../database/migrations.hpp"
#include "../repositories/product_repository.hpp"
#include "../services/inventory_service.hpp"
#include "test_support.hpp"

int main() {
    TestWorkspace workspace("inventory-service");
    const std::filesystem::path databasePath = workspace.path("stockroom.db");

    {
        Database database(databasePath);
        database.open();
        SchemaMigrator migrator;
        migrator.apply(database);
        ProductRepository products(database);
        InventoryService inventory(products);
        inventory.initialize();

        require(inventory.engine().getAllProducts().empty(),
            "The initial DSA engine should be empty.");
        require(inventory.create({42, "Cable", "Electronics", 7.25, 8, 3}) ==
                InventoryMutationResult::Success,
            "Create did not update SQLite and the DSA engine.");
        require(products.findById(42).has_value() &&
                inventory.engine().getProduct(42) != nullptr,
            "Create left SQLite and the DSA engine inconsistent.");

        require(inventory.create({42, "Duplicate", "Electronics", 7.25, 8, 3}) ==
                InventoryMutationResult::Conflict,
            "Duplicate IDs must be rejected through the service.");
        require(inventory.engine().getAllProducts().size() == 1,
            "Rejected duplicate changed the DSA engine.");

        require(inventory.create({43, "Invalid price", "Electronics", 7.251, 1, 0}) ==
                InventoryMutationResult::Invalid,
            "Imprecise monetary values must be rejected through the service.");

        require(inventory.update({42, "USB Cable", "Electronics", 8.50, 2, 3}) ==
                InventoryMutationResult::Success,
            "Update failed.");
        require(products.findById(42)->name == "USB Cable" &&
                inventory.engine().getProduct(42)->quantity == 2,
            "Update left SQLite and the DSA engine inconsistent.");

        database.close();
        require(inventory.create({99, "No Database", "Test", 1.00, 1, 0}) ==
                InventoryMutationResult::PersistenceFailure,
            "Database operation failures must be reported.");
        require(inventory.engine().getProduct(99) == nullptr,
            "A failed database operation changed the DSA engine.");
    }

    {
        Database database(databasePath);
        database.open();
        SchemaMigrator migrator;
        migrator.apply(database);
        ProductRepository products(database);
        InventoryService inventory(products);
        inventory.initialize();

        require(inventory.engine().getProduct(42) != nullptr,
            "The DSA engine was not reconstructed from SQLite.");
        require(inventory.remove(42) == InventoryMutationResult::Success,
            "Delete failed.");
        require(!products.findById(42).has_value() &&
                inventory.engine().getProduct(42) == nullptr,
            "Delete left SQLite and the DSA engine inconsistent.");
    }

    return 0;
}
