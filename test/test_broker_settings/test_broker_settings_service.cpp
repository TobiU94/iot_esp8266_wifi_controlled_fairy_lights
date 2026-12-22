#include <gmock/gmock.h>

#include "BrokerSettingsCodec.h"
#include "BrokerSettingsService.h"
#include "../mocks/HalFakes.h"
#include "../mocks/MockBrokerSettingsDependencies.h"

#include <cstring>
#include <string>

// specs/003-home-assistant-integration data-model.md "Merging", "Save limits",
// "Revision"; contracts/core-boundaries.md BrokerSettingsService.
using ::testing::_;
using ::testing::Invoke;
using ::testing::Return;
using ::testing::StrictMock;

namespace
{
    using BrokerSettingsCodec::RECORD_SIZE;

    const char *const DUMMY_PASSWORD = "dummy-password";
    const char *const CHANGED_USER = "You changed the user: enter the password for the new user";

    BrokerSettings dummySettings()
    {
        BrokerSettings settings;
        std::strcpy(settings.address, "192.168.178.20");
        settings.port = 1883;
        std::strcpy(settings.user, "lamps");
        std::strcpy(settings.password, DUMMY_PASSWORD);
        return settings;
    }

    SettingsForm form(const char *address, const char *port, const char *user, const char *password)
    {
        SettingsForm f;
        f.address = address;
        f.port = port;
        f.user = user;
        f.password = password;
        return f;
    }

    // The dummy settings as a form; the password field empty as the page sends it.
    SettingsForm sameAsStored()
    {
        return form("192.168.178.20", "1883", "lamps", "");
    }

    class BrokerSettingsServiceTest : public ::testing::Test
    {
    protected:
        StrictMock<MockSettingsStorage> storage;
        FakeClock clock;
        BrokerSettingsService service{storage, clock};
        BrokerSettings written; // what the last write() stored, decoded

        void storeRecord(const BrokerSettingsCodec::Record &record)
        {
            EXPECT_CALL(storage, read(_, RECORD_SIZE))
                .WillOnce(Invoke([record](std::uint8_t *buffer, std::size_t length)
                                 {
                                     std::memcpy(buffer, record, length);
                                     return true; }));
        }

        void loadStored(const BrokerSettings &settings)
        {
            BrokerSettingsCodec::Record record;
            BrokerSettingsCodec::encode(settings, record);
            storeRecord(record);
            service.load();
        }

        void loadErased()
        {
            BrokerSettingsCodec::Record record;
            std::memset(record, 0xFF, sizeof(record));
            storeRecord(record);
            service.load();
        }

        // Expects one write() and returns `result` from it.
        void expectWrite(bool result = true)
        {
            EXPECT_CALL(storage, write(_, RECORD_SIZE))
                .WillOnce(Invoke([this, result](const std::uint8_t *buffer, std::size_t length)
                                 {
                                     BrokerSettingsCodec::Record record;
                                     std::memcpy(record, buffer, length);
                                     BrokerSettingsCodec::decode(record, written);
                                     return result; }));
        }

        // A submit that changes the settings each time: a different port.
        SubmitResult submitPort(unsigned port)
        {
            const std::string text = std::to_string(port);
            return service.submit(form("192.168.178.20", text.c_str(), "lamps", ""));
        }
    };
}

// --- load() ---

TEST_F(BrokerSettingsServiceTest, ErasedStorageLoadsAsEmpty)
{
    const std::uint32_t before = service.revision();
    loadErased();

    EXPECT_EQ(service.state(), SettingsState::Empty);
    EXPECT_EQ(service.revision(), before); // the same as held from the start
}

TEST_F(BrokerSettingsServiceTest, StoredSettingsLoadAsValid)
{
    const std::uint32_t before = service.revision();
    loadStored(dummySettings());

    EXPECT_EQ(service.state(), SettingsState::Valid);
    EXPECT_TRUE(sameSettings(service.settings(), dummySettings()));
    EXPECT_NE(service.revision(), before);
}

TEST_F(BrokerSettingsServiceTest, CorruptRecordLoadsAsInvalid)
{
    BrokerSettingsCodec::Record record;
    BrokerSettingsCodec::encode(dummySettings(), record);
    record[BrokerSettingsCodec::USER_OFFSET] ^= 0x01;
    storeRecord(record);

    service.load();

    EXPECT_EQ(service.state(), SettingsState::Invalid);
}

TEST_F(BrokerSettingsServiceTest, StoredValuesThatFailValidationLoadAsInvalid)
{
    BrokerSettings settings = dummySettings();
    std::strcpy(settings.address, "ha.local");

    loadStored(settings);

    EXPECT_EQ(service.state(), SettingsState::Invalid);
}

