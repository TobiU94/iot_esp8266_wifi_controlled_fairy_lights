#include <gmock/gmock.h>

#include "LampIdentity.h"

#include <cctype>
#include <cstring>

// specs/003-home-assistant-integration research R6, data-model.md "LampIdentity".
namespace
{
    // The owner's lamp ESP-7AD611; the first 3 bytes are illustrative.
    constexpr std::uint8_t OWNER_MAC[LampIdentity::MAC_LENGTH] = {0xAA, 0xBB, 0xCC, 0x7A, 0xD6, 0x11};
}

TEST(LampIdentityTest, BuildsIdSuffixAndDeviceNameFromTheMac)
{
    const LampIdentity identity = makeLampIdentity(OWNER_MAC);

    EXPECT_STREQ(identity.id, "fairylights_aabbcc7ad611");
    EXPECT_STREQ(identity.suffix, "7AD611");
    EXPECT_STREQ(identity.deviceName, "Fairy Lights 7AD611");
}

TEST(LampIdentityTest, IdIsLowerCaseAndSuffixUpperCase)
{
    constexpr std::uint8_t mac[LampIdentity::MAC_LENGTH] = {0xAB, 0xCD, 0xEF, 0xFE, 0xDC, 0xBA};

    const LampIdentity identity = makeLampIdentity(mac);

    EXPECT_STREQ(identity.id, "fairylights_abcdeffedcba");
    EXPECT_STREQ(identity.suffix, "FEDCBA");
}

TEST(LampIdentityTest, KeepsLeadingZeroDigits)
{
    constexpr std::uint8_t mac[LampIdentity::MAC_LENGTH] = {0x00, 0x0A, 0x01, 0x00, 0x05, 0x0F};

    const LampIdentity identity = makeLampIdentity(mac);

    EXPECT_STREQ(identity.id, "fairylights_000a0100050f");
    EXPECT_STREQ(identity.suffix, "00050F");
    EXPECT_STREQ(identity.deviceName, "Fairy Lights 00050F");
}

TEST(LampIdentityTest, SuffixIsTheLastSixDigitsOfTheId)
{
    const LampIdentity identity = makeLampIdentity(OWNER_MAC);

    const std::size_t idLength = std::strlen(identity.id);
    ASSERT_EQ(idLength, sizeof("fairylights_") - 1 + 12);
    const char *lastSix = identity.id + idLength - LampIdentity::SUFFIX_DIGITS;
    for (std::size_t i = 0; i < LampIdentity::SUFFIX_DIGITS; ++i)
    {
        EXPECT_EQ(std::toupper(static_cast<unsigned char>(lastSix[i])), identity.suffix[i]) << "digit " << i;
    }
}
