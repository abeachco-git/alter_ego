#pragma once
#include "ExternalResourceSafety.h"
#include "LiveReleasePolicy.h"

// Dedicated release transport policy. General resource classification never
// authorizes these origins; no manifest can supply a URL.
namespace AlterEgo::Live::Distribution {
inline constexpr std::string_view Origin="https://github.com/abeachco-git/live-releases/releases/";
inline constexpr std::string_view AssetOrigin="https://release-assets.githubusercontent.com/github-production-release-asset/";
inline bool Starts(std::string_view s,std::string_view prefix){return s.substr(0,prefix.size())==prefix;}
inline std::string ImmutableTag(std::uint64_t epoch,std::uint64_t sequence){
    Require(epoch>0&&epoch<=MaxNumber&&sequence>0&&sequence<=MaxNumber,"integer");
    return "e"+std::to_string(epoch)+"-s"+std::to_string(sequence);
}
inline bool IsImmutableTag(std::string_view tag){
    if(tag.empty()||tag.front()!='e')return false;
    const auto split=tag.find("-s");
    if(split==std::string_view::npos)return false;
    try{return tag==ImmutableTag(Number(tag.substr(1,split-1)),Number(tag.substr(split+2)));}
    catch(const std::runtime_error&){return false;}
}
enum class Asset { Invalid,Policy,PolicySignature,Manifest,ManifestSignature,Binary };
struct Request {
    Asset asset=Asset::Invalid;
    bool latest=false,immutable=false;
};
inline Request Parse(std::string_view url){
    if(!ExternalResource::SafeUrlText(url)||!Starts(url,Origin)||
       url.find_first_of("?#%")!=std::string_view::npos)return {};
    url.remove_prefix(Origin.size());
    if(Starts(url,"latest/download/")){
        url.remove_prefix(std::string_view("latest/download/").size());
        if(url=="manifest.txt")return {Asset::Manifest,true,false};
        if(url=="manifest.sig")return {Asset::ManifestSignature,true,false};
        return {};
    }
    if(!Starts(url,"download/"))return {};
    url.remove_prefix(std::string_view("download/").size());
    const auto slash=url.find('/');
    if(slash==std::string_view::npos)return {};
    const auto tag=url.substr(0,slash),name=url.substr(slash+1);
    if(tag=="security-policy"){
        if(name=="policy.txt")return {Asset::Policy,false,false};
        if(name=="policy.sig")return {Asset::PolicySignature,false,false};
        return {};
    }
    // Reserved candidate discovery channel; publication and final contract
    // coordination are separate. The policy release is never discovery.
    if(tag=="binary-channel"){
        if(name=="manifest.txt")return {Asset::Manifest,true,false};
        if(name=="manifest.sig")return {Asset::ManifestSignature,true,false};
        return {};
    }
    if(!IsImmutableTag(tag))return {};
    if(name=="manifest.txt")return {Asset::Manifest,false,true};
    if(name=="manifest.sig")return {Asset::ManifestSignature,false,true};
    if(name=="GW2Live.dll")return {Asset::Binary,false,true};
    return {};
}
inline std::size_t Limit(std::string_view url){
    switch(Parse(url).asset){
    case Asset::Policy:case Asset::Manifest:return MaxMetadata;
    case Asset::PolicySignature:case Asset::ManifestSignature:return 64;
    case Asset::Binary:return MaxBinary;
    default:return 0;
    }
}
// Temporary asset redirects are transport, not publisher authentication.
// Permit only the exact HTTPS asset origin and canonical release-asset path.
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
    if(source.asset==Asset::Invalid)return false; // no redirects from CDN
    const auto target=Parse(to);
    if(source.latest&&target.immutable&&source.asset==target.asset)return true;
    return CdnAsset(to);
}
} // namespace AlterEgo::Live::Distribution
