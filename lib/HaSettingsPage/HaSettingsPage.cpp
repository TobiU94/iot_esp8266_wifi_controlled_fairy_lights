#include "HaSettingsPage.h"

#include <cstring>

namespace
{
    // Appends to a fixed buffer, and remembers whether everything fit.
    class Writer
    {
    public:
        Writer(char *buffer, std::size_t size) : _buffer(buffer), _size(size), _length(0), _fits(size > 0) {}

        void put(char c)
        {
            if (_length + 1 < _size)
            {
                _buffer[_length++] = c;
            }
            else
            {
                _fits = false;
            }
        }

        void put(const char *text)
        {
            for (; *text != '\0'; ++text)
            {
                put(*text);
            }
        }

        // HTML-escaped, so a value saved by someone else on the network
        // can't inject markup into the owner's browser (research R8).
        void putEscaped(const char *text)
        {
            for (; *text != '\0'; ++text)
            {
                switch (*text)
                {
                case '&':
                    put("&amp;");
                    break;
                case '<':
                    put("&lt;");
                    break;
                case '>':
                    put("&gt;");
                    break;
                case '"':
                    put("&quot;");
                    break;
                case '\'':
                    put("&#39;");
                    break;
                default:
                    put(*text);
                }
            }
        }

        bool finish()
        {
            if (_size > 0)
            {
                _buffer[_length] = '\0';
            }
            return _fits;
        }

    private:
        char *_buffer;
        std::size_t _size;
        std::size_t _length;
        bool _fits;
    };
}

bool formatSettingsPage(const SettingsView &view, const char *message, const char *linkLine, char *buffer,
                        std::size_t size)
{
    using namespace HaSettingsPage;
    if (std::strlen(message) > MESSAGE_MAX || std::strlen(linkLine) > LINK_LINE_MAX)
    {
        return false;
    }
    // The values for the "%s" of FORMAT, in order; only form values are
    // escaped. Written straight into `buffer`: no copies on the stack.
    struct Value
    {
        const char *text;
        bool escaped;
    };
    const Value values[] = {{message, false},
                            {view.address, true},
                            {view.port, true},
                            {view.user, true},
                            {view.passwordStored ? PASSWORD_STORED : PASSWORD_NONE, false},
                            {linkLine, false}};
    constexpr std::size_t VALUE_COUNT = sizeof(values) / sizeof(values[0]);

    Writer writer(buffer, size);
    std::size_t next = 0;
    for (const char *p = FORMAT; *p != '\0'; ++p)
    {
        if (p[0] == '%' && p[1] == 's' && next < VALUE_COUNT)
        {
            const Value &value = values[next++];
            if (value.escaped)
            {
                writer.putEscaped(value.text);
            }
            else
            {
                writer.put(value.text);
            }
            ++p;
        }
        else
        {
            writer.put(*p);
        }
    }
    return writer.finish();
}
