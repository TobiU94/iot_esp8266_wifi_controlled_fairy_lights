#pragma once

#include <cstddef>
#include <cstdlib>
#include <map>

#include <ArduinoJson.h>

// A memory source for ArduinoJson that runs out after a set number of bytes
// (specs/005-arduinojson-formatters research R3).
//
// The formatters take one as an optional last argument, so the tests can make
// memory run out and check that no partial output is reported as success.
//
// It lives in test/support/, not test/mocks/: it fakes a library interface,
// not one of the project's contracts.
//
// The count only grows: freeing doesn't give bytes back. That keeps the limit
// simple and deterministic: "at most this many bytes over the whole build".
class LimitedAllocator : public ArduinoJson::Allocator
{
public:
    explicit LimitedAllocator(std::size_t limitBytes) : _limit(limitBytes)
    {
    }

    ~LimitedAllocator()
    {
        for (auto &block : _sizes)
        {
            std::free(block.first);
        }
    }

    LimitedAllocator(const LimitedAllocator &) = delete;
    LimitedAllocator &operator=(const LimitedAllocator &) = delete;

    void *allocate(std::size_t size) override
    {
        if (!fits(size))
        {
            ++_refused;
            return nullptr;
        }
        void *block = std::malloc(size);
        if (block == nullptr)
        {
            ++_refused;
            return nullptr;
        }
        _handedOut += size;
        _sizes[block] = size;
        return block;
    }

    void deallocate(void *block) override
    {
        if (block == nullptr)
        {
            return;
        }
        _sizes.erase(block);
        std::free(block);
    }

    void *reallocate(void *block, std::size_t newSize) override
    {
        if (block == nullptr)
        {
            return allocate(newSize);
        }
        const std::size_t oldSize = _sizes[block];
        const std::size_t growth = newSize > oldSize ? newSize - oldSize : 0;
        if (!fits(growth))
        {
            ++_refused;
            return nullptr;
        }
        void *moved = std::realloc(block, newSize);
        if (moved == nullptr)
        {
            ++_refused;
            return nullptr;
        }
        _handedOut += growth;
        _sizes.erase(block);
        _sizes[moved] = newSize;
        return moved;
    }

    std::size_t bytesHandedOut() const
    {
        return _handedOut;
    }

    std::size_t refusedRequests() const
    {
        return _refused;
    }

private:
    bool fits(std::size_t size) const
    {
        return size <= _limit && _handedOut <= _limit - size;
    }

    std::size_t _limit;
    std::size_t _handedOut = 0;
    std::size_t _refused = 0;
    std::map<void *, std::size_t> _sizes;
};
