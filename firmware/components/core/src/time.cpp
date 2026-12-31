#include "core/time.hpp"

#include <cstdio>

namespace chlorophyll {
namespace {

// Reads fixed-width fields one after the other. After a failure, stays failed.
class Scanner {
public:
    explicit Scanner(std::string_view text) : text_(text) {}

    int number(std::size_t digits) {
        if (text_.size() < digits) return fail();
        int value = 0;
        for (char c : text_.substr(0, digits)) {
            if (c < '0' || c > '9') return fail();
            value = value * 10 + (c - '0');
        }
        text_.remove_prefix(digits);
        return value;
    }

    bool accept(char c) {
        if (!text_.starts_with(c)) return false;
        text_.remove_prefix(1);
        return true;
    }

    void expect(char c) {
        if (!accept(c)) fail();
    }

    void skip_digits() {
        number(1);
        while (!text_.empty() && text_.front() >= '0' && text_.front() <= '9') text_.remove_prefix(1);
    }

    bool finished() const { return ok_ && text_.empty(); }

private:
    int fail() {
        ok_ = false;
        text_ = {};
        return 0;
    }

    std::string_view text_;
    bool ok_ = true;
};

}  // namespace

std::optional<WallTime> parse_time(std::string_view text) {
    using namespace std::chrono;
    Scanner scan(text);
    const int y = scan.number(4);
    scan.expect('-');
    const int m = scan.number(2);
    scan.expect('-');
    const int d = scan.number(2);
    scan.expect('T');
    const int hour = scan.number(2);
    scan.expect(':');
    const int minute = scan.number(2);
    scan.expect(':');
    const int second = scan.number(2);
    if (scan.accept('.')) scan.skip_digits();

    minutes offset{0};
    if (!scan.accept('Z')) {
        const bool west = scan.accept('-');
        if (!west) scan.expect('+');
        const int offset_hours = scan.number(2);
        scan.expect(':');
        const int offset_minutes = scan.number(2);
        if (offset_hours > 14 || offset_minutes > 59) return std::nullopt;
        offset = hours{offset_hours} + minutes{offset_minutes};
        if (west) offset = -offset;
    }

    const year_month_day date{year{y}, month(m), day(d)};
    if (!scan.finished() || !date.ok() || hour > 23 || minute > 59 || second > 59) return std::nullopt;
    return sys_days{date} + hours{hour} + minutes{minute} + seconds{second} - offset;
}

std::string format_time(WallTime time) {
    using namespace std::chrono;
    const auto midnight = floor<days>(time);
    const year_month_day date{midnight};
    const hh_mm_ss clock{time - midnight};
    char text[40];
    std::snprintf(text, sizeof text, "%04d-%02u-%02uT%02d:%02d:%02dZ", static_cast<int>(date.year()),
                  static_cast<unsigned>(date.month()), static_cast<unsigned>(date.day()),
                  static_cast<int>(clock.hours().count()), static_cast<int>(clock.minutes().count()),
                  static_cast<int>(clock.seconds().count()));
    return text;
}

}  // namespace chlorophyll
