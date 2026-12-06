# UI component reference

This is the discoverable source of truth for developers and coding agents. Start with the helper table; read only the relevant domain section before editing. Preserve the current visuals and behavior: reuse is the goal, not blindly restyling every widget.

## Start here: adding or changing a control

Find the existing equivalent control and follow its caller into the shared helper. Use the semantic button role and existing sizing, palette, focus, disabled-state, and ID conventions. A button change should not duplicate an action handler or alter persistence or network admission.

| Work | Reference |
| --- | --- |
| Ordinary button, dropdown, search, filter, menu, footer | [Canonical control inventory](#canonical-control-inventory), [search and filters](#search-and-filter-conventions) |
| Loadouts, Components, equipment, forms, Save/Cancel | [Library and editors](ui-library.md) |
| Inventory, Skins, Shopping, special browsing layouts | [Inventory and Skins](ui-inventory-skins.md) |
| Character row, identity menu, Expected Loadout, Nexus shortcut | [Character and Nexus](ui-character.md) |
| Item, skill, upgrade and equipment tooltip | [Tooltip presentation](ui-tooltips.md) |
| Regression coverage | [Regression index](regression-testing.md), especially `presentation.selector_context` |

Search `src/UIControls.h` and `src/UIControls.cpp` first for reusable primitives; `src/AddonShared.h` and `src/SharedPresentation.cpp` for app-wide wrappers. Keep domain-specific actions in the owner (see the inventory below). Add a new helper only when the existing vocabulary cannot express the behavior; review equivalent consumers.

## Intrinsic content measurement

Use `UI::MeasurementCache<Value>` (`UIContentMeasurement.h`) and `UI::CurrentMeasurementKey(contentRevision)` (`UIContentMeasurementImGui.h`) for repeated intrinsic text/column/card measurement of stable content. Store the cache with its presentation projection; replace/reset on changed content or supply its revision. The key samples effective font/context/glyph/atlas identity, font size, framebuffer scale and relevant spacing. Never retain host font ownership or unbounded global text caches. Keep actual available width, wrapping, clipping, column count, scroll fallback, hit testing and drawing live; wrapped measurements require an explicit width-dependent content key or separate calculation.

Statistics uses this helper for its sortable character, capacity, profession and crafting tables and account metric widths. Reuse only where repeated measurements are demonstrated. Clears and Vault already share `SectionLayout` and `CompletionTheme`; their compact card layouts and live countdown/progress behavior are approved as-is. The owner approved intrinsic measurement reuse for both completion pages. `UI::TextMeasurementCache` and `UI::MeasureIntrinsicText` build on the same measurement key, caching only exact unwrapped text sizes with a bounded 512-entry render-thread owner. Actual text (including progress, rewards, names, and dates) is the content key; changed text obtains its correct measurement immediately, while unchanged strings may reuse identical metrics across refreshes. Clear this cache on entering, leaving or hiding either completion page. Font/context/atlas/scale changes invalidate it. Padding and spacing, visibility, completion state, modifiers, wrapping, packing, ellipsis and countdowns are evaluated live; do not cache card geometry or data snapshots. Vault passes the measured tag/pill/progress sizes directly to its row renderer.

## Refresh footer diagnostics

Every main refresh footer uses `RefreshUI::Row` with distinct refresh activity and retained-data freshness indicators. Use `RefreshStatus::ActivityLabel`, `FreshnessLabel`, `DisplayRow`, `ScopeRow`, `GroupRow` and the synchronous `RefreshUI::LazyRows::From` provider for compact page-specific freshness rows. Confirmed retrieval ages and coverage remain independent of pending work, retries and failures. Use relative ages, aligned values and warning colors for exceptions; group large collections rather than enumerating individuals. Size the two columns from their widest visible label and value in the current font, with a consistent gap and the existing screen-aware wrapping ceiling; do not force a fixed tooltip width. Hover the left indicator for activity rows and at most one bounded exceptional reason (`LazyDetail`); hover the right for freshness rows only. Do not append a shared diagnostic transcript, exact timestamps or repeated per-scope eligibility. Providers evaluate only on their respective hover, never during ordinary rendering. Right-click is reserved for actions; keep the existing Refresh/ellipsis action menus and do not open diagnostic popups from informational text. The activity tooltip shows automatic policy, active/queued counts, exceptions and at most the earliest ordinary eligibility when appropriate; eligibility is not a guaranteed refresh time. Never show a per-dataset countdown in the normal freshness tooltip. No API/SQL requests from presentation providers. Keep request admission, reset/period policy, automatic demand, disabled reasons and live state unchanged; retain the Statistics sample cache. Do not infer a timestamp or complete retrieval from missing evidence.

## Window appearance and contrast

Nexus Appearance > Window Transparency is an additional 0–80% background transparency, default 0% (existing theme). Persist `window_transparency` in the Settings database on slider release or reset; bound loaded values. Ordinary main, browsing and tracker windows and child panels use `UI::BeginWindow` / `UI::BeginChild`, scaling their current theme background alpha only. Native popups, modals, tooltip windows and their child panels retain current theme opacity. `UI::BackgroundRole::Editor` retains original theme opacity for Save to Library, Save Fashion and Gear Customize, including descendant child panels. Do not change global style alpha, controls, text, artwork, title bars, input behavior or the host style. New ordinary window/child consumers use these same helpers.

`UI::BackgroundRole::Protected` limits additional transparency of a selected critical window to at least 82% effective background opacity, capped at its original theme opacity. `UI::DrawProtectedBackground` composites a local backing over an ordinary window with the same policy, without changing layout or hit targets. The shared `RefreshUI::Row` uses one native same-line baseline centered to the action button height for both status and timestamp. It uses this backing and `UI::ReadableMetadataColor` for neutral status and timestamps only; semantic status colors and disabled controls remain unchanged. The Build Detected toast uses the protected window role. At 0% the original visuals are unchanged. Achievement tracker, ordinary browsing panels and completion cards remain ordinary or retain their existing custom backgrounds; popups/modal/tooltips remain excluded. Avoid blanket protection of ordinary content.

## Canonical control inventory

| Need | Canonical entry point | Source |
|---|---|---|
| Ordinary window and child background | UI::BeginWindow / UI::BeginChild | UIControls.h |
| Protected window/region and neutral metadata | UI::BackgroundRole::Protected / UI::DrawProtectedBackground / UI::ReadableMetadataColor | UIControls.h |
| Standard action | RenderActionButton(label, size) | AddonShared.h → SharedPresentation.cpp → UIControls.h |
| Primary gold action | RenderGoldButton | AddonShared.h |
| Filter or toggle chip | RenderChipButton | AddonShared.h |
| Compact / destructive action | UI::Button(label, size, ButtonRole::Compact / Destructive), UI::SmallButton | UIControls.h |
| Destructive context menu | UI::DestructiveMenuItem | UIControls.h |
| Iconized context actions and object sections | UI::MenuAction / UI::BeginActionMenu / UI::MenuSection / UI::MenuSectionHeading | UIControls.h |
| Available/disabled header actions | UI::AvailableActionButton | UIControls.h |
| Save / Cancel or confirm / cancel footer | UI::SaveCancel / UI::ConfirmCancel / UI::ActionFooter / UI::BeginConfirmationModal / UI::ActionFooterReserve | UIControls.h/.cpp (caller owns commit and validation) |
| Search and filter controls | UI::SearchField / UI::SearchToolbar / UI::FilterChoice / UI::MultiFilterChoice / UI::RenderFilterChips | UIControls.h/.cpp |
| Name-only Rename / Duplicate | UI::NameActionDraft / UI::RenderNameAction | UIControls.h |
| Saved loadout commands | ExecuteSavedLoadoutAction; RenderSavedLoadoutClipboardActions; SavedLoadoutSelectorActions; RenderBuildShareMenuItems | LibraryView.cpp (header, row and selector share domain handlers) |
| Compact character identity actions | RenderCharacterIdentityMenuActions / RenderCharacterLoadMenu | AddonShared.h / dllmain.cpp |
| Gear entity copy groups | EntityMenuCore.h / RenderGearEntityMenu / RenderSavedGearEntityMenu | ItemPresentation.cpp, shared component adapters |
| Fashion clipboard actions and Wiki search | RenderFashionClipboardActions / ReferenceWikiSearchAction | FashionUI.cpp / AddonShared.h |
| Optional native game preview | UI::NativePreviewMenuAction / UI::NativePreviewButton / CanPreviewInGame / PieUI_PreviewChatLink | UIControls.h / dllmain.cpp / FashionUI.cpp |
| Gear catalog entry | UI::CatalogMatches, CatalogCard, CatalogOption; RenderWeaponTypeChoices | UIControls.h / LibraryEditorPresentation.cpp (full gear editor and standalone component dropdowns share filtering and descriptions) |
| Native dropdown | UI::BeginCombo(id, preview, flags, width), UI::Combo | UIControls.h |
| Gold dropdown | RenderThemedCombo or UI::BeginCombo with ComboRole::Gold | UIControls.h |
| Dropdown option | UI::SelectableOption (standard selection/focus); custom drawing allowed | UIControls.h |
| Single-line text / search | UI::InputText / InputTextWithHint | UIControls.h |
| Multiline text | UI::InputTextMultiline | UIControls.h |
| Active character/template marker | UI::ActiveIndicator | UIControls.h |
| Tooltip title/body, destructive/warning/difference colors | UI::TooltipText and named palette values | UIControls.h |
| Section header (equipment/detail) | RenderSectionHeader | AddonShared.h |
| Completion/group heading, checkmark, progress | CompletionTheme::SectionHeading, CenteredSectionToggle, DrawCompleteMark, RenderPartialProgress | CompletionTheme.h |
| Custom group and compact inline disclosure | UI::DrawDisclosureChevron, UI::DisclosureToggle, UI::DisclosureHeading | UIControls.h |
| Empty state and spinner | RenderEmptyCard / RenderSpinner | AddonShared.h |
| Build and equipment template strip | RenderChipStrip | CharacterDetailView.cpp |
| Character/profession text | RenderProfessionCharacterName / DrawProfessionCharacterName, GetProfessionColor | LibraryEditorPresentation.cpp |
| Skill icons and bars | RenderSkillIcon / RenderEditableSkillIcon → RenderSkillIconCore; RenderSkillBarPreview / RenderSkillEditorSlot | LibraryEditorPresentation.cpp |
| Trait icons | RenderTraitIcon (read-only/editable) | LibraryEditorPresentation.cpp |
| Infusion section / totals | RenderInfusionsHeader (shared RenderSectionHeader), RenderInfusionTotals | InfusionTotalsView.cpp |
| Refresh footer | RefreshUI::Row / RefreshUI::LazyDetail; UI::Button / UI::ActionButtonHeight | RefreshUI.h (standard button styling; both Refresh and optional ellipsis honor availability and explain disabled states; optional ellipsis anchor for popup placement) |
| Gear summaries / ordering | Composable::Presentation::GearSlotSummary / SortedGearSlots | ComposableGearPresentation.h |
| Equipment catalogs | RUNE_LIST / SIGIL_LIST / RELIC_LIST, GetSortedStatCombos | LibraryEditorPresentation.cpp; reused by LibraryView and ComposableView |
| Library editor sessions | LibraryDraft / ComposableView typed entry points | LibraryDraft.cpp / LibraryView.cpp / ComposableView.cpp |
| Inventory projection and view modes | InventorySource / Inventory view / InventorySearchKey | NativeAccounts.cpp / InventorySource.h / InventoryView.cpp / InventorySearchCore.h |

All paths are relative to src/. UI:: is AlterEgo::UI. AddonShared.h includes UIControls.h. Use a semantic role, not arbitrary colors. Existing dense widgets may intentionally retain their compact height.

## Example
```cpp
if (RenderActionButton("Edit##item")) StartEdit();
if (AlterEgo::UI::BeginCombo("##choice", current.c_str())) {
    for (const auto& option : options) {
        ImGui::PushID(option.id.c_str());
        if (AlterEgo::UI::SelectableOption(option.name.c_str(), option.id == selected))
            selected = option.id;
        ImGui::PopID();
    }
    ImGui::EndCombo();
}
AlterEgo::UI::InputTextWithHint("##search", "Search...", searchString);
if (AlterEgo::UI::Button("Delete##item", ImVec2(0,0),
                        AlterEgo::UI::ButtonRole::Destructive)) OpenConfirmation();
```

Use stable IDs (not a display name or mutable row index when a persistent ID exists). Keep actions separate from display, and invoke the same domain action from header and context menu. Defer destructive changes until safe to mutate the collection.

## Intentional exceptions and conventions
- Use standard refresh button appearance and layout through UI::Button / RenderActionButton and UI::ActionButtonHeight. Preserve the existing disabled state, click handlers, request execution, scheduling, timeouts, retries, caching and page-specific state. Do not consolidate request logic without explicit approval.
- The existing custom Cut/Copy/Paste/Select All menu lives in lib/imgui/imgui_widgets.cpp InputTextEx and inherits the active GW2 theme (popup background, hover/active colors, padding and typography). Preserve the theme and existing native text selection, UTF-8 filtering and callbacks. Test clipboard in game; do not add a wrapper popup or change ImGui version.
- Custom draw-list cards, roster rows, raid encounter chips, drag targets, and selected/active markers can have different geometry. Reuse palette and meaningful primitives; don't replace specialized rendering solely to remove raw calls.
- Character roster rows use `MeasureCharacterRoster` (`CharacterRosterLayout.h`) to center the complete visible content block in the selectable bounds in compact and expanded modes. Name, level, profession artwork, active marker and refresh spinner share the header center; additional status/metadata lines start below the header. Preserve the single selectable and its context/drag actions, existing row density and font-scale accommodation. `selector_context` covers layout arithmetic; live verify selected and unselected entries with/without match and warning lines, optional metadata and different font sizes.
- Equipment and independent component editing still have different storage and commit paths; shared catalogs and presentation helpers are the starting point. Further consolidation must preserve slot count, unknown vs absent metadata, exact IDs, copy-on-write and shared-component semantics. Do not claim all editor behavior is unified.
- Saved loadout header and context menu share ExecuteSavedLoadoutAction and RenderBuildShareMenuItems. The developer-only `BuildRelay::Enabled` flag in `src/BuildRelayPolicy.h` controls legacy one-time-code sharing, import guidance and relay dialogs; never add a separate GUI flag. Library row and header actions use their record-specific handlers (ExecuteSavedLoadoutAction, RunComponentAction, RunEquipmentSetAction, RunFashionAction). Keep specialized domain logic and caller-owned commits separate.
- Validate at different fonts and window widths, ensure popup focus and right-click work, and verify DLL compilation/artifact for the exact commit.

## Search and filter conventions
- Search, filters, chips and sorting stay in the fixed header of their owning pane. Only results scroll. Use `UI::BeginAnchoredListPane` / `UI::BeginAnchoredListResults` for split browsing panes; existing independent scrolling result tables/children are equivalent. Preserve splitters, result reveal and context actions. Bounded picker lists use the same principle.
- `UI::SearchField(id, hint, query)` supports fixed char arrays and std::string; themed input, stable ID, clear-query button and width-aware layout. Use it in plain lists and searchable pickers, not ordinary edit fields.
- `UI::SearchToolbar(id, hint, query, collectFilters, drawFilters, resetFilters, optionalActionLabel, optionalActionClicked)` is the canonical compact toolbar for lists with filters. `collectFilters` returns `UI::FilterChips`: each active chip has a stable ID, display label and a remove callback that clears only that filter. A required default scope may have an empty callback, is shown as context, and is not counted. Count and chips derive from the same state. Chips wrap at narrow widths and each has a visible x; Clear all resets filters only. Search x clears query only. Popup body and reset callback are caller-owned; the shared immediate-apply footer provides Reset filters (left, disabled if no active filters) and Close (right, always enabled), with display-bounded wrapping. Close does not reset, roll back, save a draft or change search text. Reset keeps the popup open; optional action returns a click, never executes a request itself.
- `UI::FilterChoice` provides consistent enum and string choices. Use specific descriptive filter labels and sensible default values. Only expose relevant controls, show active values, and retain existing persisted options, sort, and selection behavior. A required category or view preference can be displayed as context without pretending to be a search match.
- Characters use SearchField (sort is separate); global Achievements uses SearchToolbar with contextual filters (category-scoped completion visibility is separate); Characters keeps search anchored even for roster-only names. Character search matches name, profession, race, crafting discipline and positively identified cached active elite specialization only; missing metadata is not inferred. Loadouts, Fashion, Components, Skinventory Browser and Shopping use SearchToolbar. Gear stat/upgrade and component picker searches use SearchField. No raw per-page search input rendering; preserve ImGui clipboard context menu. Use `SearchCore.h` for prepared case-insensitive token AND matching, optional bounded one-edit typo tolerance for longer ASCII tokens, and exact numeric catalog IDs distinct from label text. Preserve UTF-8 bytes, domain-owned searchable fields, and existing browse/search thresholds; Inventory selection remains while the typed identity matches. Loadouts include cached profession/specialization names; query preparation and matching do not initiate dataset requests or change refresh lifecycles.

- Optional toolbar actions use standard action-button height; the adjacent search and filter controls align to that height without changing popup styling. Never make a refresh button an exception to shared button styling.

- Individual filter removal must preserve other compatible filters, search text, sorting and view settings. Skinventory Shopping marks only its local filter results dirty; no price refresh. The Browser ownership chip resets to All without changing list/grid. Component kind chips remove only that kind; an empty set means all categories. Preserve compatible selection. Keep both Skinventory views and all other filter toolbars in sync through `RenderFilterChips`.

## Vault location actions

Right-click an eligible objective row or its helper strip to copy the current first suggested location's exact chat link. Right-click a suggested destination (including its guidance text) for that destination's exact link. Keep the original left-click hint/chevron and direct copy actions; unlinked destinations have no copy action. Use the same injected host clipboard/alert action and shared menu icon; copy a location chat link rather than promising every link is a teleport waypoint. Preserve period/objective and destination identity across live sorting; do not initiate acquisition.

## Collection disclosure actions

Right-click only: results counts (where present) and empty collection space expose Expand All / Collapse All; group headings expose Expand Group / Collapse Group, recursively for that branch. Append to existing heading menus with a separator; preserve entity actions, left-click, dragging and hover. Use UI::ExpansionActions, ExpansionItemContext and ExpansionWindowContext with GroupBrowse::SetExpanded / SetBranch / SetTree for persisted group states; native tree/header owners retain ImGui storage and Statistics retains its bitmask. Apply only to the filtered projection and pane. Inventory physical navigation and selected storage sections are independent; storage destinations are not disclosures. Inventory Groups, Skins Groups, Loadouts, Components, Statistics, Achievement category navigation and Compare component sections participate. Search-forced expansion is unchanged (actions disabled while text search forces branches open); filters and selection are preserved. List/Grid, achievement details/tracker, Clears/Vault, Settings and editors are excluded. No new buttons, icons, dropdown entries, or direct acquisition requests.

## Canonical-control guardrails

- Preserve dropdown active/auto semantics and keyboard navigation; always pair a successful BeginCombo with EndCombo.
- Use existing profession/rarity helpers and named palette/indicator primitives instead of new per-tab colors or size constants. Use RenderGoldButton, RenderChipButton and the shared button roles according to their established meanings.
- Full Loadout and standalone Component editors share EquipmentLayout section geometry and RenderBuildGearSlot card presentation (native component callbacks never target the aggregate draft), stat and upgrade catalog choices, typed equipment field clipboard and compatible copy/clear primitives. Weapon type and exact-item identity fields share cards, typed field clipboard, and owner-specific mutations. Exact item entry verifies cached slot/weapon/weight metadata and explicitly fetches a missing candidate only on user action; incompatible or unresolved candidates cannot apply. Clear exact identity leaves stats and sockets unchanged. Both editors render common wrapped field cards, cached item artwork and selected-item stat/upgrade details. Single-position sigil group actions change only the corresponding position; when the standalone component has no physical weapon evidence, bulk second-position copy requires an existing recorded second position. Weapon changes retain existing owner-specific displacement rules. Exact-slot JSON copy stays same-category/same-position; configuration paste never overwrites unrelated imported fields. Unknown physical capacity does not justify filling hypothetical sockets. Keep commit paths appropriate to the underlying data.
- Aquatic is an optional first-class equipment component containing underwater headgear and both weapon positions, including per-slot upgrades. Preserve exact Loadout projections and terrestrial component IDs. For supported migration and incompatible pre-freeze schemas, follow [storage](storage.md) and [Library](library.md). Mixed partial Equipment Sets retain combined aquatic configuration directly on their Loadouts. Bulk armor/weapon/infusion operations include compatible configured aquatic slots without creating missing aquatic slots. Legacy aliases remain exact.
- Loadout and standalone Skills use the same field-scoped native skill picker and utility swap operation. Characters, Loadout view/edit and standalone Base Build preview/edit use the canonical RenderSpecializationGrid, with shared specialization selection and trait actions; narrow windows use compact tier rows. Base Build uses the same profession-colored controls as Skills with a verified elite emblem and label when the trait lines establish one; the canonical row renderer supports a fixed embedded icon override, and names avoid a repeated qualification prefix. Automatic names use [Elite] First, Second or [Profession] with all recorded lines and the existing collision suffix. Protocol weapon identifiers remain stored but are not exposed as normal editing controls; independent Pets and Legends components and Loadout editors share profession-specific pair controls. Both environments have independent pairs; cached pet/legend eligibility by environment is not verified. Clear and selection affect only the selected terrestrial/aquatic bar; Cancel closes the field-scoped popup without a mutation. Both editors use non-collapsible skill sections and the same gold/orange header as equipment. Preserve missing imported fields on inspection and the existing profession/spec context. Individual cached skill NoUnderwater evidence may restrict new aquatic skill choices; missing flags remain unknown. Do not infer whole-companion underwater eligibility.
- All skin surfaces use RenderSkinContextMenu. The selected Commerce candidate is derived from complete exact-item observations and available sell listings, never rarity; missing candidate coverage is unknown, and the oldest candidate determines freshness. Copy the actual priced item's name for Trading Post search.
- Every active contextual filter must have a stable removable UI::FilterChip with its own reset callback, except required default context. Clear all preserves search text; search x preserves filters. Both Skinventory views use the shared toolbar and chips. Preserve sorting and compatible selections; changing filters does not refresh prices or make API requests.
- When a shared control changes, update this guide and migrate affected callers where the scope allows. Preserve established appearance unless a redesign is requested.

### Achievement presentation

Browser, search results, pinned browser list and tracker share the achievement header in `AchievementView.cpp`: completion theme, disclosure, AP/count badges, partial progress, tooltip and pin action. Tracker retains its compact height and independent expansion preferences. Headers, filters, category totals, objectives and tiers share `ResolvedAchievementProgress` and `AchievementPresentationCore.h`. Missing rows in a verified full-account snapshot mean unstarted (zero), while missing fields in a present row or unavailable snapshots remain unknown. Count-only achievements show interchangeable aggregate marks, never invented named objective identities. Single-tier achievements omit redundant tier lists; only verified completion of a fixed all-objective achievement justifies inferring omitted bits. Completed subset objectives without individual evidence remain unknown; recurring/repeatable cycles do not inherit inferred completion. Completed tiers and browser objective groups use the canonical disclosure heading; incomplete and unknown objectives remain visible, completed details remain inspectable. The shared objective renderer preserves artwork, stock, navigation and entity actions; the compact tracker retains its completed-step preference. Public item rewards and item objectives in expanded browser/search/pinned entries and the compact tracker collect only visible missing exact item IDs via `VisibleItemDemand` and submit a deduplicated batch per rendered surface through `GW2API::FetchMissingItemDetailsAsync`. The shared metadata owner handles policy, retries, persistence and publication; cached items do not trigger age revalidation from this path. Hidden objectives, collapsed entries and non-item identities do not generate item demand. No progress data or acquisition policy changes.

### Page and child-tab entry

Achievement tree ordering, visibility and category membership use `AchievementBrowserProjection.h` with immutable group, catalog and account-progress publications, visit/filter/event inputs and stable identities. Native tree nodes, expandable entries, pins and scroll/reveal are unchanged. Equipment Set preparation uses `ComponentBrowse::EquipmentSetProjection` keyed by the existing composable snapshot's actual renewal generation, caching ordered set indices, search matches and direct Loadout usage without retaining JSON pointers.

Loadout and Component browse use `ComponentBrowse::Preparation`, `PrepareLoadouts` and `PrepareComponents` (`ComponentBrowseCore.h`), caching ordered group membership and visible identities, not source pointers. Loadouts qualify by visit, Library revision, filters, search and specialization-name publication (only while searching); Components qualify by actual composable snapshot generation, search, type/unused filters and sort. Preserve existing draw and reorder paths.

Fashion browse uses `FashionBrowseCore.h` and the current `Fashion::Library` publication revision, visit, search and armor-weight filter; character-name search additionally qualifies against the account owner's current immutable publication. A weak ownership token prevents retaining obsolete inventory/account data. Existing identity resolution and row actions remain canonical.

For collection optimizations, preserve existing row IDs, interaction geometry, drag sources and targets, reordering, scrolling, reveal, context menus and acquisition behavior. Prefer cached preparation over risky clipping. Discuss any observable interaction or visual change with the owner before implementation; do not rewrite specialized row bodies for uniformity. Inventory's filtered aggregate compares typed effective controls and qualified character addresses, its immutable source publication and visit, retaining the existing freshness time bucket. No JSON cache-key serialization is needed.

**Collection coverage and clipping policy.** Ordinary collections should avoid unnecessary preparation, but identical clipping is not a requirement. Loadouts, Components, Equipment Sets and Fashion retain their native interaction paths; Characters retains its cached display ordering and full variable-height drag geometry. Inventory retains its grouped/physical projection and reveal logic; Achievements retains the variable-height expandable entries and tree/pin interactions. Skins retains its existing clipper; Compare retains comparison/source caches; Statistics retains visit-scoped preparation and intrinsic measurement caching. Vault and Clears retain bounded intrinsic measurement caching and live packing/countdown/progress. Their short collections, and remaining low-cost search/section preparation elsewhere, do not justify speculative changes. Revisit only for measured need and qualify drag/drop, stable IDs, keyboard navigation, scrolling, selection and reveal before changing submission of rows.

Use `Navigation::VisiblePageVisit` from `src/NavigationHistory.h` for actual visibility transitions, not the saved selected-tab ID. Follow [visible page visits](runtime-lifecycle.md#visible-page-visits) for projection renewal and freshness demand. Keep UI preferences and drafts intact; do not introduce per-view ad hoc reopening detectors.
