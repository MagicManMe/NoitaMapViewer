// End-to-end integration test against a real Noita install (wak + workshop mods).
// Exercises the full material pipeline headlessly: vanilla from data.wak, modded
// from the Steam workshop via the mods/<name>/ redirect, inheritance, and real
// texture decoding. Skips cleanly (exit 0) if Noita isn't installed, so it's safe
// to keep in the build. Paths overridable via argv for other machines.
#include "materials.h"
#include "mods.h"

#include <filesystem>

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

int main(int argc, char** argv) {
	namespace fs = std::filesystem;
	fs::path noitaRoot = argc > 1 ? argv[1] : "C:/Program Files (x86)/Steam/steamapps/common/Noita";
	fs::path wak = noitaRoot / "data" / "data.wak";
	fs::path modConfig;
	if (argc > 2)
		modConfig = argv[2];
	else if (const char* home = getenv("USERPROFILE"))
		modConfig = fs::path(home) / "AppData/LocalLow/Nolla_Games_Noita/save00/mod_config.xml";

	if (!fs::exists(wak) || !fs::exists(modConfig)) {
		printf("Noita install or mod_config.xml not found - skipping integration test.\n");
		return 0;
	}

	gameRoot = noitaRoot;
	read_wak(wak.string().c_str());

	LoadMats("");
	size_t vanillaCount = allMaterials.size();
	printf("vanilla materials: %zu\n", vanillaCount);
	CHECK(vanillaCount > 100, "vanilla materials loaded from data.wak");

	LoadModMaterials(modConfig);
	size_t modCount = allMaterials.size() - vanillaCount;
	printf("modded materials added: %zu\n", modCount);
	// Exact count tracks the installed mod version; a loose floor just guards
	// against a catastrophic parse drop. The specific-material checks below verify
	// correctness. (Installed workshop build was 112 at time of writing.)
	CHECK(modCount >= 100, "Apotheosis materials loaded from the workshop folder");

	bool redirected = false;
	for (auto& [prefix, dir] : modRedirects)
		if (prefix == "mods/Apotheosis/")
			redirected = true;
	CHECK(redirected, "mods/Apotheosis/ redirect registered");

	FinalizeMaterials();

	CHECK(allMaterials[0].name == "MISSING_RESOURCE", "MISSING_RESOURCE at index 0");
	CHECK(FindMaterial("gold") > 0, "vanilla 'gold' present");

	// Root modded material with its own workshop texture -> decoded from disk.
	int rock = FindMaterial("apotheosis_meat_water_lukki_rock");
	CHECK(rock > 0, "apotheosis_meat_water_lukki_rock resolved (not MISSING)");
	CHECK(rock > 0 && allMaterials[rock].tex && allMaterials[rock].w > 0 && allMaterials[rock].h > 0,
		"...its workshop texture decoded (tex + dims)");

	// Child material that inherits a vanilla parent's texture (loaded from the wak).
	int rage = FindMaterial("apotheosis_meat_rage");
	CHECK(rage > 0, "apotheosis_meat_rage resolved");
	CHECK(rage > 0 && allMaterials[rage].tex, "...inherited vanilla meat texture (non-null)");

	int apoCount = 0;
	for (auto& m : allMaterials)
		if (m.name.starts_with("apotheosis"))
			apoCount++;
	printf("apotheosis_* materials: %d\n", apoCount);
	CHECK(apoCount >= 100, "apotheosis_* materials present in bulk");

	// Override precedence: Apotheosis redefines vanilla 'milk'; the mod copy must win
	// (FindMaterial returns the LAST definition). Skipped if this build doesn't override it.
	int firstMilk = -1, lastMilk = -1, milkCount = 0;
	for (int i = 0; i < (int)allMaterials.size(); i++)
		if (allMaterials[i].name == "milk") {
			if (firstMilk < 0)
				firstMilk = i;
			lastMilk = i;
			milkCount++;
		}
	if (milkCount >= 2)
		CHECK(FindMaterial("milk") == lastMilk && lastMilk != firstMilk,
			"mod override of vanilla 'milk' wins (last definition)");
	else
		printf("  note: 'milk' not overridden in this install (count=%d) - override check skipped\n", milkCount);

	printf(failures ? "\n%d CHECK(S) FAILED\n" : "\nALL CHECKS PASSED\n", failures);
	return failures ? 1 : 0;
}
