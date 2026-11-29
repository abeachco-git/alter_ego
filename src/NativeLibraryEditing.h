#pragma once
#include "NativeLibrary.h"
#include <unordered_map>

namespace AlterEgo::NativeLibrary {
using Composable::Json;

// Index a single staged snapshot for candidate and usage lookups. Candidate
// equality is verified independently of the fingerprint. The index never
// owns component data or becomes a second source of truth.
class EditIndex {
    const Composable::Document& doc_;
    std::map<std::string,std::unordered_map<std::string,std::vector<std::string>>> hashes_;
    std::map<std::pair<std::string,std::string>,std::vector<std::string>> users_;
public:
    explicit EditIndex(const Composable::Document& doc):doc_(doc) {
        for(const auto& [kind,parts]:doc.components)
            for(const auto& part:parts) hashes_[kind][ExactFingerprint(part.data)].push_back(part.id);
        for(const auto& l:doc.loadouts)
            for(const auto& [kind,id]:l.refs)users_[{kind,id}].push_back(l.id);
        for(const auto& set:doc.equipment_sets)
            for(const auto& [kind,id]:set.refs)users_[{kind,id}].push_back(set.id);
    }
    const std::vector<std::string>& Users(const std::string& kind,const std::string& id)const {
        static const std::vector<std::string> empty;
        auto i=users_.find({kind,id});return i==users_.end()?empty:i->second;
    }
    std::vector<Match> Matches(const std::string& kind,const Json& data,
                              const std::string& profession={},bool requireElite=false)const {
        std::vector<Match> out;
        if(kind=="skills"&&requireElite&&!Composable::StoredSkillsElite(data))return out;
        const auto group=hashes_.find(kind);
        if(group==hashes_.end()||(!profession.empty()&&!Composable::KindApplies(kind,profession)))return out;
        const auto bucket=group->second.find(ExactFingerprint(data));
        if(bucket==group->second.end())return out;
        for(const auto& id:bucket->second) {
            const auto* part=Composable::Find(doc_,kind,id);
            if(!part||!ExactContent(part->data,data))continue;
            const auto& users=Users(kind,id);
            // Do not share profession-sensitive skills across professions.
            if(kind=="skills") {
                const auto declared=Composable::StoredSkillsProfession(data);
                const auto expected=profession.empty()?declared:profession;
                if(expected.empty()||(!declared.empty()&&declared!=expected)||
                   Composable::VerifiedSkillsProfession(doc_,id)!=expected)continue;
            }
            out.push_back({id,part->name,static_cast<std::int64_t>(users.size())});
        }
        return out;
    }
};

// Native callers use the same persisted/legacy ownership evidence.
using Composable::VerifiedSkillsProfession;

// Explicit reuse is not just exact payload equality: every existing Skills
// owner and the proposed owner must have the same current qualified context.
inline void FilterCurrentLoadoutMatches(const Composable::Document& doc,const Composable::Loadout* owner,
    const std::string& kind,std::vector<Match>& matches,const Composable::SkillEliteContextLookup& context){
    if(kind!="skills"&&kind!="legends")return;
    const auto* base=owner?Composable::DirectComponent(doc,*owner,"base_build"):nullptr;
    if(!base||(kind=="skills"&&!context)){matches.clear();return;}
    const auto legends=Composable::RecordedLegendCodes(doc,*owner);
    matches.erase(std::remove_if(matches.begin(),matches.end(),[&](const auto& match){
        const auto* candidate=Composable::Find(doc,kind,match.id);
        return !candidate||(kind=="legends"?!Composable::CurrentStancesReuseAllowed(doc,*candidate,base->data):
            !Composable::CurrentSkillsReuseAllowed(doc,*candidate,base->data,legends,context));
    }),matches.end());
}

// An explicit choice in Copy & Edit changes only one reference. Check
// source identity, exact payload and profession again inside the transaction.
inline bool ReuseEditedForLoadout(Composable::Document& doc,
    const std::string& loadoutId,const std::string& kind,
    const std::string& source,const std::string& candidate,const Json& draft,
    std::string& error,const Composable::SkillEliteContextLookup& context={}) {
    const auto* l=Composable::FindLoadout(doc,loadoutId);
    if(!l||!l->refs.count(kind)||l->refs.at(kind)!=source||source==candidate)
        return Composable::Fail(error,"The source component changed.");
    auto matches=EditIndex(doc).Matches(kind,draft,Composable::ProfessionOf(doc,*l),kind=="skills");
    FilterCurrentLoadoutMatches(doc,l,kind,matches,context);
    if(std::none_of(matches.begin(),matches.end(),[&](const Match& m){return m.id==candidate;}))
        return Composable::Fail(error,"The selected component is no longer an exact compatible match.");
    return Composable::Assign(doc,loadoutId,kind,candidate,error);
}

// Shared Base Build review uses the same exact owner-specific transition
// as commit. The plan is value-only, not a second store.
inline bool AppendBaseStanceTransition(Json& plan,const std::string& owner,const std::string& source,
    const Json& oldBase,const Json& newBase,const Json& original,
    const Composable::LegendEliteContextLookup& context,const Composable::LegendCanonical& canonical,
    std::string& error){
    if(oldBase.value("profession",std::string())!="Revenant"||
       newBase.value("profession",std::string())!="Revenant")return true;
    const auto oldSpecs=SkillEdit::ContextSpecializations(oldBase),newSpecs=SkillEdit::ContextSpecializations(newBase);
    if(oldSpecs[2]==newSpecs[2])return true;
    const auto elite=context?context(newSpecs):std::nullopt;
    auto pairs=original.value("legend_codes",Json::array());
    const bool configured=Composable::HasContextualStanceConfiguration(original);
    const auto slots=SkillEdit::JsonCompanionSlots(pairs,255);
    const bool selected=std::any_of(slots.values.begin(),slots.values.end(),[](uint32_t id){return id!=0;});
    if(!configured&&!selected)return true;
    if(!canonical||!pairs.is_array()||(configured&&(!elite||!newSpecs[2])))
        return Composable::Fail(error,"The new Base Build stance context is not verified.");
    pairs=SkillEdit::ReconcileStanceChoices(std::move(pairs),elite,canonical);
    const auto reconciled=SkillEdit::JsonCompanionSlots(pairs,255);
    for(size_t i=0;i<reconciled.values.size();++i)
        if(reconciled.values[i]&&!SkillEdit::LegendSlotChoiceAllowed(reconciled,i,reconciled.values[i],{elite},canonical))
            return Composable::Fail(error,"The remaining stance choices are incompatible or unverified.");
    auto next=original;
    if(configured){
        if(!oldSpecs[2]||!context(oldSpecs)||
           !SkillEdit::TransitionStanceContext(next,pairs,oldSpecs[2],newSpecs[2]))
            return Composable::Fail(error,"The previous Stances context could not be preserved.");
    }else next["legend_codes"]=pairs;
    if(next!=original)plan.push_back({{"owner",owner},{"source",source},{"before",original},
        {"after",std::move(next)},{"specializations",newSpecs}});
    return true;
}
inline bool PlanBaseStanceTransitions(const Composable::Document& doc,const std::string& baseId,
    const Json& draft,const std::string& onlyOwner,const std::string& excludeOwner,
    const Composable::LegendEliteContextLookup& context,const Composable::LegendCanonical& canonical,
    Json& plan,std::string& error){
    plan=Json::array();
    const auto* base=Composable::Find(doc,"base_build",baseId);
    if(!base)return Composable::Fail(error,"Base Build is no longer available.");
    for(const auto& owner:doc.loadouts){
        if((!onlyOwner.empty()&&owner.id!=onlyOwner)||owner.id==excludeOwner||
           Composable::DirectComponent(doc,owner,"base_build")!=base)continue;
        const auto* stance=Composable::DirectComponent(doc,owner,"legends");
        if(!stance)continue;
        if(!AppendBaseStanceTransition(plan,owner.id,stance->id,base->data,draft,stance->data,context,canonical,error))
            return Composable::Fail(error,"Loadout '"+owner.metadata.value("name",owner.id)+"': "+error);
    }
    return true;
}
// Keep unaffected owners on the original component. Never overwrite a
// distinct manual edit. One subset copy serves all affected owners.
inline bool ApplyBaseStanceTransitions(Composable::Document& doc,const Json& plan,std::string& error,
    const Composable::ComponentNameLookup& lookup={}){
    if(!plan.is_array())return Composable::Fail(error,"Invalid Stances transition review.");
    if(plan.empty())return true;
    return Composable::Transaction(doc,[&](Composable::Document& next,std::string& err){
        std::map<std::string,std::vector<const Json*>> groups;
        for(const auto& row:plan){
            const auto id=row.at("owner").get<std::string>(),source=row.at("source").get<std::string>();
            const auto* owner=Composable::FindLoadout(next,id);
            const auto* base=owner?Composable::DirectComponent(next,*owner,"base_build"):nullptr;
            const auto* part=owner?Composable::DirectComponent(next,*owner,"legends"):nullptr;
            if(!base||!part||part->id!=source||Json(SkillEdit::ContextSpecializations(base->data))!=row.at("specializations"))
                return Composable::Fail(err,"The reviewed Base Build or Stances owner changed.");
            if(part->data==row.at("after"))continue;
            if(part->data!=row.at("before"))
                return Composable::Fail(err,"Shared Stances have a separate incompatible edit. Review or edit them privately.");
            groups[source].push_back(&row);
        }
        for(const auto& [source,rows]:groups){
            const auto& desired=rows.front()->at("after");
            std::set<std::string> owners;
            for(const auto* row:rows){
                if(row->at("after")!=desired)return Composable::Fail(err,"Conflicting reviewed Stances transitions.");
                owners.insert(row->at("owner").get<std::string>());
            }
            const auto users=Composable::EffectiveComponentUsers(next,"legends",source);
            if(owners.size()==users.size()&&std::all_of(users.begin(),users.end(),[&](const auto& id){return owners.count(id)!=0;})){
                Composable::Find(next,"legends",source)->data=desired;
            }else{
                const auto prefix="legends:"+*owners.begin()+":base-context";
                auto id=prefix;
                for(unsigned n=1;Composable::Find(next,"legends",id);++n)id=prefix+":"+std::to_string(n);
                next.components["legends"].push_back(Composable::GeneratedComponent(next,"legends",id,desired,lookup));
                for(const auto& owner:owners)Composable::FindLoadout(next,owner)->refs["legends"]=id;
            }
        }
        return true;
    },error);
}
inline bool ReviewedBaseStanceTransitions(const Composable::Document& doc,const std::string& baseId,
    const Json& draft,const std::string& onlyOwner,const Composable::LegendEliteContextLookup& context,
    const Composable::LegendCanonical& canonical,const Json* reviewed,Json& plan,std::string& error){
    if(!PlanBaseStanceTransitions(doc,baseId,draft,onlyOwner,{},context,canonical,plan,error))return false;
    if((reviewed&&*reviewed!=plan)||(!reviewed&&!plan.empty()))
        return Composable::Fail(error,"Affected Stances changed since review. Review the Base Build edit again.");
    return true;
}

// Review and commit use the same exact-identity and current owner checks.
// A captured record remains inspectable even when it is not reusable.
inline bool ConsolidationAllowed(const Composable::Document& doc,const std::string& kind,
    const std::string& source,const std::string& survivor,std::string& error,
    const Composable::SkillEliteContextLookup& skillsContext={},
    const Composable::LegendEliteContextLookup& stanceContext={},const Composable::LegendCanonical& canonical={}) {
    const auto* a=Composable::Find(doc,kind,source);
    const auto* b=Composable::Find(doc,kind,survivor);
    if(source==survivor||!a||!b||!ExactContent(a->data,b->data))
        return Composable::Fail(error,"Components are not exact duplicates.");
    if(kind=="skills") {
        const auto first=Composable::VerifiedSkillsProfession(doc,source);
        const auto second=Composable::VerifiedSkillsProfession(doc,survivor);
        if(first.empty()||first!=second)
            return Composable::Fail(error,"Skills profession is unverified or incompatible.");
        const auto elite=Composable::StoredSkillsElite(a->data);
        if(!elite||elite!=Composable::StoredSkillsElite(b->data))
            return Composable::Fail(error,"Skills specialization is unresolved or incompatible.");
        for(const auto& owner:doc.loadouts){
            const auto* used=Composable::DirectComponent(doc,owner,"skills");
            if(used!=a&&used!=b)continue;
            const auto* base=Composable::DirectComponent(doc,owner,"base_build");
            if(!base||!skillsContext||
               !Composable::CurrentSkillsReuseAllowed(doc,*a,base->data,Json::array(),skillsContext)||
               !Composable::CurrentSkillsReuseAllowed(doc,*b,base->data,Json::array(),skillsContext))
                return Composable::Fail(error,"An affected Loadout has an incompatible or unverified Skills owner context.");
        }
    }
    if(kind=="legends"){
        if(Composable::HasContextualStanceConfiguration(a->data)&&!Composable::RecordedRevenantOwnerGraphsMatch(doc,doc,*a,*b))
            return Composable::Fail(error,"Recorded Stances have different or unverified owner contexts.");
        for(const auto& owner:doc.loadouts){
            const auto* used=Composable::DirectComponent(doc,owner,"legends");
            if(used!=a&&used!=b)continue;
            const auto* base=Composable::DirectComponent(doc,owner,"base_build");
            if(!base||!stanceContext||!canonical||
               !Composable::CurrentStancesReuseAllowed(doc,*a,base->data)||
               !Composable::CurrentStancesReuseAllowed(doc,*b,base->data))
                return Composable::Fail(error,"An affected Loadout has an incompatible or unverified Stances owner context.");
            const auto elite=stanceContext(SkillEdit::ContextSpecializations(base->data));
            const auto slots=SkillEdit::JsonCompanionSlots(a->data.value("legend_codes",Json::array()),255);
            if(!SkillEdit::QualifyLegends(slots,canonical).required)
                return Composable::Fail(error,"Stances selections are unresolved or incompatible.");
            for(size_t i=0;i<slots.values.size();++i)
                if(slots.values[i]&&!SkillEdit::LegendSlotChoiceAllowed(slots,i,slots.values[i],{elite},canonical))
                    return Composable::Fail(error,"A stance is incompatible with an affected Base Build.");
        }
    }
    return true;
}
// Explicit consolidation only: exact saved payload, never semantic similarity.
inline bool ConsolidateExact(Composable::Document& doc,const std::string& kind,
    const std::string& source,const std::string& survivor,std::string& error,
    const Composable::SkillEliteContextLookup& skillsContext={},
    const Composable::LegendEliteContextLookup& stanceContext={},const Composable::LegendCanonical& canonical={}) {
    if(!ConsolidationAllowed(doc,kind,source,survivor,error,skillsContext,stanceContext,canonical))return false;
    return Composable::Transaction(doc,[&](Composable::Document& next,std::string& err) {
        for(auto& l:next.loadouts) {
            auto ref=l.refs.find(kind);
            if(ref!=l.refs.end()&&ref->second==source)ref->second=survivor;
        }
        for(auto& set:next.equipment_sets) {
            auto ref=set.refs.find(kind);
            if(ref!=set.refs.end()&&ref->second==source)ref->second=survivor;
        }
        return Composable::RemoveUnreferenced(next,kind,source,err);
    },error);
}

// Overlay only changed fields from a typed aggregate editor. Untouched
// defaults do not erase missing values or unknown imported extensions.
inline Json PatchDraft(const Json& stored,const Json& baseline,const Json& edited) {
    if(ExactContent(baseline,edited))return stored;
    if(baseline.is_object()&&edited.is_object()&&stored.is_object()) {
        Json result=stored;
        for(auto i=baseline.begin();i!=baseline.end();++i)
            if(!edited.contains(i.key()))result.erase(i.key());
        for(auto i=edited.begin();i!=edited.end();++i) {
            const auto old=baseline.find(i.key());
            if(old==baseline.end())result[i.key()]=i.value();
            else if(!ExactContent(*old,i.value())) {
                const auto existing=stored.find(i.key());
                // Companion arrays are positional, not whole-list replacements
                // when the recorded baseline and stored lengths differ.
                if(existing!=stored.end()&&(i.key()=="pets"||i.key()=="legend_codes")&&
                   existing->is_array()&&old->is_array()&&i.value().is_array()&&
                   i.value().size()>=old->size()){
                    Json patched=*existing;
                    for(size_t slot=0;slot<i.value().size();++slot){
                        if(slot<old->size()&&ExactContent((*old)[slot],i.value()[slot]))continue;
                        // Newly added nulls are spacing for a later explicit
                        // choice, not edits to earlier stored positions.
                        if(slot>=old->size()&&i.value()[slot].is_null()&&slot<patched.size())continue;
                        while(patched.size()<=slot)patched.push_back(nullptr);
                        patched[slot]=i.value()[slot];
                    }
                    result[i.key()]=std::move(patched);
                }else result[i.key()]=existing==stored.end()?i.value():PatchDraft(*existing,*old,i.value());
            }
        }
        return result;
    }
    if(stored.is_array()&&baseline.is_array()&&edited.is_array()&&
       baseline.size()==edited.size()&&stored.size()==baseline.size()) {
        Json result=stored;
        for(size_t i=0;i<edited.size();++i)
            if(!ExactContent(baseline[i],edited[i]))result[i]=PatchDraft(stored[i],baseline[i],edited[i]);
        return result;
    }
    return edited;
}

// New or edited complete loadout. Preserve unchanged identities; exact
// reuse wins over modifying existing records; shared records are copied.
// Caller owns a disposable transaction draft; no live state is mutated.
inline bool PutLoadout(Composable::Document& doc,const Json& raw,std::string& error,
                       const Composable::ComponentNameLookup& lookup={},const Composable::SkillEliteContextLookup& context={}) {
    if(!raw.is_object()||!raw.contains("id")||!raw.at("id").is_string()||
       raw.at("id").get<std::string>().empty())
        return Composable::Fail(error,"Loadout requires a stable ID.");
    const auto id=raw.at("id").get<std::string>();
    auto* existing=Composable::FindLoadout(doc,id);
    Composable::Loadout next;
    Json prior;
    std::map<std::string,Json> oldParts;
    if(existing) {
        next=*existing;
        if(!Composable::Resolve(doc,*existing,prior,error))return false;
        oldParts=Composable::Split(prior);
    } else next.id=id;
    const auto profession=raw.value("profession",std::string());
    // A complete editor must obey the same profession guard as a private
    // Base Build editor. Otherwise unchanged Skills can remain shared with
    // another profession, even when their exact payload is empty.
    if(existing&&Composable::ProfessionOf(doc,*existing)!=profession)
        return Composable::Fail(error,"Cannot change profession of an existing Loadout; create a new Loadout instead.");
    next.metadata=Composable::Metadata(raw);
    const auto parts=Composable::Split(raw,context);
    const EditIndex index(doc);
    if(!next.equipment_set_id.empty()) {
        for(const auto& [kind,data]:parts)if(Composable::SetOwns(doc,next,kind)&&
            (!oldParts.count(kind)||!ExactContent(oldParts.at(kind),data)))
            return Composable::Fail(error,"Detach the linked equipment set before editing gear.");
        const auto refs=Composable::EffectiveRefs(doc,next);
        for(const auto& [kind,id]:refs)if(Composable::IsEquipmentKind(kind)) {
            const auto* part=Composable::Find(doc,kind,id);
            if(part)for(auto it=part->data.begin();it!=part->data.end();++it)
                if(it.key()!="gear")next.metadata.erase(it.key());
        }
    }
    for(const auto& [kind,data]:parts) {
        if(Composable::SetOwns(doc,next,kind)||!Composable::KindApplies(kind,profession))continue;
        const auto ref=next.refs.find(kind);
        if(!Composable::IncludeSplitKind(kind,data,profession)&&ref==next.refs.end())continue;
        auto* previous=ref==next.refs.end()?nullptr:Composable::Find(doc,kind,ref->second);
        const bool requalify=kind=="skills"&&previous&&context&&
            Composable::BaseElite(oldParts.count("base_build")?oldParts.at("base_build"):Json::object(),context)!=
            Composable::BaseElite(parts.at("base_build"),context)&&
            Composable::StoredSkillsElite(previous->data)!=Composable::StoredSkillsElite(data);
        if(existing&&oldParts.count(kind)&&!requalify&&(kind=="skills"?
            ExactContent(Composable::SkillSelectionPayload(oldParts.at(kind)),Composable::SkillSelectionPayload(data)):
            ExactContent(oldParts.at(kind),data))) {
            if(previous)for(auto it=previous->data.begin();it!=previous->data.end();++it)
                if(it.key()!="gear")next.metadata.erase(it.key());
            continue;
        }
        if(previous&&ExactContent(previous->data,data))continue;
        auto candidates=index.Matches(kind,data,profession,bool(context));
        if(kind=="legends")
            candidates.erase(std::remove_if(candidates.begin(),candidates.end(),[&](const auto& match){
                const auto* candidate=Composable::Find(doc,kind,match.id);
                return !candidate||!Composable::CurrentStancesReuseAllowed(doc,*candidate,parts.at("base_build"));
            }),candidates.end());
        if(kind=="skills"&&context)
            candidates.erase(std::remove_if(candidates.begin(),candidates.end(),[&](const auto& match){
                const auto* candidate=Composable::Find(doc,kind,match.id);
                return !candidate||!Composable::CurrentSkillsReuseAllowed(doc,*candidate,parts.at("base_build"),
                    parts.at("legends").value("legend_codes",Json::array()),context);
            }),candidates.end());
        if(!candidates.empty()) {next.refs[kind]=candidates.front().id;continue;}
        if(previous&&index.Users(kind,previous->id).size()==1&&
            (kind!="skills"||!Composable::StoredSkillsElite(previous->data)||
             Composable::StoredSkillsElite(previous->data)==Composable::StoredSkillsElite(data))) {
            previous->data=data;
            continue;
        }
        std::string componentId=kind+":"+id;
        for(unsigned i=1;Composable::Find(doc,kind,componentId);++i)
            componentId=kind+":"+id+":"+std::to_string(i);
        doc.components[kind].push_back(Composable::GeneratedComponent(doc,kind,componentId,data,lookup));
        next.refs[kind]=componentId;
    }
    if(existing)*existing=std::move(next);
    else doc.loadouts.push_back(std::move(next));
    Json assembled;
    const auto* saved=Composable::FindLoadout(doc,id);
    if(!Composable::Validate(doc,error)||!saved||!Composable::Resolve(doc,*saved,assembled,error))return false;
    return ExactContent(assembled,raw)||Composable::Fail(error,"Exact edited Loadout round-trip mismatch.");
}
// Save a named collection of references, never a second copy of equipment.
inline bool PutEquipmentSet(Composable::Document& doc,const std::string& id,
    const std::string& name,const Json& raw,std::string& error,
    const Composable::ComponentNameLookup& lookup={},const std::set<std::string>& kinds={}) {
    if(id.empty()||Composable::ComponentNameKey(name).empty()||Composable::FindEquipmentSet(doc,id))
        return Composable::Fail(error,"Invalid equipment set identity or name.");
    Composable::EquipmentSet set{id,name,{}};
    const auto parts=Composable::Split(raw);
    const EditIndex index(doc);
    for(const auto& [kind,data]:parts) {
        if(!Composable::IsEquipmentKind(kind)||(!kinds.empty()&&!kinds.count(kind)))continue;
        if(kind=="aquatic"&&data.empty())continue;
        const auto matches=index.Matches(kind,data);
        if(!matches.empty()) {set.refs[kind]=matches.front().id;continue;}
        std::string componentId=kind+":"+id;
        for(unsigned n=1;Composable::Find(doc,kind,componentId);++n)
            componentId=kind+":"+id+":"+std::to_string(n);
        doc.components[kind].push_back(Composable::GeneratedComponent(doc,kind,componentId,data,lookup));
        set.refs[kind]=componentId;
    }
    doc.equipment_sets.push_back(std::move(set));
    return Composable::Validate(doc,error);
}
inline bool ApplyEquipmentSet(Composable::Document& doc,const std::string& loadoutId,
    const std::string& setId,std::string& error) {
    return Composable::Transaction(doc,[&](Composable::Document& next,std::string& err) {
        auto* loadout=Composable::FindLoadout(next,loadoutId);
        const auto* set=Composable::FindEquipmentSet(next,setId);
        if(!loadout||!set)return Composable::Fail(err,"Equipment set or Loadout not found.");
        loadout->refs=Composable::EffectiveRefs(next,*loadout);
        for(const auto& [kind,id]:set->refs)loadout->refs.erase(kind);
        loadout->equipment_set_id=setId;
        Json resolved;
        return Composable::Resolve(next,*loadout,resolved,err);
    },error);
}
inline bool DetachEquipmentSet(Composable::Document& doc,const std::string& loadoutId,std::string& error) {
    return Composable::Transaction(doc,[&](Composable::Document& next,std::string& err) {
        auto* l=Composable::FindLoadout(next,loadoutId);
        if(!l||l->equipment_set_id.empty())return Composable::Fail(err,"Loadout is not linked.");
        l->refs=Composable::EffectiveRefs(next,*l);
        l->equipment_set_id.clear();
        return true;
    },error);
}
inline bool SaveSetFromLoadout(Composable::Document& doc,const std::string& loadoutId,
    const std::string& newId,const std::string& name,std::string& error,
    const std::set<std::string>& kinds={}) {
    return Composable::Transaction(doc,[&](Composable::Document& next,std::string& err) {
        auto* l=Composable::FindLoadout(next,loadoutId);
        if(!l||newId.empty()||Composable::FindEquipmentSet(next,newId)||Composable::ComponentNameKey(name).empty())
            return Composable::Fail(err,"Invalid new equipment set.");
        Composable::EquipmentSet set{newId,name,{}};
        const auto* old=Composable::FindEquipmentSet(next,l->equipment_set_id);
        l->refs=Composable::EffectiveRefs(next,*l);
        for(const auto& [kind,id]:l->refs)
            if(Composable::IsEquipmentKind(kind)&&(kinds.empty()?(!old||old->refs.count(kind)):kinds.count(kind)))set.refs[kind]=id;
        for(const auto& [kind,id]:set.refs)l->refs.erase(kind);
        next.equipment_sets.push_back(std::move(set));
        l->equipment_set_id=newId;
        return true;
    },error);
}
inline bool AssignSetComponent(Composable::Document& doc,const std::string& setId,
    const std::string& kind,const std::string& id,std::string& error) {
    return Composable::Transaction(doc,[&](Composable::Document& next,std::string& err) {
        auto* set=Composable::FindEquipmentSet(next,setId);
        if(!set||!Composable::IsEquipmentKind(kind)||(!id.empty()&&!Composable::Find(next,kind,id)))
            return Composable::Fail(err,"Equipment set or component not found.");
        if(id.empty()) {
            const auto prior=set->refs.find(kind);
            if(prior==set->refs.end())return true;
            if(set->refs.size()==1)return Composable::Fail(err,"Equipment set must include at least one category.");
            for(auto& l:next.loadouts)if(l.equipment_set_id==setId)l.refs[kind]=prior->second;
            set->refs.erase(prior);
        } else {
            set->refs[kind]=id;
            for(auto& l:next.loadouts)if(l.equipment_set_id==setId)l.refs.erase(kind);
        }
        for(const auto& l:next.loadouts)if(l.equipment_set_id==setId) {
            Json raw;if(!Composable::Resolve(next,l,raw,err))return false;
        }
        return true;
    },error);
}
inline bool CreateEquipmentSet(Composable::Document& doc,const std::string& id,const std::string& name,
    const std::map<std::string,std::string>& refs,std::string& error) {
    return Composable::Transaction(doc,[&](Composable::Document& next,std::string& err){
        if(id.empty()||Composable::FindEquipmentSet(next,id)||Composable::ComponentNameKey(name).empty()||refs.empty())
            return Composable::Fail(err,"Equipment set needs a unique ID, name and at least one category.");
        for(const auto& [kind,ref]:refs)
            if(!Composable::IsEquipmentKind(kind)||!Composable::Find(next,kind,ref))
                return Composable::Fail(err,"Invalid equipment set component.");
        if(Composable::InfusionReferenceMode(next,refs)==InfusionMode::Conflict)
            return Composable::Fail(err,"Choose compatible Infusions and Aquatic components; aggregate and slot modes cannot coexist.");
        next.equipment_sets.push_back({id,name,refs});
        return true;
    },error);
}
// Complete membership changes are atomic: transfer removed categories from
// the ORIGINAL set, then remove direct references for newly included categories.
inline bool SaveEquipmentSetDraft(Composable::Document& doc,const std::string& setId,
    const std::string& name,const std::map<std::string,std::string>& refs,std::string& error) {
    return Composable::Transaction(doc,[&](Composable::Document& next,std::string& err){
        auto* set=Composable::FindEquipmentSet(next,setId);
        if(!set||Composable::ComponentNameKey(name).empty()||refs.empty())
            return Composable::Fail(err,"Equipment set needs a name and at least one category.");
        for(const auto& [kind,id]:refs)
            if(!Composable::IsEquipmentKind(kind)||!Composable::Find(next,kind,id))
                return Composable::Fail(err,"Invalid equipment set component.");
        for(auto& l:next.loadouts)if(l.equipment_set_id==setId){
            for(const auto& [kind,id]:set->refs)if(!refs.count(kind))l.refs[kind]=id;
            for(const auto& [kind,id]:refs)l.refs.erase(kind);
        }
        set->name=name;set->refs=refs;
        for(const auto& l:next.loadouts)if(l.equipment_set_id==setId){
            Json raw;if(!Composable::Resolve(next,l,raw,err))return false;
        }
        return true;
    },error);
}
// A Loadout reference draft is independent of typed component payload edits.
inline bool SaveLoadoutReferenceDraft(Composable::Document& doc,const std::string& loadoutId,
    const std::string& setId,const std::string& fashionId,
    const std::map<std::string,std::string>& refs,std::string& error) {
    return Composable::Transaction(doc,[&](Composable::Document& next,std::string& err){
        auto* l=Composable::FindLoadout(next,loadoutId);
        if(!l||(!setId.empty()&&!Composable::FindEquipmentSet(next,setId)))
            return Composable::Fail(err,"Loadout or equipment set not found.");
        for(const auto& [kind,id]:refs) {
            if(!Composable::IsKind(kind)||!Composable::Find(next,kind,id))
                return Composable::Fail(err,"Invalid Loadout component.");
            const auto old=l->refs.find(kind);
            if((old==l->refs.end()||old->second!=id)&&!Composable::AssignCompatible(next,*l,kind,id,err))return false;
        }
        l->equipment_set_id=setId;l->fashion_id=fashionId;l->refs=refs;
        if(!Composable::Validate(next,err))return false;
        Json raw;return Composable::Resolve(next,*l,raw,err);
    },error);
}
// Inherited replacement selections are draft-only. They are never persisted
// as conflicting direct references. A shared replacement changes the set's
// reference, NOT the payload of either component.
inline bool SaveParentReferenceDraft(Composable::Document& doc,const std::string& loadoutId,
    const std::string& setId,const std::string& fashionId,
    const std::map<std::string,std::string>& refs,
    const std::map<std::string,std::string>& inherited,
    const std::set<std::string>& sharedReferences,std::string& error){
    if(inherited.empty()){
        if(!sharedReferences.empty())return Composable::Fail(error,"Shared reference consent has no replacement.");
        return SaveLoadoutReferenceDraft(doc,loadoutId,setId,fashionId,refs,error);
    }
    return Composable::Transaction(doc,[&](Composable::Document& next,std::string& err){
        if(!SaveLoadoutReferenceDraft(next,loadoutId,setId,fashionId,refs,err))return false;
        auto* l=Composable::FindLoadout(next,loadoutId);
        auto* set=Composable::FindEquipmentSet(next,setId);
        if(!l||!set)return Composable::Fail(err,"Inherited replacement requires a linked set.");
        for(const auto& kind:sharedReferences)if(!inherited.count(kind))
            return Composable::Fail(err,"Shared reference consent has no replacement.");
        for(const auto& [kind,id]:inherited){
            if(!Composable::IsEquipmentKind(kind)||!set->refs.count(kind)||
                set->refs.at(kind)==id||!Composable::Find(next,kind,id))
                return Composable::Fail(err,"Invalid inherited replacement: "+kind);
        }
        const bool sharedSet=Composable::EquipmentSetUsers(next,setId).size()>1;
        // Apply explicitly shared selections first; a private fork retains
        // those same selections plus its private replacements.
        for(const auto& [kind,id]:inherited)if(sharedReferences.count(kind))
            set->refs[kind]=id;
        const bool needsFork=sharedSet&&std::any_of(inherited.begin(),inherited.end(),
            [&](const auto& change){return !sharedReferences.count(change.first);});
        if(needsFork){
            auto copy=*set;
            const auto prefix=setId+":"+loadoutId+":references";
            copy.id=prefix;
            for(unsigned n=1;Composable::FindEquipmentSet(next,copy.id);++n)
                copy.id=prefix+":"+std::to_string(n);
            copy.name+=" - "+l->metadata.value("name",loadoutId);
            l->equipment_set_id=copy.id;
            next.equipment_sets.push_back(std::move(copy));
            set=Composable::FindEquipmentSet(next,l->equipment_set_id);
        }
        for(const auto& [kind,id]:inherited)if(!sharedReferences.count(kind))
            set->refs[kind]=id;
        if(!Composable::ValidateNoNewInfusionConflicts(doc,next,err))return false;
        for(const auto& owner:next.loadouts)if(owner.id==loadoutId||owner.equipment_set_id==setId){
            Json raw;if(!Composable::Resolve(next,owner,raw,err))return false;
        }
        return true;
    },error);
}
// Replacing a Stances reference may discard only the exact automatic
// Base Build transition, never independently edited configuration. Use the
// same transition planner as shared/private Base Build edits and the dynamic
// root ownership map (ordinary Skills fields belong to Revenant Stances).
inline bool DiscardAutomaticStanceReplacement(Json& edited,const Json& before,
    const std::array<uint32_t,3>& sourceSpecs,const Composable::LegendEliteContextLookup& context,
    const Composable::LegendCanonical& canonical){
    const auto prior=Composable::Split(before),target=Composable::Split(edited);
    auto sourceBase=prior.at("base_build");
    if(sourceSpecs!=SkillEdit::ContextSpecializations(sourceBase)){
        sourceBase["specializations"]=Json::array();
        for(auto spec:sourceSpecs)sourceBase["specializations"].push_back({{"id",spec}});
    }
    Json plan=Json::array();std::string error;
    if(!AppendBaseStanceTransition(plan,"draft","source",sourceBase,target.at("base_build"),prior.at("legends"),context,canonical,error))
        return false;
    const auto& expected=plan.empty()?prior.at("legends"):plan.front().at("after");
    if(!ExactContent(expected,target.at("legends")))return false;
    for(const auto& [field,kind]:Composable::RootOwnership()){
        if(Composable::RootFieldOwner(field,before)!="legends")continue;
        if(before.contains(field))edited[field]=before.at(field);
        else edited.erase(field);
    }
    return true;
}
// The typed bar may change only selected positions. Keep the exact raw
// null/omission/zero distinction and unrelated extension fields in both
// persistence and saved graphical projections.
inline Json OverlayRecordedStanceBar(const Json& raw,const Json& typed){
    if(!raw.is_object())return raw;
    const auto slots=SkillEdit::JsonDisplayBar(raw);
    const Json baseline={{"heal",slots[0].id},{"utilities",{slots[1].id,slots[2].id,slots[3].id}},{"elite",slots[4].id}};
    return PatchDraft(raw,baseline,typed);
}
// A recorded source is evidence for its own staged skill context only.
// Manual context changes or shared propagation require ordinary admission.
// Equipment and metadata-only edits do not invalidate the source evidence.
inline bool RecordedSourceContextUnchanged(const Json& source,const Json& draft,
    const std::map<std::string,std::string>& sourceRefs,
    const std::map<std::string,std::string>& refs,const std::set<std::string>& sharedKinds){
    if(!source.is_object()||source.empty()||source.value("id",std::string()).empty()||
        source.value("id",std::string())!=draft.value("id",std::string()))return false;
    const auto original=Composable::Split(source),edited=Composable::Split(draft);
    for(const std::string kind:{"base_build","skills","legends"}){
        if(sharedKinds.count(kind)||(kind!="skills"&&!ExactContent(original.at(kind),edited.at(kind))))return false;
        const auto old=sourceRefs.find(kind),now=refs.find(kind);
        if((old==sourceRefs.end())!=(now==refs.end())||
            (old!=sourceRefs.end()&&old->second!=now->second))return false;
    }
    return true;
}

inline bool RecordedSourceSkillContextUnchanged(const Json& source,const Json& draft,
    const std::map<std::string,std::string>& sourceRefs,
    const std::map<std::string,std::string>& refs,const std::set<std::string>& sharedKinds){
    return RecordedSourceContextUnchanged(source,draft,sourceRefs,refs,sharedKinds)&&
        ExactContent(Composable::Split(source).at("skills"),Composable::Split(draft).at("skills"));
}

// Review and commit use exactly the same patch/candidate computation.
// This is a disposable projection of the selected reference graph.
struct UnifiedChange {
    std::string kind,oldId,name;
    Json data;
    std::vector<Match> matches;
    size_t owners=0,loadouts=0,setUsers=0;
};
inline std::vector<UnifiedChange> UnifiedChanges(const Composable::Document& doc,
    const Composable::Loadout& l,const Json& before,const Json& raw,const Composable::SkillEliteContextLookup& context={},
    bool baseReferenceChanged=false){
    std::vector<UnifiedChange> changes;
    const auto prior=Composable::Split(before),edited=Composable::Split(raw,context);
    const auto refs=Composable::EffectiveRefs(doc,l);
    const EditIndex index(doc);
    const auto profession=Composable::ProfessionOf(doc,l);
    for(const auto& [kind,data]:edited){
        if(!Composable::KindApplies(kind,profession))continue;
        const auto r=refs.find(kind);
        const auto* part=r==refs.end()?nullptr:Composable::Find(doc,kind,r->second);
        const bool requalify=kind=="skills"&&part&&context&&
            (baseReferenceChanged||Composable::BaseElite(prior.at("base_build"),context)!=Composable::BaseElite(edited.at("base_build"),context))&&
            Composable::StoredSkillsElite(part->data)!=Composable::StoredSkillsElite(data);
        if(!requalify&&(kind=="skills"?ExactContent(Composable::SkillSelectionPayload(prior.at(kind)),Composable::SkillSelectionPayload(data)):
            ExactContent(prior.at(kind),data)))continue;
        UnifiedChange change;
        change.kind=kind;
        if(part){
            change.oldId=part->id;change.name=part->name;
            change.owners=index.Users(kind,part->id).size();
            change.loadouts=Composable::EffectiveComponentUsers(doc,kind,part->id).size();
        }
        if(Composable::SetOwns(doc,l,kind))
            change.setUsers=Composable::EquipmentSetUsers(doc,l.equipment_set_id).size();
        change.data=part?PatchDraft(part->data,prior.at(kind),data):data;
        if(kind=="skills"&&data.contains("profession")){
            change.data["profession"]=data.at("profession");
            if(context){
                if(const auto elite=Composable::StoredSkillsElite(data))change.data["skills_elite_id"]=*elite;
                else change.data.erase("skills_elite_id");
            }
        }
        change.matches=index.Matches(kind,change.data,profession,bool(context));
        if(kind=="legends")
            change.matches.erase(std::remove_if(change.matches.begin(),change.matches.end(),[&](const auto& match){
                const auto* candidate=Composable::Find(doc,kind,match.id);
                return !candidate||!Composable::CurrentStancesReuseAllowed(doc,*candidate,edited.at("base_build"));
            }),change.matches.end());
        if(kind=="skills"&&context)
            change.matches.erase(std::remove_if(change.matches.begin(),change.matches.end(),[&](const auto& match){
                const auto* candidate=Composable::Find(doc,kind,match.id);
                return !candidate||!Composable::CurrentSkillsReuseAllowed(doc,*candidate,edited.at("base_build"),
                    edited.at("legends").value("legend_codes",Json::array()),context);
            }),change.matches.end());
        changes.push_back(std::move(change));
    }
    return changes;
}
// A divergent explicit shared Stances edit can accompany the automatic
// Base Build transition only when all of its owners participate. Qualify
// the final graph using the same admission/replay as the durable write;
// never merge arbitrary fields into the reviewed automatic payload.
inline bool QualifyCombinedBaseStanceTransitions(const Composable::Document& doc,
    const UnifiedChange& base,const UnifiedChange& stance,const std::string& selected,
    const Json& automatic,const Composable::LegendEliteContextLookup& context,
    const Composable::LegendCanonical& canonical,const SkillEdit::StanceUtilityResolver& resolve,
    const SkillEdit::StanceUtilityReverse& reverse,Json& combined,Composable::Document& projected,std::string& error,
    const Composable::Document* stanceAdmission=nullptr){
    combined=automatic;
    std::set<std::string> participating{selected};
    for(auto& row:combined){
        if(row.at("source")!=stance.oldId)continue;
        participating.insert(row.at("owner").get<std::string>());
        row["after"]=stance.data;
    }
    const auto users=Composable::EffectiveComponentUsers(doc,"legends",stance.oldId);
    if(std::any_of(users.begin(),users.end(),[&](const auto& id){return !participating.count(id);}))
        return Composable::Fail(error,"Shared Stances also have owners outside this Base Build transition. Edit Stances privately.");
    projected=doc;
    auto* basePart=Composable::Find(projected,"base_build",base.oldId);
    auto* stancePart=Composable::Find(projected,"legends",stance.oldId);
    if(!basePart||!stancePart)return Composable::Fail(error,"The combined Base Build or Stances source is unavailable.");
    basePart->data=base.data;
    stancePart->data=stance.data;
    if(!ApplyBaseStanceTransitions(projected,combined,error))return false;
    return Composable::ValidateEditedRevenantContext(stanceAdmission?*stanceAdmission:doc,projected,context,canonical,error,resolve,reverse);
}

// Capture the metadata-sensitive component decision, independently of
// cosmetic labels. A revision guard covers the immutable library graph;
// this token additionally covers cached specialization-driven qualification.
using ContextWarningLookup=std::function<std::vector<std::string>(const Json&)>;
inline Json UnifiedSkillReviewPlan(const Composable::Document& doc,const std::vector<UnifiedChange>& changes,
    const Json& raw=Json::object(),const ContextWarningLookup& warnings={},
    const Composable::LegendEliteContextLookup& stanceContext={},const Composable::LegendCanonical& canonical={},
    const SkillEdit::StanceUtilityResolver& resolve={},const SkillEdit::StanceUtilityReverse& reverse={},
    const Composable::Document* stanceAdmission=nullptr,const Json& sourceToken=Json()){
    Json plan={{"changes",Json::array()},{"warnings",warnings?Json(warnings(raw)):Json::array()}};
    if(!sourceToken.is_null())plan["stance_source"]=sourceToken;
    const auto selected=raw.value("id",std::string());
    for(const auto& change:changes){
        if(!Composable::IsRevenantContextKind(change.kind))continue;
        Json candidates=Json::array(),ownerWarnings=Json::object();
        for(const auto& match:change.matches)candidates.push_back(match.id);
        const auto owners=Composable::EffectiveComponentUsers(doc,change.kind,change.oldId);
        if(warnings)for(const auto& id:owners){
            if(id==selected)continue;
            const auto* owner=Composable::FindLoadout(doc,id);
            Json projected;std::string error;
            if(!owner||!Composable::ProjectComponentContext(doc,*owner,change.kind,change.data,projected,error))
                return Json(); // review cannot qualify the affected owner
            ownerWarnings[id]=warnings(projected);
        }
        Json stancePlan=Json::array();std::string stanceError;
        if(change.kind=="base_build"&&stanceContext&&!change.oldId.empty()&&
            !PlanBaseStanceTransitions(doc,change.oldId,change.data,{},selected,stanceContext,canonical,stancePlan,stanceError))
            stancePlan=Json::array();
        for(const auto& transition:stancePlan){
            const auto id=transition.at("owner").get<std::string>();
            auto messages=Json::array({"Stances will be requalified; previous configuration retained in its exact context. Unaffected owners keep their Stances."});
            if(warnings){
                const auto* owner=Composable::FindLoadout(doc,id);
                Json projected;std::string error;
                if(!owner||!Composable::ProjectComponentContext(doc,*owner,"base_build",change.data,projected,error))return Json();
                const auto old=SkillEdit::StancePayload(projected);
                for(auto it=old.begin();it!=old.end();++it)projected.erase(it.key());
                for(auto it=transition.at("after").begin();it!=transition.at("after").end();++it)projected[it.key()]=it.value();
                for(const auto& issue:warnings(projected))messages.push_back(issue);
            }
            ownerWarnings[id]=std::move(messages);
        }
        plan["changes"].push_back({{"kind",change.kind},{"source",change.oldId},{"payload",change.data},
            {"reuse",std::move(candidates)},{"owners",owners},{"owner_warnings",std::move(ownerWarnings)},
            {"stance_transitions",std::move(stancePlan)},{"stance_error",std::move(stanceError)}});
    }
    // Review both consent choices before the user selects them. Only a
    // genuinely divergent shared edit needs a separate combined plan.
    const auto base=std::find_if(changes.begin(),changes.end(),[](const auto& change){return change.kind=="base_build";});
    const auto stance=std::find_if(changes.begin(),changes.end(),[](const auto& change){return change.kind=="legends";});
    if(base!=changes.end()&&stance!=changes.end()&&!stance->oldId.empty()){
        auto& rows=plan["changes"];
        auto baseRow=std::find_if(rows.begin(),rows.end(),[](const auto& row){return row.at("kind")=="base_build";});
        auto stanceRow=std::find_if(rows.begin(),rows.end(),[](const auto& row){return row.at("kind")=="legends";});
        if(baseRow!=rows.end()&&stanceRow!=rows.end()){
            const auto& automatic=baseRow->at("stance_transitions");
            const bool divergent=std::any_of(automatic.begin(),automatic.end(),[&](const auto& row){
                return row.at("source")==stance->oldId&&row.at("after")!=stance->data;
            });
            if(divergent){
                Json combined;std::string error;Composable::Document projected;
                const bool qualified=QualifyCombinedBaseStanceTransitions(doc,*base,*stance,selected,automatic,
                    stanceContext,canonical,resolve,reverse,combined,projected,error,stanceAdmission);
                (*baseRow)["combined_stance_transitions"]=qualified?combined:Json();
                (*baseRow)["combined_stance_error"]=error;
                for(const auto& row:automatic){
                    if(row.at("source")!=stance->oldId)continue;
                    const auto owner=row.at("owner").get<std::string>();
                    auto& baseMessages=(*baseRow)["owner_warnings"][owner];
                    auto& stanceMessages=(*stanceRow)["owner_warnings"][owner];
                    for(auto& message:baseMessages)message="If sharing Base Build only: "+message.get<std::string>();
                    for(auto& message:stanceMessages)message="If sharing Stances only: "+message.get<std::string>();
                    Json messages=Json::array();
                    if(qualified){
                        messages.push_back("If sharing both edits: the explicit qualified Stances configuration will be applied.");
                        if(warnings){
                            const auto* loadout=Composable::FindLoadout(projected,owner);
                            Json finalRaw;std::string projectionError;
                            if(!loadout||!Composable::Resolve(projected,*loadout,finalRaw,projectionError))return Json();
                            for(const auto& issue:warnings(finalRaw))messages.push_back("If sharing both edits: "+issue);
                        }
                    }else messages.push_back("Sharing both edits is unavailable: "+error);
                    for(const auto& message:messages){baseMessages.push_back(message);stanceMessages.push_back(message);}
                }
            }
        }
    }
    return plan;
}

// Save the edited projection over the selected reference graph. Only changed
// component kinds are touched; absent categories and unknown fields remain
// absent/preserved. Private inherited changes fork a shared set, not its
// untouched components. Shared mutation requires a per-kind explicit choice.
inline bool PutUnifiedLoadout(Composable::Document& doc,const Json& raw,
    const std::set<std::string>& sharedKinds,std::string& error,
    const Composable::ComponentNameLookup& lookup={},const Composable::SkillEliteContextLookup& context={},bool baseReferenceChanged=false,
    const Json* reviewedSkillPlan=nullptr,const ContextWarningLookup& warnings={},
    const Composable::LegendEliteContextLookup& stanceContext={},const Composable::LegendCanonical& canonical={},
    const SkillEdit::StanceUtilityResolver& resolve={},const SkillEdit::StanceUtilityReverse& reverse={},
    const Composable::Document* stanceAdmission=nullptr,const Json& sourceToken=Json()){
    return Composable::Transaction(doc,[&](Composable::Document& next,std::string& err){
        const auto id=raw.value("id",std::string());
        auto* l=Composable::FindLoadout(next,id);
        Json before;
        if(!l||!Composable::Resolve(next,*l,before,err))return false;
        if(Composable::ProfessionOf(next,*l)!=raw.value("profession",std::string()))
            return Composable::Fail(err,"Cannot change profession of a referenced Loadout.");
        const auto changes=UnifiedChanges(next,*l,before,raw,context,baseReferenceChanged);
        Json stancePlan=Json::array();
        if(reviewedSkillPlan||stanceContext){
            const auto current=UnifiedSkillReviewPlan(next,changes,raw,warnings,stanceContext,canonical,resolve,reverse,stanceAdmission,sourceToken);
            if(current.is_null()||(reviewedSkillPlan&&current!=*reviewedSkillPlan))
                return Composable::Fail(err,"Skill eligibility, reuse or context warnings changed since review. Review the draft again.");
            if(sharedKinds.count("base_build"))for(const auto& row:current.at("changes")){
                if(row.at("kind")!="base_build")continue;
                const auto reason=row.value("stance_error",std::string());
                if(!reason.empty())return Composable::Fail(err,reason);
                if(sharedKinds.count("legends")&&row.contains("combined_stance_transitions")){
                    const auto combinedError=row.value("combined_stance_error",std::string());
                    if(!combinedError.empty()||row.at("combined_stance_transitions").is_null())
                        return Composable::Fail(err,combinedError.empty()?"Combined Stances edit is not qualified.":combinedError);
                    stancePlan=row.at("combined_stance_transitions");
                }else stancePlan=row.at("stance_transitions");
            }
        }
        l->metadata=PatchDraft(l->metadata,Composable::Metadata(before),Composable::Metadata(raw));
        for(const auto& change:changes){
            const auto& kind=change.kind;
            const auto& data=change.data;
            const auto& oldId=change.oldId;
            auto* part=oldId.empty()?nullptr:Composable::Find(next,kind,oldId);
            const bool inherited=Composable::SetOwns(next,*l,kind);
            const bool shared=part&&sharedKinds.count(kind);
            const bool ownerChanged=kind=="skills"&&part&&context&&
                Composable::StoredSkillsElite(part->data)!=Composable::StoredSkillsElite(data);
            if(shared){
                if(ownerChanged)return Composable::Fail(err,"Specialization changes require a private Skills replacement.");
                if(kind=="base_build"&&part->data.value("profession",std::string())!=data.value("profession",std::string()))
                    return Composable::Fail(err,"Shared Base Build profession cannot change.");
                part->data=data;
                continue;
            }
            std::string chosen;
            for(const auto& match:change.matches){
                const auto* existing=Composable::Find(next,kind,match.id);
                if(existing&&ExactContent(existing->data,data)){chosen=match.id;break;}
            }
            const bool setShared=inherited&&Composable::EquipmentSetUsers(next,l->equipment_set_id).size()>1;
            const bool originallyShared=Composable::EffectiveComponentUsers(next,kind,oldId).size()>1;
            if(chosen.empty()&&part&&!setShared&&!originallyShared&&change.owners==1&&!ownerChanged){
                part->data=data;chosen=oldId;
            }
            if(chosen.empty()){
                chosen=kind+":"+id+":edit";
                for(unsigned n=1;Composable::Find(next,kind,chosen);++n)chosen=kind+":"+id+":edit:"+std::to_string(n);
                next.components[kind].push_back(Composable::GeneratedComponent(next,kind,chosen,data,lookup));
            }
            if(inherited){
                if(chosen==oldId)continue;
                if(setShared){
                    auto copy=*Composable::FindEquipmentSet(next,l->equipment_set_id);
                    copy.id=l->equipment_set_id+":"+id+":edit";
                    const auto prefix=copy.id;
                    for(unsigned n=1;Composable::FindEquipmentSet(next,copy.id);++n)copy.id=prefix+":"+std::to_string(n);
                    copy.name+=" - "+l->metadata.value("name",id);
                    l->equipment_set_id=copy.id;
                    next.equipment_sets.push_back(std::move(copy));
                }
                auto* set=Composable::FindEquipmentSet(next,l->equipment_set_id);
                set->refs[kind]=chosen;
            }else l->refs[kind]=chosen;
        }
        if(!ApplyBaseStanceTransitions(next,stancePlan,err,lookup))return false;
        l=Composable::FindLoadout(next,id);
        Json assembled;
        if(!l||!Composable::Resolve(next,*l,assembled,err)||!ExactContent(assembled,raw))
            return Composable::Fail(err,"Edited Loadout cannot round-trip without changing recorded fields.");
        // A shared edit must also resolve every affected owner before commit.
        for(const auto& owner:next.loadouts){
            Json projection;if(!Composable::Resolve(next,owner,projection,err))return false;
        }
        return true;
    },error);
}
inline std::vector<Match> ExactEquipmentSets(const Composable::Document& doc,const Json& raw) {
    std::vector<Match> result;
    const auto parts=Composable::Split(raw);
    for(const auto& set:doc.equipment_sets) {
        bool match=!set.refs.empty();
        for(const auto& [kind,id]:set.refs) {
            const auto* part=Composable::Find(doc,kind,id);
            auto expected=parts.find(kind);
            if(!part||expected==parts.end()||!ExactContent(part->data,expected->second)){match=false;break;}
        }
        if(match)result.push_back({set.id,set.name,static_cast<std::int64_t>(Composable::EquipmentSetUsers(doc,set.id).size())});
    }
    return result;
}
} // namespace AlterEgo::NativeLibrary
