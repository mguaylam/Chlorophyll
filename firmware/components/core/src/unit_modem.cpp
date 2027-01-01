#include "core/unit_modem.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace chlorophyll {
namespace {

constexpr std::size_t kLongestLine = 512;  // the longest command of the factory TCU takes 248

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

std::string lower(std::string_view text) {
    std::string result(text);
    std::ranges::transform(result, result.begin(), [](char c) { return lower(c); });
    return result;
}

std::string_view unquoted(std::string_view text) {
    if (text.size() >= 2 && text.front() == '"' && text.back() == '"') return text.substr(1, text.size() - 2);
    return text;
}

// Anything else could end a line of ours.
bool printable(std::string_view text) {
    return std::ranges::all_of(text, [](char c) { return c >= 0x20 && c < 0x7F; });
}

std::vector<std::string_view> split(std::string_view text) {
    std::vector<std::string_view> parts;
    while (true) {
        const auto comma = text.find(',');
        parts.push_back(text.substr(0, comma));
        if (comma == text.npos) return parts;
        text.remove_prefix(comma + 1);
    }
}

struct Range {
    std::uint64_t low, high;
};

bool within(std::string_view value, std::span<const Range> ranges) {
    const auto parts = split(value);
    if (parts.size() != ranges.size()) return false;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        std::uint64_t number = 0;
        const char* end = parts[i].data() + parts[i].size();
        const auto [stop, error] = std::from_chars(parts[i].data(), end, number);
        if (error != std::errc{} || stop != end || number < ranges[i].low || number > ranges[i].high) return false;
    }
    return true;
}

constexpr std::array<Range, 14> kNaviInfo{{{0, 1}, {0, 1}, {20000101000000, 23001231235959}, {0, 1}, {0, 1},
                                           {0, 90}, {0, 60}, {0, 6000}, {0, 180}, {0, 60}, {0, 6000},
                                           {0, 1}, {0, 1023}, {0, 1023}}};
constexpr std::string_view kNaviInfoRanges =
    "+XNAD_NAVI_Info_sent:(0,1),(0,1),(20000101000000-23001231235959),(0,1),(0,1),(0-90),(0-60),(0-6000),(0-180),"
    "(0-60),(0-6000),(0,1),(0-1023),(0-1023)";
constexpr std::array<Range, 3> kEvService{{{0, 1}, {0, 1440}, {0, 1}}};

void add(std::string& lines, std::string_view line) { lines.append("\r\n").append(line).append("\r\n"); }

}  // namespace

std::string UnitModem::on_byte(char byte, bool online) {
    std::string answer;
    if (echo_) answer = byte;
    if (byte == '\b' && !line_.empty()) line_.pop_back();
    if (byte == '\b' || byte == '\n') return answer;
    if (byte != '\r') {
        if (line_.size() < kLongestLine) line_ += byte;
        else too_long_ = true;
        return answer;
    }
    const std::string line = std::exchange(line_, {});
    if (std::exchange(too_long_, false)) return answer + final(Result::kError);
    return answer + run(line, online);
}

std::string UnitModem::on_hang_up() {
    dialled_ = false;
    line_.clear();
    return final(Result::kNoCarrier);
}

std::string UnitModem::run(std::string_view line, bool online) {
    // Anything before AT is noise, for example the end of a PPP connection.
    const std::string folded = lower(line);
    const auto start = folded.find("at");
    if (start == folded.npos) return {};
    std::string_view rest = line.substr(start + 2);

    std::string lines;
    Result result = Result::kOk;
    while (!rest.empty() && result == Result::kOk) {
        const char letter = lower(rest.front());
        if (letter == ' ' || letter == ';') {
            rest.remove_prefix(1);
        } else if (letter == '+') {
            bool quoted = false;
            std::size_t end = 0;
            for (; end < rest.size() && (quoted || rest[end] != ';'); ++end) quoted ^= rest[end] == '"';
            result = extended(rest.substr(1, end - 1), online, lines);
            rest.remove_prefix(end);
        } else if (letter == 'd') {
            // *99# or *99***1#, with or without T.
            const auto number = rest.find('*');
            const bool data = number <= 2 && rest.substr(number).starts_with("*99") && rest.contains('#');
            dialled_ = data && online;
            result = dialled_ ? Result::kConnect : Result::kNoCarrier;
        } else {
            rest.remove_prefix(1);
            if (letter == '&' && !rest.empty()) rest.remove_prefix(1);
            if (letter == 's') {  // a register: taken, without effect
                rest.remove_prefix(std::min(rest.find_first_not_of("0123456789=?"), rest.size()));
                continue;
            }
            const auto digits = std::min(rest.find_first_not_of("0123456789"), rest.size());
            const bool on = digits > 0 && rest.front() != '0';
            rest.remove_prefix(digits);
            switch (letter) {
                case 'e': echo_ = on; break;
                case 'v': words_ = on; break;
                case 'q': quiet_ = on; break;
                case 'z': echo_ = words_ = true, quiet_ = false; break;
                case 'i': add(lines, "Chlorophyll"); break;
                case '&': case 'h': case 'x': case 'l': case 'm': break;
                default: refused_ = std::string(1, letter), result = Result::kError; break;
            }
        }
    }
    return lines + final(result);
}

