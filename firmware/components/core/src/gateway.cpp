#include "core/gateway.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <vector>

namespace chlorophyll {
namespace {

// The address of CARWINGS in every car, whatever the host name: http://biz.nissan-gev.com/WARCondelivbas/it-m_gw10/
constexpr std::string_view kCarwingsPath = "/WARCondelivbas/";
constexpr std::string_view kLineEnd = "\r\n";

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

bool same(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](char x, char y) { return lower(x) == lower(y); });
}

std::string_view trimmed(std::string_view text) {
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) text.remove_prefix(1);
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) text.remove_suffix(1);
    return text;
}

struct Header {
    std::string_view name, value;
};

struct Head {
    std::string_view first_line;
    std::vector<Header> headers;

    // More than one is a way to make two programs read two different messages.
    bool repeated(std::string_view name) const {
        return std::ranges::count_if(headers, [&](const Header& h) { return same(h.name, name); }) > 1;
    }
    std::optional<std::string_view> find(std::string_view name) const {
        const auto found = std::ranges::find_if(headers, [&](const Header& h) { return same(h.name, name); });
        return found == headers.end() ? std::nullopt : std::optional(found->value);
    }
};

std::optional<Head> parse(std::string_view text) {
    if (!text.ends_with("\r\n\r\n")) return std::nullopt;
    text.remove_suffix(2);
    Head head;
    while (!text.empty()) {
        const auto end = text.find(kLineEnd);
        const std::string_view line = text.substr(0, end);
        text.remove_prefix(end + 2);
        if (std::ranges::any_of(line, [](unsigned char c) { return (c < 0x20 && c != '\t') || c == 0x7F; })) return std::nullopt;
        if (head.first_line.empty()) {
            if (line.empty()) return std::nullopt;
            head.first_line = line;
            continue;
        }
        const auto colon = line.find(':');
        if (colon == line.npos || colon == 0 || line.substr(0, colon).find_first_of(" \t") != line.npos) return std::nullopt;
        head.headers.push_back({line.substr(0, colon), trimmed(line.substr(colon + 1))});
    }
    return head;
}

std::optional<std::uint64_t> number(std::string_view text) {
    std::uint64_t value = 0;
    const auto [stop, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || stop != text.data() + text.size()) return std::nullopt;
    return value;
}

// A name with a dot, and not an address: the unit has no business in the network of the house.
bool public_name(std::string_view host) {
    const auto allowed = [](char c) {
        return (lower(c) >= 'a' && lower(c) <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.';
    };
    if (host.empty() || host.size() > 253 || !std::ranges::all_of(host, allowed)) return false;
    const auto dot = host.rfind('.');
    if (dot == host.npos || dot == 0 || host.contains("..")) return false;
    const std::string_view last = host.substr(dot + 1);
    return !last.empty() && lower(last.front()) >= 'a' && !same(last, "local");
}

void add(std::string& head, std::string_view name, std::string_view value) {
    head.append(name).append(": ").append(value).append(kLineEnd);
}

bool any_of(std::string_view name, std::initializer_list<std::string_view> names) {
    return std::ranges::any_of(names, [&](std::string_view other) { return same(name, other); });
}

}  // namespace

std::optional<std::size_t> head_size(std::string_view received) {
    const auto end = received.find("\r\n\r\n");
    return end == received.npos ? std::nullopt : std::optional(end + 4);
}

std::expected<Forward, int> forward(std::string_view text, const GatewayRules& rules) {
    const auto head = parse(text);
    if (!head) return std::unexpected(400);
    const auto space = head->first_line.find(' ');
    const auto last = head->first_line.rfind(' ');
    if (space == head->first_line.npos || last == space || space == 0) return std::unexpected(400);
    const std::string_view method = head->first_line.substr(0, space);
    const std::string_view version = head->first_line.substr(last + 1);
    std::string_view target = head->first_line.substr(space + 1, last - space - 1);
    if ((version != "HTTP/1.0" && version != "HTTP/1.1") || target.contains(' ')) return std::unexpected(400);
    if (method == "CONNECT") return std::unexpected(405);
    if (head->repeated("Host") || head->repeated("Content-Length")) return std::unexpected(400);
    if (head->find("Transfer-Encoding")) return std::unexpected(411);

    // The long form is for a unit that was told of a proxy.
    std::string_view host = head->find("Host").value_or("");
    constexpr std::string_view kScheme = "http://";
    if (target.size() > kScheme.size() && same(target.substr(0, kScheme.size()), kScheme)) {
        target.remove_prefix(kScheme.size());
        const auto slash = std::min(target.find('/'), target.size());
        host = target.substr(0, slash);
        target.remove_prefix(slash);
        if (target.empty()) target = "/";
    }
    if (!target.starts_with('/')) return std::unexpected(400);
    if (host.ends_with(":80")) host.remove_suffix(3);

    Forward result;
    result.carwings = target.starts_with(kCarwingsPath);
    if (result.carwings) {
        if (rules.carwings_host.empty()) return std::unexpected(403);
        result.host = rules.carwings_host;
        result.port = rules.carwings_port;
    } else {
        if (!rules.other_sites || !public_name(host)) return std::unexpected(403);
        result.host = host;
    }
    if (const auto size = head->find("Content-Length")) {
        const auto value = number(*size);
        if (!value) return std::unexpected(400);
        result.body_size = *value;
    }
    result.wants_continue = same(head->find("Expect").value_or(""), "100-continue");

    result.head.append(method).append(" ").append(target).append(" ").append(version).append(kLineEnd);
    add(result.head, "Host", result.port == 443 ? result.host : result.host + ":" + std::to_string(result.port));
    for (const Header& header : head->headers) {
        if (any_of(header.name, {"Host", "Connection", "Proxy-Connection", "Proxy-Authorization", "Keep-Alive", "Expect",
                                 "Upgrade", "TE"})) {
            continue;
        }
        if (result.carwings && same(header.name, "Authorization")) continue;
        add(result.head, header.name, header.value);
    }
    if (result.carwings && !rules.carwings_key.empty()) add(result.head, "Authorization", "Bearer " + rules.carwings_key);
    result.head.append("Connection: close\r\n\r\n");
    return result;
}

