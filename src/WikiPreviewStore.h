#pragma once
#include "WikiArtworkCore.h"
#include "Database.h"
#include "StoragePaths.h"
#include "CachePathGuard.h"
#include <unordered_map>

namespace AlterEgo::Cache::Wiki {
using PreviewSources=std::unordered_map<uint32_t,WikiArtwork::Source>;
// Read once on subsystem initialization; no SQL in preview demand/render.
// Individual invalid sources are ignored and never treated as verified.
inline PreviewSources ReadPreviewSources(Database::Connection& db){
    PreviewSources result;
    auto q=db.Prepare("SELECT skin_id,file,url,page,revision,verified_at,selection_version FROM wiki_preview_sources");
    while(q.Step()){
        const auto id=q.Integer(0),version=q.Integer(6);
        if(id<=0||id>4294967295LL||version<=0||version>2147483647)continue;
        WikiArtwork::Source source{q.Text(1),q.Text(2),q.Text(3),q.Text(4),q.Integer(5),static_cast<int>(version)};
        if(WikiArtwork::ValidSource(source))
            result.emplace(static_cast<uint32_t>(id),std::move(source));
    }
    return result;
}
// Retired reference files are read-only. A destructive artwork reset fences
// legacy provenance even if the independent artwork index is rebuilt later.
inline bool LegacyArtworkAvailable(const Storage::Paths& paths){
    const auto base=std::filesystem::canonical(paths.base);
    Storage::CheckMaintenancePath(base,paths.RetiredArtworkReset().lexically_relative(paths.base));
    Storage::CheckMaintenancePath(base,paths.RetiredPublicCache().lexically_relative(paths.base));
    return !std::filesystem::exists(paths.RetiredArtworkReset())&&std::filesystem::exists(paths.RetiredPublicCache());
}
inline Database::Connection OpenRetiredArtwork(const Storage::Paths& paths){
    return Database::Connection(paths.RetiredPublicCache().u8string(),Database::Connection::OpenMode::ReadOnly,
        Database::Connection::ExpectedSchema{Storage::Rev1::RetiredPublicApplicationId,Storage::Rev1::SchemaVersion});
}
// Download owner calls only after the revision-qualified file is available.
// A failed commit must not replace the previous published pointer.
inline bool StorePreviewSource(Database::Connection& db,uint32_t id,const WikiArtwork::Source& source){
    if(!id||!WikiArtwork::ValidSource(source))return false;
    Database::Transaction tx(db);
    auto existing=db.Prepare("SELECT verified_at FROM wiki_preview_sources WHERE skin_id=?");
    existing.Bind(1,id);
    if(existing.Step()&&existing.Integer(0)>source.verified)return false;
    auto q=db.Prepare("INSERT INTO wiki_preview_sources VALUES(?,?,?,?,?,?,?) ON CONFLICT(skin_id) DO UPDATE SET file=excluded.file,url=excluded.url,page=excluded.page,revision=excluded.revision,verified_at=excluded.verified_at,selection_version=excluded.selection_version");
    q.Bind(1,id);q.Bind(2,source.file);q.Bind(3,source.url);q.Bind(4,source.page);
    q.Bind(5,source.revision);q.Bind(6,source.verified);q.Bind(7,source.version);q.Execute();
    tx.Commit();return true;
}
} // namespace AlterEgo::Cache::Wiki
