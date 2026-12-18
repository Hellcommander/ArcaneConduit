#include "Magitech/Masters.h"

#include "RE/T/TESDataHandler.h"
#include "RE/T/TESFile.h"

#include <cctype>
#include <string_view>

namespace Magitech
{
	namespace
	{
		[[nodiscard]] bool NamesMatch(std::string_view a_left, std::string_view a_right)
		{
			if (a_left.size() != a_right.size()) {
				return false;
			}
			for (std::size_t i = 0; i < a_left.size(); ++i) {
				const auto a = static_cast<unsigned char>(a_left[i]);
				const auto b = static_cast<unsigned char>(a_right[i]);
				if (std::tolower(a) != std::tolower(b)) {
					return false;
				}
			}
			return true;
		}

		[[nodiscard]] bool CollectionHas(
			const RE::BSTArray<RE::TESFile*>& a_files,
			std::string_view                  a_fileName)
		{
			for (auto* file : a_files) {
				if (file && NamesMatch(std::string_view{ static_cast<const char*>(file->fileName) }, a_fileName)) {
					return true;
				}
			}
			return false;
		}
	}

	bool PluginLoaded(std::string_view a_fileName)
	{
		if (a_fileName.empty()) {
			return false;
		}

		auto* handler = RE::TESDataHandler::GetSingleton();
		if (!handler) {
			return false;
		}

		const auto& compiled = handler->compiledFileCollection;
		if (CollectionHas(compiled.files, a_fileName) ||
		    CollectionHas(compiled.smallFiles, a_fileName) ||
		    CollectionHas(compiled.mediumFiles, a_fileName)) {
			return true;
		}

		for (auto* file : handler->files) {
			if (file && NamesMatch(std::string_view{ static_cast<const char*>(file->fileName) }, a_fileName)) {
				return true;
			}
		}
		return false;
	}
}
