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
EventObservation DescribeSegment(const Json& event,const std::string& group,const std::string& target,const Json& segment){
    EventObservation out;
    out.group=group;out.segment=target;out.name=segment.at("name").get<std::string>();
    if(group.empty()||target.empty()||out.name.empty()||!Untrusted::DisplayText(group,false,128)||
        !Untrusted::DisplayText(target,false,128)||!Untrusted::DisplayText(out.name,false,512))
        throw std::runtime_error("Invalid event segment identity");
    if(auto category=event.find("category");category!=event.end()&&category->is_string()&&
       Untrusted::DisplayText(category->get_ref<const std::string&>(),false,128))
        out.category=category->get<std::string>();
    const auto link=segment.find("chatlink");
    if(link!=segment.end()&&link->is_string()){
        const auto& value=link->get_ref<const std::string&>();
        if(auto location=DecodeLocation(value)){out.chatlink=value;out.location=location;}
    }
    return out;
}
EventObservation InterpretSchedule(const Json& event,EventObservation out){
    const auto& segments=event.at("segments");
    const auto& target=out.segment;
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
    out.kind=cycle?"daily_cycle":"daily_sequence";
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
    return out;
}
}
const EventObservation* QualifiedDestination(const EventProjection& projection,const PhaseIdentity& phase){
    const EventObservation* match=nullptr;
    for(const auto& fact:projection.discovered){
        if(fact.group!=phase.group||fact.name!=phase.name)continue;
        if(match)return nullptr;
        match=&fact;
    }
    if(std::find(projection.ambiguousLabels.begin(),projection.ambiguousLabels.end(),phase.label)!=projection.ambiguousLabels.end())return nullptr;
    // Existing synthetic/portable callers may provide only classified phases.
    if(!match){auto i=projection.phases.find(phase.label);if(i!=projection.phases.end())match=&i->second;}
    if(!match||match->group!=phase.group||match->name!=phase.name||
       !match->chatlink||!match->location||DecodeLocation(*match->chatlink)!=match->location)return nullptr;
    return match;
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
    if(events.size()>512)throw std::runtime_error("Oversized event group discovery");
    for(auto group=events.begin();group!=events.end();++group){
        if(!group.value().is_object())continue;
        const auto segments=group.value().find("segments");
        if(segments==group.value().end()||!segments->is_object())continue;
        if(segments->size()>512)throw std::runtime_error("Oversized event segment discovery");
        for(auto segment=segments->begin();segment!=segments->end();++segment){
            if(!segment.value().is_object())continue;
            try{
                auto observation=DescribeSegment(group.value(),group.key(),segment.key(),segment.value());
                try{observation=InterpretSchedule(group.value(),observation);}
                catch(const std::bad_alloc&){throw;}
                catch(const std::exception&){/* identity and optional destination remain useful */}
                if(out.discovered.size()>=4096)throw std::length_error("Oversized event discovery");
                out.discovered.push_back(std::move(observation));
            }catch(const std::bad_alloc&){throw;}
            catch(const std::length_error&){throw;}
            catch(const std::exception&){/* malformed neighboring identity */}
        }
    }
    for(const auto& phase:PhaseIdentities){
        const EventObservation* match=nullptr;
        bool ambiguous=false;
        for(const auto& observation:out.discovered){
            if(observation.group!=phase.group||observation.name!=phase.name)continue;
            if(match){ambiguous=true;break;}
            match=&observation;
        }
        // Even an invalid segment key cannot make two exact source names unambiguous.
        const auto group=events.find(phase.group);
        size_t exactNames=0;
        if(group!=events.end()&&group->is_object()){
            const auto segments=group->find("segments");
            if(segments!=group->end()&&segments->is_object())for(const auto& segment:*segments){
                if(!segment.is_object())continue;
                const auto name=segment.find("name");
                if(name!=segment.end()&&name->is_string()&&name->get_ref<const std::string&>()==phase.name)++exactNames;
            }
        }
        ambiguous=ambiguous||exactNames>1;
        if(ambiguous)out.ambiguousLabels.emplace_back(phase.label);
        if(ambiguous||!match||match->starts.empty()){
            out.complete=false;out.issues.emplace_back(std::string(phase.label)+": missing, ambiguous or unsupported schedule");
            continue;
        }
        if(!match->chatlink)out.issues.emplace_back(std::string(phase.label)+": missing or invalid optional destination");
        out.phases.emplace(phase.label,*match);
    }
    return out;
}
EventProjection InterpretResponse(const std::string& body,bool wrapped){
    auto data=Untrusted::Parse(body,Untrusted::Wiki);
    if(!wrapped)return Interpret(data);
    if(data.contains("error")||data.contains("warnings"))throw std::runtime_error("Wiki API error or unqualified warning");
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