std::optional<Answer> answer(std::string_view text, bool head_only) {
    const auto head = parse(text);
    if (!head || !head->first_line.starts_with("HTTP/1.") || head->first_line.size() < 12) return std::nullopt;
    const auto status = number(head->first_line.substr(9, 3));
    if (!status || *status < 200 || head->repeated("Content-Length")) return std::nullopt;

    Answer result;
    result.head.append(head->first_line).append(kLineEnd);
    for (const Header& header : head->headers) {
        if (any_of(header.name, {"Connection", "Keep-Alive", "Strict-Transport-Security", "Alt-Svc", "Upgrade"})) continue;
        constexpr std::string_view kSecure = "https://";
        if (same(header.name, "Location") && same(header.value.substr(0, kSecure.size()), kSecure)) {
            add(result.head, header.name, "http://" + std::string(header.value.substr(kSecure.size())));
        } else {
            add(result.head, header.name, header.value);
        }
    }
    result.head.append("Connection: close\r\n\r\n");

    if (head_only || *status == 204 || *status == 304) {
        result.body_size = 0;
    } else if (const auto size = head->find("Content-Length"); size && !head->find("Transfer-Encoding")) {
        result.body_size = number(*size);
        if (!result.body_size) return std::nullopt;
    }
    return result;
}

std::string refusal(int status) {
    const std::string_view reason = [&]() -> std::string_view {
        switch (status) {
            case 400: return "Bad Request";
            case 403: return "Forbidden";
            case 405: return "Method Not Allowed";
            case 411: return "Length Required";
            case 431: return "Request Header Fields Too Large";
            case 502: return "Bad Gateway";
            default: return "Service Unavailable";
        }
    }();
    return "HTTP/1.1 " + std::to_string(status) + " " + std::string(reason) +
           "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
}

std::string dns_answer(std::string_view query, std::uint32_t address) {
    constexpr std::size_t kHeader = 12;
    const auto byte = [&](std::size_t i) { return static_cast<unsigned char>(query[i]); };
    const auto word = [&](std::size_t i) { return byte(i) << 8 | byte(i + 1); };
    // One question, and nothing unusual.
    if (query.size() < kHeader || query.size() > 512 || byte(2) & 0xF8 || word(4) != 1) return {};
    std::size_t end = kHeader;
    while (end < query.size() && byte(end) != 0) {
        if (byte(end) > 63) return {};
        end += byte(end) + 1u;
    }
    if (end + 5 > query.size()) return {};
    const bool for_ipv4 = word(end + 1) == 1 && word(end + 3) == 1;
    end += 5;

    const auto bytes = [](std::initializer_list<unsigned> values) {
        std::string text;
        for (const unsigned value : values) text += static_cast<char>(value);
        return text;
    };
    std::string result(query.substr(0, 2));
    result += bytes({0x80u | (byte(2) & 1u), 0x80, 0, 1, 0, for_ipv4, 0, 0, 0, 0});
    result += query.substr(kHeader, end - kHeader);
    if (for_ipv4) {
        result += bytes({0xC0, kHeader, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4,  // for one minute
                         address >> 24, address >> 16 & 0xFF, address >> 8 & 0xFF, address & 0xFF});
    }
    return result;
}

void DataBudget::add(std::uint64_t bytes, std::optional<WallTime> time) {
    if (time) {
        const std::int64_t today = std::chrono::floor<std::chrono::days>(*time).time_since_epoch().count();
        if (today != day_) day_ = today, used_ = 0;
    }
    used_ += bytes;
}

bool DataBudget::left(int megabytes_per_day, std::optional<WallTime> time) const {
    const bool new_day = time && std::chrono::floor<std::chrono::days>(*time).time_since_epoch().count() != day_;
    return new_day || used_ < static_cast<std::uint64_t>(megabytes_per_day) * 1'000'000;
}

}  // namespace chlorophyll
