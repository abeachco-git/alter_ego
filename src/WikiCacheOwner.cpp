#include "RuntimeLifetime.h"
#include "WikiCacheSchema.h"
namespace AlterEgo::Cache {
Database::ConnectionOwner<WikiCacheConnection>& WikiCacheOwner(){
    return AlterEgo::Runtime::Get<&WikiCacheOwner>();
}
}
