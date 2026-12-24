#pragma once

#include <string>
#include <cctype>
#include <limits>

using namespace std;

class Money {
private:
	int64_t centValue;
	
	static bool tryParseInt64(const string& text, bool allow_negative, int64_t& out_value) {
		if (text.empty()) return false;
		
		size_t i = 0;
		bool negative = false;
		
		if (text[0] == '-' || text[0] == '+') {
			if (text[0] == '-') {
				if (!allow_negative) return false;
				negative = true;
			}
			i = 1;
			if (i >= text.size()) return false;
		}
		
		int64_t value = 0;
		for (; i < text.size(); ++i) {
			const unsigned char ch = static_cast<unsigned char>(text[i]);
			if (!std::isdigit(ch)) return false;
			
			const int digit = ch - '0';
			if (value > (numeric_limits<int64_t>::max() - digit) / 10) return false;
			value = value * 10 + digit;
		}
		
		out_value = negative ? -value : value;
		return true;
	}
	
	static bool safeMultiply(int64_t value, int64_t multiplier, int64_t& out_value) {
		if (multiplier == 0) {
			out_value = 0;
			return true;
		}
		
		if (value > 0) {
			if (value > numeric_limits<int64_t>::max() / multiplier) return false;
		}
		else if (value < 0) {
			if (value < numeric_limits<int64_t>::min() / multiplier) return false;
		}
		
		out_value = value * multiplier;
		return true;
	}

public:
	Money() : centValue(0) {}
	Money(int64_t cents) : centValue(cents) {}

	int64_t getCentValue() const { return centValue; }
	void setCentValue(int64_t cv) {
		centValue = cv;
	}

	int64_t getDollarValue() const { return centValue / 100; }

	// Strict integer-only parser for dollar input. Returns false on invalid input.
	bool setFromDollarsString(const string& text, bool allow_negative) {
		int64_t dollars = 0;
		if (!tryParseInt64(text, allow_negative, dollars)) return false;
		
		int64_t cents = 0;
		if (!safeMultiply(dollars, 100, cents)) return false;
		
		centValue = cents;
		return true;
	}
	
	// Strict integer-only parser for cent input. Returns false on invalid input.
	bool setFromCentsString(const string& text, bool allow_negative) {
		int64_t cents = 0;
		if (!tryParseInt64(text, allow_negative, cents)) return false;
		
		centValue = cents;
		return true;
	}

	std::string getStringValue() const {
		int64_t absCents = centValue < 0 ? -centValue : centValue;
		int64_t dollars = absCents / 100;
		int remainingCents = absCents % 100;

		string num = std::to_string(dollars);
		string dollarStr;
		int count = 0;
		for (int i = static_cast<int>(num.size()) - 1; i >= 0; --i) {
			dollarStr.insert(dollarStr.begin(), num[i]);
			count++;
			if (count == 3 && i != 0) {
				dollarStr.insert(dollarStr.begin(), ' ');
				count = 0;
			}
		}

		string result = (centValue < 0 ? "-$" : "$");
		result += dollarStr;
		result += ".";
		if (remainingCents < 10) result += "0";
		result += std::to_string(remainingCents);

		return result;
	}
};
