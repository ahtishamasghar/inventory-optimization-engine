#ifndef STOCKROOM_REPOSITORIES_PRODUCT_REPOSITORY_HPP
#define STOCKROOM_REPOSITORIES_PRODUCT_REPOSITORY_HPP

#include "../database/database.hpp"
#include "../models/product.hpp"

#include <optional>
#include <string>
#include <vector>

class ProductRepository {
public:
    explicit ProductRepository(Database& database);

    // Returns false for invalid products and duplicate IDs. Other database
    // failures throw DatabaseError so callers can distinguish a real outage.
    bool create(const Product& product);
    std::optional<Product> findById(int id) const;
    std::vector<Product> findAll() const;
    bool update(const Product& product);
    bool remove(int id);
    std::size_t count() const;

    std::optional<std::string> metadata(const std::string& key) const;
    void setMetadata(const std::string& key, const std::string& value);

private:
    static bool isConstraintViolation(const DatabaseError& error);
    static Product productFromRow(const Statement& statement);

    Database& database_;
};

#endif
