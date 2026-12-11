#include "../src/LiveDistribution.h"
#include <cassert>
using namespace AlterEgo::Live::Distribution;
int case_live_distribution(int,char**){
    const std::string base(Origin);
    const auto policy=base+"download/security-policy/policy.txt";
    const auto signature=base+"download/security-policy/policy.sig";
    const auto discovery=base+"download/binary-channel/manifest.txt";
    const auto latest=base+"latest/download/manifest.txt";
    const auto immutable=base+"download/e2-s3/manifest.txt";
    const auto dll=base+"download/e2-s3/GW2Live.dll";
    const auto cdn=std::string(AssetOrigin)+"123456/abcd1234-1234-1234-1234-123456789abc?token=fixture";
    assert(ImmutableTag(2,3)=="e2-s3");
    assert(Limit(policy)==4096&&Limit(signature)==64&&Limit(discovery)==4096);
    assert(Limit(immutable)==4096&&Limit(dll)==8u*1024u*1024u);
    assert(Redirect(discovery,immutable)&&Redirect(discovery,cdn)&&Redirect(immutable,cdn)&&Redirect(policy,cdn));
    assert(!Limit(latest)&&!Limit(base+"latest/download/manifest.sig"));
    assert(!Redirect(latest,immutable)&&!Redirect(latest,cdn));
    assert(!Limit(base+"download/binary-channel/GW2Live.dll"));
    assert(Limit(base+"download/binary-channel/manifest.sig")==64);
    assert(!Redirect(cdn,immutable)&&!Redirect(cdn,cdn));
    assert(!Redirect(discovery,policy)&&!Redirect(discovery,dll)&&!Redirect(immutable,discovery)&&!Redirect(immutable,latest));
    assert(!Redirect(immutable,base+"download/e2-s4/manifest.txt"));
    assert(!Limit(base+"download/e02-s3/manifest.txt"));
    assert(!Limit(base+"download/e2-s0/manifest.txt"));
    assert(!Limit(base+"download/e2-s9223372036854775808/manifest.txt"));
    assert(!Limit(base+"download/e2-s3/../manifest.txt"));
    assert(!Limit(base+"download/e2-s3/%6danifest.txt"));
    assert(!Limit(base+"download/e2-s3/manifest.txt?x=1"));
    assert(!Limit(base+"download/e2-s3/manifest.txt#x"));
    assert(!Limit(base+"latest/download/GW2Live.dll"));
    assert(!Limit(base+"download/security-policy/GW2Live.dll"));
    assert(!Limit("https://github.com.evil.invalid/abeachco-git/live-releases/releases/download/e2-s3/GW2Live.dll"));
    assert(!Limit("https://github.com/another/live-releases/releases/download/e2-s3/GW2Live.dll"));
    assert(!Redirect(dll,"https://release-assets.githubusercontent.com.evil.invalid/github-production-release-asset/123456/abcd1234-1234-1234-1234-123456789abc?token=fixture"));
    assert(!Redirect(dll,std::string(AssetOrigin)+"123456/../evil?token=fixture"));
    assert(!Redirect(dll,std::string(AssetOrigin)+"123456/abcd1234-1234-1234-1234-123456789abc"));
    assert(!Redirect(dll,std::string(AssetOrigin)+"123456/abcd1234-1234-1234-1234-123456789abc?token=fixture#fragment"));
    assert(!Limit(cdn));
    assert(AlterEgo::ExternalResource::Classify(dll)==AlterEgo::ExternalResource::Origin::Unknown);
    assert(!AlterEgo::ExternalResource::SafeRedirect(dll,cdn));
    return 0;
}
