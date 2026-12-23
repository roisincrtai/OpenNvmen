#pragma once

#include "jobs.hpp"
#include "result.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace numen {

class Blob {
public:
    Blob() = default;
    Blob(std::shared_ptr<const void> owner, std::span<const std::byte> bytes) : owner_(std::move(owner)), bytes_(bytes) {}
    static Blob fromVector(std::vector<std::byte> bytes);
    static Blob fromText(std::string_view text);

    std::span<const std::byte> bytes() const { return bytes_; }
    const std::byte *data() const { return bytes_.data(); }
    std::size_t size() const { return bytes_.size(); }
    bool empty() const { return bytes_.empty(); }
    std::string_view text() const { return {reinterpret_cast<const char *>(bytes_.data()), bytes_.size()}; }
    Blob slice(std::size_t offset, std::size_t size) const;
    long owners() const { return owner_.use_count(); }

private:
    std::shared_ptr<const void> owner_;
    std::span<const std::byte> bytes_;
};

class MappedFile {
public:
    static Result<MappedFile> open(const std::filesystem::path &path);
    MappedFile() = default;
    MappedFile(MappedFile &&other) noexcept;
    MappedFile &operator=(MappedFile &&other) noexcept;
    MappedFile(const MappedFile &) = delete;
    MappedFile &operator=(const MappedFile &) = delete;
    ~MappedFile();

    std::span<const std::byte> bytes() const { return {static_cast<const std::byte *>(address_), size_}; }
    std::size_t size() const { return size_; }
    bool mapped() const { return address_ != nullptr; }

private:
    void release();
    void *address_ = nullptr;
    std::size_t size_ = 0;
};

Result<Blob> mapFile(const std::filesystem::path &path);
Result<std::vector<std::byte>> readFileBytes(const std::filesystem::path &path);
Status writeFileBytes(const std::filesystem::path &path, std::span<const std::byte> bytes);

Result<std::string> normalizePath(std::string_view path);
std::string joinPath(std::string_view folder, std::string_view name);
std::string_view parentPath(std::string_view path);
std::string_view fileName(std::string_view path);
std::string_view fileExtension(std::string_view path);

enum class EntryKind : std::uint8_t { File, Folder };

struct FileEntry {
    std::string path;
    EntryKind kind = EntryKind::File;
    std::uint64_t size = 0;
    std::int64_t modified = 0;
    bool operator==(const FileEntry &) const = default;
};

class FileSystem {
public:
    virtual ~FileSystem() = default;

    virtual std::string describe() const = 0;
    virtual Result<FileEntry> stat(std::string_view path) const = 0;
    virtual Result<Blob> load(std::string_view path) const = 0;
    virtual Result<std::vector<FileEntry>> list(std::string_view folder) const = 0;
    virtual bool writable() const { return false; }
    virtual Status save(std::string_view path, std::span<const std::byte> bytes);
    virtual Status remove(std::string_view path);

    bool exists(std::string_view path) const { return stat(path).ok(); }
    Result<std::string> loadText(std::string_view path) const;
    Status saveText(std::string_view path, std::string_view text);
    Result<std::vector<FileEntry>> listAll(std::string_view folder = {}) const;
};

class FolderFileSystem final : public FileSystem {
public:
    explicit FolderFileSystem(std::filesystem::path root, bool writable = true, std::size_t mapThreshold = 64 * 1024);

    std::string describe() const override;
    Result<FileEntry> stat(std::string_view path) const override;
    Result<Blob> load(std::string_view path) const override;
    Result<std::vector<FileEntry>> list(std::string_view folder) const override;
    bool writable() const override { return writable_; }
    Status save(std::string_view path, std::span<const std::byte> bytes) override;
    Status remove(std::string_view path) override;

    Result<std::filesystem::path> resolve(std::string_view path) const;
    const std::filesystem::path &root() const { return root_; }

private:
    std::filesystem::path root_;
    bool writable_;
    std::size_t mapThreshold_;
};

class PackageFileSystem final : public FileSystem {
public:
    static Result<std::shared_ptr<PackageFileSystem>> open(const std::filesystem::path &path);
    static Result<std::shared_ptr<PackageFileSystem>> fromBlob(Blob blob, std::string description);

