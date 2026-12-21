#include "AccountCacheSchema.h"
#include "DatabaseLayout.h"
#include "AccountCacheRevision3.h"
#include "AccountCacheRevision4.h"
#include "AccountCacheRevision5.h"
#include "AccountCacheRevision6.h"
#include "AccountCacheRevision7.h"
#include "AccountCacheRevision8.h"
#include "AccountCacheRevision9.h"
#include "AccountCacheRevision10.h"
#include "AccountCacheRevision11.h"
#include "AccountCacheRevision12.h"
#include "AccountCacheRevision13.h"
#include "AccountCacheRevision14.h"
#include "AccountCacheRevision15.h"
#include "AccountCacheRevision16.h"
#include "AccountCacheRevision17.h"
#include "AccountCacheRevision19.h"
#include "AccountCacheRevision20.h"
#include "AccountCacheRevision21.h"
#include "AccountCacheRevision22.h"
#include "AccountCacheRevision23.h"
#include "AccountCacheRevision24.h"
#include "AccountCacheRevision25.h"
#include "AccountCacheRevision26.h"

namespace AlterEgo::Cache {
namespace {
void WalletSchema(Database::Connection& db){
    db.Exec(R"SQL(
CREATE TABLE native_wallet_api_observations(
    account TEXT PRIMARY KEY,scope TEXT NOT NULL DEFAULT 'Wallet' CHECK(scope='Wallet'),
    character TEXT NOT NULL DEFAULT '' CHECK(character=''),observed_us INTEGER NOT NULL CHECK(observed_us>0),
    FOREIGN KEY(account,scope,character) REFERENCES native_inventory_scopes ON DELETE CASCADE
) STRICT;
CREATE TABLE native_wallet_provenance(
    account TEXT NOT NULL,currency_id INTEGER NOT NULL CHECK(currency_id BETWEEN 1 AND 4294967295),
    source TEXT NOT NULL CHECK(source IN ('api','api-legacy','live')),
    observed_us INTEGER NOT NULL CHECK(observed_us>0),
    PRIMARY KEY(account,currency_id),
    FOREIGN KEY(account,currency_id) REFERENCES native_wallet ON DELETE CASCADE
) STRICT;
)SQL");
}
void CanonicalAccountV2(Database::Connection& db,int version){
    CreateAccountCacheSchema(db,version);
    WalletSchema(db);
}
void CanonicalAccountV3(Database::Connection& db,int version){
    CanonicalAccountV2(db,version);
    LiveConfigurationSchema(db);
}
void CanonicalAccountV4(Database::Connection& db,int version){
    CanonicalAccountV3(db,version);
    LiveStorageSchema(db);
}
void CanonicalAccountV5(Database::Connection& db,int version){
    CanonicalAccountV4(db,version);
    LiveMaterialsSchema(db);
}
void CanonicalAccountV6(Database::Connection& db,int version){
    CanonicalAccountV5(db,version);
    LiveStorageCoverageSchema(db);
}
void CanonicalAccountV7(Database::Connection& db,int version){
    CanonicalAccountV6(db,version);
    LiveStorageOptionalQuantitySchema(db);
}
void CanonicalAccountV8(Database::Connection& db,int version){
    CanonicalAccountV7(db,version);
    LiveConfigurationEmptySchema(db);
}
void CanonicalAccountV9(Database::Connection& db,int version){
    CanonicalAccountV8(db,version);
    LiveConfigurationSkinSchema(db);
}
void CanonicalAccountV10(Database::Connection& db,int version){
    CanonicalAccountV9(db,version);
    LiveStorageQuantityEvidenceSchema(db);
}
void CanonicalAccountV11(Database::Connection& db,int version){
    CanonicalAccountV10(db,version);
    CharacterBuildEvidenceSchema(db);
}
void CanonicalAccountV12(Database::Connection& db,int version){
    CanonicalAccountV11(db,version);
    LiveConfigurationDyeSchema(db);
}
void CanonicalAccountV13(Database::Connection& db,int version){
    CanonicalAccountV12(db,version);
    CharacterSocketEvidenceSchema(db);
}
void CanonicalAccountV14(Database::Connection& db,int version){
    CanonicalAccountV13(db,version);
    LiveConfigurationSparseBuildSchema(db);
}
void CanonicalAccountV15(Database::Connection& db,int version){
    CanonicalAccountV14(db,version);
    LiveConfigurationEmptyBuildSchema(db);
}
void CanonicalAccountV16(Database::Connection& db,int version){
    CanonicalAccountV15(db,version);
    WalletApiFallbackSchema(db);
}
void AchievementProjectionEvidenceSchema(Database::Connection& db){
    db.Exec(R"SQL(
ALTER TABLE achievement_snapshots ADD COLUMN observed_us INTEGER CHECK(observed_us>0);
ALTER TABLE achievement_progress ADD COLUMN source_fields INTEGER CHECK(source_fields BETWEEN 0 AND 31);
)SQL");
}
void CanonicalAccountV17(Database::Connection& db,int version){
    CanonicalAccountV16(db,version);
    LiveConfigurationIndependentBuildSchema(db);
}
void CanonicalAccountV18(Database::Connection& db,int version){
    CanonicalAccountV17(db,version);
    AchievementProjectionEvidenceSchema(db);
}
void CanonicalAccountV19(Database::Connection& db,int version){
    CanonicalAccountV18(db,version);
    LiveStorageBindingSchema(db);
}
void CanonicalAccountV20(Database::Connection& db,int version){
    CanonicalAccountV19(db,version);
    LiveEquipmentBindingSchema(db);
}
void CanonicalAccountV21(Database::Connection& db,int version){
    CanonicalAccountV20(db,version);
    LiveExtendedConfigurationSchema(db);
}
void CanonicalAccountV22(Database::Connection& db,int version){
    CanonicalAccountV21(db,version);
    LiveEmptyStatSchema(db);
}
void CanonicalAccountV23(Database::Connection& db,int version){
    CanonicalAccountV22(db,version);
    LiveAnonymousTraitSchema(db);
}
void CanonicalAccountV24(Database::Connection& db,int version){
    CanonicalAccountV23(db,version);
    LiveArmorySchema(db);
}
void CanonicalAccountV25(Database::Connection& db,int version){
    CanonicalAccountV24(db,version);
    LiveStorageKnownZeroSchema(db);
}
void CanonicalAccountV26(Database::Connection& db,int version){
    CanonicalAccountV25(db,version);
    LiveWalletCoverageSchema(db);
}
}
void VerifyAccountCacheLayout(Database::Connection& db){
    const auto version=db.Scalar("PRAGMA user_version");
    if(version==1)Database::VerifyLayout<CreateAccountCacheSchema>(db);
    else if(version==2)Database::VerifyLayout<CanonicalAccountV2>(db);
    else if(version==3)Database::VerifyLayout<CanonicalAccountV3>(db);
    else if(version==4)Database::VerifyLayout<CanonicalAccountV4>(db);
    else if(version==5)Database::VerifyLayout<CanonicalAccountV5>(db);
    else if(version==6)Database::VerifyLayout<CanonicalAccountV6>(db);
    else if(version==7)Database::VerifyLayout<CanonicalAccountV7>(db);
    else if(version==8)Database::VerifyLayout<CanonicalAccountV8>(db);
    else if(version==9)Database::VerifyLayout<CanonicalAccountV9>(db);
    else if(version==10)Database::VerifyLayout<CanonicalAccountV10>(db);
    else if(version==11)Database::VerifyLayout<CanonicalAccountV11>(db);
    else if(version==12)Database::VerifyLayout<CanonicalAccountV12>(db);
    else if(version==13)Database::VerifyLayout<CanonicalAccountV13>(db);
    else if(version==14)Database::VerifyLayout<CanonicalAccountV14>(db);
    else if(version==15)Database::VerifyLayout<CanonicalAccountV15>(db);
    else if(version==16)Database::VerifyLayout<CanonicalAccountV16>(db);
    else if(version==17)Database::VerifyLayout<CanonicalAccountV17>(db);
    else if(version==18)Database::VerifyLayout<CanonicalAccountV18>(db);
    else if(version==19)Database::VerifyLayout<CanonicalAccountV19>(db);
    else if(version==20)Database::VerifyLayout<CanonicalAccountV20>(db);
    else if(version==21)Database::VerifyLayout<CanonicalAccountV21>(db);
    else if(version==22)Database::VerifyLayout<CanonicalAccountV22>(db);
    else if(version==23)Database::VerifyLayout<CanonicalAccountV23>(db);
    else if(version==24)Database::VerifyLayout<CanonicalAccountV24>(db);
    else if(version==25)Database::VerifyLayout<CanonicalAccountV25>(db);
    else if(version==26)Database::VerifyLayout<CanonicalAccountV26>(db);
    else throw Database::Error(SQLITE_SCHEMA,"Unsupported private cache revision");
}
void UpgradeAccountCacheSchema(Database::Connection& db,int version){
    if(version==1){CreateAccountCacheSchema(db,version);return;}
    if(version==2){
        // Legacy API completion age is a conservative upper bound, not an
        // exact request timestamp. Unstamped rows remain provenance-unknown.
        Database::VerifyLayout<CreateAccountCacheSchema>(db);
        WalletSchema(db);
        db.Exec(R"SQL(
INSERT INTO native_wallet_api_observations(account,observed_us)
SELECT account,success*1000000+999999 FROM native_inventory_scopes
WHERE scope='Wallet' AND character='' AND success BETWEEN 1 AND 9223372036853;
INSERT INTO native_wallet_provenance(account,currency_id,source,observed_us)
SELECT w.account,w.currency_id,'api-legacy',s.observed_us
FROM native_wallet w JOIN native_wallet_api_observations s USING(account)
WHERE w.currency_id BETWEEN 1 AND 4294967295;
)SQL");
        Database::VerifyLayout<CanonicalAccountV2>(db);
        return;
    }
    if(version==3){
        Database::VerifyLayout<CanonicalAccountV2>(db);
        LiveConfigurationSchema(db);
        Database::VerifyLayout<CanonicalAccountV3>(db);
        return;
    }
    if(version==4){
        Database::VerifyLayout<CanonicalAccountV3>(db);
        LiveStorageSchema(db);
        Database::VerifyLayout<CanonicalAccountV4>(db);
        return;
    }
    if(version==5){
        Database::VerifyLayout<CanonicalAccountV4>(db);
        LiveMaterialsSchema(db);
        Database::VerifyLayout<CanonicalAccountV5>(db);
        return;
    }
    if(version==6){
        Database::VerifyLayout<CanonicalAccountV5>(db);
        LiveStorageCoverageSchema(db);
        Database::VerifyLayout<CanonicalAccountV6>(db);
        return;
    }
    if(version==7){
        Database::VerifyLayout<CanonicalAccountV6>(db);
        LiveStorageOptionalQuantitySchema(db);
        Database::VerifyLayout<CanonicalAccountV7>(db);
        return;
    }
    if(version==8){
        Database::VerifyLayout<CanonicalAccountV7>(db);
        LiveConfigurationEmptySchema(db);
        Database::VerifyLayout<CanonicalAccountV8>(db);
        return;
    }
    if(version==9){
        Database::VerifyLayout<CanonicalAccountV8>(db);
        LiveConfigurationSkinSchema(db);
        Database::VerifyLayout<CanonicalAccountV9>(db);
        return;
    }
    if(version==10){
        Database::VerifyLayout<CanonicalAccountV9>(db);
        LiveStorageQuantityEvidenceSchema(db);
        Database::VerifyLayout<CanonicalAccountV10>(db);
        return;
    }
    if(version==11){
        Database::VerifyLayout<CanonicalAccountV10>(db);
        CharacterBuildEvidenceSchema(db);
        Database::VerifyLayout<CanonicalAccountV11>(db);
        return;
    }
    if(version==12){
        Database::VerifyLayout<CanonicalAccountV11>(db);
        LiveConfigurationDyeSchema(db);
        Database::VerifyLayout<CanonicalAccountV12>(db);
        return;
    }
    if(version==13){
        Database::VerifyLayout<CanonicalAccountV12>(db);
        CharacterSocketEvidenceSchema(db);
        Database::VerifyLayout<CanonicalAccountV13>(db);
        return;
    }
    if(version==14){
        Database::VerifyLayout<CanonicalAccountV13>(db);
        LiveConfigurationSparseBuildSchema(db);
        Database::VerifyLayout<CanonicalAccountV14>(db);
        return;
    }
    if(version==15){
        Database::VerifyLayout<CanonicalAccountV14>(db);
        LiveConfigurationEmptyBuildSchema(db);
        Database::VerifyLayout<CanonicalAccountV15>(db);
        return;
    }
    if(version==16){
        Database::VerifyLayout<CanonicalAccountV15>(db);
        WalletApiFallbackSchema(db);
        Database::VerifyLayout<CanonicalAccountV16>(db);
        return;
    }
    if(version==17){
        Database::VerifyLayout<CanonicalAccountV16>(db);
        LiveConfigurationIndependentBuildSchema(db);
        Database::VerifyLayout<CanonicalAccountV17>(db);
        return;
    }
    if(version==18){
        Database::VerifyLayout<CanonicalAccountV17>(db);
        AchievementProjectionEvidenceSchema(db);
        Database::VerifyLayout<CanonicalAccountV18>(db);
        return;
    }
    if(version==19){
        Database::VerifyLayout<CanonicalAccountV18>(db);
        LiveStorageBindingSchema(db);
        Database::VerifyLayout<CanonicalAccountV19>(db);
        return;
    }
    if(version==20){
        Database::VerifyLayout<CanonicalAccountV19>(db);
        LiveEquipmentBindingSchema(db);
        Database::VerifyLayout<CanonicalAccountV20>(db);
        return;
    }
    if(version==21){
        Database::VerifyLayout<CanonicalAccountV20>(db);
        LiveExtendedConfigurationSchema(db);
        Database::VerifyLayout<CanonicalAccountV21>(db);
        return;
    }
    if(version==22){
        Database::VerifyLayout<CanonicalAccountV21>(db);
        LiveEmptyStatSchema(db);
        Database::VerifyLayout<CanonicalAccountV22>(db);
        return;
    }
    if(version==23){
        Database::VerifyLayout<CanonicalAccountV22>(db);
        LiveAnonymousTraitSchema(db);
        Database::VerifyLayout<CanonicalAccountV23>(db);
        return;
    }
    if(version==24){
        Database::VerifyLayout<CanonicalAccountV23>(db);
        LiveArmorySchema(db);
        Database::VerifyLayout<CanonicalAccountV24>(db);
        return;
    }
    if(version==25){
        Database::VerifyLayout<CanonicalAccountV24>(db);
        LiveStorageKnownZeroSchema(db);
        Database::VerifyLayout<CanonicalAccountV25>(db);
        return;
    }
    if(version==26){
        Database::VerifyLayout<CanonicalAccountV25>(db);
        LiveWalletCoverageSchema(db);
        Database::VerifyLayout<CanonicalAccountV26>(db);
        return;
    }
    throw Database::Error(SQLITE_ERROR,"Unknown private cache revision");
}
}