TEST_F(BrokerSettingsServiceTest, UnreadableStorageLoadsAsInvalid)
{
    EXPECT_CALL(storage, read(_, RECORD_SIZE)).WillOnce(Return(false));

    service.load();

    EXPECT_EQ(service.state(), SettingsState::Invalid);
}

TEST_F(BrokerSettingsServiceTest, RevisionChangesOnlyWhenTheLoadedResultDiffers)
{
    BrokerSettingsCodec::Record corrupt;
    BrokerSettingsCodec::encode(dummySettings(), corrupt);
    corrupt[BrokerSettingsCodec::CRC_OFFSET] ^= 0x01;

    storeRecord(corrupt);
    service.load();
    const std::uint32_t afterFirst = service.revision();
    storeRecord(corrupt);
    service.load();

    EXPECT_EQ(service.revision(), afterFirst); // same invalid record: no change
    loadStored(dummySettings());
    EXPECT_NE(service.revision(), afterFirst);
    const std::uint32_t afterValid = service.revision();
    loadStored(dummySettings());
    EXPECT_EQ(service.revision(), afterValid);
}

// --- submit(): merging (FR-020b) ---

TEST_F(BrokerSettingsServiceTest, FirstSaveIsWrittenAtOnce)
{
    loadErased();
    const std::uint32_t before = service.revision();
    expectWrite();

    const SubmitResult result = service.submit(form("192.168.178.20", "1883", "lamps", DUMMY_PASSWORD));

    EXPECT_EQ(result.outcome, SubmitOutcome::Saved);
    EXPECT_EQ(result.message, nullptr);
    EXPECT_EQ(service.state(), SettingsState::Valid);
    EXPECT_TRUE(sameSettings(written, dummySettings()));
    EXPECT_TRUE(sameSettings(service.settings(), dummySettings()));
    EXPECT_NE(service.revision(), before);
}

TEST_F(BrokerSettingsServiceTest, EmptyPasswordWithTheSameUserKeepsTheStoredPassword)
{
    loadStored(dummySettings());
    expectWrite();

    EXPECT_EQ(service.submit(form("192.168.178.21", "1883", "lamps", "")).outcome, SubmitOutcome::Saved);

    EXPECT_STREQ(written.password, DUMMY_PASSWORD);
    EXPECT_STREQ(service.settings().address, "192.168.178.21");
}

TEST_F(BrokerSettingsServiceTest, EmptyUserDropsTheStoredPassword)
{
    loadStored(dummySettings());
    expectWrite();

    EXPECT_EQ(service.submit(form("192.168.178.20", "1883", "", "")).outcome, SubmitOutcome::Saved);

    EXPECT_STREQ(written.user, "");
    EXPECT_STREQ(written.password, "");
    EXPECT_FALSE(service.view().passwordStored);
}

TEST_F(BrokerSettingsServiceTest, ChangedUserWithoutItsPasswordIsRefused)
{
    loadStored(dummySettings());
    const std::uint32_t before = service.revision();

    const SubmitResult result = service.submit(form("192.168.178.20", "1883", "fairy", ""));

    EXPECT_EQ(result.outcome, SubmitOutcome::Invalid);
    EXPECT_STREQ(result.message, CHANGED_USER);
    EXPECT_TRUE(sameSettings(service.settings(), dummySettings()));
    EXPECT_EQ(service.revision(), before);
}

TEST_F(BrokerSettingsServiceTest, ChangedUserWithItsPasswordIsSaved)
{
    loadStored(dummySettings());
    expectWrite();

    EXPECT_EQ(service.submit(form("192.168.178.20", "1883", "fairy", "other-dummy")).outcome,
              SubmitOutcome::Saved);

    EXPECT_STREQ(written.user, "fairy");
    EXPECT_STREQ(written.password, "other-dummy");
}

TEST_F(BrokerSettingsServiceTest, UserWithoutAStoredPasswordIsSavedWithoutOne)
{
    loadErased();
    expectWrite();

    EXPECT_EQ(service.submit(form("192.168.178.20", "1883", "lamps", "")).outcome, SubmitOutcome::Saved);

    EXPECT_STREQ(written.user, "lamps");
    EXPECT_STREQ(written.password, "");
}

TEST_F(BrokerSettingsServiceTest, EmptyAddressSwitchesOffAndKeepsTheOtherFields)
{
    loadStored(dummySettings());
    expectWrite();

    EXPECT_EQ(service.submit(form("", "1884", "lamps", "")).outcome, SubmitOutcome::Saved);

    EXPECT_EQ(service.state(), SettingsState::Empty);
    EXPECT_STREQ(written.address, "");
    EXPECT_EQ(written.port, 1884);
    EXPECT_STREQ(written.user, "lamps");
    EXPECT_STREQ(written.password, DUMMY_PASSWORD);
    EXPECT_TRUE(service.view().passwordStored);
}

