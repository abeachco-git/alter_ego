#pragma once
#include "ExternalResourceSafety.h"
#include "LiveReleasePolicy.h"
#include "UntrustedInput.h"

// Only the official repository API and exact derived asset URLs are allowed.
namespace AlterEgo::Live::Distribution {
inline constexpr std::string_view Origin="https://github.com/abeachco-git/live-releases/releases/";
inline constexpr std::string_view LatestApi="https://api.github.com/repos/abeachco-git/live-releases/releases/latest";
inline constexpr std::string_view AssetOrigin="https://release-assets.githubusercontent.com/github-production-release-asset/";
inline bool Starts(std::string_view s,std::string_view prefix){return s.substr(0,prefix.size())==prefix;}
inline bool SafeTag(std::string_view tag){
    return !tag.empty()&&tag.size()<=64&&tag!="."&&tag!=".."&&
        tag!="security-policy"&&tag!="binary-channel"&&
        std::all_of(tag.begin(),tag.end(),[](char c){
            return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='_'||c=='-';
        });
}
enum class Asset {Invalid,Discovery,Checksum,Binary};
inline Asset Parse(std::string_view url){
    if(url==LatestApi)return Asset::Discovery;
    if(!ExternalResource::SafeUrlText(url)||!Starts(url,Origin)||url.find_first_of("?#%")!=std::string_view::npos)return Asset::Invalid;
    url.remove_prefix(Origin.size());
    if(!Starts(url,"download/"))return Asset::Invalid;
    url.remove_prefix(9);
    const auto slash=url.find('/');
    if(slash==std::string_view::npos||!SafeTag(url.substr(0,slash)))return Asset::Invalid;
    const auto name=url.substr(slash+1);
    if(name=="GW2Live.dll")return Asset::Binary;
    if(name=="GW2Live.dll.sha256")return Asset::Checksum;
    return Asset::Invalid;
}
inline std::string Url(std::string_view tag,std::string_view name){
    auto url=std::string(Origin)+"download/"+std::string(tag)+"/"+std::string(name);
    Require(Parse(url)==Asset::Binary||Parse(url)==Asset::Checksum,"distribution_asset");
    return url;
}
inline std::size_t Limit(std::string_view url){
    switch(Parse(url)){
    case Asset::Discovery:return MaxMetadata;
    case Asset::Checksum:return ChecksumBytes;
    case Asset::Binary:return MaxBinary;
    default:return 0;
    }
}
inline bool CdnAsset(std::string_view url){
    if(!ExternalResource::SafeUrlText(url)||!Starts(url,AssetOrigin)||url.find('#')!=std::string_view::npos)return false;
    url.remove_prefix(AssetOrigin.size());
    const auto query=url.find('?');
    if(query==std::string_view::npos||query+1>=url.size())return false;
    const auto path=url.substr(0,query);
    const auto slash=path.find('/');
    if(slash==std::string_view::npos||slash==0||slash+1>=path.size())return false;
    const auto repo=path.substr(0,slash),id=path.substr(slash+1);
    if(repo.size()>20||!std::all_of(repo.begin(),repo.end(),[](char c){return c>='0'&&c<='9';})||id.size()!=36)return false;
    for(std::size_t i=0;i<id.size();++i){
        const char c=id[i];const bool dash=i==8||i==13||i==18||i==23;
        if(dash?c!='-':!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return false;
    }
    return true;
}
inline bool Redirect(std::string_view from,std::string_view to){
    const auto source=Parse(from);
    return (source==Asset::Checksum||source==Asset::Binary)&&CdnAsset(to);
}
inline uint64_t Positive(const nlohmann::json& v,uint64_t limit=MaxNumber){
    Require(v.is_number_unsigned()||v.is_number_integer(),"release_integer");
    if(!v.is_number_unsigned())Require(v.get<int64_t>()>0,"release_integer");
    const auto n=v.get<uint64_t>();Require(n>0&&n<=limit,"release_integer");return n;
}
inline std::string NativeDigest(const nlohmann::json& asset){
    if(!asset.contains("digest")||asset.at("digest").is_null())return {};
    const auto digest=asset.at("digest").get<std::string>();
    Require(Starts(digest,"sha256:")&&LowerHex(std::string_view(digest).substr(7),64),"asset_digest");
    return digest.substr(7);
}
inline ReleaseOffer ParseRelease(std::string_view bytes){
    const auto json=Untrusted::Parse(bytes,{MaxMetadata,16000,65536,20});
    Require(json.is_object()&&json.at("draft")==false&&json.at("prerelease")==false,"release_status");
    ReleaseOffer offer;
    offer.id.releaseId=Positive(json.at("id"));
    offer.tag=json.at("tag_name").get<std::string>();Require(SafeTag(offer.tag),"release_tag");
    const auto& assets=json.at("assets");Require(assets.is_array()&&assets.size()<=64,"release_assets");
    for(const auto& asset:assets){
        const auto name=asset.at("name").get<std::string>();
        if(name!="GW2Live.dll"&&name!="GW2Live.dll.sha256")continue;
        Require(asset.at("state")=="uploaded","asset_state");
        const auto id=Positive(asset.at("id"));
        if(name=="GW2Live.dll"){
            Require(!offer.id.assetId,"duplicate_asset");
            offer.id.assetId=id;offer.size=Positive(asset.at("size"),MaxBinary);
            offer.nativeBinaryDigest=NativeDigest(asset);
        }else{
            Require(!offer.checksumAssetId,"duplicate_asset");
            offer.checksumAssetId=id;
            Require(Positive(asset.at("size"),ChecksumBytes)==ChecksumBytes,"checksum_size");
            offer.nativeChecksumDigest=NativeDigest(asset);
        }
    }
    Require(offer.id.assetId&&offer.checksumAssetId&&offer.id.assetId!=offer.checksumAssetId,"release_assets");
    return offer;
}
inline ReleaseOffer CompleteOffer(ReleaseOffer offer,std::string_view checksum){
    offer.id.digest=ParseChecksum(checksum);
    Require(offer.nativeChecksumDigest.empty()||offer.nativeChecksumDigest==Digest(checksum),"checksum_asset_digest");
    Require(offer.nativeBinaryDigest.empty()||offer.nativeBinaryDigest==offer.id.digest,"binary_asset_digest");
    ValidateIdentity(offer.id);return offer;
}
} // namespace AlterEgo::Live::Distribution
