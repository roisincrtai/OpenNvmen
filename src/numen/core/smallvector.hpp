#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace numen {

template <class T, std::size_t N>
class SmallVector {
    static_assert(N > 0, "a small vector holds at least one element inline");

public:
    using value_type = T;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using reference = T &;
    using const_reference = const T &;
    using pointer = T *;
    using const_pointer = const T *;
    using iterator = T *;
    using const_iterator = const T *;
    using reverse_iterator = std::reverse_iterator<iterator>;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;

    SmallVector() noexcept : data_(inlineData()) {}
    explicit SmallVector(size_type count) : SmallVector() { resize(count); }
    SmallVector(size_type count, const T &value) : SmallVector() { assign(count, value); }
    SmallVector(std::initializer_list<T> items) : SmallVector() { assign(items.begin(), items.end()); }
    template <std::input_iterator It>
    SmallVector(It first, It last) : SmallVector() {
        assign(first, last);
    }
    SmallVector(const SmallVector &other) : SmallVector() { assign(other.begin(), other.end()); }
    SmallVector(SmallVector &&other) noexcept(std::is_nothrow_move_constructible_v<T>) : SmallVector() {
        takeFrom(std::move(other));
    }
    ~SmallVector() {
        clear();
        releaseHeap();
    }

    SmallVector &operator=(const SmallVector &other) {
        if (this != &other) assign(other.begin(), other.end());
        return *this;
    }
    SmallVector &operator=(SmallVector &&other) noexcept(std::is_nothrow_move_constructible_v<T>) {
        if (this != &other) {
            clear();
            releaseHeap();
            takeFrom(std::move(other));
        }
        return *this;
    }
    SmallVector &operator=(std::initializer_list<T> items) {
        assign(items.begin(), items.end());
        return *this;
    }

    void assign(size_type count, const T &value) {
        clear();
        reserve(count);
        for (size_type i = 0; i < count; ++i) std::construct_at(data_ + i, value);
        size_ = count;
    }
    template <std::input_iterator It>
    void assign(It first, It last) {
        clear();
        if constexpr (std::forward_iterator<It>) reserve(size_type(std::distance(first, last)));
        for (; first != last; ++first) emplace_back(*first);
    }

    reference operator[](size_type i) { return data_[i]; }
    const_reference operator[](size_type i) const { return data_[i]; }
    reference front() { return data_[0]; }
    const_reference front() const { return data_[0]; }
    reference back() { return data_[size_ - 1]; }
    const_reference back() const { return data_[size_ - 1]; }
    pointer data() noexcept { return data_; }
    const_pointer data() const noexcept { return data_; }

    iterator begin() noexcept { return data_; }
    const_iterator begin() const noexcept { return data_; }
    const_iterator cbegin() const noexcept { return data_; }
    iterator end() noexcept { return data_ + size_; }
    const_iterator end() const noexcept { return data_ + size_; }
    const_iterator cend() const noexcept { return data_ + size_; }
    reverse_iterator rbegin() noexcept { return reverse_iterator(end()); }
    reverse_iterator rend() noexcept { return reverse_iterator(begin()); }
    const_reverse_iterator rbegin() const noexcept { return const_reverse_iterator(end()); }
    const_reverse_iterator rend() const noexcept { return const_reverse_iterator(begin()); }

    bool empty() const noexcept { return size_ == 0; }
    size_type size() const noexcept { return size_; }
    size_type capacity() const noexcept { return capacity_; }
    static constexpr size_type inlineCapacity() noexcept { return N; }
    bool isInline() const noexcept { return data_ == inlineData(); }

    void reserve(size_type wanted) {
        if (wanted <= capacity_) return;
        grow(wanted);
    }
    void shrink_to_fit() {
        if (isInline()) return;
        if (size_ <= N) {
            T *old = data_;
            data_ = inlineData();
            relocate(old, size_, data_);
            ::operator delete(old, std::align_val_t(alignof(T)));
            capacity_ = N;
        } else if (size_ < capacity_) {
            T *fresh = allocate(size_);
            relocate(data_, size_, fresh);
            ::operator delete(data_, std::align_val_t(alignof(T)));
            data_ = fresh;
            capacity_ = size_;
        }
    }

    void clear() noexcept {
        std::destroy(data_, data_ + size_);
        size_ = 0;
    }

    void push_back(const T &value) { emplace_back(value); }
    void push_back(T &&value) { emplace_back(std::move(value)); }

    template <class... Arguments>
    reference emplace_back(Arguments &&...arguments) {
        if (size_ == capacity_) {
            size_type freshCapacity = nextCapacity(size_ + 1);
            T *fresh = allocate(freshCapacity);
            try {
                std::construct_at(fresh + size_, std::forward<Arguments>(arguments)...);
            } catch (...) {
                ::operator delete(fresh, std::align_val_t(alignof(T)));
                throw;
            }
            relocate(data_, size_, fresh);
            releaseHeap();
            data_ = fresh;
            capacity_ = freshCapacity;
        } else {
            std::construct_at(data_ + size_, std::forward<Arguments>(arguments)...);
        }
        return data_[size_++];
    }