UnitModem::Result UnitModem::extended(std::string_view command, bool online, std::string& lines) {
    const auto end = std::min(command.find_first_of("=?"), command.size());
    const std::string name = lower(command.substr(0, end));
    std::string_view value = command.substr(end);
    char form = 'x';  // execute
    if (value.starts_with("=?")) {
        form = 't';  // test
    } else if (!value.empty()) {
        form = value.front() == '=' ? 's' : 'r';  // set, read
        value.remove_prefix(1);
    }

    const auto say = [&](std::string_view line) {
        add(lines, line);
        return Result::kOk;
    };
    if (name.starts_with("xnad")) {
        const Result result = nad(std::string_view(name).substr(4), form, value, lines);
        if (result == Result::kError) refused_ = name + form;
        return result;
    }

    // The usual commands of a modem before a dial. Which ones the unit sends is still to be measured.
    if (name == "cgdcont" && form == 's' && printable(value) && value.size() < 200) {
        context_ = value;
        return Result::kOk;
    }
    if (name == "cgdcont" && form == 'r') return context_.empty() ? Result::kOk : say("+CGDCONT: " + context_);
    if ((name == "cgatt" || name == "cgact") && form == 'r') {
        const std::string state = online ? "1" : "0";
        return say(name == "cgatt" ? "+CGATT: " + state : "+CGACT: 1," + state);
    }
    if ((name == "creg" || name == "cgreg") && form == 'r') {
        return say((name == "creg" ? "+CREG: 0," : "+CGREG: 0,") + std::string(online ? "1" : "2"));
    }
    if (name == "csq" && form == 'x') return say(online ? "+CSQ: 20,99" : "+CSQ: 99,99");
    if (name == "cpin" && form == 'r') return say("+CPIN: READY");
    for (const std::string_view taken : {"cmee", "cgatt", "cgact", "creg", "cgreg", "cfun", "cgqreq", "cgqmin", "xdns"}) {
        if (name == taken && form == 's') return Result::kOk;
    }
    refused_ = name + form;
    return Result::kError;
}

UnitModem::Result UnitModem::nad(std::string_view name, char form, std::string_view value, std::string& lines) {
    const auto say = [&](std::string_view line) {
        add(lines, line);
        return Result::kOk;
    };
    const auto quoted = [](std::string_view start, std::string_view text) {
        return std::string(start).append(":\"").append(text).append("\"");
    };
    constexpr std::string_view kParams = "_dcm_params_";

    if (name == "_navi_info_sent") {
        // Position and time of the unit. Checked as the factory TCU did; nothing uses them yet.
        if (form == 's') return within(value, kNaviInfo) ? Result::kOk : Result::kError;
        if (form == 't') return say(kNaviInfoRanges);
    } else if (name == "_diccidser" && form == 'r') {
        return say(quoted("+XNAD_DICCIDSER", ""));  // the SIM card, with the modem
    } else if ((name == "_driver_information_send_permission" || name == "_dcm_reset") && form == 'x') {
        return Result::kOk;
    } else if (name == "pidctrl") {
        if (form == 'r') return say(std::string("+XNADPIDCTRL: ") + pid_control_);
        if (form == 't') return say("+XNADPIDCTRL: (0,1)");
        if (form == 's' && (value == "0" || value == "1")) return pid_control_ = value[0], Result::kOk;
    } else if (name.starts_with(kParams)) {
        name.remove_prefix(kParams.size());
        if (name == "vin" && form == 'r') return say(quoted("+XNAD_DCM_Params_VIN", identity_.vin));
        if (name == "dcm_id" && form == 'r') return say(quoted("+XNAD_DCM_Params_DCM_ID", identity_.dcm_id));
        if (name == "dcm_ver" && form == 'r') return say(quoted("+XNAD_DCM_Params_DCM_VER", "   0000000"));
        if (name == "navi_id" && form == 'r') return say(quoted("+XNAD_DCM_Params_NAVI_ID", identity_.navi_id));
        if (name == "navi_id" && form == 's') {
            const std::string_view id = unquoted(value);
            if (id.empty() || id.size() > 12 || !printable(id) || id.contains('"')) return Result::kError;
            identity_.navi_id = id;
            return Result::kOk;
        }
        // The login that the factory TCU used with its own server: of no use here, and not kept.
        if (name == "pin" && form == 's') return split(value).size() == 2 ? Result::kOk : Result::kError;
        if (name == "chg_hist" && form == 'r') return say("+XNAD_DCM_Params_CHG_HIST:0");
        if (name == "chg_hist" && form == 't') return say("+XNAD_DCM_Params_CHG_HIST=(0-3)");
        if (name == "pre_ac_hist" && form == 'r') return say("+XNAD_DCM_Params_PRE_AC_HIST:0");
        if (name == "ev_svc" && form == 'r') return say("+XNAD_DCM_Params_EV_SVC:" + ev_service_);
        if (name == "ev_svc" && form == 't') return say("+XNAD_DCM_Params_EV_SVC:(0,1),(0-1440),(0,1)");
        if (name == "ev_svc" && form == 's' && within(value, kEvService)) return ev_service_ = value, Result::kOk;
    }
    return Result::kError;
}

std::string UnitModem::final(Result result) const {
    if (quiet_) return {};
    constexpr std::array<std::string_view, 4> kWords{"OK", "CONNECT", "NO CARRIER", "ERROR"};
    constexpr std::array<std::string_view, 4> kNumbers{"0", "1", "3", "4"};
    const auto index = static_cast<std::size_t>(result);
    if (words_) return std::string("\r\n").append(kWords[index]).append("\r\n");
    return std::string(kNumbers[index]).append("\r");
}

}  // namespace chlorophyll
