#include "MoneyAndDateSystem.h"
#include <iostream>

using namespace capitalist;

static int tests_run = 0;
static int tests_passed = 0;

void check(bool cond, const char* msg)
{
    ++tests_run;
    if (cond)
    {
        ++tests_passed;
    }
    else
    {
        std::cerr << "[FAIL] " << msg << "\n";
    }
}

int main()
{
    std::cout << "=== Testing MoneyAndDateSystem.h (TODO_IDEAS Work Package 1) ===\n";

    // 1. Date formatting tests (Holocene 5-digit formatting)
    // Unix epoch 0 (1970 CE) -> 01/01/11970 HE
    check(format_unix_seconds_ddmmyyyy_slash(0) == "01/01/11970", "Unix epoch 0 (1970 CE) -> 01/01/11970 HE");
    // Campaign antiquity timestamp -61375624918 (25 CE) -> 30/01/10025 HE
    check(format_unix_seconds_ddmmyyyy_slash(-61375624918LL) == "30/01/10025", "Antiquity 25 CE unix time -61375624918 -> 30/01/10025 HE");
    // Year 00025 HE (~9975 BCE, 12,000 years ago) -> 30/01/00025 HE
    CalendarDate y25_he = CalendarDate::from_civil_holocene(30, 1, 25);
    check(format_date_ddmmyyyy_slash(y25_he) == "30/01/00025", "Year 00025 HE date -> 30/01/00025");

    // 2. Money formatting tests
    check(format_cents_exact_dollars(0) == "$0.00", "0 cents -> $0.00");
    check(format_cents_exact_dollars(120000) == "$1200.00", "120000 cents -> $1200.00");
    check(format_cents_exact_dollars(120050) == "$1200.50", "120050 cents -> $1200.50");
    check(format_cents_exact_dollars(3) == "$0.03", "3 cents -> $0.03");
    check(format_cents_exact_dollars(-1234) == "-$12.34", "-1234 cents -> -$12.34");
    check(format_cents_exact_dollars(1550, false) == "15.50", "plain input 1550 -> 15.50");

    // 3. Exact decimal dollar parsing tests (from TODO_IDEAS.txt)
    {
        std::int64_t cents = 0;
        check(try_parse_dollars_to_cents("$1200", true, cents) && cents == 120000, "$1200 -> 120000 cents");
        check(try_parse_dollars_to_cents("$1200.5", true, cents) && cents == 120050, "$1200.5 -> 120050 cents");
        check(try_parse_dollars_to_cents("1200.50", true, cents) && cents == 120050, "1200.50 -> 120050 cents");
        check(try_parse_dollars_to_cents("12,34", true, cents) && cents == 1234, "12,34 -> 1234 cents");
        check(try_parse_dollars_to_cents(".3", true, cents) && cents == 30, ".3 -> 30 cents");
        check(try_parse_dollars_to_cents(",03", true, cents) && cents == 3, ",03 -> 3 cents");
        check(try_parse_dollars_to_cents("-$45,05", true, cents) && cents == -4505, "-$45,05 -> -4505 cents");
        check(!try_parse_dollars_to_cents("-$45,05", false, cents), "Reject negative when allow_negative=false");

        // Invalid cases that must be rejected
        check(!try_parse_dollars_to_cents("12.345", true, cents), "Reject >2 fractional digits: 12.345");
        check(!try_parse_dollars_to_cents("12.3.4", true, cents), "Reject multiple separators: 12.3.4");
        check(!try_parse_dollars_to_cents("12,3.4", true, cents), "Reject mixed multiple separators: 12,3.4");
        check(!try_parse_dollars_to_cents("$", true, cents), "Reject bare dollar sign: $");
        check(!try_parse_dollars_to_cents(".", true, cents), "Reject bare dot: .");
        check(!try_parse_dollars_to_cents("999999999999999999999", true, cents), "Reject 64-bit integer overflow");
    }

    // 4. Dollar formula arithmetic tests (from TODO_IDEAS.txt)
    {
        std::int64_t cents = 0;
        check(MoneyExpressionEvaluator::evaluate_to_cents("12.50 + 3", true, cents) && cents == 1550, "12.50 + 3 -> 1550 cents ($15.50)");
        check(MoneyExpressionEvaluator::evaluate_to_cents("=12,50 + .3 - ,05", true, cents) && cents == 1275, "=12,50 + .3 - ,05 -> 1275 cents ($12.75)");
        check(MoneyExpressionEvaluator::evaluate_to_cents("($100.25 + $49.75) * 2", true, cents) && cents == 30000, "($100.25 + $49.75) * 2 -> 30000 cents ($300.00)");
        check(MoneyExpressionEvaluator::evaluate_to_cents("$10 / 4", true, cents) && cents == 250, "$10 / 4 -> 250 cents ($2.50)");
        check(MoneyExpressionEvaluator::evaluate_to_cents("$100 * 0.05", true, cents) && cents == 500, "$100 * 0.05 -> 500 cents ($5.00)");
        check(!MoneyExpressionEvaluator::evaluate_to_cents("100 / 0", true, cents), "Reject division by zero");
    }

    std::cout << "Passed " << tests_passed << " / " << tests_run << " assertions.\n";
    return (tests_passed == tests_run) ? 0 : 1;
}
