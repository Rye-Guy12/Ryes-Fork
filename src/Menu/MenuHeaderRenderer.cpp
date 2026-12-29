#include "MenuHeaderRenderer.h"

#include <format>
#include <imgui.h>

#include "Globals.h"
#include "I18n/I18n.h"
#include "Menu.h"
#include "MenuShortcuts.h"
#include "Plugin.h"
#include "ShaderCache.h"
#include "Util.h"
#include "Utils/Format.h"
#include "Utils/UI.h"

void MenuHeaderRenderer::RenderHeader(RyesForkTemplate::Section& section)
{
	auto* menu = globals::menu;
	auto* cache = globals::shaderCache;
	if (!menu || !cache)
		return;

	const RyesForkTemplate::Labels labels{ T("feature.category.lighting", "Lighting"),
		T("menu.ryes_fork.sky", "Sky"), T("menu.ryes_fork.world", "World"),
		T("menu.ryes_fork.post_processing", "Post Processing"), T("menu.ryes_fork.tools", "Tools"),
		T("menu.ryes_fork.experimental", "Experimental") };
	const bool showingOriginal = !cache->IsEnabled();
	bool compare = showingOriginal;
	if (RyesForkTemplate::Header(section, Plugin::DISPLAY_NAME.data(), labels, T("menu.ryes_fork.commands", "Menu commands"),
			T("menu.ryes_fork.compare", "Compare"), compare, Util::GetUIScale()))
		ImGui::OpenPopup("##RyesForkCommands");
	if (compare != showingOriginal)
		cache->SetEnabled(!compare);

	if (ImGui::BeginPopup("##RyesForkCommands")) {
		const auto title = std::format("{} {}", Plugin::DISPLAY_NAME, Util::GetFormattedVersion(Plugin::VERSION));
		ImGui::TextDisabled("%s", title.c_str());
		if (ImGui::MenuItem(T("menu.ryes_fork.all", "All features")))
			section = RyesForkTemplate::Section::Library;
		ImGui::Separator();
		if (menu->HasUnsavedChanges())
			ImGui::TextDisabled("%s", T("menu.unsaved_changes", "Unsaved changes"));
		const auto saveHint = MenuShortcuts::GetHint(menu->GetShortcuts(), MenuShortcuts::Ids::kSave);
		if (ImGui::MenuItem(T("menu.save_settings", "Save Settings"), saveHint.c_str()))
			menu->SaveSettings();
		if (ImGui::MenuItem(T("menu.revert_settings", "Revert")))
			Util::RequestRestoreSavedSettingsConfirmation();
		if (ImGui::MenuItem(T("menu.clear_shader_cache", "Clear Shader Cache")))
			Util::RequestClearShaderCacheConfirmation();
		ImGui::Separator();
		if (ImGui::MenuItem(T("menu.ryes_fork.side", "Side panel"), nullptr, menu->IsSidePanelLayout()))
			menu->SetSidePanelLayout(!menu->IsSidePanelLayout());
		if (ImGui::MenuItem(T("menu.ryes_fork.hide", "Hide menu"), "Esc"))
			menu->Close();
		ImGui::EndPopup();
	}
}
