#pragma once
// Selected-skin descriptive fallback; no vendor parsing, costs, waypoint
// inference, transport or artwork admission.
#include "WikiArtworkCore.h"
namespace AlterEgo::WikiSkinDescription {
struct Description {std::string acquisition,collection,set;};
inline Description Read(const std::string& text,uint32_t id){
    using namespace WikiArtwork;
    std::istringstream in(text);std::string line,box;
    bool active=false;int depth=0;
    Description result;
    while(std::getline(in,line)){
        line=Trim(std::move(line));
        const auto low=Lower(line);
        if(!active){
            if(low.rfind("{{skin infobox",0)!=0)continue;
            active=true;depth=0;box.clear();result={};
        }
        if(depth==1&&!line.empty()&&line.front()=='|'){
            const auto eq=line.find('=');
            if(eq!=std::string::npos){
                const auto key=Lower(Trim(line.substr(1,eq-1)));
                auto value=Trim(line.substr(eq+1));
                if(value.size()<=2048&&Untrusted::DisplayText(value,false,2048)){
                    if(key=="acquisition")result.acquisition=value;
                    else if(key=="collection")result.collection=value;
                    else if(key=="set")result.set=value;
                }
            }
        }
        box+=line;box+='\n';
        for(size_t i=0;i+1<line.size();++i){
            if(line.compare(i,2,"{{")==0){++depth;++i;}
            else if(line.compare(i,2,"}}")==0){--depth;++i;}
        }
        if(depth<=0){
            if(depth==0&&SkinIdentityMatches(ReadGallery(box),id)){
                for(auto* v:{&result.acquisition,&result.collection,&result.set}){
                    v->erase(std::remove(v->begin(),v->end(),'['),v->end());
                    v->erase(std::remove(v->begin(),v->end(),']'),v->end());
                }
                return result;
            }
            active=false;
        }
    }
    return {};
}
}
