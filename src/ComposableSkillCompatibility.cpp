#include "SkillEditCore.h"
#include "ComposableLoadouts.h"

namespace AlterEgo::Composable {
std::string StoredSkillsProfession(const Json& data) {
    if(!data.is_object())return {};
    const auto it=data.find("profession");
    if(it==data.end()||!it->is_string())return {};
    const auto p=it->get<std::string>();
    return ProfessionMetadata::Code(p)?p:std::string{};
}

std::optional<uint32_t> StoredSkillsElite(const Json& data){
    if(!data.is_object())return std::nullopt;
    const auto it=data.find("skills_elite_id");
    if(it==data.end()||!it->is_number_integer()||*it<0||*it>UINT32_MAX)return std::nullopt;
    return it->get<uint32_t>();
}

SkillProfessionEvidence SkillsOwnerEvidence(const Document& doc,const std::string& id) {
    SkillProfessionEvidence result;
    const auto* part=Find(doc,"skills",id);
    if(!part)return result;
    result.profession=StoredSkillsProfession(part->data);
    if(!ValidSkillsProfession(part->data))result.conflict=true;
    for(const auto& l:doc.loadouts){
        const auto ref=l.refs.find("skills");
        if(ref==l.refs.end()||ref->second!=id)continue;
        const auto base=l.refs.find("base_build");
        const auto* build=base==l.refs.end()?nullptr:Find(doc,"base_build",base->second);
        const auto p=build?build->data.value("profession",std::string()):std::string{};
        if(!ProfessionMetadata::Code(p)){result.incomplete=true;continue;}
        if(!result.profession.empty()&&result.profession!=p)result.conflict=true;
        else result.profession=p;
    }
    if(result.conflict||result.incomplete)result.profession.clear();
    return result;
}

SkillProfessionEvidence InferSkillsProfession(const Json& data,const SkillProfessionLookup& lookup,
    const std::string& expected) {
    SkillProfessionEvidence result;
    std::set<std::string> candidates;
    if(ProfessionMetadata::Code(expected))candidates.insert(expected);
    else candidates.insert(ProfessionMetadata::Names().begin(),ProfessionMetadata::Names().end());
    bool qualified=!expected.empty()&&ProfessionMetadata::Code(expected);
    std::set<uint32_t> ids;
    for(const char* key:{"skills","aquatic_skills"}){
        const auto bar=data.find(key);
        if(bar==data.end())continue;
        for(const auto& slot:SkillEdit::JsonDisplayBar(*bar))if(slot.id)ids.insert(slot.id);
    }
    for(auto id:ids){
        const auto professions=lookup?lookup(id):std::nullopt;
        if(!professions){result.incomplete=true;continue;}
        if(professions->empty())continue; // racial skills are not profession evidence
        qualified=true;
        for(auto it=candidates.begin();it!=candidates.end();){
            if(std::find(professions->begin(),professions->end(),*it)==professions->end())it=candidates.erase(it);
            else ++it;
        }
    }
    result.conflict=qualified&&candidates.empty();
    // An independently verified owner is sufficient despite missing metadata;
    // metadata-only recovery requires complete positive recorded skill evidence.
    if(qualified&&candidates.size()==1&&(!result.incomplete||!expected.empty()))
        result.profession=*candidates.begin();
    return result;
}

bool RepairSkillsProfessions(Document& doc,const SkillProfessionLookup& lookup) {
    bool changed=false;
    auto group=doc.components.find("skills");
    if(group==doc.components.end())return false;
    for(auto& part:group->second){
        if(part.data.contains("profession"))continue;
        const auto owner=SkillsOwnerEvidence(doc,part.id);
        if(owner.conflict||owner.incomplete)continue;
        const auto inferred=InferSkillsProfession(part.data,lookup,owner.profession);
        if(!inferred.conflict&&!inferred.profession.empty()&&inferred.profession!="Revenant"){
            part.data["profession"]=inferred.profession;changed=true;
        }
    }
    return changed;
}

bool PreserveSkillsProfession(const Json& prior,Json& draft,std::string& error) {
    const auto known=StoredSkillsProfession(prior);
    if(!ValidSkillsIdentity(draft))return Fail(error,"Invalid Skills identity.");
    const auto elite=StoredSkillsElite(prior);
    if(elite){
        if(draft.contains("skills_elite_id")&&StoredSkillsElite(draft)!=elite)
            return Fail(error,"Cannot change the specialization of a saved Skills component.");
        draft["skills_elite_id"]=*elite;
    }
    if(!known.empty()){
        if(draft.contains("profession")&&StoredSkillsProfession(draft)!=known)
            return Fail(error,"Cannot change the profession of a saved Skills component.");
        draft["profession"]=known;
    }
    return true;
}

bool RecordedRevenantContextsMatch(const Json& skills,const Json& aBase,const Json& aLegends,
    const Json& bBase,const Json& bLegends){
    const auto a=SkillEdit::JsonCompanionSlots(aLegends,255);
    const auto b=SkillEdit::JsonCompanionSlots(bLegends,255);
    const auto active=SkillEdit::ReadPaletteEvidence(skills);
    const auto inactive=SkillEdit::ReadInactivePalettes(skills);
    const auto aThird=SkillEdit::ThirdSpecialization(aBase),bThird=SkillEdit::ThirdSpecialization(bBase);
    if(skills.contains("rev_stance_archive")||skills.contains("rev_unresolved"))
        if(!aThird||aThird!=bThird||aLegends!=bLegends)return false;
    if(!SkillEdit::RecordedPaletteContextIssues(skills,aLegends,aThird).empty()||
       !SkillEdit::RecordedPaletteContextIssues(skills,bLegends,bThird).empty())return false;
    for(size_t env=0;env<2;++env){
        const auto bar=SkillEdit::JsonDisplayBar(skills.value(env?"aquatic_skills":"skills",Json::object()));
        bool positive=std::any_of(bar.begin(),bar.end(),[](const auto& slot){return slot.id!=0;});
        if(active)for(size_t i=0;i<5;++i)positive=positive||(*active)[env*5+i][0]!=0;
        positive=positive||(inactive&&HasInactivePaletteGroup(*inactive,env));
        if(skills.contains(SkillEdit::StanceBarKey(env,1))){
            const auto typed=SkillEdit::ManualSecondStanceContext(skills.at(SkillEdit::StanceBarKey(env,1)));
            if(!typed||*typed!=LegendPaletteContext{a.values[env*2],a.values[env*2+1],aThird}||
               *typed!=LegendPaletteContext{b.values[env*2],b.values[env*2+1],bThird})return false;
            positive=true;
        }
        if(!positive)continue;
        const LegendPaletteContext left={a.values[env*2],a.values[env*2+1],aThird};
        const LegendPaletteContext right={b.values[env*2],b.values[env*2+1],bThird};
        if(!KnownLegendPaletteContext(left)||!KnownLegendPaletteContext(right)||left!=right)return false;
    }
    return true;
}

bool RecordedRevenantOwnerGraphsMatch(const Document& left,const Document& right,
    const Component& a,const Component& b){
    bool compared=false;
    for(const auto& l:left.loadouts){
        if(DirectComponent(left,l,"legends")!=&a)continue;
        const auto* lBase=DirectComponent(left,l,"base_build");
        if(!lBase)return false;
        for(const auto& r:right.loadouts){
            if(DirectComponent(right,r,"legends")!=&b)continue;
            const auto* rBase=DirectComponent(right,r,"base_build");
            if(!rBase||!RecordedRevenantContextsMatch(a.data,lBase->data,RecordedLegendCodes(left,l),
                rBase->data,RecordedLegendCodes(right,r)))return false;
            compared=true;
        }
    }
    return compared;
}

bool HasRecordedStanceSkills(const Json& data){
    for(const auto* key:{"skills","aquatic_skills","rev_second_skills","rev_second_aquatic_skills"}){
        const auto bar=SkillEdit::JsonDisplayBar(data.value(key,Json::object()));
        if(std::any_of(bar.begin(),bar.end(),[](const auto& slot){return slot.id!=0;}))return true;
    }
    const auto active=SkillEdit::ReadPaletteEvidence(data);
    if(active&&std::any_of(active->begin(),active->end(),[](const auto& row){return row[0]!=0;}))return true;
    const auto inactive=SkillEdit::ReadInactivePalettes(data);
    return inactive&&(HasInactivePaletteGroup(*inactive,0)||HasInactivePaletteGroup(*inactive,1));
}

bool CurrentStancesReuseAllowed(const Document& doc,const Component& candidate,const Json& base){
    if(base.value("profession",std::string())!="Revenant")return false;
    if(!HasContextualStanceConfiguration(candidate.data))return true;
    const auto legends=candidate.data.value("legend_codes",Json::array());
    if(!RecordedRevenantContextsMatch(candidate.data,base,legends,base,legends))return false;
    bool owned=false;
    for(const auto& owner:doc.loadouts){
        if(DirectComponent(doc,owner,"legends")!=&candidate)continue;
        owned=true;
        const auto* ownerBase=DirectComponent(doc,owner,"base_build");
        if(!ownerBase||!RecordedRevenantContextsMatch(candidate.data,base,legends,ownerBase->data,legends))return false;
    }
    return owned;
}

bool CurrentSkillsReuseAllowed(const Document& doc,const Component& candidate,const Json& base,
    const Json&,const SkillEliteContextLookup& context){
    const auto profession=base.value("profession",std::string());
    const auto elite=BaseElite(base,context);
    if(profession=="Revenant"||!elite||StoredSkillsElite(candidate.data)!=elite||StoredSkillsProfession(candidate.data)!=profession||
        VerifiedSkillsProfession(doc,candidate.id)!=profession)return false;
    for(const auto& owner:doc.loadouts){
        if(DirectComponent(doc,owner,"skills")!=&candidate)continue;
        const auto* ownerBase=DirectComponent(doc,owner,"base_build");
        if(!ownerBase||BaseElite(ownerBase->data,context)!=elite)return false;
    }
    return true;
}

bool RepairSkillsSpecializations(Document& doc,const SkillEliteContextLookup& context,
    const SkillEliteRequirementLookup& requirement){
    bool changed=false;
    auto group=doc.components.find("skills");
    if(group==doc.components.end())return false;
    for(auto& part:group->second){
        if(part.data.contains("skills_elite_id"))continue;
        const auto profession=StoredSkillsProfession(part.data);
        if(profession.empty())continue;
        bool owned=false,conflict=false,incomplete=false;
        std::optional<uint32_t> ownerElite,exclusive;
        for(const auto& l:doc.loadouts){
            const auto ref=l.refs.find("skills");
            if(ref==l.refs.end()||ref->second!=part.id)continue;
            owned=true;
            const auto b=l.refs.find("base_build");
            const auto* base=b==l.refs.end()?nullptr:Find(doc,"base_build",b->second);
            const auto elite=base?BaseElite(base->data,context):std::nullopt;
            if(!elite||base->data.value("profession",std::string())!=profession){conflict=true;break;}
            if(ownerElite&&*ownerElite!=*elite){conflict=true;break;}
            ownerElite=elite;
        }
        if(conflict)continue;
        for(const char* key:{"skills","aquatic_skills"}){
            const auto bar=part.data.find(key);
            if(bar==part.data.end())continue;
            for(const auto& slot:SkillEdit::JsonDisplayBar(*bar)){
                if(!slot.id)continue;
                const auto required=requirement?requirement(profession,slot.id):std::nullopt;
                if(!required){incomplete=true;continue;}
                if(*required){
                    if(exclusive&&*exclusive!=*required)conflict=true;
                    exclusive=required;
                }
            }
        }
        if(conflict||(ownerElite&&exclusive&&*ownerElite!=*exclusive))continue;
        const auto resolved=owned?ownerElite:(!incomplete?exclusive:std::nullopt);
        if(resolved){part.data["skills_elite_id"]=*resolved;changed=true;}
    }
    return changed;
}

bool ValidateEditedSkillsOwnership(const Document& before,const Document& after,
    const SkillEliteContextLookup& context,std::string& error){
    for(const auto& l:after.loadouts){
        const auto* old=FindLoadout(before,l.id);
        if(!old)continue; // imported/captured evidence has independent admission
        const auto* base=Find(after,"base_build",l.refs.at("base_build"));
        const auto* part=DirectComponent(after,l,"skills");
        const auto* oldBase=Find(before,"base_build",old->refs.at("base_build"));
        const auto* oldPart=DirectComponent(before,*old,"skills");
        if(!base||!part||!oldBase||!oldPart)continue;
        const auto elite=BaseElite(base->data,context);
        const auto oldElite=BaseElite(oldBase->data,context);
        const auto declared=StoredSkillsElite(part->data);
        const bool changed=part->id!=oldPart->id||base->id!=oldBase->id||declared!=StoredSkillsElite(oldPart->data)||
            elite!=oldElite||((!elite||!oldElite)&&
            SkillEdit::ContextSpecializations(base->data)!=SkillEdit::ContextSpecializations(oldBase->data));
        if(changed&&(!declared||!elite||*declared!=*elite))
            return Fail(error,"Loadout '"+l.metadata.value("name",l.id)+"' requires Skills owned by its verified specialization. Choose a compatible Skills component.");
    }
    return true;
}

bool ValidateOrdinarySkillTransition(const Json& before,const Json& after,
    const std::string& profession,std::optional<uint32_t> elite,bool requalify,
    const OrdinarySkillAdmission& allowed,std::string& error,const Json* sourceEvidence){
    if(profession=="Revenant")return true; // separate contextual palette policy
    for(bool aquatic:{false,true}){
        const char* key=aquatic?"aquatic_skills":"skills";
        const auto old=SkillEdit::JsonDisplayBar(before.value(key,Json::object()));
        const auto next=SkillEdit::JsonDisplayBar(after.value(key,Json::object()));
        const auto recorded=sourceEvidence?SkillEdit::JsonDisplayBar(sourceEvidence->value(key,Json::object())):
            std::array<SkillEdit::DisplaySlot,5>{};
        for(size_t i=0;i<next.size();++i){
            const auto id=next[i].id;
            if(!id||(!requalify&&id==old[i].id))continue;
            const auto verdict=allowed?allowed(profession,SkillEdit::SlotRole(i),elite,aquatic,id):SkillEdit::ContextVerdict::Unknown;
            // An unchanged physical slot is recorded evidence, not a new choice.
            if(verdict==SkillEdit::ContextVerdict::Unknown&&(id==old[i].id||id==recorded[i].id))continue;
            if(verdict!=SkillEdit::ContextVerdict::Compatible)
                return Fail(error,std::string(aquatic?"Aquatic ":"Terrestrial ")+SkillEdit::SlotLabel(i)+
                    " is incompatible or eligibility is unverified.");
        }
    }
    return true;
}

bool ValidateEditedOrdinarySkills(const Document& before,const Document& after,
    const SkillEliteContextLookup& context,const OrdinarySkillAdmission& allowed,std::string& error,
    const Json* sourceEvidence){
    auto baseOf=[](const Document& d,const Loadout& l)->const Component*{
        const auto ref=l.refs.find("base_build");
        return ref==l.refs.end()?nullptr:Find(d,"base_build",ref->second);
    };
    auto skillsOf=[](const Document& d,const Loadout& l)->const Component*{
        const auto ref=l.refs.find("skills");
        return ref==l.refs.end()?nullptr:Find(d,"skills",ref->second);
    };
    std::set<std::string> used;
    for(const auto& l:after.loadouts){
        const auto* part=skillsOf(after,l);
        const auto* base=baseOf(after,l);
        if(!part||!base)continue;
        used.insert(part->id);
        const auto* prior=FindLoadout(before,l.id);
        if(!prior)continue; // capture/import has its own recorded-evidence path
        const auto* oldPart=skillsOf(before,*prior);
        const auto* oldBase=baseOf(before,*prior);
        if(!oldPart||!oldBase)continue;
        const auto profession=base->data.value("profession",std::string());
        const auto oldProfession=oldBase->data.value("profession",std::string());
        if(profession=="Revenant")continue;
        const auto ids=SkillEdit::ContextSpecializations(base->data);
        const auto oldIds=SkillEdit::ContextSpecializations(oldBase->data);
        const auto elite=context?context(profession,ids):std::nullopt;
        const auto oldElite=context?context(oldProfession,oldIds):std::nullopt;
        const bool contextChanged=base->id!=oldBase->id||profession!=oldProfession||elite!=oldElite||
            ((!elite||!oldElite)&&ids!=oldIds);
        const bool reassigned=part->id!=oldPart->id&&
            SkillSelectionPayload(part->data)!=SkillSelectionPayload(oldPart->data);
        if(!contextChanged&&!reassigned&&part->data==oldPart->data)continue;
        // Only the private source draft's exact physical slots may retain
        // unknown newly recorded IDs. Other effective owners are not exempt.
        const Json* recorded=nullptr;
        if(sourceEvidence&&sourceEvidence->value("id",std::string())==l.id&&
            sourceEvidence->value("profession",std::string())==profession&&
            SkillEdit::ContextSpecializations(*sourceEvidence)==ids)
            recorded=sourceEvidence;
        if(!ValidateOrdinarySkillTransition(oldPart->data,part->data,profession,elite,
                contextChanged||reassigned,allowed,error,recorded))
            return Fail(error,"Loadout '"+l.metadata.value("name",l.id)+"': "+error);
    }
    // An unused Skills component has no verified elite context until the
    // explicit specialization-ownership field is introduced. Core choices
    // are allowed; existing recorded elite skills remain inspectable.
    const auto group=after.components.find("skills");
    if(group!=after.components.end())for(const auto& part:group->second){
        if(used.count(part.id))continue;
        const auto* prior=Find(before,"skills",part.id);
        if(prior&&prior->data==part.data)continue;
        const auto profession=StoredSkillsProfession(part.data);
        if(!ValidateOrdinarySkillTransition(prior?prior->data:Json::object(),part.data,
                profession,StoredSkillsElite(part.data),prior&&StoredSkillsElite(prior->data)!=StoredSkillsElite(part.data),allowed,error))
            return Fail(error,"Skills '"+part.name+"': "+error);
    }
    return true;
}

bool ValidateEditedRevenantContext(const Document& before,const Document& after,
    const LegendEliteContextLookup& context,const LegendCanonical& canonical,std::string& error,
    const SkillEdit::StanceUtilityResolver& resolve,const SkillEdit::StanceUtilityReverse& reverse){
    // Manual changes may preserve existing records or permute a positively
    // qualified utility group. Other membership/variant edits remain barred.
    std::map<std::string,std::vector<LegendPaletteContext>> reordered;
    const auto recorded=[](const Json& data){
        Json result=Json::object();
        for(const auto* field:{"skills","aquatic_skills","rev_second_skills","rev_second_aquatic_skills","inactive_rev_skills","rev_inactive_context","rev_active_palettes","rev_stance_archive","rev_unresolved"})
            if(data.contains(field))result[field]=data.at(field);
        return result;
    };
    const auto permutationPayload=[&](const Json& data){
        auto result=recorded(data);
        if(data.contains("legend_codes"))result["legend_codes"]=data.at("legend_codes");
        return result;
    };
    // Without original palette context, only a unanimous verified source
    // owner establishes the specialization of the captured configuration.
    const auto ownerThird=[&](const Document& graph,const std::string& id)->std::optional<uint32_t>{
        std::optional<uint32_t> third;
        for(const auto& owner:graph.loadouts){
            const auto* stance=DirectComponent(graph,owner,"legends");
            if(!stance||stance->id!=id)continue;
            const auto* base=DirectComponent(graph,owner,"base_build");
            if(!base||base->data.value("profession",std::string())!="Revenant")return std::nullopt;
            const auto specs=SkillEdit::ContextSpecializations(base->data);
            if(!context||!context(specs)||!specs[2]||(third&&*third!=specs[2]))return std::nullopt;
            third=specs[2];
        }
        return third;
    };
    const auto sourceThird=[&](const std::string& id){return ownerThird(before,id);};
    std::set<std::string> transitioned;
    const auto transitionMatches=[&](const Component& prior,const Component& part){
        const auto oldThird=sourceThird(prior.id),newThird=ownerThird(after,part.id);
        if(!newThird||(!oldThird&&HasContextualStanceConfiguration(prior.data)))return false;
        for(const auto& owner:after.loadouts){
            if(DirectComponent(after,owner,"legends")!=&part)continue;
            const auto* oldOwner=FindLoadout(before,owner.id);
            if(oldOwner&&DirectComponent(before,*oldOwner,"legends")!=&prior)return false;
        }
        const auto source=permutationPayload(prior.data);
        auto expected=source;
        const auto pairs=part.data.value("legend_codes",Json::array());
        const auto edited=permutationPayload(part.data);
        if(expected==edited&&oldThird==newThird)return false;
        const bool contextChanged=expected.value("legend_codes",Json::array())!=pairs||oldThird!=newThird;
        if(contextChanged){
            if(oldThird){
                if(!SkillEdit::TransitionStanceContext(expected,pairs,*oldThird,*newThird))return false;
            }else expected["legend_codes"]=pairs;
        }
        const auto archiveElite=[&](uint32_t third)->SkillEdit::EliteContext{
            SkillEdit::EliteContext agreed;
            if(!context||!third)return std::nullopt;
            for(const auto& owner:after.loadouts){
                if(DirectComponent(after,owner,"legends")!=&part)continue;
                const auto* base=DirectComponent(after,owner,"base_build");
                if(!base)return std::nullopt;
                auto specs=SkillEdit::ContextSpecializations(base->data);specs[2]=third;
                auto qualified=context(specs);
                if(!qualified){
                    const auto* oldOwner=FindLoadout(before,owner.id);
                    const auto* oldBase=oldOwner?DirectComponent(before,*oldOwner,"base_build"):nullptr;
                    if(oldBase){specs=SkillEdit::ContextSpecializations(oldBase->data);specs[2]=third;qualified=context(specs);}
                }
                if(!qualified||(agreed&&*agreed!=*qualified))return std::nullopt;
                agreed=qualified;
            }
            return agreed;
        };
        if(expected!=edited&&!SkillEdit::ReplayStanceDraftTransitions(expected,source,edited,resolve,canonical,reverse,
            oldThird.value_or(0),*newThird,contextChanged,archiveElite))return false;
        transitioned.insert(part.id);return true;
    };
    const auto group=after.components.find("legends");
    if(group!=after.components.end())for(const auto& part:group->second){
        const auto payload=recorded(part.data);
        const auto* prior=Find(before,"legends",part.id);
        if(prior){
            if(recorded(prior->data)!=payload&&!transitionMatches(*prior,part)&&
                !SkillEdit::RecordedStanceUtilityPermutation(permutationPayload(prior->data),permutationPayload(part.data),
                    resolve,canonical,reordered[part.id],reverse,sourceThird(prior->id)))
                return Fail(error,"Recorded Stances allow only verified utility permutations; other skill configuration edits are not qualified.");
            continue;
        }
        if(payload.empty()||(!HasRecordedStanceSkills(part.data)&&!part.data.contains("rev_stance_archive")&&!part.data.contains("rev_unresolved")))continue;
        const auto old=before.components.find("legends");
        if(old==before.components.end()||std::none_of(old->second.begin(),old->second.end(),[&](const auto& candidate){
            if(recorded(candidate.data)==payload&&candidate.data.value("legend_codes",Json::array())==part.data.value("legend_codes",Json::array()))return true;
            if(transitionMatches(candidate,part))return true;
            std::vector<LegendPaletteContext> qualified;
            if(!SkillEdit::RecordedStanceUtilityPermutation(permutationPayload(candidate.data),permutationPayload(part.data),resolve,canonical,qualified,reverse,sourceThird(candidate.id)))return false;
            reordered[part.id]=std::move(qualified);return true;
        }))return Fail(error,"Cannot create arbitrary stance skill or palette evidence.");
    }
    auto projection=[](const Component* part){
        return part?SkillEdit::JsonCompanionSlots(part->data.value("legend_codes",Json::array()),255):SkillEdit::CompanionProjection{};
    };
    auto findRef=[](const Document& doc,const Loadout& l,const char* kind)->const Component*{
        const auto ref=l.refs.find(kind);return ref==l.refs.end()?nullptr:Find(doc,kind,ref->second);
    };
    std::set<std::string> used;
    for(const auto& l:after.loadouts){
        const auto* base=findRef(after,l,"base_build");
        if(!base||base->data.value("profession",std::string())!="Revenant")continue;
        const auto* part=findRef(after,l,"legends");
        if(part)used.insert(part->id);
        const auto* old=FindLoadout(before,l.id);
        if(!part)continue;
        // New manual owners must qualify the same final graph as changed owners.
        // Recorded capture/import paths retain their distinct admission policy.
        const auto* prior=old?findRef(before,*old,"legends"):nullptr;
        const auto* oldBase=old?findRef(before,*old,"base_build"):nullptr;
        const auto ids=SkillEdit::ContextSpecializations(base->data);
        const auto oldIds=oldBase?SkillEdit::ContextSpecializations(oldBase->data):std::array<uint32_t,3>{};
        const auto elite=context?context(ids):std::nullopt;
        const auto oldElite=context?context(oldIds):std::nullopt;
        const bool contextChanged=elite!=oldElite||ids[2]!=oldIds[2]||((!elite||!oldElite)&&ids!=oldIds);
        const bool assigned=!prior||prior->id!=part->id;
        const auto order=reordered.find(part->id);
        if(order!=reordered.end()&&(!elite||std::any_of(order->second.begin(),order->second.end(),
            [&](const auto& qualified){return qualified[2]!=ids[2];})))
            return Fail(error,"Loadout '"+l.metadata.value("name",l.id)+"': reordered utility context is incompatible or unverified.");
        if(!contextChanged&&!assigned&&prior->data==part->data)continue;
        const auto pairs=part->data.value("legend_codes",Json::array());
        if(assigned&&SkillEdit::HasDifferentRecordedPaletteContext(part->data,pairs,SkillEdit::ThirdSpecialization(base->data)))
            return Fail(error,"Recorded Stances belong to a different palette context.");
        if(prior&&HasContextualStanceConfiguration(prior->data)&&!transitioned.count(part->id)&&
           (!assigned||!Find(before,"legends",part->id))&&
           (contextChanged||prior->data.value("legend_codes",Json::array())!=pairs)&&
           !transitionMatches(*prior,*part))
            return Fail(error,"Stance selection or specialization requires a qualified contextual transition.");
        if(HasContextualStanceConfiguration(part->data)){
            const auto* original=Find(before,"legends",part->id);
            const bool existingReplacement=assigned&&original;
            // Never certify stale recorded skills after changing the owner
            // specialization or either stance. Full contextual regeneration
            // is a separate editing policy, not a storage inference.
            if(!transitioned.count(part->id)&&!existingReplacement&&prior&&prior->data.value("legend_codes",Json::array())!=pairs&&recorded(prior->data)==recorded(part->data))
                return Fail(error,"Changing a recorded stance pair requires requalification of its skill configuration.");
            if(!transitioned.count(part->id)&&!existingReplacement&&contextChanged&&prior&&recorded(prior->data)==recorded(part->data))
                return Fail(error,"Changing specialization requires requalification of recorded Stances.");
            if(assigned){
                if(original&&!transitioned.count(part->id)&&!CurrentStancesReuseAllowed(before,*original,base->data))
                    return Fail(error,"Recorded Stances have an incompatible or unverified owner context.");
            }
        }
        const auto slots=projection(part),previous=projection(prior);
        if(SkillEdit::QualifyLegends(slots,canonical).conflict)
            return Fail(error,"Loadout '"+l.metadata.value("name",l.id)+"' has conflicting Legends.");
        for(size_t i=0;i<slots.values.size();++i){
            if(!slots.values[i])continue;
            // Reordering is a new qualified edit even when the original
            // recorded stance IDs are unchanged. Historical incompatible
            // imports may be retained, not certified by a new edit.
            if(contextChanged||assigned||order!=reordered.end()||transitioned.count(part->id)||slots.values[i]!=previous.values[i]){
                if(!SkillEdit::LegendSlotChoiceAllowed(slots,i,slots.values[i],{elite},canonical))
                    return Fail(error,"Loadout '"+l.metadata.value("name",l.id)+"' has incompatible or unverified Legends. Choose a compatible component.");
            }
        }
        if(assigned&&!transitioned.count(part->id)&&Find(before,"legends",part->id)&&!SkillEdit::QualifyLegends(slots,canonical).required)
            return Fail(error,"Cannot assign unresolved Legends to a Loadout.");
    }
    const auto legends=after.components.find("legends");
    if(legends!=after.components.end())for(const auto& part:legends->second){
        if(used.count(part.id))continue;
        if(reordered.count(part.id))return Fail(error,"Utility reorder requires a verified Loadout owner context.");
        const auto* prior=Find(before,"legends",part.id);
        if(prior&&prior->data==part.data)continue;
        if(prior&&HasContextualStanceConfiguration(part.data)&&prior->data.value("legend_codes",Json::array())!=part.data.value("legend_codes",Json::array()))
            return Fail(error,"Changing a recorded stance pair requires requalification of its skill configuration.");
        const auto slots=projection(&part),previous=projection(prior);
        if(SkillEdit::QualifyLegends(slots,canonical).conflict)
            return Fail(error,"Legends have conflicting elite requirements or duplicate selections.");
        for(size_t i=0;i<slots.values.size();++i)
            if(slots.values[i]!=previous.values[i]&&!SkillEdit::LegendSlotChoiceAllowed(slots,i,slots.values[i],{},canonical))
                return Fail(error,"Legend selection is incompatible or unverified.");
    }
    return true;
}

bool StancesReferenceAllowed(const Document& doc,const Component& stance,const Json& base,
    const LegendEliteContextLookup& context,const LegendCanonical& canonical){
    if(base.value("profession",std::string())!="Revenant"||!context||!canonical)return false;
    const auto elite=context(SkillEdit::ContextSpecializations(base));
    if(!elite)return false;
    const auto slots=SkillEdit::JsonCompanionSlots(stance.data.value("legend_codes",Json::array()),255);
    if(!SkillEdit::QualifyLegends(slots,canonical).required)return false;
    for(size_t i=0;i<slots.values.size();++i)
        if(!SkillEdit::LegendSlotChoiceAllowed(slots,i,slots.values[i],{elite},canonical))return false;
    return CurrentStancesReuseAllowed(doc,stance,base);
}

StagedRevenantReference StagedRevenantSource(const Document& doc,const std::string& ownerId,
    const std::map<std::string,std::string>& refs,const std::optional<SkillEdit::StanceReferenceContext>& selection){
    const auto* owner=FindLoadout(doc,ownerId);
    const auto* old=owner?DirectComponent(doc,*owner,"legends"):nullptr;
    const auto base=refs.find("base_build"),stance=refs.find("legends");
    if(!old||base==refs.end()||stance==refs.end()||stance->second==old->id)return {};
    if(selection){
        // A different selected identity cannot inherit another source's
        // specialization evidence. Force qualification to fail.
        if(selection->stances!=stance->second)return {ownerId,{},stance->second,selection->specs};
        return {ownerId,selection->base,selection->stances,selection->specs};
    }
    return {ownerId,base->second,stance->second,std::nullopt};
}

bool QualifyStagedRevenantReference(const Document& before,const StagedRevenantReference& source,
    Document& staged,const LegendEliteContextLookup& context,const LegendCanonical& canonical,std::string& error,
    const SkillEdit::StanceUtilityResolver& resolve,const SkillEdit::StanceUtilityReverse& reverse){
    staged=before;
    auto* owner=FindLoadout(staged,source.owner);
    const auto* base=Find(staged,"base_build",source.base);
    const auto* stance=Find(staged,"legends",source.stances);
    const auto* oldBase=owner?DirectComponent(staged,*owner,"base_build"):nullptr;
    const auto* oldStance=owner?DirectComponent(staged,*owner,"legends"):nullptr;
    if(!owner||!base||!stance||!oldBase||!oldStance||
       oldBase->data.value("profession",std::string())!="Revenant"||base->data.value("profession",std::string())!="Revenant"||
       !context)
        return Fail(error,"The selected Stances reference source or specialization is unverified.");
    const auto sourceSpecs=source.specs.value_or(SkillEdit::ContextSpecializations(base->data));
    if(!context(sourceSpecs)||!canonical)return Fail(error,"The selected Stances specialization is unverified.");
    // Only a private, disposable projection may represent an unsaved
    // specialization. Never edit the shared durable Base Build here.
    auto baseId=source.base;
    if(sourceSpecs!=SkillEdit::ContextSpecializations(base->data)){
        auto copy=*base;
        baseId="base_build:staged-stance-source:"+source.owner;
        while(Find(staged,"base_build",baseId))baseId+=":";
        copy.id=baseId;
        copy.data["specializations"]=Json::array();
        for(auto spec:sourceSpecs)copy.data["specializations"].push_back({{"id",spec}});
        staged.components["base_build"].push_back(std::move(copy));
    }
    const auto* qualifiedBase=Find(staged,"base_build",baseId);
    const auto* durableStance=Find(before,"legends",source.stances);
    if(!qualifiedBase||!durableStance||!StancesReferenceAllowed(before,*durableStance,qualifiedBase->data,context,canonical))
        return Fail(error,"The selected Stances have an incompatible or unverified recorded owner context.");
    owner->refs["base_build"]=baseId;
    owner->refs["legends"]=source.stances;
    return ValidateEditedRevenantContext(before,staged,context,canonical,error,resolve,reverse);
}

bool ValidateEditedRevenantWithStagedReference(const Document& before,const Document& after,
    const StagedRevenantReference& source,const LegendEliteContextLookup& context,const LegendCanonical& canonical,
    std::string& error,const SkillEdit::StanceUtilityResolver& resolve,const SkillEdit::StanceUtilityReverse& reverse){
    if(source.owner.empty())return ValidateEditedRevenantContext(before,after,context,canonical,error,resolve,reverse);
    if(!FindLoadout(after,source.owner))return Fail(error,"The selected Stances owner no longer exists.");
    Document staged;
    return QualifyStagedRevenantReference(before,source,staged,context,canonical,error,resolve,reverse)&&
        ValidateEditedRevenantContext(staged,after,context,canonical,error,resolve,reverse);
}

bool MergeCapturedCompanion(const std::string& kind,const Json& previous,
                                   const Json& captured,Json& result,std::string& error,uint8_t explicitEmpties) {
    if(!IsCompanionKind(kind))return Fail(error,"Not a companion component.");
    const auto field=CompanionField(kind);
    const auto max=kind=="legends"?255u:std::numeric_limits<uint32_t>::max();
    const auto observed=SkillEdit::JsonCompanionSlots(captured.value(field,Json()),max);
    const auto& next=observed.values;
    explicitEmpties&=observed.recorded;
    if(!HasCompanionSelection(next)&&!explicitEmpties)return Fail(error,"No verified companion selections to capture.");
    Json merged=previous;
    if(!merged.contains(field))merged[field]=Json::array();
    if(!merged[field].is_array())return Fail(error,"Saved companion data requires manual review.");
    const auto before=ProjectCompanionSlots(merged[field],max);
    for(size_t i=0;i<next.size();++i)if(next[i]||(explicitEmpties&(1u<<i))){
        SkillEdit::SetCompanionPayloadSlot(merged[field],i,next[i]);
    }
    const auto after=ProjectCompanionSlots(merged[field],max);
    for(size_t i=0;i<4;i+=2)
        if(after[i]&&after[i]==after[i+1]&&(after[i]!=before[i]||after[i+1]!=before[i+1]))
            return Fail(error,"Captured companion conflicts with a retained slot; edit manually.");
    result=std::move(merged);return true;
}

bool CaptureProfessionCompatible(const Document& doc,
                                         const std::string& kind,
                                         const std::string& id,
                                         const std::string& profession,
                                         std::string& error) {
    if(!KindApplies(kind,profession))return Fail(error,"Captured profession is not compatible with this component.");
    if(IsCompanionKind(kind))return true;
    if (kind != "base_build" && kind != "skills") return true;
    if (profession.empty()) return Fail(error, "Captured profession is unknown.");
    const auto* target = Find(doc, kind, id);
    if (!target) return Fail(error, "Target component does not exist.");
    if (kind == "base_build" || kind=="skills") {
        const std::string prior = target->data.value("profession", std::string());
        if (!prior.empty() && prior != profession)
            return Fail(error, "Captured profession differs from saved component profession.");
    }
    for (const auto& loadout : doc.loadouts) {
        const auto ref = loadout.refs.find(kind);
        if (ref == loadout.refs.end() || ref->second != id) continue;
        const auto baseRef = loadout.refs.find("base_build");
        if (baseRef == loadout.refs.end()) continue;
        const auto* base = Find(doc, "base_build", baseRef->second);
        if (!base) continue;
        const std::string expected = base->data.value("profession", std::string());
        if (!expected.empty() && expected != profession)
            return Fail(error,
                "Captured profession differs from a Loadout using this component.");
    }
    return true;
}

bool CapturedOwnerContextMatches(const Json& captureBase,const Json& savedBase,
    const SkillEliteContextLookup& context){
    const auto profession=captureBase.value("profession",std::string());
    if(profession.empty()||savedBase.value("profession",std::string())!=profession)return false;
    const auto a=SkillEdit::ThirdSpecialization(captureBase),b=SkillEdit::ThirdSpecialization(savedBase);
    if(a&&a==b)return true;
    const auto left=BaseElite(captureBase,context),right=BaseElite(savedBase,context);
    return left&&right&&*left==*right;
}

bool ValidateCapturedSkillsReplacement(const Document& doc,const std::string& id,const Json& captured,
    const Json& captureBase,const SkillEliteContextLookup& context,std::string& error){
    const auto* previous=Find(doc,"skills",id);
    if(!previous)return Fail(error,"Skills component not found.");
    const auto profession=StoredSkillsProfession(captured);
    const auto elite=StoredSkillsElite(captured),priorElite=StoredSkillsElite(previous->data);
    if(profession.empty()||StoredSkillsProfession(previous->data)!=profession||
        (elite&&priorElite&&*elite!=*priorElite))
        return Fail(error,"Captured Skills belong to a different saved component context.");
    for(const auto& owner:doc.loadouts){
        if(DirectComponent(doc,owner,"skills")!=previous)continue;
        const auto* base=DirectComponent(doc,owner,"base_build");
        if(!base||!CapturedOwnerContextMatches(captureBase,base->data,context))
            return Fail(error,"Loadout '"+owner.metadata.value("name",owner.id)+"': captured Skills belong to a different owner context.");
    }
    return true;
}

bool ValidateCapturedStancesReplacement(const Document& doc,const std::string& id,
    const Json& captured,const Json& replacement,const Json& captureBase,std::string& error){
    const auto* previous=Find(doc,"legends",id);
    if(!previous)return Fail(error,"Stances component not found.");
    // Never splice old pair choices into a newly retrieved bar.
    if(SkillEdit::StancePayload(captured)!=SkillEdit::StancePayload(replacement))
        return Fail(error,"Captured Stances must retain their reported configuration.");
    const auto third=SkillEdit::ThirdSpecialization(captureBase);
    for(const auto& owner:doc.loadouts){
        if(DirectComponent(doc,owner,"legends")!=previous)continue;
        const auto* base=DirectComponent(doc,owner,"base_build");
        if(!base||base->data.value("profession",std::string())!="Revenant"||
            SkillEdit::ThirdSpecialization(base->data)!=third)
            return Fail(error,"Loadout '"+owner.metadata.value("name",owner.id)+"': captured Stances belong to a different owner context.");
    }
    return true;
}

Json ReplaceCapturedFieldsPreservingExtensions(const Json& previous,
                                                      const Json& captured) {
    if (!previous.is_object() || !captured.is_object()) return captured;
    Json result = captured;
    for (auto it = previous.begin(); it != previous.end(); ++it) {
        if (it.key() == "gear" && it.value().is_object()) {
            for (auto slot = it.value().begin(); slot != it.value().end(); ++slot) {
                if (!slot.value().is_object()) continue;
                for (auto field = slot.value().begin();
                     field != slot.value().end(); ++field) {
                    static const std::set<std::string> knownFields = {
                        "item_id", "infusion_snapshot", "infusion_ids",
                        "infusion_attributes", "stat_id", "stat_name",
                        "rune", "rune_id", "sigil", "sigil_id",
                        "sigil2", "sigil2_id", "infusion", "weapon_type"
                    };
                    if (knownFields.count(field.key())) continue;
                    if (!result.contains("gear")) result["gear"] = Json::object();
                    if (!result["gear"].contains(slot.key()))
                        result["gear"][slot.key()] = Json::object();
                    if (result["gear"][slot.key()].is_object() &&
                        !result["gear"][slot.key()].contains(field.key()))
                        result["gear"][slot.key()][field.key()] = field.value();
                }
            }
        } else if ((!RootOwnership().count(it.key())||it.key()=="inactive_rev_skills"||it.key()=="rev_inactive_context"||it.key()=="rev_active_palettes") &&
                   !result.contains(it.key())) {
            result[it.key()] = it.value();
        }
    }
    return result;
}

void MergeCapturedRevenantSkillEvidence(const Json& previous,Json& replacement,
    uint8_t landEmpty,uint8_t waterEmpty,
    const std::optional<RevenantActivePaletteEvidence>& captured){
    auto evidence=SkillEdit::ReadPaletteEvidence(previous);
    if(!evidence&&!captured)return;
    if(!evidence)evidence=RevenantActivePaletteEvidence{};
    for(int env=0;env<2;++env){
        const char* key=env?"aquatic_skills":"skills";
        const auto before=SkillEdit::JsonDisplayBar(previous.value(key,Json::object()));
        const auto after=SkillEdit::JsonDisplayBar(replacement.value(key,Json::object()));
        SkillEdit::RetirePaletteEdits(evidence,env!=0,before,after,env?waterEmpty:landEmpty);
        if(captured)for(size_t i=0;i<5;++i){
            const auto& row=(*captured)[env*5+i];
            if(row[0]&&row[1]==after[i].id)(*evidence)[env*5+i]=row;
        }
    }
    replacement["rev_active_palettes"]=*evidence;
}

} // namespace AlterEgo::Composable