TEST_F(BrokerSettingsServiceTest, AnInvalidLoadedRecordIsReplacedBySaving)
{
    EXPECT_CALL(storage, read(_, RECORD_SIZE)).WillOnce(Return(false));
    service.load();
    expectWrite();

    EXPECT_EQ(service.submit(form("192.168.178.20", "1883", "lamps", "")).outcome, SubmitOutcome::Saved);

    EXPECT_EQ(service.state(), SettingsState::Valid);
    EXPECT_STREQ(written.password, ""); // nothing usable was stored to keep
}

// --- submit(): invalid and failed writes (FR-020c, FR-020e) ---

TEST_F(BrokerSettingsServiceTest, InvalidFormWritesNothingAndChangesNothing)
{
    loadStored(dummySettings());
    const std::uint32_t revision = service.revision();
    const std::uint32_t retries = service.retryRequests();

    const SubmitResult result = service.submit(form("ha.local", "1883", "lamps", ""));

    EXPECT_EQ(result.outcome, SubmitOutcome::Invalid);
    EXPECT_STREQ(result.message, "Broker address: .local names don't work, use the IP address");
    EXPECT_TRUE(sameSettings(service.settings(), dummySettings()));
    EXPECT_EQ(service.revision(), revision);
    EXPECT_EQ(service.retryRequests(), retries);
}

TEST_F(BrokerSettingsServiceTest, FailedWriteKeepsThePreviousSettings)
{
    loadStored(dummySettings());
    const std::uint32_t revision = service.revision();
    expectWrite(false);

    EXPECT_EQ(service.submit(form("192.168.178.21", "1883", "lamps", "")).outcome,
              SubmitOutcome::StorageFailed);

    EXPECT_TRUE(sameSettings(service.settings(), dummySettings()));
    EXPECT_EQ(service.state(), SettingsState::Valid);
    EXPECT_EQ(service.revision(), revision);
}

// --- submit(): save limits (FR-020f) ---

TEST_F(BrokerSettingsServiceTest, UnchangedSubmitRequestsARetryInsteadOfWriting)
{
    loadStored(dummySettings());
    const std::uint32_t revision = service.revision();
    const std::uint32_t retries = service.retryRequests();

    const SubmitResult result = service.submit(sameAsStored());

    EXPECT_EQ(result.outcome, SubmitOutcome::Unchanged);
    EXPECT_NE(service.retryRequests(), retries);
    EXPECT_EQ(service.revision(), revision);
}

TEST_F(BrokerSettingsServiceTest, ChangeWithin10SecondsOfASaveIsTooSoon)
{
    loadStored(dummySettings());
    clock.currentMs = 50000;
    expectWrite();
    ASSERT_EQ(submitPort(1884).outcome, SubmitOutcome::Saved);

    clock.currentMs = 59999;
    EXPECT_EQ(submitPort(1885).outcome, SubmitOutcome::TooSoon);
    EXPECT_EQ(service.settings().port, 1884);

    clock.currentMs = 60000;
    expectWrite();
    EXPECT_EQ(submitPort(1885).outcome, SubmitOutcome::Saved);
}

TEST_F(BrokerSettingsServiceTest, UnchangedSubmitWithin10SecondsIsTooSoonWithoutARetry)
{
    loadStored(dummySettings());
    clock.currentMs = 1000;
    ASSERT_EQ(service.submit(sameAsStored()).outcome, SubmitOutcome::Unchanged);
    const std::uint32_t retries = service.retryRequests();

    clock.currentMs = 10999;
    EXPECT_EQ(service.submit(sameAsStored()).outcome, SubmitOutcome::TooSoon);
    EXPECT_EQ(service.retryRequests(), retries);

    clock.currentMs = 11000;
    EXPECT_EQ(service.submit(sameAsStored()).outcome, SubmitOutcome::Unchanged);
    EXPECT_NE(service.retryRequests(), retries);
}

TEST_F(BrokerSettingsServiceTest, RetryRequestAlsoStartsThe10SecondWait)
{
    loadStored(dummySettings());
    clock.currentMs = 1000;
    ASSERT_EQ(service.submit(sameAsStored()).outcome, SubmitOutcome::Unchanged);

    clock.currentMs = 5000;
    EXPECT_EQ(submitPort(1884).outcome, SubmitOutcome::TooSoon);
}

