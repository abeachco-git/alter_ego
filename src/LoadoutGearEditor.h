#pragma once
namespace AlterEgo {struct SavedBuild;}
namespace AlterEgo::LibraryView {
// Uses the existing parent and nested equipment draft, not another editor owner.
void RenderGearCustomizeDialog();
void RenderBuildGearPanel(SavedBuild& build,bool editable);
}
