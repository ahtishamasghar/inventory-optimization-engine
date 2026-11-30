#include "crow.h"
#include "crow/middlewares/cors.h"
#include "database/database.hpp"
#include "database/migrations.hpp"
#include "repositories/product_repository.hpp"
#include "services/inventory_service.hpp"
#include "storage/legacy_json_migration.hpp"

#include <climits>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;
using namespace crow;

#ifndef STOCKROOM_DEFAULT_DATABASE_PATH
#define STOCKROOM_DEFAULT_DATABASE_PATH "data/stockroom.db"
#endif

#ifndef STOCKROOM_DEFAULT_LEGACY_JSON_PATH
#define STOCKROOM_DEFAULT_LEGACY_JSON_PATH "storage/products.json"
#endif

namespace {

filesystem::path configuredPath(const char* environmentVariable, const char* defaultValue) {
    const char* configuredValue = std::getenv(environmentVariable);
    return configuredValue != nullptr && *configuredValue != '\0'
        ? filesystem::path(configuredValue)
        : filesystem::path(defaultValue);
}

void writeProduct(json::wvalue& target, const Product& product) {
    target["id"] = product.id;
    target["name"] = product.name;
    target["category"] = product.category;
    target["price"] = product.price;
    target["quantity"] = product.quantity;
    target["minStock"] = product.minStock;
}

void writeProducts(json::wvalue& response, const vector<Product>& products) {
    response["products"] = json::wvalue::list();
    for (int index = 0; index < static_cast<int>(products.size()); ++index) {
        writeProduct(response["products"][index], products[index]);
    }
}

bool hasValidIntegerProductFields(const json::rvalue& body, bool requireId) {
    if ((requireId && body["id"].t() != json::type::Number) ||
        body["quantity"].t() != json::type::Number ||
        body["minStock"].t() != json::type::Number) {
        return false;
    }

    const double quantity = body["quantity"].d();
    const double minStock = body["minStock"].d();
    if (!isfinite(quantity) || !isfinite(minStock) ||
        floor(quantity) != quantity || floor(minStock) != minStock ||
        quantity < 0 || quantity > INT_MAX ||
        minStock < 0 || minStock > INT_MAX) {
        return false;
    }

    if (requireId) {
        const double id = body["id"].d();
        if (!isfinite(id) || floor(id) != id || id < 0 || id > INT_MAX) {
            return false;
        }
    }
    return true;
}

bool isServiceAvailable(const InventoryService& inventory) {
    return inventory.healthy();
}

} // namespace

