// Shared entry point for every native test suite (test/test_*/).
//
// PlatformIO compiles files in the root of test/ into each suite, so suites
// contain no main() and no list of tests: TEST/TEST_F/TEST_P register
// themselves.
//
// The exit status is the gate (specs/001-googletest-migration, research R4/R5):
// - non-zero when any test fails, so `pio test` and CI fail;
// - non-zero when no test ran at all (for example a filter that matches
//   nothing). Without this check PlatformIO reports such a run as SKIPPED and
//   exits 0. The check has to come *after* RUN_ALL_TESTS(), because GoogleTest
//   applies --gtest_filter inside the run; beforehand the count is always 0.

#include <cstdio>

#include <gmock/gmock.h>

// The code under test is also compiled for the ESP8266 with -std=gnu++17
// (xtensa GCC 10.3). Testing it with any other standard could hide code that
// does not compile for the lamp.
static_assert(__cplusplus == 201703L,
              "Native tests must use C++17 to match the firmware build (gnu++17)");

int main(int argc, char **argv)
{
    ::testing::InitGoogleMock(&argc, argv);

    const int result = RUN_ALL_TESTS();

    if (::testing::UnitTest::GetInstance()->test_to_run_count() == 0)
    {
        std::fprintf(stderr, "ERROR: no tests ran\n");
        return 1;
    }

    return result;
}
