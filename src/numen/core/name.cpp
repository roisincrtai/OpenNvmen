#include "name.hpp"

#include "log.hpp"

#include <deque>
#include <memory>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>

namespace numen {

namespace {

struct IdentityHash {
    std::size_t operator()(std::uint64_t value) const noexcept { return std::size_t(value); }
};

class NameTable {
public:
    std::uint64_t intern(std::string_view text) {
        std::uint64_t hash = Name::hashOf(text);
        if (hash == 0) return 0;
        {
            std::shared_lock lock(mutex_);
            auto it = entries_.find(hash);
            if (it != entries_.end()) {
                if (it->second != text) noteCollision(it->second, text);
                return hash;
            }
        }
        std::unique_lock lock(mutex_);
        auto it = entries_.find(hash);
        if (it != entries_.end()) {
            if (it->second != text) noteCollision(it->second, text);
            return hash;
        }
        std::string_view stored = store(text);
        entries_.emplace(hash, stored);
        return hash;
    }

    std::optional<std::string_view> lookup(std::uint64_t hash) const {
        std::shared_lock lock(mutex_);
        auto it = entries_.find(hash);
        if (it == entries_.end()) return std::nullopt;
        return it->second;
    }

    std::size_t count() const {
        std::shared_lock lock(mutex_);
        return entries_.size();
    }

    std::size_t collisions() const { return collisions_.load(std::memory_order_relaxed); }

    std::size_t bytes() const {
        std::shared_lock lock(mutex_);
        return chunks_.size() * kChunk + large_;
    }

private:
    static constexpr std::size_t kChunk = 64 * 1024;

    std::string_view store(std::string_view text) {
        if (text.size() > kChunk / 4) {
            auto &block = blocks_.emplace_back(std::make_unique<char[]>(text.size()));
            std::copy(text.begin(), text.end(), block.get());
            large_ += text.size();
            return {block.get(), text.size()};
        }
        if (chunks_.empty() || used_ + text.size() > kChunk) {
            chunks_.emplace_back(std::make_unique<char[]>(kChunk));
            used_ = 0;
        }
        char *place = chunks_.back().get() + used_;
        std::copy(text.begin(), text.end(), place);
        used_ += text.size();
        return {place, text.size()};
    }

    void noteCollision(std::string_view existing, std::string_view text) {
        collisions_.fetch_add(1, std::memory_order_relaxed);
        logError("core", "the names \"{}\" and \"{}\" have the same hash", existing, text);
    }

    mutable std::shared_mutex mutex_;
    std::unordered_map<std::uint64_t, std::string_view, IdentityHash> entries_;
    std::deque<std::unique_ptr<char[]>> chunks_;
    std::deque<std::unique_ptr<char[]>> blocks_;
    std::size_t used_ = 0;
    std::size_t large_ = 0;
    std::atomic<std::size_t> collisions_{0};
};

NameTable &table() {
    static NameTable *instance = new NameTable();
    return *instance;
}

}

Name::Name(std::string_view text) : hash_(table().intern(text)) {}

std::string_view Name::view() const {
    if (hash_ == 0) return {};
    auto found = table().lookup(hash_);
    return found ? *found : std::string_view("<unknown name>");
}

bool Name::known() const { return hash_ == 0 || table().lookup(hash_).has_value(); }

std::optional<std::string_view> Name::lookup(std::uint64_t hash) { return table().lookup(hash); }

std::size_t Name::count() { return table().count(); }

std::size_t Name::collisions() { return table().collisions(); }

std::size_t Name::bytes() { return table().bytes(); }

}
