#include "../src/LiveDistribution.h"
#include <cassert>
using namespace AlterEgo::Live;
using namespace AlterEgo::Live::Distribution;
namespace {
template<class F>void Reject(F f){try{f();}catch(const std::exception&){return;}assert(false);}
}
int case_live_distribution(int,char**){
    const std::string base(Origin);
    const auto dll=Url("v1.2.3","GW2Live.dll");
    const auto checksum=Url("v1.2.3","GW2Live.dll.sha256");
    const auto cdn=std::string(AssetOrigin)+"123456/abcd1234-1234-1234-1234-123456789abc?token=fixture";
    assert(Limit(LatestApi)==MaxMetadata&&Limit(checksum)==ChecksumBytes&&Limit(dll)==MaxBinary);
    assert(Redirect(dll,cdn)&&Redirect(checksum,cdn));
    assert(!Redirect(LatestApi,cdn)&&!Redirect(dll,checksum)&&!Redirect(cdn,dll)&&!Redirect(cdn,cdn));
    for(auto tag:{"..",".","a/b","%2e","a?x","a#x"}){
        assert(!Limit(base+"download/"+tag+"/GW2Live.dll"));
    }
    assert(Limit(Url("security-policy","GW2Live.dll"))==MaxBinary);
    assert(Limit(Url("binary-channel","GW2Live.dll"))==MaxBinary);
    assert(!Limit(base+"latest/download/GW2Live.dll"));
    assert(!Limit(base+"download/v1.2.3/manifest.txt"));
    assert(!Limit("https://github.com.evil.invalid/abeachco-git/live-releases/releases/download/v1.2.3/GW2Live.dll"));
    assert(!Limit("https://github.com/another/live-releases/releases/download/v1.2.3/GW2Live.dll"));
    assert(!Limit("https://api.github.com/repos/another/live-releases/releases/latest"));
    assert(!Redirect(dll,"https://release-assets.githubusercontent.com.evil.invalid/github-production-release-asset/123456/abcd1234-1234-1234-1234-123456789abc?token=fixture"));
    assert(!Redirect(dll,std::string(AssetOrigin)+"123456/../evil?token=fixture"));
    assert(!Redirect(dll,std::string(AssetOrigin)+"123456/abcd1234-1234-1234-1234-123456789abc"));
    assert(!Redirect(dll,std::string(AssetOrigin)+"123456/abcd1234-1234-1234-1234-123456789abc?token=fixture#fragment"));
    assert(!Limit(cdn));
    assert(AlterEgo::ExternalResource::Classify(dll)==AlterEgo::ExternalResource::Origin::Unknown);
    assert(!AlterEgo::ExternalResource::SafeRedirect(dll,cdn));
    const auto hash=Digest("fixture"),sidecar=hash+"  GW2Live.dll\n";
    const nlohmann::json json={{"id",17},{"tag_name","v1.2.3"},{"draft",false},{"prerelease",false},
        {"assets",nlohmann::json::array({
            {{"name","GW2Live.dll"},{"id",18},{"size",7},{"state","uploaded"},{"digest","sha256:"+hash},{"browser_download_url","https://evil.invalid/file"}},
            {{"name","GW2Live.dll.sha256"},{"id",19},{"size",ChecksumBytes},{"state","uploaded"},{"digest","sha256:"+Digest(sidecar)}}
        })}};
    auto offer=CompleteOffer(ParseRelease(json.dump()),sidecar);
    assert(offer.id.releaseId==17&&offer.id.assetId==18&&offer.checksumAssetId==19&&offer.id.digest==hash);
    assert(offer.size==7&&offer.tag=="v1.2.3");
    for(auto key:{"draft","prerelease"}){auto bad=json;bad[key]=true;Reject([&]{ParseRelease(bad.dump());});}
    {auto bad=json;bad["assets"].push_back(bad["assets"][0]);Reject([&]{ParseRelease(bad.dump());});}
    {auto bad=json;bad["assets"].erase(1);Reject([&]{ParseRelease(bad.dump());});}
    {auto bad=json;bad["assets"][0]["id"]=-1;Reject([&]{ParseRelease(bad.dump());});}
    {auto bad=json;bad["assets"][0]["size"]=MaxBinary+1;Reject([&]{ParseRelease(bad.dump());});}
    {auto bad=json;bad["assets"][1]["size"]=79;Reject([&]{ParseRelease(bad.dump());});}
    {auto bad=json;bad["assets"][0]["digest"]="sha256:"+std::string(64,'0');Reject([&]{CompleteOffer(ParseRelease(bad.dump()),sidecar);});}
    {auto bad=json;bad["id"]=20;assert(CompleteOffer(ParseRelease(bad.dump()),sidecar)!=offer);}
    {auto bad=json;bad["assets"][1]["id"]=20;assert(CompleteOffer(ParseRelease(bad.dump()),sidecar)!=offer);}
    {auto bad=json;bad["assets"][0]["id"]=20;assert(CompleteOffer(ParseRelease(bad.dump()),sidecar)!=offer);}
    {auto bad=json;bad["tag_name"]="v2";assert(CompleteOffer(ParseRelease(bad.dump()),sidecar)!=offer);}
    Reject([&]{CompleteOffer(ParseRelease(json.dump()),std::string(64,'0')+"  GW2Live.dll\n");});
    Reject([&]{ParseChecksum(hash+"  GW2Live.dll\r\n");});
    Reject([&]{ParseChecksum(hash+"  another.dll\n");});
    Reject([&]{ParseRelease(std::string(MaxMetadata+1,'x'));});
    return 0;
}
