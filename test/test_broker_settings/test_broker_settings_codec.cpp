#include <gmock/gmock.h>

#include "BrokerSettingsCodec.h"

#include <cstring>
#include <string>

// specs/003-home-assistant-integration data-model.md "SettingsRecord".
namespace
{
    using namespace BrokerSettingsCodec;

    BrokerSettings dummySettings()
    {
        BrokerSettings settings;
        std::strcpy(settings.address, "192.168.178.20");
        settings.port = 1883;
        std::strcpy(settings.user, "lamps");
        std::strcpy(settings.password, "dummy-password");
        return settings;
    }

    void storeCrc(Record &record)
    {
        const std::uint32_t crc = crc32(record, CRC_OFFSET);
        for (std::size_t i = 0; i < 4; ++i)
        {
            record[CRC_OFFSET + i] = static_cast<std::uint8_t>(crc >> (8 * i));
        }
    }
}

TEST(BrokerSettingsCodecTest, LayoutMatchesTheDataModel)
{
    EXPECT_EQ(MAGIC_OFFSET, 0u);
    EXPECT_EQ(VERSION_OFFSET, 4u);
    EXPECT_EQ(ADDRESS_OFFSET, 5u);
    EXPECT_EQ(PORT_OFFSET, 69u);
    EXPECT_EQ(USER_OFFSET, 71u);
    EXPECT_EQ(PASSWORD_OFFSET, 135u);
    EXPECT_EQ(CRC_OFFSET, 263u);
    EXPECT_EQ(RECORD_SIZE, 267u);
}

TEST(BrokerSettingsCodecTest, Crc32IsTheIeeeChecksum)
{
    const char *check = "123456789";
    EXPECT_EQ(crc32(reinterpret_cast<const std::uint8_t *>(check), 9), 0xCBF43926u);
}

TEST(BrokerSettingsCodecTest, EncodesEveryFieldAtItsOffset)
{
    BrokerSettings settings = dummySettings();
    settings.port = 0x1234;
    Record record;
    std::memset(record, 0xAA, sizeof(record));

    encode(settings, record);

    EXPECT_EQ(std::string(reinterpret_cast<const char *>(record), 4), "FLHA");
    EXPECT_EQ(record[VERSION_OFFSET], 1);
    EXPECT_STREQ(reinterpret_cast<const char *>(record + ADDRESS_OFFSET), "192.168.178.20");
    EXPECT_EQ(record[PORT_OFFSET], 0x34);     // little-endian
    EXPECT_EQ(record[PORT_OFFSET + 1], 0x12);
    EXPECT_STREQ(reinterpret_cast<const char *>(record + USER_OFFSET), "lamps");
    EXPECT_STREQ(reinterpret_cast<const char *>(record + PASSWORD_OFFSET), "dummy-password");
    EXPECT_EQ(record[ADDRESS_OFFSET + BrokerSettings::ADDRESS_MAX], 0); // unused bytes are 0
    EXPECT_EQ(record[PASSWORD_OFFSET + BrokerSettings::PASSWORD_MAX], 0);

    const std::uint32_t crc = crc32(record, CRC_OFFSET);
    EXPECT_EQ(record[CRC_OFFSET], static_cast<std::uint8_t>(crc));
    EXPECT_EQ(record[CRC_OFFSET + 3], static_cast<std::uint8_t>(crc >> 24));
}

TEST(BrokerSettingsCodecTest, RoundTripsTheLongestValues)
{
    BrokerSettings settings;
    std::memset(settings.address, 'a', BrokerSettings::ADDRESS_MAX);
    settings.port = 65535;
    std::memset(settings.user, 'u', BrokerSettings::USER_MAX);
    std::memset(settings.password, 'p', BrokerSettings::PASSWORD_MAX);
    Record record;
    encode(settings, record);

    BrokerSettings decoded;
    EXPECT_EQ(decode(record, decoded), SettingsState::Valid);

    EXPECT_TRUE(sameSettings(decoded, settings));
    EXPECT_EQ(std::strlen(decoded.password), BrokerSettings::PASSWORD_MAX);
}

TEST(BrokerSettingsCodecTest, EmptyAddressDecodesAsEmptyAndKeepsTheOtherFields)
{
    BrokerSettings settings = dummySettings();
    settings.address[0] = '\0';
    settings.port = 1884;
    Record record;
    encode(settings, record);

    BrokerSettings decoded;
    EXPECT_EQ(decode(record, decoded), SettingsState::Empty);

    EXPECT_EQ(decoded.port, 1884);
    EXPECT_STREQ(decoded.user, "lamps");
    EXPECT_STREQ(decoded.password, "dummy-password");
}

TEST(BrokerSettingsCodecTest, ErasedSectorDecodesAsEmptyWithDefaults)
{
    Record record;
    std::memset(record, 0xFF, sizeof(record));
    BrokerSettings decoded = dummySettings();

    EXPECT_EQ(decode(record, decoded), SettingsState::Empty);

    EXPECT_TRUE(sameSettings(decoded, BrokerSettings{}));
}

TEST(BrokerSettingsCodecTest, WrongMagicDecodesAsEmpty)
{
    Record record;
    encode(dummySettings(), record);
    record[0] = 'X';
    storeCrc(record);
    BrokerSettings decoded;

    EXPECT_EQ(decode(record, decoded), SettingsState::Empty);

    EXPECT_TRUE(sameSettings(decoded, BrokerSettings{}));
}

TEST(BrokerSettingsCodecTest, FlippedByteDecodesAsInvalid)
{
    for (std::size_t offset : {VERSION_OFFSET + 0, ADDRESS_OFFSET + 3, PORT_OFFSET + 0, USER_OFFSET + 1,
                               PASSWORD_OFFSET + 2, PASSWORD_OFFSET + 100, CRC_OFFSET + 2})
    {
        Record record;
        encode(dummySettings(), record);
        record[offset] ^= 0x01;
        BrokerSettings decoded;

        EXPECT_EQ(decode(record, decoded), SettingsState::Invalid) << "offset " << offset;
        EXPECT_TRUE(sameSettings(decoded, BrokerSettings{})) << "offset " << offset;
    }
}

TEST(BrokerSettingsCodecTest, WrongVersionDecodesAsInvalid)
{
    Record record;
    encode(dummySettings(), record);
    record[VERSION_OFFSET] = 2;
    storeCrc(record);
    BrokerSettings decoded;

    EXPECT_EQ(decode(record, decoded), SettingsState::Invalid);
}

TEST(BrokerSettingsCodecTest, FieldWithoutItsNulDecodesAsInvalid)
{
    struct Field
    {
        std::size_t offset;
        std::size_t size;
    };
    for (const Field field : {Field{ADDRESS_OFFSET, BrokerSettings::ADDRESS_MAX + 1},
                              Field{USER_OFFSET, BrokerSettings::USER_MAX + 1},
                              Field{PASSWORD_OFFSET, BrokerSettings::PASSWORD_MAX + 1}})
    {
        Record record;
        encode(dummySettings(), record);
        std::memset(record + field.offset, 'a', field.size); // no '\0' anywhere in the field
        storeCrc(record);
        BrokerSettings decoded;

        EXPECT_EQ(decode(record, decoded), SettingsState::Invalid) << "field at " << field.offset;
    }
}

TEST(BrokerSettingsCodecTest, StoredValuesThatFailValidationDecodeAsInvalid)
{
    BrokerSettings settings = dummySettings();
    settings.port = 0;
    Record record;
    encode(settings, record);
    BrokerSettings decoded;

    EXPECT_EQ(decode(record, decoded), SettingsState::Invalid);
}
