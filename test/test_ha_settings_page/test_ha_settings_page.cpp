#include <gmock/gmock.h>

#include "HaSettingsPage.h"

#include <cstring>
#include <string>
#include <vector>

// specs/003-home-assistant-integration contracts/ha-http.md GET /ha/settings,
// research R8.
using ::testing::HasSubstr;
using ::testing::Not;

namespace
{
    SettingsView storedView()
    {
        SettingsView view;
        std::strcpy(view.address, "192.168.178.20");
        std::strcpy(view.port, "1883");
        std::strcpy(view.user, "lamps");
        view.passwordStored = true;
        return view;
    }

    std::string page(const SettingsView &view, const char *message = "", const char *linkLine = "HA link: off")
    {
        std::vector<char> buffer(HaSettingsPage::BUFFER_SIZE);
        EXPECT_TRUE(formatSettingsPage(view, message, linkLine, buffer.data(), buffer.size()));
        return buffer.data();
    }
}

TEST(HaSettingsPageTest, FormPostsTheFourFieldsToTheSettingsAddress)
{
    const std::string html = page(storedView());

    EXPECT_THAT(html, HasSubstr("<form method=\"post\" action=\"/ha/settings\">"));
    EXPECT_THAT(html, HasSubstr("name=\"address\""));
    EXPECT_THAT(html, HasSubstr("name=\"port\""));
    EXPECT_THAT(html, HasSubstr("name=\"user\""));
    EXPECT_THAT(html, HasSubstr("name=\"password\" type=\"password\""));
}

TEST(HaSettingsPageTest, FillsTheStoredValues)
{
    const std::string html = page(storedView());

    EXPECT_THAT(html, HasSubstr("name=\"address\" maxlength=\"63\" value=\"192.168.178.20\""));
    EXPECT_THAT(html, HasSubstr("name=\"port\" maxlength=\"5\" value=\"1883\""));
    EXPECT_THAT(html, HasSubstr("name=\"user\" maxlength=\"63\" value=\"lamps\""));
}

TEST(HaSettingsPageTest, PasswordInputNeverHasAValue)
{
    const std::string html = page(storedView());

    const std::size_t input = html.find("name=\"password\"");
    ASSERT_NE(input, std::string::npos);
    const std::string tag = html.substr(input, html.find('>', input) - input);
    EXPECT_THAT(tag, Not(HasSubstr("value")));
}

TEST(HaSettingsPageTest, SaysWhetherAPasswordIsStored)
{
    SettingsView none = storedView();
    none.passwordStored = false;

    EXPECT_THAT(page(storedView()), HasSubstr("Password (stored; leave empty to keep)"));
    EXPECT_THAT(page(none), HasSubstr("Password (none stored)"));
}

TEST(HaSettingsPageTest, EscapesHtmlInAddressPortAndUser)
{
    SettingsView view;
    std::strcpy(view.address, "<script>\"&'");
    std::strcpy(view.port, "<>");
    std::strcpy(view.user, "a\"onfocus='x'");

    const std::string html = page(view);

    EXPECT_THAT(html, HasSubstr("value=\"&lt;script&gt;&quot;&amp;&#39;\""));
    EXPECT_THAT(html, HasSubstr("value=\"&lt;&gt;\""));
    EXPECT_THAT(html, HasSubstr("value=\"a&quot;onfocus=&#39;x&#39;\""));
    EXPECT_THAT(html, Not(HasSubstr("<script>")));
}

TEST(HaSettingsPageTest, ShowsTheMessageAndTheLinkLine)
{
    const std::string html = page(storedView(), "Saved. The HA link is off.", "HA link: not available yet");

    EXPECT_THAT(html, HasSubstr("<p><b>Saved. The HA link is off.</b></p>"));
    EXPECT_THAT(html, HasSubstr("<p>HA link: not available yet</p>"));
    EXPECT_THAT(html, HasSubstr("no login, and the connection to the broker is not encrypted"));
}

TEST(HaSettingsPageTest, LongestPageFitsTheBuffer)
{
    SettingsView view;
    std::memset(view.address, '"', BrokerSettings::ADDRESS_MAX);
    std::memset(view.port, '"', sizeof(view.port) - 1);
    std::memset(view.user, '"', BrokerSettings::USER_MAX);
    view.passwordStored = true;
    const std::string message(HaSettingsPage::MESSAGE_MAX, 'm');
    const std::string linkLine(HaSettingsPage::LINK_LINE_MAX, 'l');
    std::vector<char> buffer(HaSettingsPage::BUFFER_SIZE);

    EXPECT_TRUE(formatSettingsPage(view, message.c_str(), linkLine.c_str(), buffer.data(), buffer.size()));
    EXPECT_THAT(std::string(buffer.data()), HasSubstr("</body></html>"));
}

TEST(HaSettingsPageTest, TooSmallBufferReturnsFalse)
{
    const std::string html = page(storedView());
    std::vector<char> buffer(html.size()); // one byte short: no room for the '\0'

    EXPECT_FALSE(formatSettingsPage(storedView(), "", "HA link: off", buffer.data(), buffer.size()));
}

TEST(HaSettingsPageTest, TooLongMessageOrLinkLineReturnsFalse)
{
    const std::string tooLong(HaSettingsPage::MESSAGE_MAX + 1, 'm');
    std::vector<char> buffer(HaSettingsPage::BUFFER_SIZE);

    EXPECT_FALSE(formatSettingsPage(storedView(), tooLong.c_str(), "", buffer.data(), buffer.size()));
    EXPECT_FALSE(formatSettingsPage(storedView(), "", tooLong.c_str(), buffer.data(), buffer.size()));
}
