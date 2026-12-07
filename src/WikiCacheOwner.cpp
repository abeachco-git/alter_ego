#include "WikiCacheSchema.h"
namespace AlterEgo::Cache {
Database::ConnectionOwner<WikiCacheConnection>& WikiCacheOwner(){
    static Database::ConnectionOwner<WikiCacheConnection> owner;
    return owner;
}
}
