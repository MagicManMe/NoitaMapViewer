#pragma once
#include "binops.h"
#include "file_access.h"
#include "pngutils.h"
#include "winapi_wrappers.h"
#include <SFML/Graphics.hpp>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <vector>

std::unordered_map<std::string, std::string> globalWakContents;
std::string empty_str;

// Folder containing data.wak. Mod files (mods/<mod>/...) live on disk relative to
// this, so get_file() falls back to reading from here when a path isn't in the wak.
std::filesystem::path gameRoot;

// Virtual-path redirects: a "mods/<name>/" prefix -> that mod's real folder on
// disk. Workshop mods live outside <gameRoot>/mods, so get_file() consults these
// before the plain gameRoot fallback. Populated by LoadModMaterials (mods.h).
std::vector<std::pair<std::string, std::filesystem::path>> modRedirects;

void read_wak(const char* wak_path) {
	globalWakContents.clear();
	std::string contents = read_file(wak_path);
	std::istringstream data(contents);

	uint32_t z1 = read_le<std::uint32_t>(data);
	uint32_t fileCount = read_le<std::uint32_t>(data);
	uint32_t dataStart = read_le<std::uint32_t>(data);
	uint32_t z2 = read_le<std::uint32_t>(data);

	for (int i = 0; i < fileCount; i++) {
		uint32_t offset = read_le<std::uint32_t>(data);
		uint32_t size = read_le<std::uint32_t>(data);
		std::string name = read_le<std::string>(data);
		globalWakContents.emplace(name, std::string(contents.c_str() + offset, size));
	}
}

std::string& get_file(const std::string& path) {
	auto it = globalWakContents.find(path);
	if (it != globalWakContents.end())
		return it->second;

	// Redirect virtual mod paths (mods/<name>/...) to the mod's real folder.
	for (auto& [prefix, dir] : modRedirects) {
		if (path.starts_with(prefix)) {
			std::filesystem::path disk = dir / path.substr(prefix.size());
			if (file_exists(disk.string().c_str())) {
				auto [ins, _] = globalWakContents.emplace(path, read_file(disk.string().c_str()));
				return ins->second;
			}
		}
	}

	// Not in the wak: try the filesystem (mod files live under the game root).
	if (!gameRoot.empty()) {
		std::filesystem::path disk = gameRoot / path;
		if (file_exists(disk.string().c_str())) {
			auto [ins, _] = globalWakContents.emplace(path, read_file(disk.string().c_str()));
			return ins->second;
		}
	}
	return empty_str;
}

void load_texture(sf::Texture& tex, const std::string& path) {
	std::string& contents = get_file(path);
	if (!contents.size())
		return;
	Vec2i dims = GetBufferImageDimensions((uint8_t*)contents.data());
	tex.loadFromMemory(contents.data(), contents.size(), {0, 0, dims.x, dims.y});
}

std::filesystem::path find_wak(const char* wakpath) {
	if (file_exists(wakpath))
		return read_file(wakpath);

	std::filesystem::path dialog_ret = locate_file_dialog(
		"", "data.wak\0data.wak\0", "Locate your install's data.wak, in the steam install directory");
	write_file(wakpath, dialog_ret.string().c_str());

	if (dialog_ret.filename().string() != std::string_view("data.wak"))
		exit(-1);

	return dialog_ret;
}