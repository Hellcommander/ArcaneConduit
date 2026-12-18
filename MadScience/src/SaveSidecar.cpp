#include "SaveSidecar.h"

#include "REX/LOG.h"

#include <exception>
#include <map>
#include <mutex>
#include <string>
#include <utility>

namespace SFCF::SaveSidecar
{
	namespace
	{
		using json = nlohmann::json;

		struct Section
		{
			SaveFn save;
			LoadFn load;
		};

		std::mutex                     g_lock;
		std::map<std::string, Section> g_sections;
		// Sections of the loaded save whose module is not registered (its
		// plugin is off this session): carried into the next save untouched.
		json g_carried = json::object();
	}

	void Register(std::string_view a_key, SaveFn a_save, LoadFn a_load)
	{
		std::scoped_lock lock(g_lock);
		g_sections[std::string{ a_key }] = { std::move(a_save), std::move(a_load) };
	}

	json Collect()
	{
		std::map<std::string, Section> sections;
		json                           out;
		{
			std::scoped_lock lock(g_lock);
			sections = g_sections;
			out = g_carried;
		}
		for (const auto& [key, section] : sections) {
			if (!section.save) {
				continue;
			}
			try {
				if (auto data = section.save(); !data.is_null()) {
					out[key] = std::move(data);
				}
			} catch (const std::exception& e) {
				REX::WARN("[SaveSidecar] {} save threw: {}", key, e.what());
			}
		}
		return out;
	}

	void Deliver(const json* a_shared)
	{
		std::map<std::string, Section> sections;
		{
			std::scoped_lock lock(g_lock);
			sections = g_sections;
			g_carried = json::object();
			if (a_shared && a_shared->is_object()) {
				for (const auto& [key, value] : a_shared->items()) {
					if (!g_sections.contains(key)) {
						g_carried[key] = value;
					}
				}
			}
		}
		std::size_t with = 0;
		for (const auto& [key, section] : sections) {
			if (!section.load) {
				continue;
			}
			const json* data = nullptr;
			if (a_shared && a_shared->is_object()) {
				if (const auto it = a_shared->find(key); it != a_shared->end()) {
					data = &*it;
					++with;
				}
			}
			try {
				section.load(data);
			} catch (const std::exception& e) {
				REX::WARN("[SaveSidecar] {} load threw: {}", key, e.what());
			}
		}
		if (!sections.empty()) {
			REX::INFO("[SaveSidecar] load: {} of {} section(s) have data in this save.", with, sections.size());
		}
	}
}
