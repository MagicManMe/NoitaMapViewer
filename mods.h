#pragma once
// Phase 2: auto-discovery of modded materials. Reads Noita's mod_config.xml for
// enabled mods (in load order), locates each on disk (local mods/ or the Steam
// workshop), scans its init.lua for ModMaterialsFileAdd(...) calls, and feeds
// those XML files through the same ParseMaterialsXml pipeline as vanilla.
#include "file_access.h"
#include "materials.h"
#include "wak.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

struct ModEntry {
	std::string name;
	std::string workshop_id;
	bool enabled;
};

// Parse mod_config.xml. Document order is load order; that order is preserved.
std::vector<ModEntry> ParseModConfig(std::string_view xml) {
	std::vector<ModEntry> out;
	for (size_t pos = 0; (pos = xml.find("<Mod ", pos)) != std::string_view::npos;) {
		size_t end = xml.find('>', pos);
		if (end == std::string_view::npos)
			break;
		std::string_view tag = xml.substr(pos, end - pos);
		ModEntry e;
		e.name = std::string(xml_attr(tag, "name"));
		e.workshop_id = std::string(xml_attr(tag, "workshop_item_id"));
		e.enabled = xml_attr(tag, "enabled") == "1";
		if (!e.name.empty())
			out.emplace_back(std::move(e));
		pos = end + 1;
	}
	return out;
}

// Extract the string argument of each ModMaterialsFileAdd("...") call, skipping
// any occurrence whose line is Lua-commented (-- before the call).
std::vector<std::string> ScanModMaterialsFileAdd(std::string_view lua) {
	std::vector<std::string> out;
	constexpr std::string_view key = "ModMaterialsFileAdd";
	for (size_t pos = 0; (pos = lua.find(key, pos)) != std::string_view::npos; pos += key.size()) {
		size_t ls = lua.rfind('\n', pos);
		ls = ls == std::string_view::npos ? 0 : ls + 1;
		if (lua.substr(ls, pos - ls).find("--") != std::string_view::npos)
			continue; // commented out
		size_t paren = lua.find(')', pos);
		size_t q1 = lua.find('"', pos);
		if (q1 == std::string_view::npos || (paren != std::string_view::npos && q1 > paren))
			continue;
		size_t q2 = lua.find('"', q1 + 1);
		if (q2 == std::string_view::npos)
			continue;
		out.emplace_back(lua.substr(q1 + 1, q2 - q1 - 1));
	}
	return out;
}

// Locate a mod's folder on disk: a local install under <gameRoot>/mods/<name>,
// else the Steam workshop copy under steamapps/workshop/content/881100/<id>.
inline std::filesystem::path ResolveModFolder(const ModEntry& mod) {
	namespace fs = std::filesystem;
	fs::path local = gameRoot / "mods" / mod.name;
	if (fs::exists(local / "mod.xml"))
		return local;
	if (!mod.workshop_id.empty() && mod.workshop_id != "0") {
		// <library>/steamapps/common/Noita -> <library>/steamapps/workshop/...
		fs::path workshop =
			gameRoot.parent_path().parent_path() / "workshop" / "content" / "881100" / mod.workshop_id;
		if (fs::exists(workshop / "mod.xml"))
			return workshop;
	}
	return {};
}

// Load materials from every enabled mod, in load order. Registers a virtual-path
// redirect (mods/<name>/ -> real folder) so the mod's textures resolve too.
void LoadModMaterials(const std::filesystem::path& mod_config_path) {
	namespace fs = std::filesystem;
	if (!fs::exists(mod_config_path)) {
		printf("mod_config.xml not found at %s - skipping modded materials.\n", mod_config_path.string().c_str());
		return;
	}
	std::string cfg = read_file(mod_config_path.string().c_str());
	for (const ModEntry& mod : ParseModConfig(cfg)) {
		if (!mod.enabled)
			continue;
		fs::path folder = ResolveModFolder(mod);
		if (folder.empty()) {
			printf("enabled mod '%s' folder not found on disk - skipping.\n", mod.name.c_str());
			continue;
		}
		// Make mods/<name>/... resolve to this mod's real files (textures, etc).
		modRedirects.emplace_back("mods/" + mod.name + "/", folder);

		fs::path init = folder / "init.lua";
		if (!fs::exists(init))
			continue;
		std::string lua = read_file(init.string().c_str());
		for (const std::string& mat_file : ScanModMaterialsFileAdd(lua)) {
			std::string& xml = get_file(mat_file); // resolved via the redirect above
			if (xml.empty()) {
				printf("  %s: material file not found: %s\n", mod.name.c_str(), mat_file.c_str());
				continue;
			}
			printf("  %s: loading materials from %s\n", mod.name.c_str(), mat_file.c_str());
			ParseMaterialsXml(xml);
		}
	}
}
