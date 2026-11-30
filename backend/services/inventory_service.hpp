#ifndef STOCKROOM_SERVICES_INVENTORY_SERVICE_HPP
#define STOCKROOM_SERVICES_INVENTORY_SERVICE_HPP

#include "../inventory_engine.hpp"
#include "../repositories/product_repository.hpp"

#include <memory>

enum class InventoryMutationResult {
    Success,
    Invalid,
    Conflict,
    NotFound,
    PersistenceFailure,
    SynchronizationFailure
};

// Keeps SQLite authoritative while retaining the custom DSA engine for all
// in-memory lookup, sorting, and low-stock operations.
class InventoryService {
public:
    explicit InventoryService(ProductRepository& products);

    void initialize();
    bool healthy() const noexcept;
    const InventoryEngine& engine() const;
    InventoryEngine& engine();

    InventoryMutationResult create(const Product& product);
    InventoryMutationResult update(const Product& product);
    InventoryMutationResult remove(int id);

private:
    bool rebuildFromDatabase() noexcept;
    InventoryMutationResult recoverAfterSynchronizationFailure();

    ProductRepository& products_;
    std::unique_ptr<InventoryEngine> engine_;
    bool healthy_ = false;
};

#endif
