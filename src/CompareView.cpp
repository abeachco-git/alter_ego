#include "SkillEditCore.h"
#include <windows.h>
#include "CompareView.h"
#include "LibraryView.h"
#include "AddonShared.h"
#include "UIControls.h"
#include "ItemPresentation.h"
#include "ComposableSemantics.h"
#include "InfusionTotalsCore.h"
#include "CompletionTheme.h"
#include "FastLoadUIState.h"
#include "LiveRuntime.h"
#include "LiveSourceUI.h"
#include "NativeAccounts.h"
#include "InventorySource.h"
#include "AcquisitionRuntime.h"
#include "CatalogPresentation.h"
#include "EquipmentChoiceCore.h"
#include "imgui_internal.h"
#include <chrono>

namespace AlterEgo::CompareView {
// Selection is character-first: empty means follow the active MumbleLink
// character, even if the previously selected saved build came from another hero.
static const AlterEgo::Character* ResolveComparisonCharacter(
    const std::vector<const AlterEgo::Character*>& matches,const Context& view) {
    if (matches.empty()) return nullptr;
    if (!view.state.selection.Empty()) {
        view.resolveSelection(view.state.selection);
        for(const auto* ch:matches)if(view.matchesSelection(view.state.selection,*ch))return ch;
        return nullptr; // keep manual target through incomplete adoption
    }
    const auto account=AlterEgo::GW2API::GetCurrentAccountName();
    for (const auto* ch : matches)
        if (!account.empty()&&ch->name == view.currentCharacter&&ch->account_name==account) return ch;
    return matches.front();
}

static void RenderUnavailableCompareTarget(const std::vector<const AlterEgo::Character*>& matches,const Context& view){
    if(view.state.selection.Empty()){ImGui::TextDisabled("No retrieved characters. Refresh characters first.");return;}
    ImGui::TextDisabled("Selected character unavailable.");
    ImGui::SetNextItemWidth(ImMax(1.f,ImMin(290.f,ImGui::GetContentRegionAvail().x)));
    if(AlterEgo::UI::BeginCombo("##unavailableCompareTarget",view.state.selection.name.c_str())){
        if(AlterEgo::UI::SelectableOption("Automatic",false)){
            view.markNavigation();view.state.selection={};view.state.manual=false;
            view.state.buildTab=-1;view.state.equipmentTab=0;
        }
        for(const auto* ch:matches){
            ImGui::PushID(ch->account_name.c_str());ImGui::PushID(ch->name.c_str());
            if(view.selectCharacterEntry("##availableCompareTarget",false,ch->profession,ch->name,nullptr,ImGuiSelectableFlags_None,ch->account_name)){
                view.markNavigation();view.state.selection=view.selectIdentity(*ch);
                view.state.manual=false;view.state.buildTab=-1;view.state.equipmentTab=0;
            }
            ImGui::PopID();ImGui::PopID();
        }
        ImGui::EndCombo();
    }
}
static void RenderSavedVsLiveComparison(const AlterEgo::SavedBuild& saved,const Context& view,uint64_t visit,
    const Character* character,uint64_t characterRevision,int displayedBuildTab,int equipmentTab,
    bool explicitBuild,bool explicitEquipment,const Live::RuntimeHost::ConfigurationEvidence& evidence) {
    // Use the frame's exact target, tabs and receipt for ranking and
    // detailed comparison. Navigation changes take effect next frame.
    const auto* selected=Live::RuntimeHost::BrowsingBuildSource(*character,displayedBuildTab,evidence);
    if(!selected){
        ImGui::TextDisabled("Active build body is unavailable. Select a retrieved tab or refresh the character.");
        return;
    }
    const auto& live = *selected;

    if (character->name == view.currentCharacter && view.activeBuildIndex(*character)>=0&&
        view.hasLiveSpecMismatch(*character)) {
        const int cachedIndex = view.activeBuildIndex(*character);
        const uint32_t currentId = view.liveSpecialization;
        const uint32_t cachedId =
            character->build_tabs[cachedIndex].specializations[2].spec_id;
        ImGui::TextColored(ImVec4(1.0f, 0.80f, 0.34f, 1.0f),
            "Cached specialization may be outdated (hover for details)");
        if (ImGui::IsItemHovered())
            AlterEgo::UI::DetailTooltip("Cached specialization may be outdated",(std::string("Live: ")+view.specName(currentId)+"\nRetrieved: "+view.specName(cachedId)+"\nRefresh character data to update.").c_str());
    }

    // A detailed comparison can perform many metadata lookups. Reuse its result
    // while the inputs are unchanged, rather than recomputing every render frame.
    // Expire after 500 ms as public item/stat metadata may arrive asynchronously
    // without changing the character or saved-build revision.
    struct CompareSection {
        std::string kind, label, sourceName, sourceId;
        bool recorded = false;
        std::vector<const AlterEgo::ComparisonRow*> rows;
        size_t differences = 0, unverified = 0, matches = 0;
    };
    struct ComparisonCache {
        AlterEgo::BuildComparison result;
        std::vector<CompareSection> sections;
        std::string savedBuildId;
        std::string characterName,characterAccount;
        uint64_t characterRevision = 0;
        uint64_t libraryRevision = 0;
        uint64_t visit=0;
        decltype(evidence.ComparisonKey(*character,equipmentTab)) evidenceKey{};
        int buildTab = -1;
        int equipmentTab = -1;
        bool exactItems = false;
        std::chrono::steady_clock::time_point updated{};
    };
    static ComparisonCache cache;
    const auto evidenceKey=evidence.ComparisonKey(*character,equipmentTab,live.tab);
    const uint64_t libraryRevision = AlterEgo::GW2API::GetBuildLibraryRevision();
    const auto now = std::chrono::steady_clock::now();
    if (cache.evidenceKey!=evidenceKey||cache.visit!=visit || cache.savedBuildId != saved.id ||
        cache.characterName != character->name || cache.characterAccount!=character->account_name ||
        cache.characterRevision != characterRevision ||
        cache.libraryRevision != libraryRevision ||
        cache.buildTab != displayedBuildTab ||
        cache.equipmentTab != equipmentTab ||
        cache.exactItems != view.state.exactItems ||
        now - cache.updated >= std::chrono::milliseconds(500)) {
        // Only the selected inputs need public definitions. Keep acquisition
        // separate from the pure comparison and its hover/context actions.
        view.demandMetadata(saved,*character,live,equipmentTab);
        cache.sections.clear(); // borrowed rows must retire before replacing result
        cache.result = view.calculate(
            saved, *character, live, equipmentTab, view.state.exactItems,evidence);
        cache.visit=visit;cache.evidenceKey=evidenceKey;
        cache.savedBuildId = saved.id;
        cache.characterName = character->name;
        cache.characterAccount=character->account_name;
        cache.characterRevision = characterRevision;
        cache.libraryRevision = libraryRevision;
        cache.buildTab = displayedBuildTab;
        cache.equipmentTab = equipmentTab;
        cache.exactItems = view.state.exactItems;
        cache.updated = now;
    }
    const auto& result = cache.result;
    view.savedWarnings(saved);

    // One independently expandable section per v3 component; fields retain
    // the same semantic comparison rules as the active-character matcher.
    const struct { const char* kind; const char* label; } categories[] = {
        {"base_build", "Base Build"}, {"skills", "Skills"}, {"pets", "Pets"}, {"legends", AlterEgo::Composable::kStancesLabel},
        {"weapons", "Weapons"}, {"armor", "Armor"},
        {"trinkets", "Trinkets"}, {"runes", "Runes"},
        {"sigils", "Sigils"}, {"infusions", "Infusions"}, {"relic", "Relic"}, {"aquatic", "Aquatic"}
    };
    auto& sections=cache.sections;
    if(sections.empty()){
    for (const auto& kind : categories)
        if(AlterEgo::Composable::KindApplies(kind.kind,saved.profession))sections.push_back({kind.kind, kind.label});

    // Resolve linked Equipment Set ownership using the canonical graph helper.
    // Cache this projection by the same library revision rather than parsing
    // the graph or touching storage for every render frame.
    struct SectionSources {
        uint64_t revision=0;std::string id;
        std::map<std::string,std::pair<std::string,std::string>> records;
    };
    static SectionSources sources;
    if(sources.revision!=libraryRevision||sources.id!=saved.id){
        sources={};
        if(AlterEgo::GW2API::GetLoadoutComponentSources(saved.id,libraryRevision,sources.records)){
            sources.revision=libraryRevision;sources.id=saved.id;
        }
    }
    for(auto& section:sections){
        auto found=sources.records.find(section.kind);
        if(found==sources.records.end())continue;
        section.sourceId=found->second.first;section.sourceName=found->second.second;section.recorded=true;
    }

    for (const auto& row : result.Rows()) {
        const std::string kind =
            AlterEgo::Composable::Semantics::ComparisonComponent(row.group, row.field,saved.profession);
        auto found = std::find_if(sections.begin(), sections.end(),
            [&](const CompareSection& value) { return value.kind == kind; });
        if (found == sections.end()) {
            found = std::find_if(sections.begin(), sections.end(),
                [](const CompareSection& value) { return value.kind == "other"; });
            if (found == sections.end()) {
                sections.push_back({"other", "Other fields"});
                found = sections.end() - 1;
            }
        }
        found->rows.push_back(&row);
        if (!row.verified) ++found->unverified;
        else if (!row.matches) ++found->differences;
        else ++found->matches;
    }
    // Sort only the local presentation pointers. Verdicts, identities,
    // evidence and matching counts remain exactly as constructed.
    for(auto& section:sections){
        if(section.kind!="armor"&&section.kind!="trinkets"&&section.kind!="weapons"&&
            section.kind!="aquatic"&&section.kind!="infusions")continue;
        std::stable_sort(section.rows.begin(),section.rows.end(),[](const auto* a,const auto* b){
            return EquipmentChoice::ComparisonDisplayField(a->field).rank<
                EquipmentChoice::ComparisonDisplayField(b->field).rank;
        });
    }
    }
    size_t matchingComponents = 0, differentComponents = 0;
    size_t unknownComponents = 0, optionalComponents=0, actionableComponents = 0;
    for (const auto& section : sections) {
        if (section.differences) ++differentComponents;
        else if(AlterEgo::Composable::IsOptionalKind(section.kind)&&!section.recorded&&section.rows.empty())++optionalComponents;
        else if ((section.kind != "other" && !section.recorded) ||
                 section.unverified || section.rows.empty()||(section.kind=="aquatic"&&result.AquaticPartial())) ++unknownComponents;
        else ++matchingComponents;
        if (section.differences || section.unverified) ++actionableComponents;
    }
    const size_t differences = result.DifferenceCount();
    const size_t unverified = result.UnverifiedCount();
    const ImVec4 warningColor = AlterEgo::UI::WarningText;
    const ImVec4 differenceColor = AlterEgo::UI::DifferenceText;
    const int observedBuild=evidence.ObservedBuildTab(*character),observedEquipment=evidence.ObservedEquipmentTab(*character);
    const bool buildIdentity=explicitBuild||(observedBuild>0?live.tab==observedBuild:
        live.is_active||(character->active_build_tab>0&&live.tab==character->active_build_tab));
    const bool equipmentIdentity=equipmentTab>0&&
        (observedEquipment==equipmentTab||equipmentTab<=view.equipmentTabCount(*character))&&
        (explicitEquipment||(observedEquipment>0?observedEquipment==equipmentTab:character->active_equipment_tab==equipmentTab));
    // Selection-only receipts may use the retrieved body, but a known
    // contradiction still prevents a complete match.
    const bool buildContradiction=!result.UsesLiveBuild()&&
        evidence.BuildConflictFor(live.tab,character->active_build_tab);
    const bool equipmentContradiction=!result.UsesLiveEquipment()&&
        evidence.EquipmentConflictFor(equipmentTab,character->active_equipment_tab);
    const auto recognition=AlterEgo::Recognize(result);
    const auto health=Live::RuntimeHost::Status();
    const bool applicable=Live::SourceUI::CurrentCharacter(character->account_name,character->name);
    const auto buildSource=Live::SourceUI::Label(health,GWL_CAP_BUILD,applicable,
        result.UsesLiveBuild(),!result.UsesLiveBuild()||recognition.buildApiFallback);
    const auto gearSource=Live::SourceUI::Label(health,GWL_CAP_EQUIPMENT,applicable,
        result.UsesLiveEquipment(),recognition.equipmentApiFallback||
        (!result.UsesLiveEquipment()&&CaptureSource::HasRetrievedEquipmentBody(*character,equipmentTab)));
    Live::SourceUI::Text(buildSource,"Build: ");
    const std::string gearLabel=std::string("Equipment: ")+(gearSource.text?gearSource.text:"Not reported");
    if(ImGui::GetItemRectMax().x+ImGui::GetStyle().ItemSpacing.x+ImGui::CalcTextSize(gearLabel.c_str()).x<=
       ImGui::GetWindowPos().x+ImGui::GetWindowContentRegionMax().x)ImGui::SameLine();
    Live::SourceUI::Text(gearSource.text?gearSource:Live::Health::SourceLabel{"Not reported",false},"Equipment: ");
    if(buildContradiction||equipmentContradiction)
        ImGui::TextColored(warningColor,"Selected configuration changed; retrieved comparison is incomplete");
    const bool verifiedMatch=recognition.Full()&&!unknownComponents&&buildIdentity&&equipmentIdentity&&
        !buildContradiction&&!equipmentContradiction;
    const bool verifiedRequirements=recognition.SavedRequirementsMatch()&&buildIdentity&&equipmentIdentity&&
        !buildContradiction&&!equipmentContradiction;
    if (differences)
        ImGui::TextColored(differenceColor, "%zu field difference%s",
            differences, differences == 1 ? "" : "s");
    else if (verifiedMatch)
        ImGui::TextColored(AlterEgo::UI::SuccessText,"Verified complete match");
    else if(verifiedRequirements)
        ImGui::TextColored(AlterEgo::UI::SuccessText,"Saved requirements verified");
    else
        ImGui::TextColored(warningColor,"No verified differences - comparison incomplete");
    if (unverified) {
        ImGui::SameLine();
        ImGui::TextColored(warningColor, "| %zu unverified", unverified);
    }
    if (ImGui::IsItemHovered())
        AlterEgo::UI::Hint((result.UsesLiveBuild()||result.UsesLiveEquipment())?"Live is authoritative for supported configuration fields. API is used for unsupported capabilities or when no Live body is available; retrieved data is not current Live evidence.":"Compared against retrieved character data. Unverified fields lack sufficient evidence.");
    int bulkExpansion=-1;
    if(!verifiedMatch){
        ImGui::TextDisabled("%zu matching / %zu different / %zu not fully checked",
            matchingComponents,differentComponents,unknownComponents);
        if(ImGui::IsItemHovered())AlterEgo::UI::Hint("Components with no saved data, no comparison rows, or unverified fields are not counted as matches.");
        AlterEgo::UI::ExpansionItemContext("##compare_count_expansion",true,true,[&](bool open){bulkExpansion=open?1:0;});
    }
    if (saved.gear.empty())
        ImGui::TextDisabled("No saved equipment snapshot.");
    else if (character->equipment.empty()&&!result.UsesLiveEquipment())
        ImGui::TextDisabled("No retrieved equipment data.");
    ImGui::Checkbox("Show all components##compare", &view.state.showMatches);
    if (ImGui::IsItemHovered())
        AlterEgo::UI::Hint("Include matching fields and components with no recorded data.");
    ImGui::Separator();
    if (!verifiedMatch&&!actionableComponents&&!view.state.showMatches)
        ImGui::TextDisabled("Nothing to change in the verified fields; unchecked fields may remain.");
    if(verifiedMatch&&!view.state.showMatches)return;

    // Separate exact-ID acquisition aid; never changes semantic comparison.
    // Aggregate deficits across the selected tab before checking stock.
    // Partial Live gear is not a complete stock deficit. Retain the API
    // acquisition feature for retrieved comparisons, but never turn missing
    // local coverage or a contradicted active tab into purchase advice.
    if(!saved.gear.empty()&&(result.UsesLiveEquipment()||equipmentContradiction))
        ImGui::TextDisabled("Equipment acquisition suggestions require reconciled equipment data.");
    if(!saved.gear.empty()&&!character->equipment.empty()&&!result.UsesLiveEquipment()&&!equipmentContradiction){
        std::map<uint32_t,int> wanted,have;
        std::map<uint32_t,int> upgradesWanted,upgradesHave;
        for(const auto& [slot,gs]:saved.gear){
            if(gs.item_id)++wanted[gs.item_id];
            if(gs.rune_id)++upgradesWanted[gs.rune_id];
            else if(saved.rune_id&&(slot=="Helm"||slot=="Shoulders"||slot=="Coat"||slot=="Gloves"||slot=="Leggings"||slot=="Boots"))++upgradesWanted[saved.rune_id];
            if(gs.sigil_id)++upgradesWanted[gs.sigil_id];
            if(gs.sigil2_id)++upgradesWanted[gs.sigil2_id];
            if(AlterEgo::GetInfusionMode(saved)==AlterEgo::InfusionMode::Slots)for(size_t n=0;n<gs.infusion_ids.size();++n)
                if(gs.infusion_ids[n]&&(n>=gs.infusion_attributes.size()||gs.infusion_attributes[n].empty()))++upgradesWanted[gs.infusion_ids[n]];
        }
        if(saved.relic_id&&std::none_of(saved.gear.begin(),saved.gear.end(),[](const auto& entry){return entry.first=="Relic"&&entry.second.item_id!=0;}))++wanted[saved.relic_id];
        for(const auto& e:character->equipment)if(AlterEgo::IsEquipmentInCapturedBuild(e.slot,e.tab,equipmentTab)){
            for(auto id:e.upgrades)if(id)++upgradesHave[id];
            for(auto id:e.infusions)if(id)++upgradesHave[id];
            if(e.slot=="Relic"&&!saved.gear.count("Relic")&&e.id)++have[e.id];
        }
        for(const auto& [slot,gs]:saved.gear){
            (void)gs;const auto* eq=view.findEquipment(*character,slot,equipmentTab);
            if(eq&&eq->id)++have[eq->id];
        }
        std::vector<std::pair<uint32_t,int>> missing;
        for(const auto& [id,count]:wanted)if(count>have[id])missing.emplace_back(id,count-have[id]);
        for(const auto& [id,count]:upgradesWanted)if(count>upgradesHave[id])missing.emplace_back(id,count-upgradesHave[id]);
        if(!missing.empty()&&AlterEgo::UI::ChevronTreeNode("Find required equipment")){
            ImGui::TextWrapped("Exact gear and upgrade ID deficits only; equivalent gear or attribute-based infusions may already match. Verify stats, restrictions and template reuse before moving items.");
            const auto verifiedOwner=AlterEgo::NativeAccounts::VerifiedAccountForCharacter(character->name);
            const auto owner=verifiedOwner==character->account_name?verifiedOwner:std::string{};
            std::map<uint32_t,int> totals;
            for(const auto& [id,count]:missing)totals[id]+=count;
            namespace A=AlterEgo::Acquisition;
            using Group=A::RequiredStockGroup;
            const auto inventory=AlterEgo::NativeAccounts::InventorySource::Read();
            struct RequiredItem {uint32_t id;int count;A::StockProgress stock;};
            std::map<Group,std::vector<RequiredItem>> groups;
            for(const auto& [id,count]:totals){
                auto stock=owner.empty()?A::StockProgress{}:A::InspectRequiredItemStock(id,count,owner,character->name,*inventory);
                groups[A::ClassifyRequiredStock(stock,count)].push_back({id,count,std::move(stock)});
            }
            for(const auto& [group,items]:groups){
                ImGui::PushID(static_cast<int>(group));
                const char* name=group==Group::Available?"Available":group==Group::Partial?"Partially available":
                    group==Group::NotFound?"Not found in verified loose stock":"Unknown or unverified";
                const auto heading=std::string(name)+" ("+std::to_string(items.size())+")###required_group";
                if(AlterEgo::UI::ChevronTreeNode(heading.c_str())){
                    for(const auto& required:items){
                        const auto id=required.id;const auto count=required.count;
                        ImGui::PushID(static_cast<int>(id));
                        const auto item=AlterEgo::GW2API::GetItemInfo(id);
                        if(item&&!item->icon_url.empty()){
                            const auto* tex=AlterEgo::IconManager::GetOrRequestIcon(id,item->icon_url,true);
                            if(tex&&tex->Resource){
                                const float size=ImGui::GetTextLineHeight();
                                ImGui::Image(tex->Resource,ImVec2(size,size));ImGui::SameLine();
                            }
                        }
                        const auto name=item&&!item->name.empty()?item->name:std::string("Item metadata pending");
                        const auto label=name+" - required x"+std::to_string(count)+"###acquisition";
                        const bool expanded=AlterEgo::UI::ChevronTreeNode(label.c_str());
                        AlterEgo::UI::EntityContext("##acquisition_item_actions",[&]{
                            CopyEntityMenu(item?item->name:std::string{},AlterEgo::LINK_ITEM,id);
                            AlterEgo::UI::FindInInventoryMenuAction(id,view.openInventory);
                        });
                        if(expanded){
                            const auto balance=A::ResourceBalanceText(required.stock,count);
                            if(balance.empty())ImGui::TextColored(AlterEgo::UI::WarningText,"Usable loose-stock quantity unverified");
                            else ImGui::TextWrapped("%s",balance.c_str());
                            if(!owner.empty())AlterEgo::NativeAccounts::RenderItemAvailability(id,owner,character->name);
                            else ImGui::TextDisabled("Personal stock ownership unverified");
                            if(AlterEgo::UI::Button("Find in Inventory",ImVec2(0,0),AlterEgo::UI::ButtonRole::Compact))view.openInventory(id);
                            ImGui::TreePop();
                        }
                        ImGui::PopID();
                    }
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
    }

    std::vector<ImGuiID> sectionIds;
    auto* sectionStorage=ImGui::GetStateStorage();
    for (const auto& section : sections) {
        if (!view.state.showMatches && !section.differences && !section.unverified && !(section.kind=="aquatic"&&result.AquaticPartial()))
            continue;
        ImGui::PushID(section.kind.c_str());
        namespace UI=AlterEgo::UI;
        std::string status,uncertainty;
        ImU32 statusColor=ImGui::GetColorU32(UI::TooltipBody);
        if(section.differences){
            status=std::to_string(section.differences)+(section.differences==1?" difference":" differences");
            statusColor=ImGui::GetColorU32(UI::DifferenceText);
        }
        if(section.unverified)uncertainty=std::to_string(section.unverified)+" unverified";
        if(status.empty()&&uncertainty.empty()){
            if(section.kind!="other"&&!section.recorded)status="Not recorded";
            else if(section.rows.empty())status="Not checked";
            else if(section.kind=="aquatic"&&result.AquaticPartial()){
                status="Partial match";statusColor=ImGui::GetColorU32(UI::WarningText);
            }else{status="Matches";statusColor=ImGui::GetColorU32(UI::SuccessText);}
        }
        if(status.empty()){status=std::move(uncertainty);uncertainty.clear();statusColor=ImGui::GetColorU32(UI::WarningText);}
        const char* title="###component_compare_section";
        const auto sectionId=ImGui::GetID(title);
        sectionIds.push_back(sectionId);
        if(bulkExpansion>=0)ImGui::SetNextItemOpen(bulkExpansion!=0);
        const bool expanded=UI::StatusDisclosureHeader(title,section.label,status,statusColor,
            uncertainty,ImGui::GetColorU32(UI::WarningText),true);
        if(ImGui::IsItemHovered()){
            namespace UI=AlterEgo::UI;
            ImGui::BeginTooltip();
            UI::TooltipLine(section.label.c_str(),UI::TooltipTitle);
            UI::TooltipLine((std::to_string(section.matches)+" matching fields").c_str());
            if(section.differences)UI::TooltipLine((std::to_string(section.differences)+" different fields").c_str(),UI::DifferenceText);
            if(section.unverified)UI::TooltipLine((std::to_string(section.unverified)+" unverified fields").c_str(),UI::WarningText);
            UI::TooltipLine(("Saved component: "+(section.sourceName.empty()?std::string("No saved component name"):section.sourceName)).c_str());
            UI::TooltipLine("Right-click the header for component actions.");
            ImGui::EndTooltip();
        }
        if (ImGui::BeginPopupContextItem("##component_actions")) {
            if(!section.sourceId.empty()){
                CopyNameMenuItem(section.sourceName);
                view.componentMenu(section.kind,section.sourceId);
                ImGui::Separator();
            }
            AlterEgo::UI::ExpansionActions(false,true,[&](bool value){sectionStorage->SetInt(sectionId,value?1:0);});
            ImGui::EndPopup();
        }
        if (expanded) {
            if (view.state.showMatches && !section.sourceName.empty()) {
                ImGui::TextDisabled("Saved: %s", section.sourceName.c_str());
                if (!section.sourceId.empty()) {
                    ImGui::SameLine();
                    if (RenderActionButton("Open component##compare_source"))
                        view.openComponent(section.kind,section.sourceId);
                }
            }
            if (section.kind != "other" && !section.recorded)
                ImGui::TextDisabled("No component data recorded. Default field values cannot establish a match.");
            if (section.rows.empty()) {
                ImGui::TextDisabled(section.recorded
                    ? "No verifiable fields in retrieved character data."
                    : "No fields saved for this component.");
            } else if (ImGui::BeginTable("##comparison_section", 3,
                ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_Resizable | ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn("Field", ImGuiTableColumnFlags_WidthStretch, 1.1f);
                ImGui::TableSetupColumn("Required", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableSetupColumn("Current", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                ImGui::TableHeadersRow();
                size_t displayed = 0;
                for (const auto* row : section.rows) {
                    if (row->matches && !view.state.showMatches) continue;
                    ++displayed;
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    const auto field=EquipmentChoice::ComparisonDisplayField(row->field).label;
                    if (row->group == section.label)
                        ImGui::TextWrapped("%s", field.c_str());
                    else
                        ImGui::TextWrapped("%s / %s", row->group.c_str(),field.c_str());
                    if(ImGui::IsItemHovered()){
                        if(row->source==ComparisonSource::ApiFallback)AlterEgo::UI::Hint("Source: retrieved API");
                        else if(row->source==ComparisonSource::MixedApiLive)AlterEgo::UI::Hint("Source: Live + API; insufficient current evidence");
                        else if(row->source==ComparisonSource::CompatibleApiLive)AlterEgo::UI::Hint("Source: Live + compatible API fields");
                        else if(row->source==ComparisonSource::PartialLive)AlterEgo::UI::Hint("Source: Live");
                    }
                    auto renderEntity=[&](bool live){
                        const auto& label=live?row->current:row->saved;
                        const auto& ids=live?row->liveLinks:row->savedLinks;
                        const auto companion=live?row->liveCompanion:row->savedCompanion;
                        ImGui::PushID(row->group.c_str());ImGui::PushID(row->field.c_str());ImGui::PushID(live?1:0);
                        bool handled=false;
                        if(companion&&(row->group=="Ranger pets"||row->group=="Revenant stances")){
                            const bool legend=row->group=="Revenant stances";
                            view.renderCompanion(legend,companion,label);
                            handled=true;
                        }else if(row->linkType==AlterEgo::LINK_SKILL&&AlterEgo::IsSkillComparisonGroup(row->group)){
                            const auto count=std::count_if(ids.begin(),ids.end(),[](uint32_t id){return id!=0;});
                            if(count){
                                const float size=30.f;
                                const int columns=AlterEgo::SkillEdit::IconColumns(ImGui::GetContentRegionAvail().x,size,ImGui::GetStyle().ItemSpacing.x,3);
                                int shown=0;
                                for(size_t i=0;i<ids.size();++i)if(ids[i]){
                                    if(shown++%columns)ImGui::SameLine();
                                    ImGui::PushID(static_cast<int>(i));view.renderSkill(ids[i],size);ImGui::PopID();
                                }
                            }
                            ImGui::TextWrapped("%s",label.c_str());
                            handled=true;
                        }
                        if(!handled)ImGui::TextWrapped("%s",label.c_str());
                        ImGui::PopID();ImGui::PopID();ImGui::PopID();
                        return handled;
                    };
                    ImGui::TableSetColumnIndex(1);
                    const bool savedHandled=renderEntity(false);
                    auto linkMenu=[&](const std::vector<uint32_t>& ids,const char* popup){
                        if(!row->linkType)return;
                        std::set<uint32_t> unique;for(auto id:ids)if(ChatLinkIdValid(id))unique.insert(id);
                        if(unique.empty())return;
                        if(unique.size()==1&&ImGui::IsItemHovered()){
                            const auto id=*unique.begin();
                            if(row->linkType==AlterEgo::LINK_SKILL){const auto v=AlterEgo::GW2API::GetSkillInfo(id);if(v)RenderSkillTooltip(*v);}
                            else if(row->linkType==AlterEgo::LINK_TRAIT){const auto v=AlterEgo::GW2API::GetTraitInfo(id);if(v)RenderTraitTooltip(*v);}
                            else if(row->linkType==AlterEgo::LINK_ITEM){
                                const auto v=AlterEgo::GW2API::GetItemInfo(id);
                                if(v){
                                    if(v->type=="UpgradeComponent"||v->type=="Relic")RenderInstalledUpgradeTooltip(*v);
                                    else RenderConfiguredItemTooltip(*v);
                                }
                            }
                        }
                        ImGui::PushID(row->group.c_str());ImGui::PushID(row->field.c_str());
                        for(auto id:unique)ImGui::PushID(static_cast<int>(id));
                        AlterEgo::UI::EntityContext(popup,[&]{for(auto id:unique){
                            const auto type=static_cast<AlterEgo::ChatLinkType>(row->linkType);
                            std::string name;
                            if(type==AlterEgo::LINK_SKILL){const auto info=AlterEgo::GW2API::GetSkillInfo(id);if(info)name=info->name;}
                            else if(type==AlterEgo::LINK_TRAIT){const auto info=AlterEgo::GW2API::GetTraitInfo(id);if(info)name=info->name;}
                            else if(type==AlterEgo::LINK_ITEM){const auto info=AlterEgo::GW2API::GetItemInfo(id);if(info)name=info->name;}
                            if(unique.size()>1){
                                view.renderEntitySubmenu(name,type,id);
                            }else ReferenceEntityActions(name,type,id);
                        }});
                        for(size_t i=0;i<unique.size();++i)ImGui::PopID();ImGui::PopID();ImGui::PopID();
                    };
                    if(!savedHandled)linkMenu(row->savedLinks,"##saved_link_actions");
                    ImGui::TableSetColumnIndex(2);
                    if (!row->verified)
                        ImGui::PushStyleColor(ImGuiCol_Text,
                            ImVec4(0.92f, 0.81f, 0.50f, 1));
                    else if (!row->matches)
                        ImGui::PushStyleColor(ImGuiCol_Text,
                            ImVec4(1, 0.58f, 0.50f, 1));
                    const bool liveHandled=renderEntity(true);
                    if (!row->verified || !row->matches) ImGui::PopStyleColor();
                    if(!liveHandled)linkMenu(row->liveLinks,"##live_link_actions");
                }
                if (!displayed) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::TextDisabled("No differences in displayed fields.");
                }
                ImGui::EndTable();
            }
        }
        ImGui::PopID();
    }
    int paneExpansion=-1;
    AlterEgo::UI::ExpansionWindowContext("##compare_sections_expansion",true,[&](bool open){paneExpansion=open?1:0;});
    if(paneExpansion>=0)for(auto id:sectionIds)sectionStorage->SetInt(id,paneExpansion);

}

// Dedicated top-level Compare tab. Keep the selection by saved build ID so
// reordering or deleting entries in Build Library doesn't select a wrong build.
void Render(const Context& view,uint64_t visit) {
    view.state.renderedSelection={};
    const auto& builds = AlterEgo::GW2API::GetSavedBuilds();
    // Live selectors remain useful even with an empty saved-build library.
    // Use the exact character ordering selected on the Characters tab:
    // Custom, Name, Class, Level, Age, Birthday and Last Login, including the
    // ascending/descending toggle and multi-account grouping.
    // Active (auto) remains the first popup option regardless of sort mode.
    uint64_t charRev=0;
    const auto compareRosterSnapshot = AlterEgo::GW2API::GetCharactersWithRevision(charRev);
    const auto& compareRoster = *compareRosterSnapshot;
    const auto& order=view.rosterOrder(compareRosterSnapshot);

    const uint64_t libraryRev=AlterEgo::GW2API::GetBuildLibraryRevision();
    const auto currentAccount=AlterEgo::GW2API::GetCurrentAccountName();
    const auto activeEvidence=Live::RuntimeHost::CurrentConfiguration(currentAccount,view.currentCharacter,charRev);
    const auto available=[&](const Character& ch){
        return !ch.build_tabs.empty()||Live::RuntimeHost::DisplayConfiguration(ch,charRev).ObservedBuildTab(ch)>0;
    };
    std::vector<const AlterEgo::Character*> compareMatches;
    compareMatches.reserve(compareRoster.size());
    std::vector<bool> added(compareRoster.size(), false);
    for (const int realIdx : order) {
        if (realIdx < 0 || realIdx >= static_cast<int>(compareRoster.size()) ||
            added[realIdx]) continue;
        added[realIdx] = true;
        const auto& ch = compareRoster[realIdx];
        if (available(ch)) compareMatches.push_back(&ch);
    }
    // Defensive fallback if roster data changed while order was rebuilt.
    for (size_t i = 0; i < compareRoster.size(); ++i)
        if (!added[i] && available(compareRoster[i]))
            compareMatches.push_back(&compareRoster[i]);

    const AlterEgo::Character* target = ResolveComparisonCharacter(compareMatches,view);
    if(!target){RenderUnavailableCompareTarget(compareMatches,view);return;}
    view.state.renderedSelection=view.selectIdentity(*target);
    view.resolveSelection(view.state.previousSelection);
    if(!view.state.previousSelection.SameIdentity(view.state.renderedSelection)){
        if(!view.state.previousSelection.Empty())view.state.manual=false;
        view.state.previousSelection=view.state.renderedSelection;
        view.state.buildTab = -1;
        view.state.equipmentTab = 0;
    }

    static std::string autoChar,autoAccount,autoId;
    static uint64_t autoRev=0,autoLibraryRev=0;
    static decltype(activeEvidence.ComparisonKey(*target,0)) autoEvidenceKey{};
    static int autoBuildTab=-99,autoEquipTab=-99;
    static std::chrono::steady_clock::time_point autoUpdated{};
    const auto now=std::chrono::steady_clock::now();
    auto liveEvidence=Live::RuntimeHost::DisplayConfiguration(*target,charRev);
    const int maxTab=std::max(view.equipmentTabCount(*target),Live::RuntimeHost::RetainedEquipmentTabCount(liveEvidence));
    if(view.state.equipmentTab<0||view.state.equipmentTab>maxTab)view.state.equipmentTab=0;
    const int activeTab=view.activeEquipmentTab(*target);
    if(view.state.buildTab>=0)view.state.buildTab=Live::RuntimeHost::BrowsingBuildIndex(*target,view.state.buildTab,liveEvidence);
    // Demand belongs to the visible selector, not to a cache miss, saved
    // loadout availability or public metadata lookup. Both comparison paths
    // consume the same post-renewal snapshot and exact frame tab.
    const bool explicitBuild=view.state.buildTab>=0,explicitEquipment=view.state.equipmentTab>0;
    const int requestedBuild=Live::RuntimeHost::BuildTabForIndex(*target,view.state.buildTab,liveEvidence.ObservedBuildTab(*target));
    const int requestedEquip=ComparisonSelection::EquipmentTab(view.state.equipmentTab,
        activeTab>=1&&activeTab<=maxTab?activeTab:1,liveEvidence.ObservedEquipmentTab(*target));
    liveEvidence=Live::RuntimeHost::ResolveVisibleConfigurationEvidence(
        *target,requestedBuild,explicitBuild,requestedEquip,explicitEquipment,charRev,std::move(liveEvidence));
    const int observedBuild=liveEvidence.ObservedBuildTab(*target),observedEquipment=liveEvidence.ObservedEquipmentTab(*target);
    const int currentBuild=Live::RuntimeHost::BrowsingBuildIndex(*target,view.state.buildTab,liveEvidence);
    const int currentEquip=ComparisonSelection::EquipmentTab(view.state.equipmentTab,
        activeTab>=1&&activeTab<=maxTab?activeTab:1,observedEquipment);
    const int semanticBuild=Live::RuntimeHost::BuildTabForIndex(*target,currentBuild,observedBuild);
    const auto evidenceKey=liveEvidence.ComparisonKey(*target,currentEquip,semanticBuild);
    if (!view.state.manual &&
        (autoChar!=target->name||autoAccount!=target->account_name||autoRev!=charRev||autoLibraryRev!=libraryRev||autoEvidenceKey!=evidenceKey||
         autoBuildTab!=currentBuild||autoEquipTab!=currentEquip||now-autoUpdated>=std::chrono::milliseconds(500))) {
        autoChar=target->name;autoAccount=target->account_name;autoRev=charRev;autoLibraryRev=libraryRev;
        autoBuildTab=currentBuild;autoEquipTab=currentEquip;autoUpdated=now;autoEvidenceKey=evidenceKey;
        autoId=view.rankCandidate(*target,currentBuild,currentEquip,liveEvidence);
    }
    if (!view.state.manual) view.state.savedId = autoId;

    const AlterEgo::SavedBuild* saved = nullptr;
    for (const auto& b : builds) {
        if (b.id == view.state.savedId && b.profession == target->profession) {
            saved = &b;
            break;
        }
    }
    if (view.state.manual && !saved) {
        view.state.manual = false;
        view.state.savedId = autoId;
        for (const auto& b : builds)
            if (b.id == autoId && b.profession == target->profession) {
                saved = &b; break;
            }
    }
    const AlterEgo::Character* character = target;
    const int selectedBuild=currentBuild;
    const auto* live=Live::RuntimeHost::BrowsingBuildSource(*character,selectedBuild,liveEvidence);
    const ImVec4 compareLabelColor = ImGui::ColorConvertU32ToFloat4(
        AlterEgo::CompletionTheme::kAvailableText);
    if (ImGui::BeginTable("##compareSelectors", 2,
        ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoPadOuterX)) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored(compareLabelColor, "Character");
        ImGui::TableNextColumn();
        ImGui::TextColored(compareLabelColor, "Saved Loadout");
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::SetNextItemWidth(-1.0f);
        // Keep native ImGui popup/keyboard behavior, but draw profession names in
        // the same colors as the character list, including the closed preview.
        const auto isActive=[&](const AlterEgo::Character& ch){return AlterEgo::FastLoadUI::IsActive(ch.name,ch.account_name,view.currentCharacter,currentAccount);};
        const char* autoPrefix = isActive(*character)?"Active: ":"Fallback: ";
        const ImVec2 previewMin = ImGui::GetCursorScreenPos();
        const float previewWidth = ImGui::GetContentRegionAvail().x;
        const float previewHeight = ImGui::GetFrameHeight();
        ImDrawList* previewDraw = ImGui::GetWindowDrawList();
        if (AlterEgo::UI::BeginCombo("##compareCharacter", "")) {
            const AlterEgo::Character* autoCharacter = compareMatches.front();
            for (const auto* ch : compareMatches)
                if (isActive(*ch)) { autoCharacter = ch; break; }
            const char* automaticPrefix=isActive(*autoCharacter)?"Active: ":"Fallback: ";
            const bool autoClicked = view.selectCharacterEntry("##compareAutoCharacter",
                view.state.selection.Empty(),autoCharacter->profession,autoCharacter->name,automaticPrefix,ImGuiSelectableFlags_None,autoCharacter->account_name);
            if (autoClicked) {
                view.markNavigation();view.state.selection={};
                view.state.manual = false;
            }
            for (const auto* ch : compareMatches) {
                ImGui::PushID(ch->account_name.c_str());ImGui::PushID(ch->name.c_str());
                const bool selected=view.matchesSelection(view.state.selection,*ch);
                const bool clicked = view.selectCharacterEntry("##compareCharacterEntry",
                    selected,ch->profession,ch->name,nullptr,ImGuiSelectableFlags_None,ch->account_name);
                if (clicked) {
                    view.markNavigation();view.state.selection=view.selectIdentity(*ch);
                    view.state.manual = false;
                    view.state.buildTab = -1;
                    view.state.equipmentTab = 0;
                }
                if (selected) ImGui::SetItemDefaultFocus();
                ImGui::PopID();ImGui::PopID();
            }
            ImGui::EndCombo();
        }else{ImGui::PushID(character->account_name.c_str());ImGui::PushID(character->name.c_str());AlterEgo::UI::EntityContext("##compare_character_actions",[&]{view.characterActions(character->name,character->account_name);});ImGui::PopID();ImGui::PopID();}
        view.drawCharacterEntry(previewDraw, previewMin,
            ImVec2(previewMin.x+previewWidth, previewMin.y+previewHeight),
            character->profession, character->name,
            view.state.selection.Empty() ? autoPrefix : nullptr, true);
        ImGui::TableNextColumn();
        const std::string chosenName = saved ?
            (view.state.manual ? "" : "Auto: ") +
                saved->name :
            "Choose a saved loadout";
        ImGui::SetNextItemWidth(-1.0f);
        if (view.beginSavedCombo("##savedBuildCompare",chosenName,saved?saved->profession:std::string{},
            saved?view.savedEliteIcon(*saved):0u)) {
            if (ImGui::Selectable("Auto-match for selected character", !view.state.manual)) {
                view.markNavigation();
                view.state.manual = false;
                view.state.savedId.clear();
            }
            for (const auto& b : builds) {
                if (b.profession != target->profession) continue;
                const bool selected = saved && b.id == saved->id;
                ImGui::PushID(b.id.c_str());
                const bool clicked=view.selectSavedEntry("##saved_loadout",selected,b.profession,b.name,
                    view.savedEliteIcon(b),ImGuiSelectableFlags_None,view.gameModeLabel(b.game_mode),true);
                AlterEgo::UI::EntityContext("##saved_compare_option",[&]{view.savedActions(b,character);});
                if (clicked) {
                    view.markNavigation();view.state.savedId = b.id;
                    view.state.manual = true;
                    saved = &b;
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }else if(saved){ImGui::PushID(saved->id.c_str());AlterEgo::UI::EntityContext("##saved_compare_context",[&]{view.savedActions(*saved,character);});ImGui::PopID();}
        ImGui::EndTable();
    }
    auto tabLabel = [](const AlterEgo::BuildTemplate& bt) {
        return bt.name.empty() ? ("Tab " + std::to_string(bt.tab)) : bt.name;
    };
    const bool activeBuildKnown=live&&(observedBuild>0?live->tab==observedBuild:
        live->is_active||(character->active_build_tab>0&&live->tab==character->active_build_tab));
    std::string currentTabLabel=live?(view.state.buildTab<0?
        (activeBuildKnown?"Active: ":"Active unverified; using ")+tabLabel(*live):tabLabel(*live)):
        observedBuild>0?"Active: Tab "+std::to_string(observedBuild)+" (not retrieved)":"Build unavailable";
    if(live&&(selectedBuild<0||Live::RuntimeHost::IsLiveBuildIndex(selectedBuild)))currentTabLabel+=" (Live)";
    // The equipment selector belongs to retrieved character data, not the
    // saved library. It remains available when the character has no matching
    // saved build or when a saved build contains no equipment snapshot.
    const int selectedEquipTab=currentEquip;
    auto equipmentTabName = [&](int tab) {
        const auto it = character->equipment_tab_names.find(tab);
        if (it != character->equipment_tab_names.end() && !it->second.empty())
            return it->second;
        return std::string("Tab ") + std::to_string(tab);
    };
    std::string equipmentLabel = equipmentTabName(selectedEquipTab);
    if (view.state.equipmentTab == 0)
        equipmentLabel = ((observedEquipment>0?observedEquipment==selectedEquipTab:
            character->active_equipment_tab>0&&character->active_equipment_tab==selectedEquipTab)?
            "Active: ":"Active unverified; using ")+equipmentLabel;
    namespace UI=AlterEgo::UI;
    // The existing character/Loadout controls remain independently usable.
    // Template overrides and matching policy move to a single native popup.
    const std::string summary="Build: "+currentTabLabel+"  |  Equipment: "+equipmentLabel+
        (view.state.exactItems?"  |  Exact items":"");
    ImGui::BeginGroup();
    const float width=std::max(1.f,ImGui::GetContentRegionAvail().x);
    const float icon=ImGui::GetFrameHeight(),gap=ImGui::GetStyle().ItemSpacing.x;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX()+std::max(1.f,width-icon-gap));
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(compareLabelColor,"%s",summary.c_str());
    ImGui::PopTextWrapPos();
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(),ImGui::GetWindowContentRegionMax().x-icon));
    if(UI::IconButton("##compare_options_button",UI::MenuIcon::Settings,"Comparison settings"))
        ImGui::OpenPopup("##compare_options");
    ImGui::EndGroup();
    if(ImGui::IsPopupOpen("##compare_options")){
        const float preferred=std::min(ImGui::GetFontSize()*36.f,
            std::max(1.f,ImGui::GetIO().DisplaySize.x-2.f*ImGui::GetStyle().DisplaySafeAreaPadding.x));
        ImGui::SetNextWindowSizeConstraints(ImVec2(preferred,0),ImVec2(preferred,FLT_MAX));
    }
    if (ImGui::BeginPopup("##compare_options")) {
        if (ImGui::BeginTable("##compareTabs", 2,
            ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoPadOuterX)) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextColored(compareLabelColor, "Build Tab");
            ImGui::TableNextColumn();
            ImGui::TextColored(compareLabelColor, "Equipment Tab");
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1.0f);
            if (AlterEgo::UI::BeginCombo("##compareBuildTab", currentTabLabel.c_str())) {
                if (ImGui::Selectable("Active (auto)##build", view.state.buildTab < 0)) {view.markNavigation();view.state.buildTab = -1;}
                for (int i = 0; i < (int)character->build_tabs.size(); ++i) {
                    const auto& bt = character->build_tabs[i];
                    std::string label = tabLabel(bt) + ((observedBuild>0?bt.tab==observedBuild:bt.is_active) ? " (active)" : "");
                    ImGui::PushID(bt.tab);
                    if (AlterEgo::UI::EntityOption(label.c_str(), i == view.state.buildTab,[&]{CopyNameMenuItem(bt.name,"Copy Name",true);AlterEgo::LibraryView::RenderLiveBuildLinkCopy(*character,bt);})) {view.markNavigation();view.state.buildTab = i;}
                    ImGui::PopID();
                }
                for(int index:Live::RuntimeHost::BrowsingBuildIndices(*character,liveEvidence)){
                    if(!Live::RuntimeHost::IsLiveBuildIndex(index))continue;
                    const int tab=Live::RuntimeHost::BuildTabForIndex(*character,index,observedBuild);
                    const std::string label="Tab "+std::to_string(tab)+" (Live)"+(tab==observedBuild?" (active)":"");
                    ImGui::PushID(tab);
                    if(ImGui::Selectable(label.c_str(),index==view.state.buildTab)){view.markNavigation();view.state.buildTab=index;}
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }else if(live&&selectedBuild>=0&&!Live::RuntimeHost::IsLiveBuildIndex(selectedBuild)){ImGui::PushID(character->account_name.c_str());ImGui::PushID(character->name.c_str());ImGui::PushID(live->tab);AlterEgo::UI::EntityContext("##compare_build_tab_actions",[&]{CopyNameMenuItem(live->name,"Copy Name",true);AlterEgo::LibraryView::RenderLiveBuildLinkCopy(*character,*live);});ImGui::PopID();ImGui::PopID();ImGui::PopID();}
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1.0f);
            if (AlterEgo::UI::BeginCombo("##compareEquipTab", equipmentLabel.c_str())) {
                if (ImGui::Selectable("Active (auto)##equipment", view.state.equipmentTab == 0)) {view.markNavigation();view.state.equipmentTab = 0;}
                for (int tab = 1; tab <= maxTab; ++tab) {
                    std::string name = equipmentTabName(tab);
                    if (tab == (observedEquipment>0?observedEquipment:character->active_equipment_tab)) name += " (active)";
                    ImGui::PushID(tab);
                    if (AlterEgo::UI::EntityOption(name.c_str(), tab == view.state.equipmentTab,[&]{CopyNameMenuItem(equipmentTabName(tab),"Copy Name",true);})) {view.markNavigation();view.state.equipmentTab = tab;}
                    ImGui::PopID();
                }
                ImGui::EndCombo();
            }else if(view.state.equipmentTab>0)NameOptionContext(equipmentTabName(view.state.equipmentTab));
            ImGui::EndTable();
        }
        if (saved && !saved->gear.empty()) {
            ImGui::Checkbox("Exact item IDs##compare", &view.state.exactItems);
            if (ImGui::IsItemHovered())
                AlterEgo::UI::Hint("Require identical item IDs instead of equivalent equipment stats.");
        }
        ImGui::EndPopup();
    }
    if (!saved) {
        if (builds.empty())
            ImGui::TextDisabled("No builds saved yet. Use Save on Characters to capture this build and equipment.");
        else
            ImGui::TextDisabled("No saved build matches %s. Choose one above or save a build for this character.",
                target->name.c_str());
        return;
    }
    ImGui::Spacing();
    AlterEgo::UI::BeginChild("##CompareResultScroll", ImVec2(0, 0), false);
    RenderSavedVsLiveComparison(*saved,view,visit,character,charRev,currentBuild,currentEquip,explicitBuild,explicitEquipment,liveEvidence);
    ImGui::EndChild();
}

}
