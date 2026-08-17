// Standalone test for the material XML parser + inheritance resolution.
// Runs against the real Apotheosis fixtures in testdata/ and needs no data.wak
// (parsing and inheritance never touch textures). Run from the project root:
//   mat_parse_test [custom_materials.xml] [secret_materials.xml]
#include "materials.h"
#include "mods.h"

#include <fstream>
#include <sstream>

static int failures = 0;
#define CHECK(cond, msg)                                                                                                \
	do {                                                                                                               \
		if (cond)                                                                                                      \
			printf("  ok  : %s\n", msg);                                                                              \
		else {                                                                                                         \
			printf("  FAIL: %s\n", msg);                                                                              \
			failures++;                                                                                                \
		}                                                                                                              \
	} while (0)

static std::string slurp(const char* p) {
	std::ifstream f(p, std::ios::binary);
	if (!f) {
		fprintf(stderr, "cannot open fixture: %s\n", p);
		exit(2);
	}
	std::stringstream ss;
	ss << f.rdbuf();
	return ss.str();
}

static void seedParent(const char* name, const char* tex, uint32_t color) {
	Material m{};
	m.name = name;
	m.has_graphics = true;
	m.texture_path = tex ? tex : "";
	m.color = color;
	allMaterials.emplace_back(std::move(m));
}

int main(int argc, char** argv) {
	const char* customPath =
		argc > 1 ? argv[1] : "testdata/mods/Apotheosis/files/scripts/materials/custom_materials.xml";
	const char* secretPath =
		argc > 2 ? argv[2] : "testdata/mods/Apotheosis/files/scripts/materials/secret_materials.xml";

	// Stand in for MISSING_RESOURCE (index 0) and the vanilla parents Apotheosis
	// inherits from — normally loaded from the wak, seeded here so resolution works.
	Material miss{};
	miss.name = "MISSING_RESOURCE";
	miss.has_graphics = true;
	allMaterials.emplace_back(std::move(miss));
	seedParent("meat", "data/materials_gfx/meat.png", 0xff112233);
	seedParent("meat_slime", "data/materials_gfx/meat_slime.png", 0xff445566);

	size_t before = allMaterials.size();
	ParseMaterialsXml(slurp(customPath));
	size_t parsedCustom = allMaterials.size() - before;
	printf("Parsed %zu materials from custom_materials.xml\n", parsedCustom);
	CHECK(parsedCustom == 119, "119 CellData/CellDataChild parsed from custom_materials.xml");

	ParseMaterialsXml(slurp(secretPath));

	ResolveInheritance();

	// 1. CellDataChild with NO graphics inherits its vanilla parent's texture.
	Material* rage = FindMaterialPtr("apotheosis_meat_rage");
	CHECK(rage && rage->parent == "meat", "apotheosis_meat_rage._parent == meat");
	CHECK(rage && rage->texture_path == "data/materials_gfx/meat.png", "apotheosis_meat_rage inherits meat texture");

	// 2. CellDataChild WITH its own graphics keeps them (no inheritance).
	Material* worm = FindMaterialPtr("apotheosis_meat_worm_strong");
	CHECK(worm && worm->texture_path == "data/materials_gfx/wormmeat.png", "worm_strong keeps its own texture");
	CHECK(worm && worm->color == 0xffebcd00u, "worm_strong keeps its own graphics color");

	// 3. Root CellData with a mod-local texture path (needs the disk fallback at load).
	Material* rock = FindMaterialPtr("apotheosis_meat_water_lukki_rock");
	CHECK(rock && rock->texture_path == "mods/Apotheosis/files/materials_gfx/sunken_rock.png",
		"sunken rock keeps mod-local texture path");
	CHECK(rock && rock->color == 0xff4a7c91u, "sunken rock keeps its color");

	// 4. Multi-hop chain: a child -> apotheosis_meat_fire_lukki (a mod material with
	//    no own graphics) -> vanilla parent. The child must resolve to the same
	//    appearance the intermediate mod material does.
	Material* fireLukki = FindMaterialPtr("apotheosis_meat_fire_lukki");
	Material* fireChild = nullptr;
	for (auto& m : allMaterials)
		if (m.parent == "apotheosis_meat_fire_lukki") {
			fireChild = &m;
			break;
		}
	CHECK(fireLukki && !fireLukki->texture_path.empty(), "apotheosis_meat_fire_lukki resolved a texture via chain");
	CHECK(fireChild && fireLukki && fireChild->texture_path == fireLukki->texture_path,
		"child of fire_lukki resolves through the mod-material chain");

	// 5. Root with neither graphics nor parent falls back to wang_color.
	Material* catalyst = FindMaterialPtr("apotheosis_hidden_liquid_magic_catalyst");
	CHECK(catalyst && catalyst->texture_path.empty(), "hidden_liquid_magic_catalyst has no texture");
	CHECK(catalyst && catalyst->color == 0x808fd508u, "hidden_liquid_magic_catalyst uses wang_color");

	// --- Phase 2: mod discovery (pure parsing, no disk/Noita needed) ---
	printf("\nmod discovery:\n");
	const char* cfgPath = argc > 3 ? argv[3] : "testdata/config/mod_config.xml";
	std::vector<ModEntry> mods = ParseModConfig(slurp(cfgPath));
	CHECK(mods.size() == 75, "parsed 75 <Mod> entries from mod_config.xml");

	std::vector<std::string> enabled;
	for (const ModEntry& m : mods)
		if (m.enabled)
			enabled.push_back(m.name);
	std::vector<std::string> expected = {"Random_Robesv2", "disable-mod-restrictions", "Apotheosis", "QoL_mod",
		"predict_perk_lottery", "chainsaw_mana_fix"};
	CHECK(enabled == expected, "enabled mods parsed in load order");

	// Apotheosis is a workshop mod; confirm its id is captured (folder resolution
	// needs Noita installed, so it's not exercised here).
	for (const ModEntry& m : mods)
		if (m.name == "Apotheosis")
			CHECK(m.workshop_id == "3032128572" && m.enabled, "Apotheosis: enabled + workshop id captured");

	std::vector<std::string> matFiles =
		ScanModMaterialsFileAdd(slurp("testdata/mods/Apotheosis/init.lua"));
	std::vector<std::string> expectedMats = {"mods/Apotheosis/files/scripts/materials/secret_materials.xml",
		"mods/Apotheosis/files/scripts/materials/custom_materials.xml"};
	CHECK(matFiles == expectedMats, "ModMaterialsFileAdd scan finds both (uncommented) material files in order");

	printf(failures ? "\n%d CHECK(S) FAILED\n" : "\nALL CHECKS PASSED\n", failures);
	return failures ? 1 : 0;
}
