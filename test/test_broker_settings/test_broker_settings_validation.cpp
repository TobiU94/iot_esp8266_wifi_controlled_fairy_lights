#include <gmock/gmock.h>

#include "BrokerSettings.h"

#include <cstring>
#include <string>

// specs/003-home-assistant-integration data-model.md "Validation" (FR-020c),
// research R8.
namespace
{
    const char *const ADDRESS_SYNTAX = "Broker address: use an IP address or a host name";
    const char *const ADDRESS_LOCAL = "Broker address: .local names don't work, use the IP address";
    const char *const ADDRESS_LENGTH = "Broker address: at most 63 characters";
    const char *const USER_LENGTH = "User: at most 63 characters";
    const char *const PASSWORD_LENGTH = "Password: at most 127 characters";
    const char *const PORT_RANGE = "Port: 1 to 65535";
    const char *const USER_CONTROL = "User: no control characters";
    const char *const PASSWORD_CONTROL = "Password: no control characters";
    const char *const PASSWORD_WITHOUT_USER = "Password needs a user";

    SettingsForm form(const char *address, const char *port = "1883", const char *user = "",
                      const char *password = "")
    {
        SettingsForm f;
        f.address = address;
        f.port = port;
        f.user = user;
        f.password = password;
        return f;
    }

    // validateForm() result as a std::string, "" when it passes.
    std::string check(const SettingsForm &f)
    {
        const char *message = validateForm(f);
        return message == nullptr ? "" : message;
    }
}

TEST(BrokerSettingsValidationTest, AcceptsIpAddressesAndHostNames)
{
    for (const char *address : {"192.168.178.20", "homeassistant", "ha-server.fritz.box", "a", "10.0.0.1"})
    {
        EXPECT_EQ(check(form(address)), "") << address;
    }
}

TEST(BrokerSettingsValidationTest, AcceptsAnEmptyAddressAsLinkOff)
{
    EXPECT_EQ(check(form("")), "");
}

TEST(BrokerSettingsValidationTest, RejectsCharactersOutsideHostNames)
{
    for (const char *address : {"ha server", "ha_server", "http://ha", "ha:1883", "<script>", "häuser"})
    {
        EXPECT_EQ(check(form(address)), ADDRESS_SYNTAX) << address;
    }
}

TEST(BrokerSettingsValidationTest, RejectsLeadingOrTrailingDotOrDash)
{
    for (const char *address : {".ha", "ha.", "-ha", "ha-", "."})
    {
        EXPECT_EQ(check(form(address)), ADDRESS_SYNTAX) << address;
    }
}

TEST(BrokerSettingsValidationTest, RejectsLocalNames)
{
    for (const char *address : {"homeassistant.local", "HomeAssistant.LOCAL", "a.b.local"})
    {
        EXPECT_EQ(check(form(address)), ADDRESS_LOCAL) << address;
    }
    EXPECT_EQ(check(form("local")), "");
    EXPECT_EQ(check(form("ha.localdomain")), "");
}

TEST(BrokerSettingsValidationTest, AddressAndUserTakeAtMost63Characters)
{
    const std::string ok(63, 'a');
    const std::string tooLong(64, 'a');

    EXPECT_EQ(check(form(ok.c_str())), "");
    EXPECT_EQ(check(form(tooLong.c_str())), ADDRESS_LENGTH);
    EXPECT_EQ(check(form("ha", "1883", ok.c_str())), "");
    EXPECT_EQ(check(form("ha", "1883", tooLong.c_str())), USER_LENGTH);
}

TEST(BrokerSettingsValidationTest, PasswordTakesAtMost127Characters)
{
    const std::string ok(127, 'p');
    const std::string tooLong(128, 'p');

    EXPECT_EQ(check(form("ha", "1883", "lamps", ok.c_str())), "");
    EXPECT_EQ(check(form("ha", "1883", "lamps", tooLong.c_str())), PASSWORD_LENGTH);
}

TEST(BrokerSettingsValidationTest, PortIsAWholeNumberFrom1To65535)
{
    EXPECT_EQ(check(form("ha", "1")), "");
    EXPECT_EQ(check(form("ha", "65535")), "");
    for (const char *port : {"0", "65536", "abc", "", "18 83", "-1", "+1883", "1883.0", "99999999999"})
    {
        EXPECT_EQ(check(form("ha", port)), PORT_RANGE) << '"' << port << '"';
    }
}

TEST(BrokerSettingsValidationTest, UserAndPasswordHaveNoControlCharacters)
{
    EXPECT_EQ(check(form("ha", "1883", "lam\tps")), USER_CONTROL);
    EXPECT_EQ(check(form("ha", "1883", "lamps\x7f")), USER_CONTROL);
    EXPECT_EQ(check(form("ha", "1883", "lamps", "dummy\npassword")), PASSWORD_CONTROL);
    EXPECT_EQ(check(form("ha", "1883", "läm ps", "dümmy pässword")), ""); // UTF-8 and spaces are fine
}

TEST(BrokerSettingsValidationTest, PasswordNeedsAUser)
{
    EXPECT_EQ(check(form("ha", "1883", "", "dummy-password")), PASSWORD_WITHOUT_USER);
}

TEST(BrokerSettingsValidationTest, StoredValuesFollowTheSameRules)
{
    BrokerSettings settings;
    std::strcpy(settings.address, "192.168.178.20");
    std::strcpy(settings.user, "lamps");
    std::strcpy(settings.password, "dummy-password");
    EXPECT_EQ(validateSettings(settings), nullptr);

    BrokerSettings badPort = settings;
    badPort.port = 0;
    EXPECT_STREQ(validateSettings(badPort), PORT_RANGE);

    BrokerSettings badAddress = settings;
    std::strcpy(badAddress.address, "ha.local");
    EXPECT_STREQ(validateSettings(badAddress), ADDRESS_LOCAL);

    BrokerSettings noUser = settings;
    noUser.user[0] = '\0';
    EXPECT_STREQ(validateSettings(noUser), PASSWORD_WITHOUT_USER);

    BrokerSettings control = settings;
    std::strcpy(control.password, "a\rb");
    EXPECT_STREQ(validateSettings(control), PASSWORD_CONTROL);

    BrokerSettings off = settings;
    off.address[0] = '\0';
    EXPECT_EQ(validateSettings(off), nullptr);
}

TEST(BrokerSettingsValidationTest, ViewOfAFormNeverHoldsThePassword)
{
    const std::string longAddress(80, 'a');
    const SettingsView view = viewOfForm(form(longAddress.c_str(), "abcdefgh", "lamps", "dummy-password"), true);

    EXPECT_EQ(std::string(view.address), std::string(63, 'a')); // cut to the view's size
    EXPECT_STREQ(view.port, "abcde");
    EXPECT_STREQ(view.user, "lamps");
    EXPECT_TRUE(view.passwordStored);
}
