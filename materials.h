#pragma once
#include "binops.h"
#include "pngutils.h"
#include "wak.h"
#include "winapi_wrappers.h"
#include <charconv>
#include <string>
#include <string_view>
#include <unordered_map>

struct Material {
	std::string name;
	uint32_t color;
	int w, h;
	uint32_t* tex;

	// Transient definition data used while loading/resolving materials.
	// A CellDataChild inherits its parent's graphics unless it declares its own.
	std::string parent;        // _parent value (CellDataChild), empty otherwise
	std::string texture_path;  // own <Graphics texture_file>, empty if none
	bool has_graphics = false; // element declared its own <Graphics> block
};

std::vector<Material> allMaterials;

// name -> index into allMaterials, built by FinalizeMaterials(). Later (mod)
// definitions overwrite earlier (vanilla) ones, so mod overrides win — matching
// Noita, where a mod redefining a material replaces the base game's version.
std::unordered_map<std::string, int> materialIndex;

static uint32_t to_int(const std::string_view s) {
	uint32_t result;
	auto err = std::from_chars(s.data(), s.data() + s.size(), result, 16);
	if (err.ec != std::errc{} || err.ptr != s.data() + s.size()) {
		fprintf(stderr, "Value '%.*s' could not be converted to a number.\n", (uint32_t)s.size(), s.data());
		std::exit(-1);
	}
	return result;
}
// Returns the quoted value of attribute `key` within `element`, or "" if absent.
// Whitespace-tolerant (tabs or spaces) and disambiguates e.g. "color" from
// "wang_color" by requiring a delimiter before the key.
static std::string_view xml_attr(std::string_view element, std::string_view key) {
	for (size_t pos = 0; (pos = element.find(key, pos)) != std::string_view::npos; pos += key.size()) {
		bool boundary = pos == 0;
		if (!boundary) {
			char prev = element[pos - 1];
			boundary = prev == ' ' || prev == '\t' || prev == '\n' || prev == '\r' || prev == '<';
		}
		size_t after = pos + key.size();
		if (boundary && after + 1 < element.size() && element[after] == '=' && element[after + 1] == '"') {
			size_t start = after + 2;
			size_t end = element.find('"', start);
			if (end != std::string_view::npos)
				return element.substr(start, end - start);
		}
	}
	return {};
}

// Parse a Noita materials XML buffer, appending every <CellData>/<CellDataChild>
// to allMaterials. Textures are NOT loaded here and inheritance is NOT resolved;
// that happens in FinalizeMaterials() once every file (vanilla + mods) is parsed.
void ParseMaterialsXml(std::string_view mats) {
	while (true) {
		size_t it = mats.find("<CellData");
		if (it == std::string_view::npos)
			break;
		mats = mats.substr(it);
		bool is_child = mats.starts_with("<CellDataChild");
		size_t close = mats.find(is_child ? "</CellDataChild" : "</CellData");
		if (close == std::string_view::npos)
			break;
		std::string_view mat = mats.substr(0, close);
		mats = mats.substr(close + 1);

		// Own attributes live in the opening tag, before the first '>'. Restricting
		// to the header avoids matching name=/color= inside nested child elements.
		size_t gt = mat.find('>');
		std::string_view header = mat.substr(0, gt == std::string_view::npos ? mat.size() : gt);

		std::string_view name = xml_attr(header, "name");
		if (name.empty())
			continue;

		Material m{};
		m.name = std::string(name);
		if (is_child)
			m.parent = std::string(xml_attr(header, "_parent"));

		size_t g = mat.find("<Graphics");
		if (g != std::string_view::npos) {
			std::string_view gfx = mat.substr(g);
			gfx = gfx.substr(0, gfx.find('>'));
			m.has_graphics = true;
			m.texture_path = std::string(xml_attr(gfx, "texture_file"));
			std::string_view col = xml_attr(gfx, "color");
			if (!col.empty())
				m.color = to_int(col);
		} else {
			// No graphics of its own: fall back to wang_color (used for roots; a
			// child with a parent inherits the parent's graphics in FinalizeMaterials).
			std::string_view wang = xml_attr(header, "wang_color");
			if (!wang.empty())
				m.color = to_int(wang);
		}

		allMaterials.emplace_back(std::move(m));
	}
}

static Material* FindMaterialPtr(const std::string& name) {
	// Search back-to-front so a mod's redefinition shadows the vanilla one.
	for (size_t i = allMaterials.size(); i-- > 0;)
		if (allMaterials[i].name == name)
			return &allMaterials[i];
	return nullptr;
}

