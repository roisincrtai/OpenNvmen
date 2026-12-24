#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

namespace numen {

template <class Tag = void>
struct Handle {
    std::uint32_t index = 0;
    std::uint32_t generation = 0;

    constexpr bool valid() const { return generation != 0; }
    constexpr explicit operator bool() const { return valid(); }
    constexpr std::uint64_t bits() const { return (std::uint64_t(generation) << 32) | index; }
    static constexpr Handle fromBits(std::uint64_t bits) {
        return {std::uint32_t(bits & 0xffffffffu), std::uint32_t(bits >> 32)};
    }
    constexpr bool operator==(const Handle &) const = default;
};

template <class Tag = void>
class HandlePool {
public:
    using HandleType = Handle<Tag>;

    HandleType allocate() {
        std::uint32_t index;
        if (freeHead_ != kNone) {
            index = freeHead_;
            freeHead_ = next_[index];
        } else {
            index = std::uint32_t(generations_.size());
            generations_.push_back(1);
            next_.push_back(kNone);
        }
        next_[index] = kAlive;
        ++alive_;
        return {index, generations_[index]};
    }

    bool release(HandleType handle) {
        if (!alive(handle)) return false;
        --alive_;
        if (generations_[handle.index] == kLastGeneration) {
            generations_[handle.index] = 0;
            next_[handle.index] = kRetired;
            ++retired_;
            return true;
        }
        ++generations_[handle.index];
        next_[handle.index] = freeHead_;
        freeHead_ = handle.index;
        return true;
    }

    bool alive(HandleType handle) const {
        return handle.valid() && handle.index < generations_.size() && next_[handle.index] == kAlive &&
               generations_[handle.index] == handle.generation;
    }

    std::size_t size() const { return alive_; }
    std::size_t capacity() const { return generations_.size(); }
    std::size_t retired() const { return retired_; }

    void clear() {
        for (std::uint32_t i = 0; i < generations_.size(); ++i)
            if (next_[i] == kAlive) release({i, generations_[i]});
    }

private:
    static constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();
    static constexpr std::uint32_t kAlive = kNone - 1;
    static constexpr std::uint32_t kRetired = kNone - 2;
    static constexpr std::uint32_t kLastGeneration = std::numeric_limits<std::uint32_t>::max();

    std::vector<std::uint32_t> generations_;
    std::vector<std::uint32_t> next_;
    std::uint32_t freeHead_ = kNone;
    std::size_t alive_ = 0;
    std::size_t retired_ = 0;

public:
    void setGenerationForTesting(std::uint32_t index, std::uint32_t generation) { generations_[index] = generation; }
};

template <class T, class Tag = T>
class SlotMap {
public:
    using HandleType = Handle<Tag>;

    template <class... Arguments>
    HandleType emplace(Arguments &&...arguments) {
        HandleType handle = handles_.allocate();
        if (handle.index >= denseOf_.size()) denseOf_.resize(handle.index + 1, 0);
        denseOf_[handle.index] = std::uint32_t(values_.size());
        values_.emplace_back(std::forward<Arguments>(arguments)...);
        owners_.push_back(handle);
        return handle;
    }
    HandleType insert(const T &value) { return emplace(value); }
    HandleType insert(T &&value) { return emplace(std::move(value)); }

    bool erase(HandleType handle) {
        if (!handles_.alive(handle)) return false;
        std::uint32_t dense = denseOf_[handle.index];
        std::uint32_t last = std::uint32_t(values_.size() - 1);
        if (dense != last) {
            values_[dense] = std::move(values_[last]);
            owners_[dense] = owners_[last];
            denseOf_[owners_[dense].index] = dense;
        }
        values_.pop_back();
        owners_.pop_back();
        handles_.release(handle);
        return true;
    }

    bool contains(HandleType handle) const { return handles_.alive(handle); }

    T *get(HandleType handle) {
        return handles_.alive(handle) ? &values_[denseOf_[handle.index]] : nullptr;
    }
    const T *get(HandleType handle) const {
        return handles_.alive(handle) ? &values_[denseOf_[handle.index]] : nullptr;
    }

    std::size_t size() const { return values_.size(); }
    bool empty() const { return values_.empty(); }
    void reserve(std::size_t count) {
        values_.reserve(count);
        owners_.reserve(count);
    }
    void clear() {
        for (auto handle : owners_) handles_.release(handle);
        values_.clear();
        owners_.clear();
    }

    std::size_t retiredSlots() const { return handles_.retired(); }

    auto begin() { return values_.begin(); }
    auto end() { return values_.end(); }
    auto begin() const { return values_.begin(); }
    auto end() const { return values_.end(); }
    T *data() { return values_.data(); }
    HandleType handleAt(std::size_t denseIndex) const { return owners_[denseIndex]; }

    template <class Function>
    void forEach(Function &&function) {
        for (std::size_t i = 0; i < values_.size(); ++i) function(owners_[i], values_[i]);
    }

    void setGenerationForTesting(std::uint32_t index, std::uint32_t generation) {
        handles_.setGenerationForTesting(index, generation);
    }

private:
    HandlePool<Tag> handles_;
    std::vector<T> values_;
    std::vector<HandleType> owners_;
    std::vector<std::uint32_t> denseOf_;
};

}

template <class Tag>
struct std::hash<numen::Handle<Tag>> {
    std::size_t operator()(const numen::Handle<Tag> &handle) const noexcept {
        return std::hash<std::uint64_t>{}(handle.bits());
    }
};