    std::string describe() const override { return description_; }
    Result<FileEntry> stat(std::string_view path) const override;
    Result<Blob> load(std::string_view path) const override;
    Result<std::vector<FileEntry>> list(std::string_view folder) const override;

    std::size_t files() const { return entries_.size(); }
    Status verify() const;

    struct Entry {
        std::string path;
        std::uint64_t offset = 0;
        std::uint64_t size = 0;
        std::uint64_t hash = 0;
    };

private:
    PackageFileSystem() = default;
    const Entry *find(std::string_view path) const;
    bool isFolder(std::string_view path) const;

    Blob blob_;
    std::string description_;
    std::vector<Entry> entries_;
};

class PackageWriter {
public:
    Status add(std::string_view path, std::span<const std::byte> bytes);
    Status addText(std::string_view path, std::string_view text);
    Status addAll(const FileSystem &source, std::string_view folder = {}, std::string_view prefix = {});
    std::size_t files() const { return files_.size(); }
    std::vector<std::byte> build() const;
    Status save(const std::filesystem::path &path) const;

private:
    struct File {
        std::string path;
        std::vector<std::byte> bytes;
    };
    std::vector<File> files_;
};

class MountTable final : public FileSystem {
public:
    using MountId = std::uint32_t;

    Result<MountId> mount(std::string_view point, std::shared_ptr<FileSystem> fileSystem, int priority = 0);
    bool unmount(MountId id);
    std::size_t mounts() const;
    Result<std::string> where(std::string_view path) const;

    std::string describe() const override;
    Result<FileEntry> stat(std::string_view path) const override;
    Result<Blob> load(std::string_view path) const override;
    Result<std::vector<FileEntry>> list(std::string_view folder) const override;
    bool writable() const override;
    Status save(std::string_view path, std::span<const std::byte> bytes) override;
    Status remove(std::string_view path) override;

private:
    struct Mount {
        MountId id;
        std::string point;
        std::shared_ptr<FileSystem> fileSystem;
        int priority;
        std::uint64_t order;
    };
    std::vector<Mount> matching(const std::string &path, std::vector<std::string> &inner) const;

    mutable std::mutex mutex_;
    std::vector<Mount> mounts_;
    MountId next_ = 1;
    std::uint64_t order_ = 0;
};

enum class LoadState : std::uint8_t { Pending, Loading, Done, Failed, Cancelled };

class LoadRequest {
public:
    LoadRequest() = default;

    bool valid() const { return state_ != nullptr; }
    LoadState state() const;
    bool finished() const;
    const std::string &path() const;
    const Blob &data() const;
    const Error &error() const;
    bool cancel();
    void wait(JobSystem &jobs) const;

private:
    friend class AsyncLoader;
    struct State {
        std::string path;
        std::atomic<LoadState> state{LoadState::Pending};
        Blob data;
        Error error;
        JobHandle handle;
        std::mutex handleMutex;
    };
    explicit LoadRequest(std::shared_ptr<State> state) : state_(std::move(state)) {}
    std::shared_ptr<State> state_;
};

class AsyncLoader {
public:
    AsyncLoader(std::shared_ptr<const FileSystem> fileSystem, JobSystem &jobs);
    ~AsyncLoader();
    AsyncLoader(const AsyncLoader &) = delete;
    AsyncLoader &operator=(const AsyncLoader &) = delete;

    LoadRequest load(std::string path, Priority priority = Priority::Low,
                     std::function<void(const LoadRequest &)> onMainThread = {});
    void waitAll();
    std::size_t inFlight() const;
    std::uint64_t bytesLoaded() const { return bytes_.load(std::memory_order_relaxed); }
    std::uint64_t completed() const { return completed_.load(std::memory_order_relaxed); }
    std::uint64_t failed() const { return failed_.load(std::memory_order_relaxed); }

private:
    std::shared_ptr<const FileSystem> fileSystem_;
    JobSystem &jobs_;
    mutable std::mutex mutex_;
    std::vector<JobHandle> handles_;
    std::atomic<std::uint64_t> bytes_{0};
    std::atomic<std::uint64_t> completed_{0};
    std::atomic<std::uint64_t> failed_{0};
};

}
