#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace chlorophyll {

// What the navigation unit asks its telematics box about itself.
struct UnitIdentity {
    std::string vin;
    std::string dcm_id;   // of the factory TCU, as registered with OpenCARWINGS
    std::string navi_id;  // given by the unit itself
};

// The modem that the navigation unit believes it has: AT commands, until it dials. Grammar and answers from the
// firmware of the factory TCU: docs/original-tcu/protocol-navi-usb.md. The unit is not trusted: nothing it sends
// goes further than here.
class UnitModem {
public:
    explicit UnitModem(UnitIdentity identity) : identity_(std::move(identity)) {}

    // One byte from the unit, what to send back. Not to be called after a dial: those bytes are PPP.
    std::string on_byte(char byte, bool online);

    bool dialled() const { return dialled_; }
    std::string on_hang_up();  // the PPP connection is over: back to commands

    const UnitIdentity& identity() const { return identity_; }

    // Name of a command that was refused, for the log: what a real unit sends is still unknown. Never its content.
    std::optional<std::string> take_refused() { return std::exchange(refused_, std::nullopt); }

private:
    enum class Result { kOk, kConnect, kNoCarrier, kError };

    std::string run(std::string_view line, bool online);
    Result extended(std::string_view command, bool online, std::string& lines);
    Result nad(std::string_view name, char form, std::string_view value, std::string& lines);
    std::string final(Result result) const;

    UnitIdentity identity_;
    std::string line_;
    bool too_long_ = false;
    bool echo_ = true;
    bool words_ = true;  // ATV1: results in words, not numbers
    bool quiet_ = false;
    bool dialled_ = false;
    std::string context_;  // of AT+CGDCONT
    std::string ev_service_ = "0,0,0";
    char pid_control_ = '0';
    std::optional<std::string> refused_;
};

}  // namespace chlorophyll