TEST_F(BrokerSettingsServiceTest, The21stWriteSinceStartIsRefused)
{
    loadStored(dummySettings());
    for (unsigned i = 1; i <= BrokerSettingsService::MAX_WRITES_PER_BOOT; ++i)
    {
        clock.currentMs = i * 10000;
        expectWrite();
        ASSERT_EQ(submitPort(2000 + i).outcome, SubmitOutcome::Saved) << "write " << i;
    }

    clock.currentMs = 21 * 10000;
    const std::uint32_t revision = service.revision();
    EXPECT_EQ(submitPort(3000).outcome, SubmitOutcome::LimitReached);
    EXPECT_EQ(service.settings().port, 2020);
    EXPECT_EQ(service.revision(), revision);

    // An unchanged submit still requests a retry: it writes nothing.
    clock.currentMs = 22 * 10000;
    EXPECT_EQ(submitPort(2020).outcome, SubmitOutcome::Unchanged);
}

TEST_F(BrokerSettingsServiceTest, FailedWritesCountTowardTheLimit)
{
    loadStored(dummySettings());
    for (unsigned i = 1; i <= BrokerSettingsService::MAX_WRITES_PER_BOOT; ++i)
    {
        clock.currentMs = i * 10000;
        expectWrite(false);
        ASSERT_EQ(submitPort(2000 + i).outcome, SubmitOutcome::StorageFailed) << "write " << i;
    }

    clock.currentMs = 21 * 10000;
    EXPECT_EQ(submitPort(3000).outcome, SubmitOutcome::LimitReached);
}

TEST_F(BrokerSettingsServiceTest, InvalidFormsCountTowardNeitherLimit)
{
    loadStored(dummySettings());
    clock.currentMs = 1000;
    for (int i = 0; i < 30; ++i)
    {
        ASSERT_EQ(service.submit(form("ha.local", "1883", "lamps", "")).outcome, SubmitOutcome::Invalid);
    }

    expectWrite();
    EXPECT_EQ(submitPort(1884).outcome, SubmitOutcome::Saved); // not too soon, not over the limit
}

TEST_F(BrokerSettingsServiceTest, ARestartStartsTheLimitsFromZero)
{
    loadStored(dummySettings());
    for (unsigned i = 1; i <= BrokerSettingsService::MAX_WRITES_PER_BOOT; ++i)
    {
        clock.currentMs = i * 10000;
        expectWrite();
        ASSERT_EQ(submitPort(2000 + i).outcome, SubmitOutcome::Saved);
    }

    FakeClock restartedClock; // a new boot: the uptime starts at 0 again
    BrokerSettingsService restarted{storage, restartedClock};
    BrokerSettings stored = dummySettings();
    stored.port = 2020;
    BrokerSettingsCodec::Record record;
    BrokerSettingsCodec::encode(stored, record);
    storeRecord(record);
    restarted.load();

    expectWrite();
    EXPECT_EQ(restarted.submit(form("192.168.178.20", "3000", "lamps", "")).outcome, SubmitOutcome::Saved);
}

TEST_F(BrokerSettingsServiceTest, SaveLimitsSurviveTheClockWrappingAround)
{
    loadStored(dummySettings());
    clock.currentMs = 0xFFFFF000u; // 4096 ms before the wrap
    expectWrite();
    ASSERT_EQ(submitPort(1884).outcome, SubmitOutcome::Saved);

    clock.currentMs = 5903; // 9999 ms later
    EXPECT_EQ(submitPort(1885).outcome, SubmitOutcome::TooSoon);
    clock.currentMs = 5904;
    expectWrite();
    EXPECT_EQ(submitPort(1885).outcome, SubmitOutcome::Saved);
}

// --- view() (FR-020b, FR-022) ---

TEST_F(BrokerSettingsServiceTest, ViewShowsTheSettingsButNeverThePassword)
{
    loadStored(dummySettings());

    const SettingsView view = service.view();

    EXPECT_STREQ(view.address, "192.168.178.20");
    EXPECT_STREQ(view.port, "1883");
    EXPECT_STREQ(view.user, "lamps");
    EXPECT_TRUE(view.passwordStored);
    const std::string bytes(reinterpret_cast<const char *>(&view), sizeof(view));
    EXPECT_EQ(bytes.find(DUMMY_PASSWORD), std::string::npos);
}

TEST_F(BrokerSettingsServiceTest, ViewOfNothingStoredShowsTheDefaultPort)
{
    loadErased();

    const SettingsView view = service.view();

    EXPECT_STREQ(view.address, "");
    EXPECT_STREQ(view.port, "1883");
    EXPECT_STREQ(view.user, "");
    EXPECT_FALSE(view.passwordStored);
}