    void pop_back() {
        std::destroy_at(data_ + size_ - 1);
        --size_;
    }

    void resize(size_type count) {
        if (count < size_) {
            std::destroy(data_ + count, data_ + size_);
            size_ = count;
            return;
        }
        reserve(count);
        for (; size_ < count; ++size_) std::construct_at(data_ + size_);
    }
    void resize(size_type count, const T &value) {
        if (count < size_) {
            std::destroy(data_ + count, data_ + size_);
            size_ = count;
            return;
        }
        reserve(count);
        for (; size_ < count; ++size_) std::construct_at(data_ + size_, value);
    }

    iterator insert(const_iterator position, const T &value) { return emplace(position, value); }
    iterator insert(const_iterator position, T &&value) { return emplace(position, std::move(value)); }

    template <class... Arguments>
    iterator emplace(const_iterator position, Arguments &&...arguments) {
        size_type index = size_type(position - data_);
        if (index == size_) {
            emplace_back(std::forward<Arguments>(arguments)...);
            return data_ + index;
        }
        T value(std::forward<Arguments>(arguments)...);
        emplace_back(std::move(data_[size_ - 1]));
        std::move_backward(data_ + index, data_ + size_ - 2, data_ + size_ - 1);
        data_[index] = std::move(value);
        return data_ + index;
    }

    template <std::input_iterator It>
    iterator insert(const_iterator position, It first, It last) {
        size_type index = size_type(position - data_);
        size_type before = size_;
        for (; first != last; ++first) emplace_back(*first);
        std::rotate(data_ + index, data_ + before, data_ + size_);
        return data_ + index;
    }

    iterator insert(const_iterator position, std::initializer_list<T> items) {
        return insert(position, items.begin(), items.end());
    }

    iterator erase(const_iterator position) { return erase(position, position + 1); }
    iterator erase(const_iterator first, const_iterator last) {
        size_type from = size_type(first - data_);
        size_type to = size_type(last - data_);
        if (from == to) return data_ + from;
        std::move(data_ + to, data_ + size_, data_ + from);
        size_type removed = to - from;
        std::destroy(data_ + size_ - removed, data_ + size_);
        size_ -= removed;
        return data_ + from;
    }

    void swap(SmallVector &other) {
        SmallVector temporary(std::move(other));
        other = std::move(*this);
        *this = std::move(temporary);
    }

    friend bool operator==(const SmallVector &a, const SmallVector &b) {
        return std::equal(a.begin(), a.end(), b.begin(), b.end());
    }
    friend auto operator<=>(const SmallVector &a, const SmallVector &b) {
        return std::lexicographical_compare_three_way(a.begin(), a.end(), b.begin(), b.end());
    }

private:
    T *inlineData() noexcept { return std::launder(reinterpret_cast<T *>(storage_)); }
    const T *inlineData() const noexcept { return std::launder(reinterpret_cast<const T *>(storage_)); }

    static T *allocate(size_type count) {
        return static_cast<T *>(::operator new(count * sizeof(T), std::align_val_t(alignof(T))));
    }

    size_type nextCapacity(size_type wanted) const { return std::max(wanted, capacity_ * 2); }

    static void relocate(T *from, size_type count, T *to) {
        for (size_type i = 0; i < count; ++i) {
            std::construct_at(to + i, std::move_if_noexcept(from[i]));
            std::destroy_at(from + i);
        }
    }

    void grow(size_type wanted) {
        size_type freshCapacity = nextCapacity(wanted);
        T *fresh = allocate(freshCapacity);
        relocate(data_, size_, fresh);
        releaseHeap();
        data_ = fresh;
        capacity_ = freshCapacity;
    }

    void releaseHeap() noexcept {
        if (!isInline()) {
            ::operator delete(data_, std::align_val_t(alignof(T)));
            data_ = inlineData();
            capacity_ = N;
        }
    }

    void takeFrom(SmallVector &&other) {
        if (other.isInline()) {
            for (size_type i = 0; i < other.size_; ++i) std::construct_at(data_ + i, std::move(other.data_[i]));
            size_ = other.size_;
            other.clear();
        } else {
            data_ = other.data_;
            size_ = other.size_;
            capacity_ = other.capacity_;
            other.data_ = other.inlineData();
            other.size_ = 0;
            other.capacity_ = N;
        }
    }

    T *data_;
    size_type size_ = 0;
    size_type capacity_ = N;
    alignas(T) std::byte storage_[sizeof(T) * N];
};

}
