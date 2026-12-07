// Host-only adapter for build resource preparation. Uses the same portable
// interpreter and native chat-link codec as the runtime Data Core.
#include "../src/WikiEventInterpreter.h"
#include <iostream>
#include <stdexcept>
#include <string>
int main(int argc,char** argv){
    namespace W=AlterEgo::WikiEvents;
    try{
        if(argc!=2)throw std::runtime_error("Expected --raw, --wrapped or --validate-links");
        std::string input;
        char c;
        while(std::cin.get(c)){
            if(input.size()>=AlterEgo::Untrusted::Wiki.bytes)throw std::runtime_error("Oversized input");
            input+=c;
        }
        const std::string mode=argv[1];
        if(mode=="--validate-links"){
            const auto links=AlterEgo::Untrusted::Parse(input,AlterEgo::Untrusted::Wiki);
            if(!links.is_object()||links.size()!=sizeof(W::PhaseIdentities)/sizeof(W::PhaseIdentities[0]))
                throw std::runtime_error("Invalid event link coverage");
            for(const auto& phase:W::PhaseIdentities){
                const auto link=links.at(phase.label).get<std::string>();
                if(!link.empty()&&!W::DecodeLocation(link))throw std::runtime_error("Invalid event location: "+std::string(phase.label));
            }
            std::cout<<"true\n";return 0;
        }
        if(mode!="--raw"&&mode!="--wrapped")throw std::runtime_error("Unknown event tool mode");
        const auto projection=W::InterpretResponse(input,mode=="--wrapped");
        W::Json links=W::Json::object(),phases=W::Json::object();
        for(const auto& [label,phase]:projection.phases){
            links[label]=phase.chatlink.value_or("");
            W::Json row={{"group",phase.group},{"name",phase.name},{"segment",phase.segment},{"kind",phase.kind}};
            if(phase.location)row["location"]=*phase.location;
            phases[label]=std::move(row);
        }
        // Only the existing fallback registry is exported. Destination facts
        // do not depend on the phase being present in the schedule projection.
        W::Json destinations=W::Json::object();
        for(const auto& identity:W::PhaseIdentities){
            const auto* fact=W::QualifiedDestination(projection,identity);
            if(!fact)continue;
            destinations[identity.label]={{"group",fact->group},{"name",fact->name},{"segment",fact->segment},
                {"chatlink",*fact->chatlink},{"location",*fact->location}};
        }
        W::Json out={{"timers",projection.Starts()},{"chatlinks",links},{"phases",phases},
                     {"destinations",destinations},{"complete",projection.complete},{"issues",projection.issues}};
        if(projection.revision)out["revision"]=*projection.revision;
        std::cout<<out.dump()<<'\n';return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
