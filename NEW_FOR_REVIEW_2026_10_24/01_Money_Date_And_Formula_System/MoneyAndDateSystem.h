#pragma once
// ============================================================================
// CAPITALIST 03 — Exact Money Decimal Parser, Dollar Arithmetic Evaluator,
// and Shared Slash-Date Formatter (Implements Project/TODO_IDEAS.txt)
// ============================================================================

#include <cstdint>
#include <cctype>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

#if __has_include("Calendar.h")
#include "Calendar.h"
#elif __has_include("../../Project/src/simulation/Calendar.h")
#include "../../Project/src/simulation/Calendar.h"
#else
#include "../Project/src/simulation/Calendar.h"
#endif

namespace capitalist
{
	// ------------------------------------------------------------------------
	// 1. Zero-padded dd/mm/yyyy date formatter helper
	//    CalendarDate and format_date_ddmmyyyy_slash are defined in Calendar.h
	// ------------------------------------------------------------------------
	inline std::string format_unix_seconds_ddmmyyyy_slash(std::int64_t unix_seconds)
	{
		return format_date_ddmmyyyy_slash(CalendarDate(unix_seconds));
	}

	// ------------------------------------------------------------------------
	// 2. Exact Cents-to-Dollars UI Formatter (No float conversion!)
	//    Example: 1234 -> "$12.34", -50 -> "-$0.50", 120000 -> "$1200.00"
	// ------------------------------------------------------------------------
	inline std::string format_cents_exact_dollars(std::int64_t cents, bool include_dollar_sign = true, char thousands_sep = '\0')
	{
		const bool negative = (cents < 0);
		// Handle INT64_MIN safely using unsigned magnitude
		const std::uint64_t abs_cents = negative
			? (static_cast<std::uint64_t>(-(cents + 1)) + 1ULL)
			: static_cast<std::uint64_t>(cents);

		const std::uint64_t dollars = abs_cents / 100ULL;
		const std::uint64_t rem_cents = abs_cents % 100ULL;

		std::string dollar_str = std::to_string(dollars);
		if (thousands_sep != '\0' && dollar_str.size() > 3)
		{
			std::string grouped;
			grouped.reserve(dollar_str.size() + dollar_str.size() / 3);
			int count = 0;
			for (int i = static_cast<int>(dollar_str.size()) - 1; i >= 0; --i)
			{
				grouped.insert(grouped.begin(), dollar_str[static_cast<std::size_t>(i)]);
				count++;
				if (count == 3 && i != 0)
				{
					grouped.insert(grouped.begin(), thousands_sep);
					count = 0;
				}
			}
			dollar_str = grouped;
		}

		std::string out;
		if (negative) out += "-";
		if (include_dollar_sign) out += "$";
		out += dollar_str;
		out += ".";
		if (rem_cents < 10ULL) out += "0";
		out += std::to_string(rem_cents);
		return out;
	}

