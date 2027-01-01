#include "core/gateway.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;

namespace {

const GatewayRules kRules{"ocw.example", 443, "the-key", true};

std::string request(std::string_view first, std::string_view headers = "") {
    return std::string(first) + " HTTP/1.1\r\n" + std::string(headers) + "\r\n";
}

int refused(const std::string& head, const GatewayRules& rules = kRules) {
    const auto result = forward(head, rules);
    return result ? 0 : result.error();
}

}  // namespace

TEST_CASE("a CARWINGS request goes to the server of the owner, with the key") {
    const std::string head = request("POST /WARCondelivbas/it-m_gw10/",
                                     "Host: biz.nissan-gev.com\r\nUser-Agent: NISSAN CARWINGS\r\nAuthorization: x\r\n"
                                     "Content-Type: application/x-carwings-nz\r\nContent-Length: 512\r\n"
                                     "Connection: Keep-Alive\r\nExpect: 100-continue\r\n");
    const auto result = forward(head, kRules);
    REQUIRE(result);
    CHECK(result->host == "ocw.example");
    CHECK(result->body_size == 512);
    CHECK(result->wants_continue);
    CHECK(result->head ==
          "POST /WARCondelivbas/it-m_gw10/ HTTP/1.1\r\nHost: ocw.example\r\nUser-Agent: NISSAN CARWINGS\r\n"
          "Content-Type: application/x-carwings-nz\r\nContent-Length: 512\r\nAuthorization: Bearer the-key\r\n"
          "Connection: close\r\n\r\n");

    CHECK(refused(head, {}) == 403);
    CHECK(forward(head, {"ocw.example", 8443, "", false})->head.contains("Host: ocw.example:8443\r\n"));
}

TEST_CASE("another site never sees the key") {
    for (const auto& head : {request("GET /a?b=c", "Host: example.org:80\r\nAuthorization: mine\r\n"),
                             request("GET http://example.org/a?b=c", "Host: other\r\nAuthorization: mine\r\n")}) {
        const auto result = forward(head, kRules);
        REQUIRE(result);
        CHECK(result->host == "example.org");
        CHECK(result->head == "GET /a?b=c HTTP/1.1\r\nHost: example.org\r\nAuthorization: mine\r\nConnection: close\r\n\r\n");
    }
    CHECK(refused(request("GET /", "Host: example.org\r\n"), {"ocw.example", 443, "the-key", false}) == 403);
}

TEST_CASE("the unit cannot look into the network of the house") {
    for (const char* host : {"192.168.1.1", "router", "printer.local", "10.0.0.1:80", "example.org:8080", "[::1]", "a..b", "",
                             "3232235777", "0x7f.1", "user@example.org"}) {
        CAPTURE(host);
        CHECK(refused(request("GET /", "Host: " + std::string(host) + "\r\n")) == 403);
    }
}

TEST_CASE("unclear requests are refused") {
    CHECK(refused("GET / HTTP/1.1\r\n") == 400);
    CHECK(refused("GET /\r\n\r\n") == 400);
    CHECK(refused("\r\n\r\n") == 400);
    CHECK(refused("GET / HTTP/2\r\nHost: example.org\r\n\r\n") == 400);
    CHECK(refused(request("GET /", "Host: example.org\r\nHost: b.example\r\n")) == 400);
    CHECK(refused(request("GET /", "Host: example.org\r\n folded: x\r\n")) == 400);
    CHECK(refused(request("GET /", "Host: example.org\nX: y\r\n")) == 400);
    CHECK(refused(request("POST /", "Host: example.org\r\nContent-Length: 5\r\nContent-Length: 6\r\n")) == 400);
    CHECK(refused(request("POST /", "Host: example.org\r\nContent-Length: -5\r\n")) == 400);
    CHECK(refused(request("POST /", "Host: example.org\r\nTransfer-Encoding: chunked\r\n")) == 411);
    CHECK(refused(request("CONNECT example.org:443")) == 405);
    CHECK_FALSE(head_size("GET / HTTP/1.1\r\n"));
    CHECK(head_size("GET / HTTP/1.1\r\n\r\nbody") == 18);
}

TEST_CASE("the answer never mentions https to the unit") {
    const auto moved = answer("HTTP/1.1 301 Moved\r\nLocation: https://example.org/b\r\nStrict-Transport-Security: max-age=1\r\n"
                              "Content-Length: 0\r\nConnection: keep-alive\r\n\r\n", false);
    REQUIRE(moved);
    CHECK(moved->head ==
          "HTTP/1.1 301 Moved\r\nLocation: http://example.org/b\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    CHECK(moved->body_size == 0);
    CHECK_FALSE(answer("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n", false)->body_size);
    CHECK(answer("HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\n", true)->body_size == 0);
    CHECK(answer("HTTP/1.1 304 \r\nContent-Length: 9\r\n\r\n", false)->body_size == 0);
    CHECK_FALSE(answer("SSH-2.0\r\n\r\n", false));
    CHECK_FALSE(answer("HTTP/1.1 200 OK\r\nContent-Length: x\r\n\r\n", false));
}

TEST_CASE("every name has our address") {
    using namespace std::string_literals;
    const std::string question = "\3biz\12nissan-gev\3com\0\0\1\0\1"s;
    const std::string query = "\x12\x34\1\0\0\1\0\0\0\0\0\0"s + question;
    CHECK(dns_answer(query, 0x0A404040) ==
          "\x12\x34\x81\x80\0\1\0\1\0\0\0\0"s + question + "\xC0\x0C\0\1\0\1\0\0\0\x3C\0\4\x0A\x40\x40\x40"s);
    std::string ipv6 = query;
    ipv6[ipv6.size() - 3] = 28;
    CHECK(dns_answer(ipv6, 1).substr(4, 4) == "\0\1\0\0"s);
    for (std::size_t size = 0; size < query.size(); ++size) CHECK(dns_answer(query.substr(0, size), 1).empty());
    std::string response = query;
    response[2] = '\x80';
    CHECK(dns_answer(response, 1).empty());
}

TEST_CASE("the data limit is per day") {
    const WallTime noon = *parse_time("2027-01-01T12:00:00Z");
    DataBudget budget;
    budget.add(900'000, std::nullopt);  // before the clock is set
    CHECK(budget.left(1, std::nullopt));
    budget.add(600'000, noon);
    budget.add(500'000, noon);
    CHECK_FALSE(budget.left(1, noon));
    CHECK_FALSE(budget.left(1, std::nullopt));
    CHECK(budget.left(2, noon));
    CHECK(budget.left(1, noon + std::chrono::hours(12)));
}