int main() {
    try {
        const filesystem::path databasePath = configuredPath(
            "STOCKROOM_DB_PATH", STOCKROOM_DEFAULT_DATABASE_PATH);
        const filesystem::path legacyJsonPath = configuredPath(
            "STOCKROOM_LEGACY_JSON_PATH", STOCKROOM_DEFAULT_LEGACY_JSON_PATH);

        Database database(databasePath);
        database.open();

        SchemaMigrator schemaMigrator;
        schemaMigrator.apply(database);

        ProductRepository products(database);
        LegacyJsonMigrator legacyJsonMigrator(database, products, legacyJsonPath);
        const LegacyJsonMigrationResult migration = legacyJsonMigrator.migrateIfNeeded();
        cout << migration.message << endl;

        InventoryService inventory(products);
        inventory.initialize();
        cout << "Loaded " << inventory.engine().getAllProducts().size()
             << " products from SQLite database '" << database.path().string() << "'." << endl;

        crow::App<crow::CORSHandler> app;
        auto& cors = app.get_middleware<crow::CORSHandler>();
        cors.global()
            .origin("http://127.0.0.1:5500")
            .methods("GET"_method, "POST"_method, "PUT"_method, "DELETE"_method, "OPTIONS"_method)
            .headers("Content-Type");
        mutex inventoryMutex;

        CROW_ROUTE(app, "/api/health")([]() {
            json::wvalue response;
            response["status"] = "ok";
            response["service"] = "Inventory Optimization Engine";
            return response;
        });

        CROW_ROUTE(app, "/api/products")
        ([&inventory, &inventoryMutex]() {
            lock_guard<mutex> lock(inventoryMutex);
            if (!isServiceAvailable(inventory)) {
                return response(500, "Inventory synchronization is unavailable");
            }
            json::wvalue result;
            writeProducts(result, inventory.engine().getAllProducts());
            return response(200, result);
        });

        CROW_ROUTE(app, "/api/products").methods(HTTPMethod::POST)
        ([&inventory, &inventoryMutex](const request& req) {
            auto body = json::load(req.body);
            if (!body) {
                return response(400, "Invalid JSON");
            }
            if (!body.has("id") || !body.has("name") ||
                !body.has("category") || !body.has("price") ||
                !body.has("quantity") || !body.has("minStock")) {
                return response(400, "Missing product fields");
            }
            try {
                if (body["name"].t() != json::type::String ||
                    body["category"].t() != json::type::String ||
                    body["price"].t() != json::type::Number ||
                    !hasValidIntegerProductFields(body, true)) {
                    return response(400, "Invalid product field types");
                }

                Product product{
                    static_cast<int>(body["id"].d()),
                    body["name"].s(),
                    body["category"].s(),
                    body["price"].d(),
                    static_cast<int>(body["quantity"].d()),
                    static_cast<int>(body["minStock"].d())
                };

                lock_guard<mutex> lock(inventoryMutex);
                const InventoryMutationResult result = inventory.create(product);
                if (result == InventoryMutationResult::Success) {
                    return response(201, "Product added successfully");
                }
                if (result == InventoryMutationResult::Invalid ||
                    result == InventoryMutationResult::Conflict) {
                    return response(400, "Invalid or duplicate product");
                }
                return response(500, "Failed to save product");
            } catch (const exception&) {
                return response(400, "Invalid product field types");
            }
        });

        CROW_ROUTE(app, "/api/products/lowest-stock")
        ([&inventory, &inventoryMutex]() {
            lock_guard<mutex> lock(inventoryMutex);
            if (!isServiceAvailable(inventory)) {
                return response(500, "Inventory synchronization is unavailable");
            }
            const Product* product = inventory.engine().getLowestStock();
            if (product == nullptr) {
                return response(404, "Inventory is empty");
            }
            json::wvalue result;
            writeProduct(result, *product);
            return response(200, result);
        });

        CROW_ROUTE(app, "/api/products/<int>")
        ([&inventory, &inventoryMutex](int id) {
            lock_guard<mutex> lock(inventoryMutex);
            if (!isServiceAvailable(inventory)) {
                return response(500, "Inventory synchronization is unavailable");
            }
            const Product* product = inventory.engine().getProduct(id);
            if (product == nullptr) {
                return response(404, "Product not found");
            }
            json::wvalue result;
            writeProduct(result, *product);
            return response(200, result);
        });

        CROW_ROUTE(app, "/api/products/<int>").methods(HTTPMethod::PUT)
        ([&inventory, &inventoryMutex](const request& req, int id) {
            auto body = json::load(req.body);
            if (!body) {
                return response(400, "Invalid JSON");
            }
            if (!body.has("name") || !body.has("category") ||
                !body.has("price") || !body.has("quantity") || !body.has("minStock")) {
                return response(400, "Missing product fields");
            }
            try {
                if (body["name"].t() != json::type::String ||
                    body["category"].t() != json::type::String ||
                    body["price"].t() != json::type::Number ||
                    !hasValidIntegerProductFields(body, false)) {
                    return response(400, "Invalid product field types");
                }

                Product product{
                    id,
                    body["name"].s(),
                    body["category"].s(),
                    body["price"].d(),
                    static_cast<int>(body["quantity"].d()),
                    static_cast<int>(body["minStock"].d())
                };

                lock_guard<mutex> lock(inventoryMutex);
                const InventoryMutationResult result = inventory.update(product);
                if (result == InventoryMutationResult::Success) {
                    return response(200, "Product updated successfully");
                }
                if (result == InventoryMutationResult::NotFound) {
                    return response(404, "Product not found");
                }
                if (result == InventoryMutationResult::Invalid) {
                    return response(400, "Invalid product data");
                }
                return response(500, "Failed to save updated product");
            } catch (const exception&) {
                return response(400, "Invalid product field types");
            }
        });

        CROW_ROUTE(app, "/api/products/<int>").methods(HTTPMethod::DELETE)
        ([&inventory, &inventoryMutex](int id) {
            lock_guard<mutex> lock(inventoryMutex);
            if (!isServiceAvailable(inventory)) {
                return response(500, "Inventory synchronization is unavailable");
            }
            const InventoryMutationResult result = inventory.remove(id);
            if (result == InventoryMutationResult::Success) {
                return response(200, "Product deleted successfully");
            }
            if (result == InventoryMutationResult::NotFound) {
                return response(404, "Product not found");
            }
            return response(500, "Failed to save inventory");
        });

        CROW_ROUTE(app, "/api/products/search")
        ([&inventory, &inventoryMutex](const request& req) {
            const char* name = req.url_params.get("name");
            if (name == nullptr || string(name).find_first_not_of(" \t\r\n") == string::npos) {
                return response(400, "Please provide a product name.");
            }
            lock_guard<mutex> lock(inventoryMutex);
            if (!isServiceAvailable(inventory)) {
                return response(500, "Inventory synchronization is unavailable");
            }
            json::wvalue result;
            writeProducts(result, inventory.engine().searchProductsByName(name));
            return response(200, result);
        });

        CROW_ROUTE(app, "/api/products/sorted-by-price")
        ([&inventory, &inventoryMutex]() {
            lock_guard<mutex> lock(inventoryMutex);
            if (!isServiceAvailable(inventory)) {
                return response(500, "Inventory synchronization is unavailable");
            }
            json::wvalue result;
            writeProducts(result, inventory.engine().getProductsSortedByPrice());
            return response(200, result);
        });

        CROW_ROUTE(app, "/api/products/sorted-by-id")
        ([&inventory, &inventoryMutex]() {
            lock_guard<mutex> lock(inventoryMutex);
            if (!isServiceAvailable(inventory)) {
                return response(500, "Inventory synchronization is unavailable");
            }
            json::wvalue result;
            writeProducts(result, inventory.engine().getProductsSortedById());
            return response(200, result);
        });

        app.bindaddr("127.0.0.1").port(8080).run();
        return 0;
    } catch (const exception& error) {
        cerr << "Startup error: " << error.what() << endl;
        return 1;
    }
}
