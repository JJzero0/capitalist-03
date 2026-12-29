#pragma once

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace capitalist::planet
{
struct BodyInfo
{
	std::string object_type;
	std::string name;
	std::string parent_body;
	std::string body_class;

	double radius_km = 0.0;
	double mass_earth = 0.0;
	double rotation_period_hours = 0.0;
	double obliquity_deg = 0.0;
	double atmosphere_pressure = 0.0;
	double atmosphere_density = 0.0;
	double surface_sea_level = 0.0;
	double surface_humidity = 0.0;

	bool has_atmosphere = false;
	bool has_ocean = false;
	bool has_life = false;
	bool found = false;
};

inline std::string sc_trim(const std::string& s)
{
	const std::size_t first = s.find_first_not_of(" \t\r\n");
	if (first == std::string::npos)
	{
		return "";
	}

	const std::size_t last = s.find_last_not_of(" \t\r\n");
	return s.substr(first, last - first + 1);
}

inline std::string sc_strip_comment(const std::string& s)
{
	const std::size_t comment = s.find("//");
	if (comment == std::string::npos)
	{
		return s;
	}

	return s.substr(0, comment);
}

inline std::vector<std::string> sc_split_lines(const std::string& text)
{
	std::vector<std::string> lines;
	std::istringstream stream(text);
	std::string line;

	while (std::getline(stream, line))
	{
		lines.push_back(line);
	}

	return lines;
}

inline bool sc_is_section_name(const std::string& line)
{
	if (line.empty())
	{
		return false;
	}

	for (char c : line)
	{
		const unsigned char ch = static_cast<unsigned char>(c);
		if (!std::isalnum(ch) && c != '_' && c != '-')
		{
			return false;
		}
	}

	return true;
}

inline bool sc_parse_object_header(const std::string& line,
								   std::string& object_type,
								   std::string& object_name)
{
	const std::string clean = sc_trim(sc_strip_comment(line));
	const std::size_t quote_a = clean.find('"');
	if (quote_a == std::string::npos)
	{
		return false;
	}

	const std::size_t quote_b = clean.find('"', quote_a + 1);
	if (quote_b == std::string::npos)
	{
		return false;
	}

	object_type = sc_trim(clean.substr(0, quote_a));
	object_name = clean.substr(quote_a + 1, quote_b - quote_a - 1);

	return !object_type.empty() && !object_name.empty();
}

inline bool sc_is_supported_body_type(const std::string& type)
{
	return type == "Planet" ||
		   type == "Moon" ||
		   type == "DwarfPlanet" ||
		   type == "Asteroid";
}

inline std::string sc_read_all_text(const std::string& file_path)
{
	std::ifstream file(file_path, std::ios::binary | std::ios::ate);
	if (!file)
	{
		return "";
	}

	const std::streamsize size = file.tellg();
	file.seekg(0, std::ios::beg);
	if (size > 0)
	{
		std::string text(static_cast<std::size_t>(size), '\0');
		if (file.read(text.data(), size))
		{
			return text;
		}
		return "";
	}

	std::ostringstream buffer;
	buffer << file.rdbuf();
	return buffer.str();
}

inline bool sc_extract_body_block(const std::string& text,
								  const std::string& wanted_name,
								  std::string& out_type,
								  std::string& out_block)
{
	const std::vector<std::string> lines = sc_split_lines(text);

	int depth = 0;

	for (std::size_t i = 0; i < lines.size(); ++i)
	{
		const std::string& line = lines[i];

		if (depth == 0)
		{
			std::string object_type;
			std::string object_name;

			if (sc_parse_object_header(line, object_type, object_name) &&
				sc_is_supported_body_type(object_type) &&
				object_name == wanted_name)
			{
				out_type = object_type;

				bool opened = false;
				int block_depth = 0;
				std::string block;
				block.reserve(1024);

				for (std::size_t j = i; j < lines.size(); ++j)
				{
					const std::string& current = lines[j];

					for (char c : current)
					{
						if (c == '{')
						{
							opened = true;
							++block_depth;
						}
						else if (c == '}')
						{
							--block_depth;
						}
					}

					if (opened && j != i)
					{
						if (block_depth > 0)
						{
							block.append(current);
							block.push_back('\n');
						}
						else
						{
							out_block = std::move(block);
							return true;
						}
					}
				}

				return false;
			}
		}

		for (char c : line)
		{
			if (c == '{')
			{
				++depth;
			}
			else if (c == '}')
			{
				--depth;
			}
		}
	}

	return false;
}

inline std::string sc_join_path(const std::vector<std::string>& sections,
								const std::string& key)
{
	std::string path;

	for (const std::string& section : sections)
	{
		if (!path.empty())
		{
			path += ".";
		}

		path += section;
	}

	if (!path.empty())
	{
		path += ".";
	}

	path += key;
	return path;
}

inline std::unordered_map<std::string, std::string> sc_parse_fields(const std::string& block)
{
	std::unordered_map<std::string, std::string> fields;
	std::vector<std::string> sections;
	std::string pending_section;

	const std::vector<std::string> lines = sc_split_lines(block);

	for (const std::string& raw_line : lines)
	{
		const std::string line = sc_trim(sc_strip_comment(raw_line));

		if (line.empty())
		{
			continue;
		}

		if (line == "{")
		{
			if (!pending_section.empty())
			{
				sections.push_back(pending_section);
				pending_section.clear();
			}
			continue;
		}

		if (line == "}")
		{
			if (!sections.empty())
			{
				sections.pop_back();
			}
			pending_section.clear();
			continue;
		}

		const std::size_t inline_open = line.find('{');
		if (inline_open != std::string::npos)
		{
			const std::string section = sc_trim(line.substr(0, inline_open));
			if (!section.empty())
			{
				sections.push_back(section);
			}
			pending_section.clear();
			continue;
		}

		if (sc_is_section_name(line))
		{
			pending_section = line;
			continue;
		}

		std::istringstream parts(line);
		std::string key;
		parts >> key;

		std::string value;
		std::getline(parts, value);
		value = sc_trim(value);

		if (!key.empty() && !value.empty())
		{
			fields[sc_join_path(sections, key)] = value;
		}

		pending_section.clear();
	}

	return fields;
}

inline std::string sc_get_string(const std::unordered_map<std::string, std::string>& fields,
								 const std::string& key)
{
	const auto found = fields.find(key);
	if (found == fields.end())
	{
		return "";
	}

	std::string value = found->second;

	if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
	{
		value = value.substr(1, value.size() - 2);
	}

	return value;
}

inline double sc_get_double(const std::unordered_map<std::string, std::string>& fields,
							const std::string& key,
							double fallback = 0.0)
{
	const auto found = fields.find(key);
	if (found == fields.end())
	{
		return fallback;
	}

	char* end = nullptr;
	const double value = std::strtod(found->second.c_str(), &end);

	if (end == found->second.c_str())
	{
		return fallback;
	}

	return value;
}

inline bool sc_has_key(const std::unordered_map<std::string, std::string>& fields,
					   const std::string& key)
{
	return fields.find(key) != fields.end();
}

inline BodyInfo read_sc_body(const std::string& file_path,
							 const std::string& body_name)
{
	BodyInfo body;

	const std::string text = sc_read_all_text(file_path);
	if (text.empty())
	{
		return body;
	}

	std::string object_type;
	std::string block;

	if (!sc_extract_body_block(text, body_name, object_type, block))
	{
		return body;
	}

	const std::unordered_map<std::string, std::string> fields = sc_parse_fields(block);

	body.found = true;
	body.object_type = object_type;
	body.name = body_name;
	body.parent_body = sc_get_string(fields, "ParentBody");
	body.body_class = sc_get_string(fields, "Class");

	body.radius_km = sc_get_double(fields, "Radius");
	body.mass_earth = sc_get_double(fields, "Mass");
	body.rotation_period_hours = sc_get_double(fields, "RotationPeriod");
	body.obliquity_deg = sc_get_double(fields, "Obliquity");

	body.atmosphere_pressure = sc_get_double(fields, "Atmosphere.Pressure");
	body.atmosphere_density = sc_get_double(fields, "Atmosphere.Density");

	body.surface_sea_level = sc_get_double(fields, "Surface.seaLevel");
	body.surface_humidity = sc_get_double(fields, "Surface.humidity");

	body.has_atmosphere = !sc_has_key(fields, "NoAtmosphere");
	body.has_ocean = !sc_has_key(fields, "NoOcean");
	body.has_life = sc_has_key(fields, "Life.Class") ||
					sc_has_key(fields, "Life.Type") ||
					sc_has_key(fields, "Life.Biome");

	return body;
}

inline std::vector<std::string> sc_list_planet_names(const std::string& file_path)
{
	std::vector<std::string> names;
	const std::string text = sc_read_all_text(file_path);
	if (text.empty())
	{
		return names;
	}

	const std::vector<std::string> lines = sc_split_lines(text);
	for (const std::string& raw_line : lines)
	{
		std::string obj_type;
		std::string obj_name;
		if (sc_parse_object_header(raw_line, obj_type, obj_name))
		{
			if (sc_is_supported_body_type(obj_type))
			{
				names.push_back(obj_name);
			}
		}
	}
	return names;
}
}