// A material's effective appearance: its own graphics if it declared any,
// otherwise its nearest ancestor's (following _parent). Cycle-guarded by depth.
static std::pair<uint32_t, std::string> ResolveAppearance(Material* m, int depth) {
	if (!m || m->has_graphics || m->parent.empty() || depth > 64)
		return {m ? m->color : 0, m ? m->texture_path : std::string()};
	Material* p = FindMaterialPtr(m->parent);
	if (!p)
		return {m->color, m->texture_path};
	return ResolveAppearance(p, depth + 1);
}

// Resolve CellDataChild inheritance across every loaded material. Computed against
// pre-resolution values (terminals hold their own graphics), then applied.
void ResolveInheritance() {
	std::vector<std::pair<uint32_t, std::string>> out(allMaterials.size());
	for (size_t i = 0; i < allMaterials.size(); i++)
		out[i] = ResolveAppearance(&allMaterials[i], 0);
	for (size_t i = 0; i < allMaterials.size(); i++) {
		allMaterials[i].color = out[i].first;
		allMaterials[i].texture_path = out[i].second;
	}
}

// Decode each material's resolved texture, sharing decoded pixels across materials
// that point at the same file. Missing textures leave tex=null (color is used).
void LoadMaterialTextures() {
	std::unordered_map<std::string, Material*> loaded;
	for (auto& m : allMaterials) {
		if (m.texture_path.empty() || m.tex)
			continue;
		if (Material* prev = loaded.count(m.texture_path) ? loaded[m.texture_path] : nullptr) {
			m.tex = prev->tex;
			m.w = prev->w;
			m.h = prev->h;
			continue;
		}
		std::string& img = get_file(m.texture_path);
		if (img.empty()) {
			printf("missing texture: %s (material %s)\n", m.texture_path.c_str(), m.name.c_str());
			continue;
		}
		Vec2i dims = GetBufferImageDimensions((const uint8_t*)img.c_str());
		uint8_t* data = (uint8_t*)malloc(4 * dims.x * dims.y);
		ReadBufferImage((const uint8_t*)img.c_str(), data, true);
		m.tex = (uint32_t*)data;
		m.w = dims.x;
		m.h = dims.y;
		loaded[m.texture_path] = &m;
	}
}

void LoadMats(const char* path) {
	uint32_t* missingTexture = (uint32_t*)malloc(4 * 84 * 84);
	for (int py = 0; py < 84; py++) {
		for (int px = 0; px < 84; px++) {
			uint32_t color = 0;
			if (((px / 42) + (py / 42)) % 2 == 0)
				color = 0xffdc00ff;
			missingTexture[py * 84 + px] = color;
		}
	}
	Material miss{};
	miss.name = "MISSING_RESOURCE";
	miss.w = 84;
	miss.h = 84;
	miss.tex = missingTexture;
	miss.has_graphics = true;
	allMaterials.emplace_back(std::move(miss));

	ParseMaterialsXml(get_file("data/materials.xml"));
}

// Call once after all material files (vanilla + mods) have been parsed.
void FinalizeMaterials() {
	ResolveInheritance();
	LoadMaterialTextures();
	if (allMaterials.size() > 1)
		allMaterials[1].color = 0; // air

	// Build the name->index lookup last, so later (mod) definitions win.
	materialIndex.clear();
	for (int i = 0; i < (int)allMaterials.size(); i++)
		materialIndex[allMaterials[i].name] = i;
}

struct CachedMat {
	std::string name;
	int index;
};

int FindMaterial(const char* mat) {
	if (!materialIndex.empty()) {
		auto it = materialIndex.find(mat);
		if (it != materialIndex.end())
			return it->second;
	} else {
		// Map not built yet: linear back-to-front so mod overrides still win.
		for (size_t i = allMaterials.size(); i-- > 0;)
			if (std::string_view(mat) == allMaterials[i].name)
				return (int)i;
	}
	printf("missing material resource: \"%s\"\n", mat);
	return 0;
}
int IndexOrAdd(std::vector<CachedMat>& mats, const char* mat) {
	for (int i = 0; i < mats.size(); i++)
		if (mats[i].name == std::string_view(mat))
			return i;
	mats.emplace_back(CachedMat{mat, FindMaterial(mat)});
	return mats.size() - 1;
}

template <>
CachedMat read_be(std::istream& s) {
	std::string name = read_be<std::string>(s);
	return {name, FindMaterial(name.c_str())};
}
template <>
void write_be(std::ostream& s, const CachedMat& val) {
	write_be<std::string>(s, val.name);
}

/*
uint32_t createRGB(const uint8_t r, const uint8_t g, const uint8_t b) {
	return (r << 16) | (g << 8) | b;
}
uint32_t swapEndianness(uint32_t n) {
	uint8_t a = (n >> 24) & 0xff;
	uint8_t b = (n >> 16) & 0xff;
	uint8_t c = (n >> 8) & 0xff;
	uint8_t d = (n >> 0) & 0xff;
	return (d << 24) | (c << 16) | (b << 8) | (a << 0);
}
*/