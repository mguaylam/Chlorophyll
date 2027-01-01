#include "core/unit_modem.hpp"

#include <doctest/doctest.h>

using namespace chlorophyll;

namespace {

struct Unit {
    UnitModem modem{{"SJNFAAZE0U0000000", "123456789012", ""}};
    bool online = true;

    std::string send(std::string_view text) {
        std::string answer;
        for (const char c : text) answer += modem.on_byte(c, online);
        return answer;
    }
};

struct QuietUnit : Unit {
    QuietUnit() { send("ATE0\r"); }
};

}  // namespace

TEST_CASE_FIXTURE(Unit, "the modem repeats what it hears, until it is told not to") {
    CHECK(send("AT\r") == "AT\r\r\nOK\r\n");
    CHECK(send("ATE0\r") == "ATE0\r\r\nOK\r\n");
    CHECK(send("at\r\n") == "\r\nOK\r\n");
    CHECK(send("ATV0E0Q0\r") == "0\r");
    CHECK(send("ATX\bV1\r") == "\r\nOK\r\n");
}

TEST_CASE_FIXTURE(QuietUnit, "identity") {
    CHECK(send("AT+XNAD_DCM_Params_VIN?\r") == "\r\n+XNAD_DCM_Params_VIN:\"SJNFAAZE0U0000000\"\r\n\r\nOK\r\n");
    CHECK(send("AT+XNAD_DCM_PARAMS_DCM_ID?\r") == "\r\n+XNAD_DCM_Params_DCM_ID:\"123456789012\"\r\n\r\nOK\r\n");
    CHECK(send("AT+XNAD_DCM_Params_VIN=\"X\"\r") == "\r\nERROR\r\n");
    CHECK(modem.take_refused() == "xnad_dcm_params_vins");
    CHECK_FALSE(modem.take_refused());

    CHECK(send("AT+XNAD_DCM_Params_NAVI_ID=\"ABC123\"\r") == "\r\nOK\r\n");
    CHECK(send("AT+XNAD_DCM_Params_NAVI_ID?\r").contains("NAVI_ID:\"ABC123\""));
    CHECK(send("AT+XNAD_DCM_Params_NAVI_ID=\"ABCDEFGHIJKLM\"\r") == "\r\nERROR\r\n");
    CHECK(send("AT+XNAD_DCM_Params_NAVI_ID=A\"B\r") == "\r\nERROR\r\n");
    CHECK(modem.identity().navi_id == "ABC123");
}

TEST_CASE_FIXTURE(QuietUnit, "the information of the unit is checked as the factory TCU does") {
    const std::string start = "AT+XNAD_NAVI_Info_sent=";
    CHECK(send(start + "0,1,20270101120000,0,0,45,30,1234,73,34,5678,1,0,1023\r") == "\r\nOK\r\n");
    CHECK(send(start + "0,1,20270101120000,0,0,91,30,1234,73,34,5678,1,0,1023\r") == "\r\nERROR\r\n");
    CHECK(send(start + "0,1,20270101120000,0,0,45,30,1234,73,34,5678,1,0\r") == "\r\nERROR\r\n");
    CHECK(send(start + "0,1,20270101120000,0,0,45,,1234,73,34,5678,1,0,1\r") == "\r\nERROR\r\n");
    CHECK(send("AT+XNAD_NAVI_Info_sent=?\r").contains("(0-1023),(0-1023)\r\n"));
}

TEST_CASE_FIXTURE(QuietUnit, "other settings of the factory TCU") {
    CHECK(send("AT+XNAD_DCM_Params_EV_SVC=1,90,0\r") == "\r\nOK\r\n");
    CHECK(send("AT+XNAD_DCM_Params_EV_SVC?\r").contains("EV_SVC:1,90,0\r\n"));
    CHECK(send("AT+XNAD_DCM_Params_EV_SVC=1,1441,0\r") == "\r\nERROR\r\n");
    CHECK(send("AT+XNAD_DCM_Params_PIN=\"user\",\"secret\"\r") == "\r\nOK\r\n");
    CHECK(send("AT+XNADPIDAT=1,\"<AT>\"\r") == "\r\nERROR\r\n");
    CHECK(send("AT+XNAD_Read_DTCs\r") == "\r\nERROR\r\n");
}

TEST_CASE_FIXTURE(QuietUnit, "dialling") {
    CHECK(send("AT+CGDCONT=1,\"IP\",\"internet\";+CGATT=1;+CGATT?\r") == "\r\n+CGATT: 1\r\n\r\nOK\r\n");
    CHECK(send("AT+CGDCONT?\r").contains("+CGDCONT: 1,\"IP\",\"internet\"\r\n"));
    SUBCASE("with a network") {
        CHECK(send("ATDT*99***1#\r") == "\r\nCONNECT\r\n");
        CHECK(modem.dialled());
        CHECK(modem.on_hang_up() == "\r\nNO CARRIER\r\n");
        CHECK_FALSE(modem.dialled());
        CHECK(send("AT\r") == "\r\nOK\r\n");
    }
    SUBCASE("without") {
        online = false;
        CHECK(send("ATD*99#\r") == "\r\nNO CARRIER\r\n");
        CHECK_FALSE(modem.dialled());
        CHECK(send("AT+CGREG?\r").contains("+CGREG: 0,2"));
    }
    SUBCASE("a telephone number") { CHECK(send("ATD911;\r") == "\r\nNO CARRIER\r\n"); }
}

TEST_CASE_FIXTURE(QuietUnit, "noise") {
    CHECK(send("\x7E\xFF\x7D\x23~hello\r") == "");
    CHECK(send("AT" + std::string(5000, 'A') + "\r") == "\r\nERROR\r\n");
    CHECK(send("AT\r") == "\r\nOK\r\n");
    CHECK(send("AT+\r") == "\r\nERROR\r\n");
    CHECK(send("AT+CGDCONT=1,\"\x01\"\r") == "\r\nERROR\r\n");
}
