#pragma once
// Host-only maintainer diagnostics. Neither report nor its schema is a seed
// admission or freshness authority. Source adapters compare qualified records.
#include "seed_candidate_stage.h"
#include <iostream>
#include <vector>
#include <chrono>

namespace AlterEgo::PublicSeed {
struct DifferenceCounts {
    size_t added=0,modified=0,removed=0,reverified=0,retained=0;
    Json Summary() const {
        return {{"added",added},{"modified",modified},{"removed",removed},
                {"reverified",reverified},{"retained",retained}};
    }
};

// ArenaNet adapter for the existing acquisition manifest; other owners may
// supply their own compact normalized source coverage.
inline Json SummarizeArenaNetSourceCoverage(const Json& source) {
    Json result=Json::object();
    for(const auto& [key,entry]:source.items()){
        if(entry.is_null()){result[key]={{"state","unavailable"},{"observed",0}};continue;}
        if(entry.value("excluded",false)){result[key]={{"state","excluded"}};continue;}
        size_t expected=0,observed=0;
        if(key=="achievement_groups"){
            expected=entry.at("group_ids").size()+entry.at("category_ids").size();
            observed=entry.at("observed_group_ids").size()+entry.at("observed_category_ids").size();
        }else{
            expected=entry.at("ids").size();observed=entry.at("observed_ids").size();
        }
        Json summary={{"state",entry.at("complete")==true?"complete":"partial"},
            {"expected",expected},{"observed",observed}};
        for(const char* stamp:{"opened_us","closed_us","request_us","category_request_us","skills_request_us"})
            if(entry.contains(stamp))summary[stamp]=entry.at(stamp);
        result[key]=std::move(summary);
    }
    return result;
}

class SeedDifferenceReport {
    // Keep only substantive identities/field names, not payload values or
    // histories. Counts remain exact if a pathological report is truncated.
    static constexpr size_t MaxDetailBytes=4*1024*1024,MaxDetails=50000;
    size_t detailBytes_=0;
public:
    Json data;
    explicit SeedDifferenceReport(Storage::Rev1::PublicDatabaseIdentity owner):
        data{{"format",1},{"owner",owner.filename},{"application_id",owner.applicationId},
             {"schema",owner.schemaVersion},{"historical_comparison",false},
             {"outcome","failed"},{"source_coverage",Json::object()},
             {"datasets",Json::object()},{"changes",Json::array()},
             {"omitted_details",0},{"omitted_by_dataset",Json::object()}}{}
    void Coverage(Json summary){data["source_coverage"]=std::move(summary);}
    bool HasObservations() const{
        for(const auto& [key,entry]:data.at("source_coverage").items()){
            (void)key;
            if(entry.value("observed",size_t(0))||entry.at("state")=="complete")return true;
        }
        return false;
    }
    void Dataset(const std::string& key,const DifferenceCounts& counts){
        data["datasets"][key]=counts.Summary();
    }
    void Change(const std::string& dataset,Json identity,const std::string& name,
                const char* classification,const std::vector<std::string>& fields={}){
        Json row={{"dataset",dataset},{"id",std::move(identity)},{"change",classification}};
        if(!name.empty())row["name"]=name;
        if(!fields.empty())row["fields"]=fields;
        const auto bytes=row.dump().size()+1;
        if(data["changes"].size()>=MaxDetails||bytes>MaxDetailBytes-detailBytes_){
            data["omitted_details"]=data["omitted_details"].get<size_t>()+1;
            auto& omitted=data["omitted_by_dataset"];
            omitted[dataset]=omitted.value(dataset,size_t(0))+1;
        }else{
            detailBytes_+=bytes;
            data["changes"].push_back(std::move(row));
        }
    }
    // Keep the actual retained baseline counts if reconciliation is discarded.
    // No staged content changes or advances are attributed to a publication.
    void RetainBaseline(){
        for(auto& [key,counts]:data.at("datasets").items()){
            (void)key;
            counts["retained"]=counts.at("retained").get<size_t>()+
                counts.at("modified").get<size_t>()+counts.at("reverified").get<size_t>()+
                counts.at("removed").get<size_t>();
            for(const char* field:{"added","modified","removed","reverified"})counts[field]=0;
        }
        data["changes"]=Json::array();
        data["omitted_details"]=0;
        data["omitted_by_dataset"]=Json::object();
        detailBytes_=0;
    }
    void Failed(const char* stage){
        data["outcome"]="failed";
        data["failure_stage"]=stage;
        data["historical_comparison"]=false;
        data["datasets"]=Json::object();
        data["changes"]=Json::array();
        data["omitted_details"]=0;
        data["omitted_by_dataset"]=Json::object();
        data.erase("candidate_sha256");
        data.erase("profiles");
    }
};

// Reporting is observational. Failure never converts a qualified seed into
// a rejected one. The caller still enforces generation cancellation.
template<class Capture>
void TrySeedReport(SeedDifferenceReport& report,Capture capture){
    try{capture();}
    catch(const std::exception& e){
        std::cerr<<"Warning: seed difference comparison unavailable: "<<e.what()<<"\n";
        report.Failed("reporting");
        report.data["report_error"]=true;
    }
}

inline fs::path SeedDiagnosticsDirectory(fs::path output){output+=".diagnostics";return output;}

// A separate atomic directory deliberately survives the unchanged-refresh
// path. Never overwrite existing diagnostics or weaken candidate admission.
inline void WriteSeedDifferenceReport(const fs::path& output,SeedDifferenceReport& report) noexcept{
    try{
        report.data["generated_us"]=std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const auto bytes=report.data.dump()+"\n";
        RequireSeed(bytes.size()<=5*1024*1024,"Difference report size limit");
        StageSeedOutput(SeedDiagnosticsDirectory(output),[&](const fs::path& stage){
            std::ofstream out(stage/"report.json",std::ios::binary);
            out<<bytes;out.close();
            RequireSeed(bool(out),"Cannot write difference report");
        });
        std::cerr<<"Seed difference report: "<<report.data.at("outcome")<<", "
                 <<bytes.size()<<" bytes, "<<report.data.at("omitted_details")<<" omitted details\n";
        for(const auto& [key,entry]:report.data.at("datasets").items())
            std::cerr<<"Seed difference "<<key<<": "<<entry.dump()<<"\n";
    }catch(const std::exception& e){std::cerr<<"Warning: seed difference report unavailable: "<<e.what()<<"\n";}
}
}
