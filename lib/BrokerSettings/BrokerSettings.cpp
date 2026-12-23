#include "BrokerSettings.h"

#include <cstring>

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

    bool isHostChar(char c)
    {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-';
    }

    char toLower(char c)
    {
        return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }

    bool hasControlChar(const char *text)
    {
        for (; *text != '\0'; ++text)
        {
            const unsigned char c = static_cast<unsigned char>(*text);
            if (c < 0x20 || c == 0x7F)
            {
                return true;
            }
        }
        return false;
    }

    // Empty, or a host name or IPv4 address: letters, digits, '.' and '-',
    // not starting or ending with '.' or '-'.
    const char *checkAddress(const char *address)
    {
        const std::size_t length = std::strlen(address);
        if (length == 0)
        {
            return nullptr;
        }
        for (std::size_t i = 0; i < length; ++i)
        {
            if (!isHostChar(address[i]))
            {
                return ADDRESS_SYNTAX;
            }
        }
        const char first = address[0];
        const char last = address[length - 1];
        if (first == '.' || first == '-' || last == '.' || last == '-')
        {
            return ADDRESS_SYNTAX;
        }
        // The core's resolver doesn't do mDNS (research R8).
        static const char LOCAL[] = ".local";
        const std::size_t localLength = sizeof(LOCAL) - 1;
        if (length > localLength)
        {
            bool endsInLocal = true;
            for (std::size_t i = 0; i < localLength; ++i)
            {
                endsInLocal = endsInLocal && toLower(address[length - localLength + i]) == LOCAL[i];
            }
            if (endsInLocal)
            {
                return ADDRESS_LOCAL;
            }
        }
        return nullptr;
    }

    // The rules a form and a stored record share, on texts known to fit.
    const char *checkCommon(const char *address, const char *user, const char *password)
    {
        if (const char *message = checkAddress(address))
        {
            return message;
        }
        if (hasControlChar(user))
        {
            return USER_CONTROL;
        }
        if (hasControlChar(password))
        {
            return PASSWORD_CONTROL;
        }
        if (user[0] == '\0' && password[0] != '\0')
        {
            return PASSWORD_WITHOUT_USER;
        }
        return nullptr;
    }

    // Copies at most `size - 1` characters and terminates.
    void copyCut(char *target, std::size_t size, const char *source)
    {
        std::strncpy(target, source, size - 1);
        target[size - 1] = '\0';
    }
}

bool sameSettings(const BrokerSettings &a, const BrokerSettings &b)
{
    return a.port == b.port && std::strcmp(a.address, b.address) == 0 && std::strcmp(a.user, b.user) == 0
           && std::strcmp(a.password, b.password) == 0;
}

bool parsePort(const char *text, std::uint16_t &port)
{
    const std::size_t length = std::strlen(text);
    if (length == 0 || length > 5)
    {
        return false;
    }
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < length; ++i)
    {
        if (text[i] < '0' || text[i] > '9')
        {
            return false;
        }
        value = value * 10 + static_cast<std::uint32_t>(text[i] - '0');
    }
    if (value < 1 || value > 65535)
    {
        return false;
    }
    port = static_cast<std::uint16_t>(value);
    return true;
}

SettingsView viewOfForm(const SettingsForm &form, bool passwordStored)
{
    SettingsView view;
    copyCut(view.address, sizeof(view.address), form.address);
    copyCut(view.port, sizeof(view.port), form.port);
    copyCut(view.user, sizeof(view.user), form.user);
    view.passwordStored = passwordStored;
    return view;
}

const char *validateForm(const SettingsForm &form)
{
    if (std::strlen(form.address) > BrokerSettings::ADDRESS_MAX)
    {
        return ADDRESS_LENGTH;
    }
    if (std::strlen(form.user) > BrokerSettings::USER_MAX)
    {
        return USER_LENGTH;
    }
    if (std::strlen(form.password) > BrokerSettings::PASSWORD_MAX)
    {
        return PASSWORD_LENGTH;
    }
    if (const char *message = checkAddress(form.address))
    {
        return message;
    }
    std::uint16_t port = 0;
    if (!parsePort(form.port, port))
    {
        return PORT_RANGE;
    }
    return checkCommon(form.address, form.user, form.password);
}

const char *validateSettings(const BrokerSettings &settings)
{
    if (const char *message = checkAddress(settings.address))
    {
        return message;
    }
    if (settings.port == 0)
    {
        return PORT_RANGE;
    }
    return checkCommon(settings.address, settings.user, settings.password);
}
