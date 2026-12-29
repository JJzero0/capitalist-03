#pragma once

#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace capitalist::json
{
	enum class Type : std::uint8_t
	{
		Null,
		Bool,
		Int64,
		Uint64,
		Double,
		String,
		Array,
		Object
	};

	struct Value
	{
		using ArrayType = std::vector<Value>;
		using ObjectMember = std::pair<std::string, Value>;
		using ObjectType = std::vector<ObjectMember>;

		Type type = Type::Null;
		bool bool_val = false;
		std::int64_t int64_val = 0;
		std::uint64_t uint64_val = 0;
		double double_val = 0.0;
		std::string string_val;
		ArrayType array_val;
		ObjectType object_val;

		Value() = default;

		static Value make_null()
		{
			return Value{};
		}

		static Value make_bool(bool v)
		{
			Value out;
			out.type = Type::Bool;
			out.bool_val = v;
			return out;
		}

		static Value make_int64(std::int64_t v)
		{
			Value out;
			out.type = Type::Int64;
			out.int64_val = v;
			return out;
		}

		static Value make_uint64(std::uint64_t v)
		{
			Value out;
			if (v <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
			{
				out.type = Type::Int64;
				out.int64_val = static_cast<std::int64_t>(v);
			}
			else
			{
				out.type = Type::Uint64;
				out.uint64_val = v;
			}
			return out;
		}

		static Value make_double(double v)
		{
			Value out;
			out.type = Type::Double;
			out.double_val = std::isfinite(v) ? v : 0.0;
			return out;
		}

		static Value make_string(std::string v)
		{
			Value out;
			out.type = Type::String;
			out.string_val = std::move(v);
			return out;
		}

		static Value make_array()
		{
			Value out;
			out.type = Type::Array;
			return out;
		}

		static Value make_object()
		{
			Value out;
			out.type = Type::Object;
			return out;
		}

		bool is_null() const { return type == Type::Null; }
		bool is_bool() const { return type == Type::Bool; }
		bool is_int64() const { return type == Type::Int64; }
		bool is_uint64() const { return type == Type::Uint64; }
		bool is_integer() const { return type == Type::Int64 || type == Type::Uint64; }
		bool is_number() const { return type == Type::Int64 || type == Type::Uint64 || type == Type::Double; }
		bool is_string() const { return type == Type::String; }
		bool is_array() const { return type == Type::Array; }
		bool is_object() const { return type == Type::Object; }

		void push_back(Value v)
		{
			if (type != Type::Array)
			{
				type = Type::Array;
				array_val.clear();
			}
			array_val.push_back(std::move(v));
		}

		void set(std::string key, Value v)
		{
			if (type != Type::Object)
			{
				type = Type::Object;
				object_val.clear();
			}
			for (auto& kv : object_val)
			{
				if (kv.first == key)
				{
					kv.second = std::move(v);
					return;
				}
			}
			object_val.emplace_back(std::move(key), std::move(v));
		}

		const Value* find(std::string_view key) const
		{
			if (type != Type::Object)
			{
				return nullptr;
			}
			for (const auto& kv : object_val)
			{
				if (kv.first == key)
				{
					return &kv.second;
				}
			}
			return nullptr;
		}

		bool has(std::string_view key) const
		{
			return find(key) != nullptr;
		}

		bool try_get_bool(bool& out) const
		{
			if (type == Type::Bool)
			{
				out = bool_val;
				return true;
			}
			return false;
		}

		bool try_get_int64(std::int64_t& out) const
		{
			if (type == Type::Int64)
			{
				out = int64_val;
				return true;
			}
			if (type == Type::Uint64 &&
				uint64_val <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
			{
				out = static_cast<std::int64_t>(uint64_val);
				return true;
			}
			return false;
		}

		bool try_get_uint64(std::uint64_t& out) const
		{
			if (type == Type::Uint64)
			{
				out = uint64_val;
				return true;
			}
			if (type == Type::Int64 && int64_val >= 0)
			{
				out = static_cast<std::uint64_t>(int64_val);
				return true;
			}
			return false;
		}

		bool try_get_double(double& out) const
		{
			if (type == Type::Double)
			{
				out = double_val;
				return std::isfinite(out);
			}
			if (type == Type::Int64)
			{
				out = static_cast<double>(int64_val);
				return true;
			}
			if (type == Type::Uint64)
			{
				out = static_cast<double>(uint64_val);
				return true;
			}
			return false;
		}

		bool try_get_string(std::string& out) const
		{
			if (type == Type::String)
			{
				out = string_val;
				return true;
			}
			return false;
		}
	};

	namespace detail
	{
		inline void append_escaped_string(std::string& out, std::string_view s)
		{
			out.push_back('"');
			const char* data = s.data();
			const std::size_t n = s.size();
			std::size_t i = 0;
			while (i < n)
			{
				const std::size_t run_start = i;
				while (i < n)
				{
					const unsigned char c = static_cast<unsigned char>(data[i]);
					if (c < 0x20 || c == '"' || c == '\\')
					{
						break;
					}
					++i;
				}
				if (i > run_start)
				{
					out.append(data + run_start, i - run_start);
				}
				if (i < n)
				{
					const unsigned char c = static_cast<unsigned char>(data[i++]);
					switch (c)
					{
						case '"':  out += "\\\""; break;
						case '\\': out += "\\\\"; break;
						case '\b': out += "\\b";  break;
						case '\f': out += "\\f";  break;
						case '\n': out += "\\n";  break;
						case '\r': out += "\\r";  break;
						case '\t': out += "\\t";  break;
						default:
						{
							char buf[8];
							std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(c));
							out += buf;
							break;
						}
					}
				}
			}
			out.push_back('"');
		}

		inline void serialize_value(const Value& v, std::string& out)
		{
			char num_buf[64];
			switch (v.type)
			{
				case Type::Null:
					out += "null";
					break;
				case Type::Bool:
					out += (v.bool_val ? "true" : "false");
					break;
				case Type::Int64:
				{
					auto [ptr, ec] = std::to_chars(num_buf, num_buf + sizeof(num_buf), v.int64_val);
					if (ec == std::errc{})
					{
						out.append(num_buf, static_cast<std::size_t>(ptr - num_buf));
					}
					else
					{
						out.push_back('0');
					}
					break;
				}
				case Type::Uint64:
				{
					auto [ptr, ec] = std::to_chars(num_buf, num_buf + sizeof(num_buf), v.uint64_val);
					if (ec == std::errc{})
					{
						out.append(num_buf, static_cast<std::size_t>(ptr - num_buf));
					}
					else
					{
						out.push_back('0');
					}
					break;
				}
				case Type::Double:
				{
					if (!std::isfinite(v.double_val))
					{
						out += "0.0";
					}
					else
					{
						auto [ptr, ec] = std::to_chars(num_buf, num_buf + sizeof(num_buf), v.double_val);
						if (ec == std::errc{})
						{
							out.append(num_buf, static_cast<std::size_t>(ptr - num_buf));
						}
						else
						{
							const int len = std::snprintf(num_buf, sizeof(num_buf), "%.17g", v.double_val);
							if (len > 0 && len < static_cast<int>(sizeof(num_buf)))
							{
								out.append(num_buf, static_cast<std::size_t>(len));
							}
							else
							{
								out += "0.0";
							}
						}
					}
					break;
				}
				case Type::String:
					append_escaped_string(out, v.string_val);
					break;
				case Type::Array:
					out.push_back('[');
					for (std::size_t i = 0; i < v.array_val.size(); ++i)
					{
						if (i > 0)
						{
							out.push_back(',');
						}
						serialize_value(v.array_val[i], out);
					}
					out.push_back(']');
					break;
				case Type::Object:
					out.push_back('{');
					for (std::size_t i = 0; i < v.object_val.size(); ++i)
					{
						if (i > 0)
						{
							out.push_back(',');
						}
						append_escaped_string(out, v.object_val[i].first);
						out.push_back(':');
						serialize_value(v.object_val[i].second, out);
					}
					out.push_back('}');
					break;
			}
		}

		struct Parser
		{
			std::string_view src;
			std::size_t pos = 0;
			int depth = 0;
			static constexpr int kMaxDepth = 128;

			void skip_whitespace()
			{
				// Also skip UTF-8 BOM at start of file if present
				if (pos == 0 && src.size() >= 3 &&
					static_cast<unsigned char>(src[0]) == 0xEF &&
					static_cast<unsigned char>(src[1]) == 0xBB &&
					static_cast<unsigned char>(src[2]) == 0xBF)
				{
					pos = 3;
				}
				while (pos < src.size())
				{
					const char c = src[pos];
					if (c == ' ' || c == '\t' || c == '\n' || c == '\r')
					{
						++pos;
					}
					else
					{
						break;
					}
				}
			}

			bool parse_hex4(std::uint32_t& out)
			{
				if (pos + 4 > src.size())
				{
					return false;
				}
				out = 0;
				for (int i = 0; i < 4; ++i)
				{
					const char c = src[pos++];
					out <<= 4;
					if (c >= '0' && c <= '9') out |= static_cast<std::uint32_t>(c - '0');
					else if (c >= 'a' && c <= 'f') out |= static_cast<std::uint32_t>(10 + (c - 'a'));
					else if (c >= 'A' && c <= 'F') out |= static_cast<std::uint32_t>(10 + (c - 'A'));
					else return false;
				}
				return true;
			}

			static void append_utf8(std::string& out, std::uint32_t cp)
			{
				if (cp <= 0x7Fu)
				{
					out.push_back(static_cast<char>(cp));
				}
				else if (cp <= 0x7FFu)
				{
					out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
					out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
				}
				else if (cp <= 0xFFFFu)
				{
					out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
					out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
					out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
				}
				else if (cp <= 0x10FFFFu)
				{
					out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
					out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
					out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
					out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
				}
			}

			bool parse_string(std::string& out)
			{
				const std::size_t n = src.size();
				if (pos >= n || src[pos] != '"')
				{
					return false;
				}
				++pos;
				out.clear();
				const char* data = src.data();

				while (pos < n)
				{
					const std::size_t run_start = pos;
					while (pos < n)
					{
						const unsigned char uc = static_cast<unsigned char>(data[pos]);
						if (uc == '"' || uc == '\\' || uc < 0x20)
						{
							break;
						}
						++pos;
					}
					if (pos > run_start)
					{
						out.append(data + run_start, pos - run_start);
					}
					if (pos >= n)
					{
						return false;
					}
					const char c = data[pos++];
					if (c == '"')
					{
						return true;
					}
					if (static_cast<unsigned char>(c) < 0x20)
					{
						return false;
					}
					// c == '\\'
					if (pos >= n)
					{
						return false;
					}
					const char esc = data[pos++];
					switch (esc)
					{
						case '"':  out.push_back('"');  break;
						case '\\': out.push_back('\\'); break;
						case '/':  out.push_back('/');  break;
						case 'b':  out.push_back('\b'); break;
						case 'f':  out.push_back('\f'); break;
						case 'n':  out.push_back('\n'); break;
						case 'r':  out.push_back('\r'); break;
						case 't':  out.push_back('\t'); break;
						case 'u':
						{
							std::uint32_t cp = 0;
							if (!parse_hex4(cp))
							{
								return false;
							}
							if (cp >= 0xD800u && cp <= 0xDBFFu)
							{
								if (pos + 2 > n || data[pos] != '\\' || data[pos + 1] != 'u')
								{
									return false;
								}
								pos += 2;
								std::uint32_t low = 0;
								if (!parse_hex4(low) || low < 0xDC00u || low > 0xDFFFu)
								{
									return false;
								}
								cp = 0x10000u + (((cp - 0xD800u) << 10) | (low - 0xDC00u));
							}
							append_utf8(out, cp);
							break;
						}
						default:
							return false;
					}
				}
				return false;
			}

			bool parse_number(Value& out)
			{
				const std::size_t start = pos;
				bool is_negative = false;
				bool is_float = false;

				if (pos < src.size() && src[pos] == '-')
				{
					is_negative = true;
					++pos;
				}

				if (pos >= src.size())
				{
					return false;
				}

				if (src[pos] == '0')
				{
					++pos;
				}
				else if (src[pos] >= '1' && src[pos] <= '9')
				{
					while (pos < src.size() && src[pos] >= '0' && src[pos] <= '9')
					{
						++pos;
					}
				}
				else
				{
					return false;
				}

				if (pos < src.size() && src[pos] == '.')
				{
					is_float = true;
					++pos;
					if (pos >= src.size() || src[pos] < '0' || src[pos] > '9')
					{
						return false;
					}
					while (pos < src.size() && src[pos] >= '0' && src[pos] <= '9')
					{
						++pos;
					}
				}

				if (pos < src.size() && (src[pos] == 'e' || src[pos] == 'E'))
				{
					is_float = true;
					++pos;
					if (pos < src.size() && (src[pos] == '+' || src[pos] == '-'))
					{
						++pos;
					}
					if (pos >= src.size() || src[pos] < '0' || src[pos] > '9')
					{
						return false;
					}
					while (pos < src.size() && src[pos] >= '0' && src[pos] <= '9')
					{
						++pos;
					}
				}

				const char* begin_ptr = src.data() + start;
				const char* end_ptr = src.data() + pos;

				if (!is_float)
				{
					if (is_negative)
					{
						std::int64_t val = 0;
						auto [ptr, ec] = std::from_chars(begin_ptr, end_ptr, val);
						if (ec == std::errc{} && ptr == end_ptr)
						{
							out = Value::make_int64(val);
							return true;
						}
						return false;
					}
					else
					{
						std::uint64_t uval = 0;
						auto [ptr, ec] = std::from_chars(begin_ptr, end_ptr, uval);
						if (ec == std::errc{} && ptr == end_ptr)
						{
							out = Value::make_uint64(uval);
							return true;
						}
						return false;
					}
				}

				double dval = 0.0;
				auto [ptr, ec] = std::from_chars(begin_ptr, end_ptr, dval);
				if (ec == std::errc{} && ptr == end_ptr && std::isfinite(dval))
				{
					out = Value::make_double(dval);
					return true;
				}
				return false;
			}

			bool parse_value(Value& out)
			{
				if (++depth > kMaxDepth)
				{
					return false;
				}

				skip_whitespace();
				if (pos >= src.size())
				{
					--depth;
					return false;
				}

				const char c = src[pos];
				bool ok = false;

				if (c == 'n')
				{
					if (src.substr(pos, 4) == "null")
					{
						pos += 4;
						out = Value::make_null();
						ok = true;
					}
				}
				else if (c == 't')
				{
					if (src.substr(pos, 4) == "true")
					{
						pos += 4;
						out = Value::make_bool(true);
						ok = true;
					}
				}
				else if (c == 'f')
				{
					if (src.substr(pos, 5) == "false")
					{
						pos += 5;
						out = Value::make_bool(false);
						ok = true;
					}
				}
				else if (c == '"')
				{
					std::string s;
					if (parse_string(s))
					{
						out = Value::make_string(std::move(s));
						ok = true;
					}
				}
				else if (c == '[')
				{
					++pos;
					out = Value::make_array();
					skip_whitespace();
					if (pos < src.size() && src[pos] == ']')
					{
						++pos;
						ok = true;
					}
					else
					{
						while (pos < src.size())
						{
							Value elem;
							if (!parse_value(elem))
							{
								break;
							}
							out.array_val.push_back(std::move(elem));
							skip_whitespace();
							if (pos < src.size() && src[pos] == ',')
							{
								++pos;
								skip_whitespace();
								// Tolerate trailing comma for legacy files like initialState1.json
								if (pos < src.size() && src[pos] == ']')
								{
									++pos;
									ok = true;
									break;
								}
								continue;
							}
							if (pos < src.size() && src[pos] == ']')
							{
								++pos;
								ok = true;
								break;
							}
							break;
						}
					}
				}
				else if (c == '{')
				{
					++pos;
					out = Value::make_object();
					skip_whitespace();
					if (pos < src.size() && src[pos] == '}')
					{
						++pos;
						ok = true;
					}
					else
					{
						while (pos < src.size())
						{
							skip_whitespace();
							// Tolerate trailing comma in objects (e.g. initialState1.json)
							if (pos < src.size() && src[pos] == '}')
							{
								++pos;
								ok = true;
								break;
							}
							std::string key;
							if (!parse_string(key))
							{
								break;
							}
							skip_whitespace();
							if (pos >= src.size() || src[pos] != ':')
							{
								break;
							}
							++pos;
							Value val;
							if (!parse_value(val))
							{
								break;
							}
							out.set(std::move(key), std::move(val));
							skip_whitespace();
							if (pos < src.size() && src[pos] == ',')
							{
								++pos;
								continue;
							}
							if (pos < src.size() && src[pos] == '}')
							{
								++pos;
								ok = true;
								break;
							}
							break;
						}
					}
				}
				else if (c == '-' || (c >= '0' && c <= '9'))
				{
					ok = parse_number(out);
				}

				--depth;
				return ok;
			}
		};
	} // namespace detail

	inline std::string stringify(const Value& root)
	{
		std::string out;
		out.reserve(16384);
		detail::serialize_value(root, out);
		return out;
	}

	inline bool parse(std::string_view json_text, Value& out_root)
	{
		detail::Parser parser{ json_text, 0, 0 };
		Value parsed;
		if (!parser.parse_value(parsed))
		{
			return false;
		}
		parser.skip_whitespace();
		if (parser.pos != json_text.size())
		{
			return false;
		}
		out_root = std::move(parsed);
		return true;
	}
} // namespace capitalist::json
