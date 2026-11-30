#include "inventory_service.hpp"

#include <exception>
#include <stdexcept>
#include <utility>

InventoryService::InventoryService(ProductRepository& products)
    : products_(products), engine_(std::make_unique<InventoryEngine>()) {}

void InventoryService::initialize() {
    const std::vector<Product> products = products_.findAll();
    auto replacement = std::make_unique<InventoryEngine>();
    for (const Product& product : products) {
        if (!replacement->addProduct(product)) {
            throw std::runtime_error(
                "A product loaded from SQLite could not be reconstructed in the inventory engine.");
        }
    }
    engine_ = std::move(replacement);
    healthy_ = true;
}

bool InventoryService::healthy() const noexcept {
    return healthy_;
}

const InventoryEngine& InventoryService::engine() const {
    if (!healthy_) {
        throw std::runtime_error("Inventory service is unavailable due to a synchronization failure.");
    }
    return *engine_;
}

InventoryEngine& InventoryService::engine() {
    if (!healthy_) {
        throw std::runtime_error("Inventory service is unavailable due to a synchronization failure.");
    }
    return *engine_;
}

InventoryMutationResult InventoryService::create(const Product& product) {
    if (!healthy_) {
        return InventoryMutationResult::SynchronizationFailure;
    }
    if (!isValidProduct(product)) {
        return InventoryMutationResult::Invalid;
    }

    try {
        if (!products_.create(product)) {
            return InventoryMutationResult::Conflict;
        }
    } catch (const DatabaseError&) {
        return InventoryMutationResult::PersistenceFailure;
    }

    if (engine_->addProduct(product)) {
        return InventoryMutationResult::Success;
    }
    return recoverAfterSynchronizationFailure();
}

InventoryMutationResult InventoryService::update(const Product& product) {
    if (!healthy_) {
        return InventoryMutationResult::SynchronizationFailure;
    }
    if (!isValidProduct(product)) {
        return InventoryMutationResult::Invalid;
    }

    try {
        if (!products_.update(product)) {
            return InventoryMutationResult::NotFound;
        }
    } catch (const DatabaseError&) {
        return InventoryMutationResult::PersistenceFailure;
    }

    if (engine_->updateProduct(product)) {
        return InventoryMutationResult::Success;
    }
    return recoverAfterSynchronizationFailure();
}

InventoryMutationResult InventoryService::remove(int id) {
    if (!healthy_) {
        return InventoryMutationResult::SynchronizationFailure;
    }
    if (id < 0) {
        return InventoryMutationResult::NotFound;
    }

    try {
        if (!products_.remove(id)) {
            // SQLite is authoritative. If the DSA state was stale, replace it
            // before returning the database's not-found result.
            if (engine_->getProduct(id) != nullptr && !rebuildFromDatabase()) {
                return InventoryMutationResult::SynchronizationFailure;
            }
            return InventoryMutationResult::NotFound;
        }
    } catch (const DatabaseError&) {
        return InventoryMutationResult::PersistenceFailure;
    }

    if (engine_->removeProduct(id)) {
        return InventoryMutationResult::Success;
    }
    return recoverAfterSynchronizationFailure();
}

bool InventoryService::rebuildFromDatabase() noexcept {
    try {
        initialize();
        return true;
    } catch (...) {
        healthy_ = false;
        return false;
    }
}

InventoryMutationResult InventoryService::recoverAfterSynchronizationFailure() {
    return rebuildFromDatabase()
        ? InventoryMutationResult::Success
        : InventoryMutationResult::SynchronizationFailure;
}