	// ------------------------------------------------------------------------
	// 3. Exact Decimal Dollar String -> Integer Cents Parser
	//    Follows every rule in TODO_IDEAS.txt:
	//    - Optional '$' prefix (either "+$12.50", "-$12.50", "$12.50", "$-12.50" rejected unless clean)
	//    - Accepts '.' or ',' as decimal separator (never both / mixed)
	//    - Accepts leading-decimal inputs: ".3" -> 30, ",03" -> 3, "-.5" -> -50
	//    - Rejects > 2 fractional digits ("12.345" -> false)
	//    - Rejects overflow beyond int64_t cents
	//    - Zero floating-point operations
	// ------------------------------------------------------------------------
	inline bool try_parse_dollars_to_cents(std::string_view raw_text, bool allow_negative, std::int64_t& out_cents)
	{
		// Trim ASCII whitespace
		while (!raw_text.empty() && std::isspace(static_cast<unsigned char>(raw_text.front())))
			raw_text.remove_prefix(1);
		while (!raw_text.empty() && std::isspace(static_cast<unsigned char>(raw_text.back())))
			raw_text.remove_suffix(1);

		if (raw_text.empty()) return false;

		std::size_t i = 0;
		bool negative = false;
		bool saw_sign = false;

		if (raw_text[i] == '+' || raw_text[i] == '-')
		{
			negative = (raw_text[i] == '-');
			saw_sign = true;
			++i;
			if (i >= raw_text.size()) return false;
		}

		if (raw_text[i] == '$')
		{
			++i;
			if (i >= raw_text.size()) return false;
			// Also allow sign right after '$' if no sign came before '$' (e.g. "$-12.50")
			if (!saw_sign && (raw_text[i] == '+' || raw_text[i] == '-'))
			{
				negative = (raw_text[i] == '-');
				saw_sign = true;
				++i;
				if (i >= raw_text.size()) return false;
			}
		}

		if (negative && !allow_negative) return false;

		constexpr std::uint64_t kMaxPosCents = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max());
		constexpr std::uint64_t kMaxNegCents = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) + 1ULL;
		const std::uint64_t limit_cents = negative ? kMaxNegCents : kMaxPosCents;

		std::uint64_t whole_dollars = 0;
		std::uint64_t frac_cents = 0;
		int whole_digits = 0;
		int frac_digits = 0;
		bool in_fraction = false;
		char sep_char = '\0';

		for (; i < raw_text.size(); ++i)
		{
			const char c = raw_text[i];
			if (c == '.' || c == ',')
			{
				// Reject multiple or mixed separators
				if (in_fraction) return false;
				in_fraction = true;
				sep_char = c;
				continue;
			}

			if (!std::isdigit(static_cast<unsigned char>(c)))
			{
				return false;
			}

			const std::uint64_t digit = static_cast<std::uint64_t>(c - '0');
			if (!in_fraction)
			{
				whole_digits++;
				if (whole_dollars > (limit_cents / 100ULL - digit) / 10ULL)
				{
					return false; // Overflow
				}
				whole_dollars = whole_dollars * 10ULL + digit;
			}
			else
			{
				frac_digits++;
				if (frac_digits > 2)
				{
					return false; // Reject > 2 decimal places per TODO_IDEAS.txt
				}
				frac_cents = frac_cents * 10ULL + digit;
			}
		}

		// Must have at least one digit overall (e.g. "." or "$." is invalid; "12." is rejected as incomplete decimal)
		if (whole_digits == 0 && frac_digits == 0) return false;
		if (in_fraction && frac_digits == 0) return false;

		if (frac_digits == 1)
		{
			frac_cents *= 10ULL; // ".3" -> 30 cents, "12.3" -> 1230 cents
		}

		const std::uint64_t base_cents = whole_dollars * 100ULL;
		if (base_cents > limit_cents - frac_cents)
		{
			return false; // Overflow
		}

		const std::uint64_t total_cents = base_cents + frac_cents;
		if (!negative)
		{
			out_cents = static_cast<std::int64_t>(total_cents);
		}
		else
		{
			if (total_cents == kMaxNegCents)
				out_cents = std::numeric_limits<std::int64_t>::min();
			else
				out_cents = -static_cast<std::int64_t>(total_cents);
		}
		return true;
	}

	// ------------------------------------------------------------------------
	// 4. Exact Dollar Arithmetic Expression Evaluator
	//    Evaluates expressions like:
	//      "12.50 + 3"         -> 1550 cents ("15.50")
	//      "= $1200.50 + ,3"   -> 120080 cents ("1200.80")
	//      "= (10.25 + 4.75)*2"-> 3000 cents ("30.00")
	//    Supports +, -, *, / and parentheses using exact 64-bit cent arithmetic.
	// ------------------------------------------------------------------------
	class MoneyExpressionEvaluator
	{
	public:
		static bool evaluate_to_cents(std::string_view expr, bool allow_negative, std::int64_t& out_cents)
		{
			while (!expr.empty() && std::isspace(static_cast<unsigned char>(expr.front())))
				expr.remove_prefix(1);
			if (!expr.empty() && expr.front() == '=')
				expr.remove_prefix(1);

			Parser p(expr);
			std::int64_t val = 0;
			if (!p.parse_expr(val) || !p.at_end())
				return false;
			if (val < 0 && !allow_negative)
				return false;
			out_cents = val;
			return true;
		}

	private:
		struct Parser
		{
			std::string_view s;
			std::size_t pos = 0;

			explicit Parser(std::string_view sv) : s(sv) {}

			void skip_ws()
			{
				while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos])))
					pos++;
			}

			bool at_end()
			{
				skip_ws();
				return pos == s.size();
			}

			static bool safe_add(std::int64_t a, std::int64_t b, std::int64_t& out)
			{
				if (b > 0 && a > std::numeric_limits<std::int64_t>::max() - b) return false;
				if (b < 0 && a < std::numeric_limits<std::int64_t>::min() - b) return false;
				out = a + b;
				return true;
			}

			static bool safe_sub(std::int64_t a, std::int64_t b, std::int64_t& out)
			{
				if (b < 0 && a > std::numeric_limits<std::int64_t>::max() + b) return false;
				if (b > 0 && a < std::numeric_limits<std::int64_t>::min() + b) return false;
				out = a - b;
				return true;
			}

			// Both operands are scaled by 100 (cents).
			// For multiplication: (a_cents * b_cents) / 100 (must divide cleanly or round to nearest cent if exact).
			static bool safe_mul_cents(std::int64_t a_cents, std::int64_t b_cents, std::int64_t& out_cents)
			{
				// Use double-word check via long double / int64 bounds
				const double approx = static_cast<double>(a_cents) * static_cast<double>(b_cents) / 100.0;
				if (approx > static_cast<double>(std::numeric_limits<std::int64_t>::max()) * 0.999999 ||
					approx < static_cast<double>(std::numeric_limits<std::int64_t>::min()) * 0.999999)
					return false;
				// Reject if product overflows int64 before /100 when large
				if (a_cents != 0 && std::abs(b_cents) > std::numeric_limits<std::int64_t>::max() / std::abs(a_cents))
				{
					// Divide one side by 100 if exact whole dollar
					if (a_cents % 100 == 0)
						out_cents = (a_cents / 100) * b_cents;
					else if (b_cents % 100 == 0)
						out_cents = a_cents * (b_cents / 100);
					else
						return false;
					return true;
				}
				const std::int64_t prod = a_cents * b_cents;
				if (prod % 100 != 0) return false; // Reject sub-cent fractional products
				out_cents = prod / 100;
				return true;
			}

			static bool safe_div_cents(std::int64_t a_cents, std::int64_t b_cents, std::int64_t& out_cents)
			{
				if (b_cents == 0) return false;
				if (std::abs(a_cents) > std::numeric_limits<std::int64_t>::max() / 100)
					return false;
				const std::int64_t num = a_cents * 100;
				if (num % b_cents != 0) return false; // Reject non-exact cent division
				out_cents = num / b_cents;
				return true;
			}

			bool parse_expr(std::int64_t& out)
			{
				if (!parse_term(out)) return false;
				while (true)
				{
					skip_ws();
					if (pos < s.size() && (s[pos] == '+' || s[pos] == '-'))
					{
						const char op = s[pos++];
						std::int64_t rhs = 0;
						if (!parse_term(rhs)) return false;
						if (op == '+' && !safe_add(out, rhs, out)) return false;
						if (op == '-' && !safe_sub(out, rhs, out)) return false;
					}
					else break;
				}
				return true;
			}

			bool parse_term(std::int64_t& out)
			{
				if (!parse_factor(out)) return false;
				while (true)
				{
					skip_ws();
					if (pos < s.size() && (s[pos] == '*' || s[pos] == '/'))
					{
						const char op = s[pos++];
						std::int64_t rhs = 0;
						if (!parse_factor(rhs)) return false;
						if (op == '*' && !safe_mul_cents(out, rhs, out)) return false;
						if (op == '/' && !safe_div_cents(out, rhs, out)) return false;
					}
					else break;
				}
				return true;
			}

			bool parse_factor(std::int64_t& out)
			{
				skip_ws();
				if (pos >= s.size()) return false;

				if (s[pos] == '+' || s[pos] == '-')
				{
					const bool neg = (s[pos] == '-');
					pos++;
					std::int64_t inner = 0;
					if (!parse_factor(inner)) return false;
					if (neg)
					{
						if (inner == std::numeric_limits<std::int64_t>::min()) return false;
						inner = -inner;
					}
					out = inner;
					return true;
				}

				if (s[pos] == '(')
				{
					pos++;
					if (!parse_expr(out)) return false;
					skip_ws();
					if (pos >= s.size() || s[pos] != ')') return false;
					pos++;
					return true;
				}

				// Parse a money literal token: optional '$', digits, '.' or ','
				const std::size_t start = pos;
				if (s[pos] == '$') pos++;
				while (pos < s.size() && (std::isdigit(static_cast<unsigned char>(s[pos])) || s[pos] == '.' || s[pos] == ','))
				{
					pos++;
				}
				const std::string_view token = s.substr(start, pos - start);
				return try_parse_dollars_to_cents(token, true, out);
			}
		};
	};
} // namespace capitalist
