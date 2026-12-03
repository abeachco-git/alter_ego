#include "WikiEventInterpreter.h"
#include "ChatLink.h"
#include <algorithm>
#include <new>
#include <stdexcept>

namespace AlterEgo::WikiEvents {
std::optional<uint32_t> DecodeLocation(const std::string& link){
    if(link.size()!=11)return std::nullopt;
    std::string payload;
    if(!ChatLink::ExtractPayload(link,payload))return std::nullopt;
    const auto bytes=ChatLink::Base64Decode(payload);
    if(bytes.size()!=5||bytes[0]!=LINK_MAP||bytes[4]!=0)return std::nullopt;
    const auto id=uint32_t(bytes[1])|(uint32_t(bytes[2])<<8)|(uint32_t(bytes[3])<<16);
    if(!ChatLink::EntityIdValid(id)||ChatLink::EncodeEntity(LINK_MAP,id)!=link)return std::nullopt;
    return id;
}
namespace {
int BoundedInt(const Json& n,int low,int high){
    if(!n.is_number_integer())throw std::runtime_error("Noninteger event step");
    if(n.is_number_unsigned()&&n.get<uint64_t>()>static_cast<uint64_t>(high))
        throw std::runtime_error("Out of range event step");
    const auto value=n.get<int64_t>();
    if(value<low||value>high)throw std::runtime_error("Out of range event step");
    return static_cast<int>(value);
}
std::string SegmentKey(const Json& row){
    const auto& value=row.at("r");
    if(value.is_string()){
        const auto key=value.get<std::string>();
        if(key.empty()||!Untrusted::DisplayText(key,false,128))
            throw std::runtime_error("Invalid event segment identity");
        return key;
    }
    return std::to_string(BoundedInt(value,0,1000000));
}
EventObservation InterpretPhase(const Json& events,const PhaseIdentity& phase){
    const auto& event=events.at(phase.group);
    const auto& segments=event.at("segments");
    if(!segments.is_object()||segments.empty())throw std::runtime_error("Missing event segments");
    std::string target;
    for(auto it=segments.begin();it!=segments.end();++it){
        if(!it.value().is_object())continue;
        const auto name=it.value().find("name");
        if(name!=it.value().end()&&name->is_string()&&name->get_ref<const std::string&>()==phase.name){
            if(!target.empty())throw std::runtime_error("Ambiguous event phase");
            if(it.key().empty()||!Untrusted::DisplayText(it.key(),false,128))
                throw std::runtime_error("Invalid event phase identity");
            target=it.key();
        }
    }
    if(target.empty())throw std::runtime_error("Missing event phase");
    const auto& seq=event.at("sequences");
    const auto& partial=seq.at("partial");
    const auto& pattern=seq.at("pattern");
    auto duration=[&](const Json& rows){
        if(!rows.is_array()||rows.size()>1440)throw std::runtime_error("Invalid event sequence");
        int total=0;
        for(const auto& step:rows){
            if(!segments.contains(SegmentKey(step)))throw std::runtime_error("Unknown event segment");
            total+=BoundedInt(step.at("d"),1,1440);
            if(total>2880)throw std::runtime_error("Oversized event sequence");
        }
        return total;
    };
    const int prefix=duration(partial),cycle=duration(pattern);
    EventObservation out;
    out.group=phase.group;out.name=phase.name;out.segment=target;out.kind=cycle?"daily_cycle":"daily_sequence";
    int t=cycle?prefix:0;
    if(cycle){
        if(cycle>1440||1440%cycle)throw std::runtime_error("Non-daily event cycle");
        for(const auto& step:pattern){
            if(SegmentKey(step)==target)
                for(int start=t%cycle;start<1440;start+=cycle)out.starts.push_back(start);
            t+=BoundedInt(step.at("d"),1,1440);
        }
    }else{
        if(prefix<1440)throw std::runtime_error("Incomplete daily event sequence");
        for(const auto& step:partial){
            if(SegmentKey(step)==target&&t<1440)out.starts.push_back(t);
            t+=BoundedInt(step.at("d"),1,1440);
        }
    }
    std::sort(out.starts.begin(),out.starts.end());
    out.starts.erase(std::unique(out.starts.begin(),out.starts.end()),out.starts.end());
    if(out.starts.empty())throw std::runtime_error("Missing event starts");
    const auto& segment=segments.at(target);
    const auto link=segment.find("chatlink");
    if(link!=segment.end()&&link->is_string()){
        const auto& text=link->get_ref<const std::string&>();
        if(auto location=DecodeLocation(text)){out.chatlink=text;out.location=location;}
    }
    return out;
}
}
Timers EventProjection::Starts() const{
    Timers out;
    for(const auto& [label,phase]:phases)out.emplace(label,phase.starts);
    return out;
}
EventProjection Interpret(const Json& raw){
    const auto& events=raw.at("events");
    if(!events.is_object())throw std::runtime_error("Invalid event groups");
    EventProjection out;
    for(const auto& phase:PhaseIdentities){
        try{
            auto observation=InterpretPhase(events,phase);
            if(!observation.chatlink)out.issues.emplace_back(std::string(phase.label)+": missing or invalid optional destination");
            out.phases.emplace(phase.label,std::move(observation));
        }catch(const std::bad_alloc&){throw;}
        catch(const std::exception& e){
            out.complete=false;out.issues.emplace_back(std::string(phase.label)+": "+e.what());
        }
    }
    return out;
}
EventProjection InterpretResponse(const std::string& body,bool wrapped){
    auto data=Untrusted::Parse(body,Untrusted::Wiki);
    if(!wrapped)return Interpret(data);
    if(data.contains("error"))throw std::runtime_error("Wiki API error");
    const auto& parse=data.at("parse");
    if(parse.at("title").get<std::string>()!="Widget:Event timer/data.json")
        throw std::runtime_error("Unexpected Wiki page");
    auto out=Interpret(Untrusted::Parse(parse.at("wikitext").at("*").get<std::string>(),Untrusted::Wiki));
    const auto revision=parse.find("revid");
    if(revision!=parse.end()&&revision->is_number_integer()&&
       (!revision->is_number_unsigned()||revision->get<uint64_t>()<=INT64_MAX)){
        const auto value=revision->get<int64_t>();if(value>0)out.revision=value;
    }
    return out;
}
}
