#ifndef STOCKROOM_DATABASE_MIGRATIONS_HPP
#define STOCKROOM_DATABASE_MIGRATIONS_HPP

#include "database.hpp"

class SchemaMigrator {
public:
    void apply(Database& database) const;
};

#endif
