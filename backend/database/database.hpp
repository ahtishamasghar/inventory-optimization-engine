#ifndef STOCKROOM_DATABASE_DATABASE_HPP
#define STOCKROOM_DATABASE_DATABASE_HPP

#include <filesystem>
#include <stdexcept>
#include <string>

#include <sqlite3.h>

class DatabaseError : public std::runtime_error {
public:
    DatabaseError(const std::string& message, int code);

    int code() const noexcept;

private:
    int code_;
};

class Database;

class Statement {
public:
    Statement() = default;
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
    Statement(Statement&& other) noexcept;
    Statement& operator=(Statement&& other) noexcept;
    ~Statement();

    void bindInt(int index, int value);
    void bindInt64(int index, sqlite3_int64 value);
    void bindText(int index, const std::string& value);

    // Returns true for a row and false once the statement has completed.
    bool step();
    void execute();

    int columnInt(int index) const;
    sqlite3_int64 columnInt64(int index) const;
    std::string columnText(int index) const;

private:
    friend class Database;
    Statement(sqlite3* database, sqlite3_stmt* statement);

    sqlite3* database_ = nullptr;
    sqlite3_stmt* statement_ = nullptr;
};

class Transaction {
public:
    explicit Transaction(Database& database);
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;
    ~Transaction();

    void commit();
    void rollback();

private:
    Database& database_;
    bool active_ = true;
};

class Database {
public:
    explicit Database(std::filesystem::path path, int busyTimeoutMilliseconds = 5000);
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;
    ~Database();

    void open();
    void close();
    bool isOpen() const noexcept;

    const std::filesystem::path& path() const noexcept;
    void execute(const std::string& sql);
    Statement prepare(const std::string& sql);
    int changes() const;

private:
    friend class Statement;
    friend class Transaction;

    [[noreturn]] void throwError(const std::string& context, int code) const;
    sqlite3* requireConnection() const;

    std::filesystem::path path_;
    int busyTimeoutMilliseconds_;
    sqlite3* connection_ = nullptr;
};

#endif
