#include "migrations.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace {

struct Migration {
    int version;
    const char* sql;
};

const char* kInitialSchemaFallback = R"SQL(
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
        )SQL";

std::string migrationSql(const std::string& filename, const char* fallback) {
#ifdef STOCKROOM_MIGRATIONS_DIR
    const std::filesystem::path path =
        std::filesystem::path(STOCKROOM_MIGRATIONS_DIR) / filename;
    std::ifstream input(path);
    if (input.is_open()) {
        const std::string contents(
            (std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
        if (!input.bad() && !contents.empty()) {
            return contents;
        }
    }
#else
    (void)filename;
#endif
    return fallback;
}

const Migration migrations[] = {
    {1, kInitialSchemaFallback}
};

bool isApplied(Database& database, int version) {
    Statement statement = database.prepare(
        "SELECT 1 FROM schema_migrations WHERE version = ? LIMIT 1;");
    statement.bindInt(1, version);
    return statement.step();
}

} // namespace

void SchemaMigrator::apply(Database& database) const {
    database.execute(
        "CREATE TABLE IF NOT EXISTS schema_migrations ("
        "version INTEGER PRIMARY KEY, "
        "applied_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP"
        ");");

    for (const Migration& migration : migrations) {
        if (isApplied(database, migration.version)) {
            continue;
        }

        Transaction transaction(database);
        // Check under the transaction lock as well, so two application
        // processes cannot apply the same migration concurrently.
        if (!isApplied(database, migration.version)) {
            database.execute(migrationSql("001_initial_schema.sql", migration.sql));
            Statement record = database.prepare(
                "INSERT INTO schema_migrations (version) VALUES (?);");
            record.bindInt(1, migration.version);
            record.execute();
        }
        transaction.commit();
    }
}
