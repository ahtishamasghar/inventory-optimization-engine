#include "database.hpp"

#include <sstream>
#include <system_error>
#include <utility>

DatabaseError::DatabaseError(const std::string& message, int code)
    : std::runtime_error(message), code_(code) {}

int DatabaseError::code() const noexcept {
    return code_;
}

Statement::Statement(sqlite3* database, sqlite3_stmt* statement)
    : database_(database), statement_(statement) {}

Statement::Statement(Statement&& other) noexcept
    : database_(other.database_), statement_(other.statement_) {
    other.database_ = nullptr;
    other.statement_ = nullptr;
}

Statement& Statement::operator=(Statement&& other) noexcept {
    if (this != &other) {
        if (statement_ != nullptr) {
            sqlite3_finalize(statement_);
        }
        database_ = other.database_;
        statement_ = other.statement_;
        other.database_ = nullptr;
        other.statement_ = nullptr;
    }
    return *this;
}

Statement::~Statement() {
    if (statement_ != nullptr) {
        sqlite3_finalize(statement_);
    }
}

void Statement::bindInt(int index, int value) {
    const int result = sqlite3_bind_int(statement_, index, value);
    if (result != SQLITE_OK) {
        throw DatabaseError("Unable to bind integer parameter: " +
            std::string(sqlite3_errmsg(database_)), result);
    }
}

void Statement::bindInt64(int index, sqlite3_int64 value) {
    const int result = sqlite3_bind_int64(statement_, index, value);
    if (result != SQLITE_OK) {
        throw DatabaseError("Unable to bind integer parameter: " +
            std::string(sqlite3_errmsg(database_)), result);
    }
}

void Statement::bindText(int index, const std::string& value) {
    const int result = sqlite3_bind_text(
        statement_, index, value.c_str(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
    if (result != SQLITE_OK) {
        throw DatabaseError("Unable to bind text parameter: " +
            std::string(sqlite3_errmsg(database_)), result);
    }
}

bool Statement::step() {
    const int result = sqlite3_step(statement_);
    if (result == SQLITE_ROW) {
        return true;
    }
    if (result == SQLITE_DONE) {
        return false;
    }
    throw DatabaseError("Unable to execute prepared statement: " +
        std::string(sqlite3_errmsg(database_)), result);
}

void Statement::execute() {
    if (step()) {
        throw DatabaseError("Expected a statement without result rows", SQLITE_MISUSE);
    }
}

int Statement::columnInt(int index) const {
    return sqlite3_column_int(statement_, index);
}

sqlite3_int64 Statement::columnInt64(int index) const {
    return sqlite3_column_int64(statement_, index);
}

std::string Statement::columnText(int index) const {
    const unsigned char* value = sqlite3_column_text(statement_, index);
    return value == nullptr ? "" : reinterpret_cast<const char*>(value);
}

Transaction::Transaction(Database& database) : database_(database) {
    database_.execute("BEGIN IMMEDIATE TRANSACTION;");
}

Transaction::~Transaction() {
    if (active_) {
        try {
            database_.execute("ROLLBACK;");
        } catch (...) {
            // Destructors must not throw. The original failure is more useful
            // to callers, and SQLite has already attempted the rollback.
        }
    }
}

void Transaction::commit() {
    if (!active_) {
        throw DatabaseError("Transaction is no longer active", SQLITE_MISUSE);
    }
    database_.execute("COMMIT;");
    active_ = false;
}

void Transaction::rollback() {
    if (active_) {
        database_.execute("ROLLBACK;");
        active_ = false;
    }
}

Database::Database(std::filesystem::path path, int busyTimeoutMilliseconds)
    : path_(std::move(path)), busyTimeoutMilliseconds_(busyTimeoutMilliseconds) {}

Database::~Database() {
    close();
}

void Database::open() {
    if (connection_ != nullptr) {
        return;
    }

    if (path_ != ":memory:") {
        const std::filesystem::path parent = path_.parent_path();
        if (!parent.empty()) {
            std::error_code error;
            std::filesystem::create_directories(parent, error);
            if (error) {
                throw DatabaseError("Unable to create database directory '" +
                    parent.string() + "': " + error.message(), SQLITE_CANTOPEN);
            }
        }
    }

    sqlite3* handle = nullptr;
    const int result = sqlite3_open_v2(
        path_.string().c_str(),
        &handle,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
        nullptr);
    if (result != SQLITE_OK) {
        const std::string message = handle == nullptr ? "unknown SQLite error" : sqlite3_errmsg(handle);
        if (handle != nullptr) {
            sqlite3_close(handle);
        }
        throw DatabaseError("Unable to open database '" + path_.string() + "': " + message, result);
    }

    connection_ = handle;
    try {
        const int timeoutResult = sqlite3_busy_timeout(connection_, busyTimeoutMilliseconds_);
        if (timeoutResult != SQLITE_OK) {
            throwError("Unable to configure SQLite busy timeout", timeoutResult);
        }
        execute("PRAGMA foreign_keys = ON;");
    } catch (...) {
        close();
        throw;
    }
}

void Database::close() {
    if (connection_ != nullptr) {
        sqlite3_close_v2(connection_);
        connection_ = nullptr;
    }
}

bool Database::isOpen() const noexcept {
    return connection_ != nullptr;
}

const std::filesystem::path& Database::path() const noexcept {
    return path_;
}

void Database::execute(const std::string& sql) {
    sqlite3* database = requireConnection();
    char* error = nullptr;
    const int result = sqlite3_exec(database, sql.c_str(), nullptr, nullptr, &error);
    if (result != SQLITE_OK) {
        const std::string message = error == nullptr ? sqlite3_errmsg(database) : error;
        sqlite3_free(error);
        throw DatabaseError("SQLite execution failed: " + message, result);
    }
}

Statement Database::prepare(const std::string& sql) {
    sqlite3* database = requireConnection();
    sqlite3_stmt* statement = nullptr;
    const int result = sqlite3_prepare_v2(
        database, sql.c_str(), static_cast<int>(sql.size()), &statement, nullptr);
    if (result != SQLITE_OK) {
        if (statement != nullptr) {
            sqlite3_finalize(statement);
        }
        throwError("Unable to prepare SQL statement", result);
    }
    return Statement(database, statement);
}

int Database::changes() const {
    return sqlite3_changes(requireConnection());
}

[[noreturn]] void Database::throwError(const std::string& context, int code) const {
    const char* message = connection_ == nullptr ? "database is not open" : sqlite3_errmsg(connection_);
    throw DatabaseError(context + ": " + message, code);
}

sqlite3* Database::requireConnection() const {
    if (connection_ == nullptr) {
        throw DatabaseError("Database connection is not open", SQLITE_MISUSE);
    }
    return connection_;
}
