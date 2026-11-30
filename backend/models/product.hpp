#ifndef PRODUCT_H
#define PRODUCT_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>

using namespace std;

struct Product {
    int id;
    string name;
    string category;
    double price;
    int quantity;
    int minStock;
};

// The HTTP API represents prices in major currency units (for example, 12.34).
// SQLite persists the exact equivalent in minor units (1234). A value is only
// accepted when converting it to cents and back produces the same API double;
// values that require a rounding decision are rejected.
inline optional<int64_t> priceToMinorUnits(double price) {
    if (!isfinite(price) || price < 0.0) {
        return nullopt;
    }

    constexpr long double scale = 100.0L;
    const long double scaled = static_cast<long double>(price) * scale;
    const long double maximum =
        static_cast<long double>(numeric_limits<int64_t>::max());

    if (scaled > maximum) {
        return nullopt;
    }

    const long double rounded = round(scaled);
    if (rounded < 0.0L || rounded > maximum) {
        return nullopt;
    }

    const int64_t minorUnits = static_cast<int64_t>(rounded);
    if (static_cast<double>(minorUnits) / 100.0 != price) {
        return nullopt;
    }
    return minorUnits;
}

inline double priceFromMinorUnits(int64_t priceMinorUnits) {
    return static_cast<double>(priceMinorUnits) / 100.0;
}

inline bool isValidProduct(const Product& product) {
    return product.id >= 0 && !product.name.empty() &&
        product.quantity >= 0 && product.minStock >= 0 &&
        priceToMinorUnits(product.price).has_value();
}
#endif
