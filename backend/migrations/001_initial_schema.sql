CREATE TABLE IF NOT EXISTS products (
    id INTEGER PRIMARY KEY CHECK (id >= 0),
    name TEXT NOT NULL CHECK (length(name) > 0),
    category TEXT NOT NULL,
    price_minor_units INTEGER NOT NULL CHECK (price_minor_units >= 0),
    quantity INTEGER NOT NULL CHECK (quantity >= 0),
    min_stock INTEGER NOT NULL CHECK (min_stock >= 0),
    created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
    updated_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX IF NOT EXISTS idx_products_name ON products(name);

CREATE TABLE IF NOT EXISTS application_metadata (
    key TEXT PRIMARY KEY,
    value TEXT NOT NULL,
    updated_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
);
