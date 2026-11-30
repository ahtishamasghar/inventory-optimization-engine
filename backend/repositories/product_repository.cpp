#include "product_repository.hpp"

#include <limits>
#include <stdexcept>

ProductRepository::ProductRepository(Database& database) : database_(database) {}

bool ProductRepository::create(const Product& product) {
    const auto priceMinorUnits = priceToMinorUnits(product.price);
    if (!isValidProduct(product) || !priceMinorUnits.has_value()) {
        return false;
    }

    try {
        Statement statement = database_.prepare(
            "INSERT INTO products "
            "(id, name, category, price_minor_units, quantity, min_stock) "
            "VALUES (?, ?, ?, ?, ?, ?);");
        statement.bindInt(1, product.id);
        statement.bindText(2, product.name);
        statement.bindText(3, product.category);
        statement.bindInt64(4, *priceMinorUnits);
        statement.bindInt(5, product.quantity);
        statement.bindInt(6, product.minStock);
        statement.execute();
        return true;
    } catch (const DatabaseError& error) {
        if (isConstraintViolation(error)) {
            return false;
        }
        throw;
    }
}

std::optional<Product> ProductRepository::findById(int id) const {
    if (id < 0) {
        return std::nullopt;
    }

    Statement statement = database_.prepare(
        "SELECT id, name, category, price_minor_units, quantity, min_stock "
        "FROM products WHERE id = ?;");
    statement.bindInt(1, id);
    if (!statement.step()) {
        return std::nullopt;
    }
    return productFromRow(statement);
}

std::vector<Product> ProductRepository::findAll() const {
    Statement statement = database_.prepare(
        "SELECT id, name, category, price_minor_units, quantity, min_stock "
        "FROM products ORDER BY id ASC;");

    std::vector<Product> products;
    while (statement.step()) {
        products.push_back(productFromRow(statement));
    }
    return products;
}

bool ProductRepository::update(const Product& product) {
    const auto priceMinorUnits = priceToMinorUnits(product.price);
    if (!isValidProduct(product) || !priceMinorUnits.has_value()) {
        return false;
    }

    Statement statement = database_.prepare(
        "UPDATE products SET "
        "name = ?, category = ?, price_minor_units = ?, quantity = ?, min_stock = ?, "
        "updated_at = CURRENT_TIMESTAMP WHERE id = ?;");
    statement.bindText(1, product.name);
    statement.bindText(2, product.category);
    statement.bindInt64(3, *priceMinorUnits);
    statement.bindInt(4, product.quantity);
    statement.bindInt(5, product.minStock);
    statement.bindInt(6, product.id);
    statement.execute();
    return database_.changes() == 1;
}

bool ProductRepository::remove(int id) {
    if (id < 0) {
        return false;
    }

    Statement statement = database_.prepare("DELETE FROM products WHERE id = ?;");
    statement.bindInt(1, id);
    statement.execute();
    return database_.changes() == 1;
}

std::size_t ProductRepository::count() const {
    Statement statement = database_.prepare("SELECT COUNT(*) FROM products;");
    if (!statement.step()) {
        throw DatabaseError("Unable to count products", SQLITE_ERROR);
    }
    const sqlite3_int64 result = statement.columnInt64(0);
    if (result < 0 || static_cast<unsigned long long>(result) >
        std::numeric_limits<std::size_t>::max()) {
        throw DatabaseError("Product count is outside the supported range", SQLITE_TOOBIG);
    }
    return static_cast<std::size_t>(result);
}

std::optional<std::string> ProductRepository::metadata(const std::string& key) const {
    Statement statement = database_.prepare(
        "SELECT value FROM application_metadata WHERE key = ?;");
    statement.bindText(1, key);
    if (!statement.step()) {
        return std::nullopt;
    }
    return statement.columnText(0);
}

void ProductRepository::setMetadata(const std::string& key, const std::string& value) {
    Statement statement = database_.prepare(
        "INSERT INTO application_metadata (key, value, updated_at) VALUES (?, ?, CURRENT_TIMESTAMP) "
        "ON CONFLICT(key) DO UPDATE SET value = excluded.value, "
        "updated_at = CURRENT_TIMESTAMP;");
    statement.bindText(1, key);
    statement.bindText(2, value);
    statement.execute();
}

bool ProductRepository::isConstraintViolation(const DatabaseError& error) {
    return error.code() == SQLITE_CONSTRAINT ||
        (error.code() & 0xff) == SQLITE_CONSTRAINT;
}

Product ProductRepository::productFromRow(const Statement& statement) {
    const sqlite3_int64 id = statement.columnInt64(0);
    const sqlite3_int64 priceMinorUnits = statement.columnInt64(3);
    const sqlite3_int64 quantity = statement.columnInt64(4);
    const sqlite3_int64 minStock = statement.columnInt64(5);

    if (id < 0 || id > std::numeric_limits<int>::max() ||
        priceMinorUnits < 0 || quantity < 0 ||
        quantity > std::numeric_limits<int>::max() ||
        minStock < 0 || minStock > std::numeric_limits<int>::max()) {
        throw DatabaseError("Stored product contains invalid values", SQLITE_CORRUPT);
    }

    Product product{
        static_cast<int>(id),
        statement.columnText(1),
        statement.columnText(2),
        priceFromMinorUnits(priceMinorUnits),
        static_cast<int>(quantity),
        static_cast<int>(minStock)
    };
    if (!isValidProduct(product)) {
        throw DatabaseError("Stored product failed validation", SQLITE_CORRUPT);
    }
    return product;
}
