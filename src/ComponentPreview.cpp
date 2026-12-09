#include "ComponentPreview.h"
#include "ComponentGearPresentation.h"
#include "ComposableReadProjection.h"
#include "ComposableLoadouts.h"
#include "ComposableSemantics.h"
#include "LibraryEditorPresentation.h"
#include "EquipmentChoiceCore.h"
#include "InfusionTotalsView.h"
#include "SkillEditCore.h"
#include "GW2API.h"
#include "AddonShared.h"
#include "UIControls.h"

namespace AlterEgo::LibraryView {
std::string ComponentUIShortDescription(const std::string& kind,
                                                const ComponentJson& data) {
    if (!data.is_object()) return "Invalid data";
    if (kind == "relic")
        return data.value("relic_name", std::string("Relic")) +
               (data.contains("relic_id") ? " (#" + data["relic_id"].dump() + ")" : "");
    if (kind == "base_build") {
        const std::string profession = data.value("profession", std::string());
        return profession.empty() ? "Specializations and traits" : profession;
    }
    if (kind == "skills") return "Heal, utility and elite skills";
    if (AlterEgo::Composable::IsCompanionKind(kind)) return "Terrestrial and aquatic selections";
    if(kind=="infusions"){
        const auto mode=AlterEgo::Composable::InfusionPayloadMode(data);
        return mode==AlterEgo::InfusionMode::Conflict?"Mixed legacy requirements":
            mode==AlterEgo::InfusionMode::Totals?"Aggregate AR / stat targets":"Per-slot infusion requirements";
    }
    if (kind == "runes") {
        auto summary = AlterEgo::Composable::Semantics::Runes(data);
        if (summary.known) {
            int count = 0;
            for (const auto& entry : summary.counts) count += entry.second;
            return std::to_string(count) + " recorded runes";
        }
        return data.contains("rune_name") ? data.value("rune_name", std::string("Rune"))
                                           : "Rune requirements unknown";
    }
    if (kind == "sigils") {
        auto summary = AlterEgo::Composable::Semantics::Sigils(data);
        if (summary.known) {
            int count = 0;
            for (const auto& entry : summary.counts) count += entry.second;
            return std::to_string(count) + " sigils in weapon sets";
        }
        return "No recorded sigils";
    }
    if (data.contains("gear") && data["gear"].is_object())
        return std::to_string(data["gear"].size()) + " equipment slots";
    return "No saved fields";
}
// Human-readable inventory before the advanced JSON representation. This
// remains deliberately lossless: it reads the same component payload, without
// interpreting missing item names as empty slots.
void RenderComponentInventory(const std::string& kind, const ComponentJson& data,const std::string& id) {
    if (!data.is_object()) return;
    DemandComponentItemMetadata(kind,data);
    if(kind=="infusions"){
        AlterEgo::SavedBuild projection;
        if(ComponentInfusionProjection(data,projection)){
            const auto mode=AlterEgo::GetInfusionMode(projection);
            if(mode==AlterEgo::InfusionMode::Conflict)ImGui::TextWrapped("Mixed legacy requirements: resolve in Edit before comparing.");
            else if(mode==AlterEgo::InfusionMode::Totals)RenderInfusionTotals(GetSavedInfusionSummary(projection));
            else RenderSlotInfusionSummaries(projection);
        }else ImGui::TextDisabled("Unsupported infusion data; exact fields preserved.");
    }
    if(kind=="runes"||kind=="sigils"){
        const auto summary=kind=="runes"?AlterEgo::Composable::Semantics::Runes(data):AlterEgo::Composable::Semantics::Sigils(data);
        // Player-facing cards below show the recorded positions and names.
        // Keep the semantic projection for qualification, not its raw keys.
        if(!summary.known)ImGui::TextDisabled("Totals cannot be verified from saved fields");
    }
    if(kind=="relic")RenderComponentGearCards(kind,data,{});
    if(kind=="base_build"){
        const auto lines=AlterEgo::SkillEdit::JsonSpecializationLines<AlterEgo::SpecLine>(data);
        AlterEgo::GW2API::FetchSpecDetailsAsync({lines[0].spec_id,lines[1].spec_id,lines[2].spec_id});
        RenderSpecializationGrid(lines.data(),data.value("profession",std::string()),false,[](int,uint32_t){},[](int,int,int){});
    }
    if(AlterEgo::Composable::IsCompanionKind(kind)){
        const bool legend=kind=="legends";
        const auto field=data.find(AlterEgo::Composable::CompanionField(kind));
        const auto payload=field==data.end()?nlohmann::json():*field;
        auto slots=AlterEgo::SkillEdit::JsonCompanionSlots(payload,legend?255u:UINT32_MAX);
        RenderSectionHeader(legend?AlterEgo::Composable::kStancesLabel:"Pets",AlterEgo::UI::SectionGold);
        std::vector<std::optional<uint32_t>> ownerThirds;
        if(legend)for(const auto& specs:ComponentStanceOwnerSpecs(kind,id))ownerThirds.push_back(QualifiedStanceOwnerThird(specs,slots));
        const auto third=CommonStanceOwnerThird(ownerThirds);
        RenderProfessionPairSection(legend,slots,false,{},[&](size_t env,size_t position){
            RenderSavedStancePosition(data,env,position,ICON_SIZE,third);
        },false,!legend||AlterEgo::SkillEdit::SavedStanceEnvironmentVisible(data,slots,1));
        if(legend&&data.contains("rev_active_palettes"))ImGui::TextDisabled("Original Revenant palette evidence retained");
        if(legend&&data.contains("inactive_rev_skills")&&!AlterEgo::SkillEdit::ReadInactivePalettes(data))
            ImGui::TextDisabled("Unrecognized inactive utility order; retained");
    }
    if (kind == "skills") {
        namespace SE=AlterEgo::SkillEdit;
        const auto evidence=SE::ReadPaletteEvidence(data);
        for (const auto* bar : {"skills", "aquatic_skills"}) {
            const bool aquatic=std::string(bar)=="aquatic_skills";
            const bool malformed=data.contains(bar)&&!data[bar].is_object();
            const auto slots=SE::JsonPaletteDisplayBar(
                malformed?ComponentJson::object():data.value(bar,ComponentJson::object()),evidence,aquatic);
            // An absent/empty aquatic selection may be omitted in a read-only
            // view; unresolved wire or malformed stored evidence remains visible.
            if(aquatic&&!malformed&&!SE::HasSkillSelection(slots))continue;
            ImGui::PushID(bar);
            RenderSkillSectionHeader(aquatic);
            if(malformed)ImGui::TextDisabled("Unrecognized skill data");
            else RenderSkillBarPreview(slots,ICON_SIZE,aquatic);
            ImGui::PopID();
        }
        if(data.contains("rev_active_palettes"))ImGui::TextDisabled("Original Revenant palette evidence retained");
        if(const auto inactive=SE::ReadInactivePalettes(data))
            RenderInactiveRevenantOrder(*inactive,SE::ReadInactiveLegendContext(data),ICON_SIZE);
        else if(data.contains("inactive_rev_skills"))ImGui::TextDisabled("Unrecognized inactive utility order; retained");
    }
    if(AlterEgo::EquipmentChoice::ComponentSections(kind)&&kind!="relic"&&
       (kind!="infusions"||AlterEgo::Composable::InfusionPayloadMode(data)!=AlterEgo::InfusionMode::Totals)){
        ImGui::PushID(id.c_str());
        RenderComponentGearCards(kind,data,ComponentUIProfession(kind,data,{}));
        ImGui::PopID();
        if(data.contains("gear")&&!data.at("gear").is_object())ImGui::TextDisabled("Unsupported recorded gear; retained.");
    }
}
}
