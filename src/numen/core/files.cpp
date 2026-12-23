#include "files.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <format>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace numen {

namespace {

Error systemError(std::string_view action, const std::filesystem::path &path, int code) {
    Errc kind = code == ENOENT || code == ENOTDIR ? Errc::NotFound : code == EEXIST ? Errc::Exists : Errc::Io;
    return Error(kind, std::format("cannot {} {}: {}", action, path.string(), std::strerror(code)));
}

class Descriptor {
public:
    explicit Descriptor(int fd) : fd_(fd) {}
    ~Descriptor() {
        if (fd_ >= 0) ::close(fd_);
    }
    Descriptor(const Descriptor &) = delete;
    Descriptor &operator=(const Descriptor &) = delete;
    int get() const { return fd_; }
    int release() {
        int fd = fd_;
        fd_ = -1;
        return fd;
    }

private:
    int fd_;
};

int openRetrying(const char *path, int flags, mode_t mode = 0) {
    int fd;
    do {
        fd = ::open(path, flags | O_CLOEXEC, mode);
    } while (fd < 0 && errno == EINTR);
    return fd;
}

std::int64_t modifiedNanoseconds(const struct stat &info) {
#if defined(__APPLE__)
    const struct timespec &time = info.st_mtimespec;
#else
    const struct timespec &time = info.st_mtim;
#endif
    return std::int64_t(time.tv_sec) * 1'000'000'000 + std::int64_t(time.tv_nsec);
}

}

Blob Blob::fromVector(std::vector<std::byte> bytes) {
    auto owner = std::make_shared<std::vector<std::byte>>(std::move(bytes));
    std::span<const std::byte> view(owner->data(), owner->size());
    return Blob(std::move(owner), view);
}

Blob Blob::fromText(std::string_view text) {
    auto *p = reinterpret_cast<const std::byte *>(text.data());
    return fromVector(std::vector<std::byte>(p, p + text.size()));
}

Blob Blob::slice(std::size_t offset, std::size_t size) const {
    if (offset > bytes_.size()) return Blob(owner_, {});
    size = std::min(size, bytes_.size() - offset);
    return Blob(owner_, bytes_.subspan(offset, size));
}

Result<MappedFile> MappedFile::open(const std::filesystem::path &path) {
    Descriptor fd(openRetrying(path.c_str(), O_RDONLY));
    if (fd.get() < 0) return systemError("open", path, errno);
    struct stat info;
    if (::fstat(fd.get(), &info) != 0) return systemError("read the size of", path, errno);
    if (S_ISDIR(info.st_mode)) return Error(Errc::Invalid, std::format("{} is a folder", path.string()));
    MappedFile file;
    file.size_ = std::size_t(info.st_size);
    if (file.size_ == 0) return file;
    void *address = ::mmap(nullptr, file.size_, PROT_READ, MAP_PRIVATE, fd.get(), 0);
    if (address == MAP_FAILED) return systemError("map", path, errno);
    file.address_ = address;
    return file;
}

MappedFile::MappedFile(MappedFile &&other) noexcept : address_(other.address_), size_(other.size_) {
    other.address_ = nullptr;
    other.size_ = 0;
}

MappedFile &MappedFile::operator=(MappedFile &&other) noexcept {
    if (this != &other) {
        release();
        address_ = other.address_;
        size_ = other.size_;
        other.address_ = nullptr;
        other.size_ = 0;
    }
    return *this;
}

MappedFile::~MappedFile() { release(); }

void MappedFile::release() {
    if (address_) ::munmap(address_, size_);
    address_ = nullptr;
    size_ = 0;
}

Result<Blob> mapFile(const std::filesystem::path &path) {
    auto file = MappedFile::open(path);
    if (!file) return file.error();
    auto owner = std::make_shared<MappedFile>(std::move(*file));
    auto bytes = owner->bytes();
    return Blob(std::move(owner), bytes);
}

Result<std::vector<std::byte>> readFileBytes(const std::filesystem::path &path) {
    Descriptor fd(openRetrying(path.c_str(), O_RDONLY));
    if (fd.get() < 0) return systemError("open", path, errno);
    struct stat info;
    if (::fstat(fd.get(), &info) != 0) return systemError("read the size of", path, errno);
    if (S_ISDIR(info.st_mode)) return Error(Errc::Invalid, std::format("{} is a folder", path.string()));
    std::vector<std::byte> bytes(std::size_t(info.st_size));
    std::size_t done = 0;
    while (true) {
        if (done == bytes.size()) bytes.resize(bytes.size() + 4096);
        ssize_t count = ::read(fd.get(), bytes.data() + done, bytes.size() - done);
        if (count < 0) {
            if (errno == EINTR) continue;
            return systemError("read", path, errno);
        }
        if (count == 0) break;
        done += std::size_t(count);
    }
    bytes.resize(done);
    return bytes;
}

Status writeFileBytes(const std::filesystem::path &path, std::span<const std::byte> bytes) {
    std::filesystem::path temporary = path;
    temporary += std::format(".writing-{}", ::getpid());
    Descriptor fd(openRetrying(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644));
    if (fd.get() < 0) return systemError("create", temporary, errno);
    std::size_t done = 0;
    while (done < bytes.size()) {
        ssize_t count = ::write(fd.get(), bytes.data() + done, bytes.size() - done);
        if (count < 0) {
            if (errno == EINTR) continue;
            int code = errno;
            ::unlink(temporary.c_str());
            return systemError("write", temporary, code);
        }
        done += std::size_t(count);
    }
    if (::close(fd.release()) != 0) {
        int code = errno;
        ::unlink(temporary.c_str());
        return systemError("write", temporary, code);
    }
    if (::rename(temporary.c_str(), path.c_str()) != 0) {
        int code = errno;
        ::unlink(temporary.c_str());
        return systemError("replace", path, code);
    }
    return {};
}

Result<std::string> normalizePath(std::string_view path) {
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    std::string unified(path);
    std::replace(unified.begin(), unified.end(), '\\', '/');
    std::string_view view(unified);
    if (view.find('\0') != std::string_view::npos) return Error(Errc::Invalid, "a path cannot hold a zero byte");
    while (start <= view.size()) {
        std::size_t slash = view.find('/', start);
        std::string_view part = view.substr(start, slash == std::string_view::npos ? std::string_view::npos : slash - start);
        if (part == "..") {
            if (parts.empty()) return Error(Errc::Invalid, std::format("the path {} leaves its root", path));
            parts.pop_back();
        } else if (!part.empty() && part != ".") {
            parts.push_back(part);
        }
        if (slash == std::string_view::npos) break;
        start = slash + 1;
    }
    std::string out;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i) out.push_back('/');
        out.append(parts[i]);
    }
    return out;
}

std::string joinPath(std::string_view folder, std::string_view name) {
    if (folder.empty()) return std::string(name);
    if (name.empty()) return std::string(folder);
    std::string out(folder);
    if (out.back() != '/') out.push_back('/');
    out.append(name.front() == '/' ? name.substr(1) : name);
    return out;
}

std::string_view parentPath(std::string_view path) {
    std::size_t slash = path.rfind('/');
    return slash == std::string_view::npos ? std::string_view() : path.substr(0, slash);
}

std::string_view fileName(std::string_view path) {
    std::size_t slash = path.rfind('/');
    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

std::string_view fileExtension(std::string_view path) {
    std::string_view name = fileName(path);
    std::size_t dot = name.rfind('.');
    if (dot == std::string_view::npos || dot == 0) return {};
    return name.substr(dot + 1);
}

Status FileSystem::save(std::string_view path, std::span<const std::byte>) {
    return Error(Errc::Unsupported, std::format("{} cannot be written to save {}", describe(), path));
}

Status FileSystem::remove(std::string_view path) {
    return Error(Errc::Unsupported, std::format("{} cannot be written to remove {}", describe(), path));
}

Result<std::string> FileSystem::loadText(std::string_view path) const {
    auto blob = load(path);
    if (!blob) return blob.error();
    return std::string(blob->text());
}

Status FileSystem::saveText(std::string_view path, std::string_view text) {
    return save(path, {reinterpret_cast<const std::byte *>(text.data()), text.size()});
}

Result<std::vector<FileEntry>> FileSystem::listAll(std::string_view folder) const {
    std::vector<FileEntry> all;
    std::vector<std::string> pending{std::string(folder)};
    while (!pending.empty()) {
        std::string current = std::move(pending.back());
        pending.pop_back();
        auto entries = list(current);
        if (!entries) return entries.error();
        for (auto &entry : *entries) {
            if (entry.kind == EntryKind::Folder) pending.push_back(entry.path);
            all.push_back(entry);
        }
    }
    std::sort(all.begin(), all.end(), [](const FileEntry &a, const FileEntry &b) { return a.path < b.path; });
    return all;
}

FolderFileSystem::FolderFileSystem(std::filesystem::path root, bool writable, std::size_t mapThreshold)
    : root_(std::move(root)), writable_(writable), mapThreshold_(mapThreshold) {}

std::string FolderFileSystem::describe() const { return std::format("folder {}", root_.string()); }

Result<std::filesystem::path> FolderFileSystem::resolve(std::string_view path) const {
    auto normal = normalizePath(path);
    if (!normal) return normal.error();
    return normal->empty() ? root_ : root_ / *normal;
}

Result<FileEntry> FolderFileSystem::stat(std::string_view path) const {
    auto full = resolve(path);
    if (!full) return full.error();
    struct stat info;
    if (::stat(full->c_str(), &info) != 0) return systemError("find", *full, errno);
    FileEntry entry;
    entry.path = *normalizePath(path);
    entry.kind = S_ISDIR(info.st_mode) ? EntryKind::Folder : EntryKind::File;
    entry.size = entry.kind == EntryKind::File ? std::uint64_t(info.st_size) : 0;
    entry.modified = modifiedNanoseconds(info);
    return entry;
}

Result<Blob> FolderFileSystem::load(std::string_view path) const {
    auto full = resolve(path);
    if (!full) return full.error();
    struct stat info;
    if (::stat(full->c_str(), &info) != 0) return systemError("find", *full, errno);
    if (S_ISDIR(info.st_mode)) return Error(Errc::Invalid, std::format("{} is a folder", path));
    if (std::size_t(info.st_size) >= mapThreshold_) return mapFile(*full);
    auto bytes = readFileBytes(*full);
    if (!bytes) return bytes.error();
    return Blob::fromVector(std::move(*bytes));
}

Result<std::vector<FileEntry>> FolderFileSystem::list(std::string_view folder) const {
    auto full = resolve(folder);
    if (!full) return full.error();
    auto base = *normalizePath(folder);
    std::error_code code;
    std::filesystem::directory_iterator it(*full, code);
    if (code) return Error(code == std::errc::no_such_file_or_directory ? Errc::NotFound : Errc::Io,
                           std::format("cannot list {}: {}", full->string(), code.message()));
    std::vector<FileEntry> entries;
    for (; it != std::filesystem::directory_iterator(); it.increment(code)) {
        if (code) return Error(Errc::Io, std::format("cannot list {}: {}", full->string(), code.message()));
        std::string name = it->path().filename().string();
        struct stat info;
        if (::stat(it->path().c_str(), &info) != 0) continue;
        FileEntry entry;
        entry.path = joinPath(base, name);
        entry.kind = S_ISDIR(info.st_mode) ? EntryKind::Folder : EntryKind::File;
        entry.size = entry.kind == EntryKind::File ? std::uint64_t(info.st_size) : 0;
        entry.modified = modifiedNanoseconds(info);
        entries.push_back(std::move(entry));
    }
    std::sort(entries.begin(), entries.end(), [](const FileEntry &a, const FileEntry &b) { return a.path < b.path; });
    return entries;
}

Status FolderFileSystem::save(std::string_view path, std::span<const std::byte> bytes) {
    if (!writable_) return FileSystem::save(path, bytes);
    auto full = resolve(path);
    if (!full) return full.error();
    if (full->filename().empty() || *full == root_) return Error(Errc::Invalid, "a file needs a name");
    std::error_code code;
    std::filesystem::create_directories(full->parent_path(), code);
    if (code) return Error(Errc::Io, std::format("cannot make the folder {}: {}", full->parent_path().string(), code.message()));
    return writeFileBytes(*full, bytes);
}

Status FolderFileSystem::remove(std::string_view path) {
    if (!writable_) return FileSystem::remove(path);
    auto full = resolve(path);
    if (!full) return full.error();
    if (*full == root_) return Error(Errc::Invalid, "the root cannot be removed");
    std::error_code code;
    if (!std::filesystem::remove(*full, code)) {
        if (code) return Error(Errc::Io, std::format("cannot remove {}: {}", full->string(), code.message()));
        return Error(Errc::NotFound, std::format("{} does not exist", path));
    }
    return {};
}

Result<MountTable::MountId> MountTable::mount(std::string_view point, std::shared_ptr<FileSystem> fileSystem, int priority) {
    if (!fileSystem) return Error(Errc::Invalid, "nothing to mount");
    auto normal = normalizePath(point);
    if (!normal) return normal.error();
    std::lock_guard lock(mutex_);
    MountId id = next_++;
    mounts_.push_back({id, *normal, std::move(fileSystem), priority, order_++});
    std::stable_sort(mounts_.begin(), mounts_.end(), [](const Mount &a, const Mount &b) {
        if (a.priority != b.priority) return a.priority > b.priority;
        return a.order > b.order;
    });
    return id;
}

bool MountTable::unmount(MountId id) {
    std::lock_guard lock(mutex_);
    auto it = std::find_if(mounts_.begin(), mounts_.end(), [&](const Mount &m) { return m.id == id; });
    if (it == mounts_.end()) return false;
    mounts_.erase(it);
    return true;
}

std::size_t MountTable::mounts() const {
    std::lock_guard lock(mutex_);
    return mounts_.size();
}

std::string MountTable::describe() const { return std::format("mount table with {} mounts", mounts()); }

std::vector<MountTable::Mount> MountTable::matching(const std::string &path, std::vector<std::string> &inner) const {
    std::lock_guard lock(mutex_);
    std::vector<Mount> found;
    for (auto &m : mounts_) {
        if (m.point.empty()) {
            found.push_back(m);
            inner.push_back(path);
        } else if (path == m.point) {
            found.push_back(m);
            inner.emplace_back();
        } else if (path.size() > m.point.size() && path.compare(0, m.point.size(), m.point) == 0 &&
                   path[m.point.size()] == '/') {
            found.push_back(m);
            inner.push_back(path.substr(m.point.size() + 1));
        }
    }
    return found;
}

Result<std::string> MountTable::where(std::string_view path) const {
    auto normal = normalizePath(path);
    if (!normal) return normal.error();
    std::vector<std::string> inner;
    auto found = matching(*normal, inner);
    for (std::size_t i = 0; i < found.size(); ++i)
        if (found[i].fileSystem->exists(inner[i])) return found[i].fileSystem->describe();
    return Error(Errc::NotFound, std::format("{} is in no mount", *normal));
}

Result<FileEntry> MountTable::stat(std::string_view path) const {
    auto normal = normalizePath(path);
    if (!normal) return normal.error();
    std::vector<std::string> inner;
    auto found = matching(*normal, inner);
    for (std::size_t i = 0; i < found.size(); ++i) {
        auto entry = found[i].fileSystem->stat(inner[i]);
        if (entry) {
            entry->path = *normal;
            return entry;
        }
    }
    {
        std::lock_guard lock(mutex_);
        for (auto &m : mounts_) {
            if (normal->empty() || (m.point.size() > normal->size() && m.point.compare(0, normal->size(), *normal) == 0 &&
                                    m.point[normal->size()] == '/'))
                return FileEntry{*normal, EntryKind::Folder, 0, 0};
        }
    }
    return Error(Errc::NotFound, std::format("{} is in no mount", *normal));
}

Result<Blob> MountTable::load(std::string_view path) const {
    auto normal = normalizePath(path);
    if (!normal) return normal.error();
    std::vector<std::string> inner;
    auto found = matching(*normal, inner);
    Error last(Errc::NotFound, std::format("{} is in no mount", *normal));
    for (std::size_t i = 0; i < found.size(); ++i) {
        auto blob = found[i].fileSystem->load(inner[i]);
        if (blob) return blob;
        if (blob.error().code != Errc::NotFound) last = blob.error();
    }
    return last;
}

Result<std::vector<FileEntry>> MountTable::list(std::string_view folder) const {
    auto normal = normalizePath(folder);
    if (!normal) return normal.error();
    std::vector<std::string> inner;
    auto found = matching(*normal, inner);
    std::vector<FileEntry> entries;
    bool any = false;
    auto add = [&](FileEntry entry) {
        for (auto &existing : entries)
            if (existing.path == entry.path) return;
        entries.push_back(std::move(entry));
    };
    for (std::size_t i = 0; i < found.size(); ++i) {
        auto listed = found[i].fileSystem->list(inner[i]);
        if (!listed) continue;
        any = true;
        for (auto &entry : *listed) {
            std::string name(fileName(entry.path));
            entry.path = joinPath(*normal, name);
            add(std::move(entry));
        }
    }
    {
        std::lock_guard lock(mutex_);
        for (auto &m : mounts_) {
            std::string_view point = m.point;
            if (point.empty()) continue;
            std::string_view rest;
            if (normal->empty()) {
                rest = point;
            } else if (point.size() > normal->size() && point.compare(0, normal->size(), *normal) == 0 &&
                       point[normal->size()] == '/') {
                rest = point.substr(normal->size() + 1);
            } else {
                continue;
            }
            any = true;
            std::string_view child = rest.substr(0, rest.find('/'));
            add(FileEntry{joinPath(*normal, child), EntryKind::Folder, 0, 0});
        }
    }
    if (!any) return Error(Errc::NotFound, std::format("{} is in no mount", *normal));
    std::sort(entries.begin(), entries.end(), [](const FileEntry &a, const FileEntry &b) { return a.path < b.path; });
    return entries;
}

bool MountTable::writable() const {
    std::lock_guard lock(mutex_);
    return std::any_of(mounts_.begin(), mounts_.end(), [](const Mount &m) { return m.fileSystem->writable(); });
}

Status MountTable::save(std::string_view path, std::span<const std::byte> bytes) {
    auto normal = normalizePath(path);
    if (!normal) return normal.error();
    std::vector<std::string> inner;
    auto found = matching(*normal, inner);
    for (std::size_t i = 0; i < found.size(); ++i)
        if (found[i].fileSystem->writable() && !inner[i].empty()) return found[i].fileSystem->save(inner[i], bytes);
    return Error(Errc::Unsupported, std::format("no writable mount holds {}", *normal));
}

Status MountTable::remove(std::string_view path) {
    auto normal = normalizePath(path);
    if (!normal) return normal.error();
    std::vector<std::string> inner;
    auto found = matching(*normal, inner);
    for (std::size_t i = 0; i < found.size(); ++i)
        if (found[i].fileSystem->writable() && found[i].fileSystem->exists(inner[i]))
            return found[i].fileSystem->remove(inner[i]);
    return Error(Errc::NotFound, std::format("no writable mount holds {}", *normal));
}

LoadState LoadRequest::state() const {
    return state_ ? state_->state.load(std::memory_order_acquire) : LoadState::Failed;
}

bool LoadRequest::finished() const {
    LoadState s = state();
    return s == LoadState::Done || s == LoadState::Failed || s == LoadState::Cancelled;
}

const std::string &LoadRequest::path() const {
    static const std::string none;
    return state_ ? state_->path : none;
}

const Blob &LoadRequest::data() const {
    static const Blob none;
    return state() == LoadState::Done ? state_->data : none;
}

const Error &LoadRequest::error() const {
    static const Error none;
    static const Error invalid(Errc::Invalid, "the request was never made");
    if (!state_) return invalid;
    LoadState s = state();
    return s == LoadState::Failed || s == LoadState::Cancelled ? state_->error : none;
}

bool LoadRequest::cancel() {
    if (!state_) return false;
    LoadState expected = LoadState::Pending;
    if (!state_->state.compare_exchange_strong(expected, LoadState::Loading, std::memory_order_acq_rel)) return false;
    state_->error = Error(Errc::Cancelled, std::format("the load of {} was cancelled", state_->path));
    state_->state.store(LoadState::Cancelled, std::memory_order_release);
    return true;
}

void LoadRequest::wait(JobSystem &jobs) const {
    if (!state_) return;
    JobHandle handle;
    {
        std::lock_guard lock(state_->handleMutex);
        handle = state_->handle;
    }
    jobs.wait(handle);
}

AsyncLoader::AsyncLoader(std::shared_ptr<const FileSystem> fileSystem, JobSystem &jobs)
    : fileSystem_(std::move(fileSystem)), jobs_(jobs) {}

AsyncLoader::~AsyncLoader() { waitAll(); }

LoadRequest AsyncLoader::load(std::string path, Priority priority, std::function<void(const LoadRequest &)> onMainThread) {
    auto state = std::make_shared<LoadRequest::State>();
    state->path = std::move(path);
    LoadRequest request(state);
    std::lock_guard handleLock(state->handleMutex);
    auto handle = jobs_.async(
        [this, state, callback = std::move(onMainThread)]() mutable {
            LoadState expected = LoadState::Pending;
            if (state->state.compare_exchange_strong(expected, LoadState::Loading, std::memory_order_acq_rel)) {
                auto blob = fileSystem_->load(state->path);
                if (blob) {
                    state->data = std::move(*blob);
                    bytes_.fetch_add(state->data.size(), std::memory_order_relaxed);
                    completed_.fetch_add(1, std::memory_order_relaxed);
                    state->state.store(LoadState::Done, std::memory_order_release);
                } else {
                    state->error = blob.error();
                    failed_.fetch_add(1, std::memory_order_relaxed);
                    state->state.store(LoadState::Failed, std::memory_order_release);
                }
            }
            if (callback) {
                jobs_.runOnMain([state, callback = std::move(callback)] { callback(LoadRequest(state)); });
            }
        },
        priority);
    state->handle = handle;
    std::lock_guard lock(mutex_);
    std::erase_if(handles_, [](const JobHandle &h) { return h.done(); });
    handles_.push_back(std::move(handle));
    return request;
}

void AsyncLoader::waitAll() {
    std::vector<JobHandle> handles;
    {
        std::lock_guard lock(mutex_);
        handles = handles_;
    }
    for (auto &handle : handles) jobs_.wait(handle);
    std::lock_guard lock(mutex_);
    std::erase_if(handles_, [](const JobHandle &h) { return h.done(); });
}

std::size_t AsyncLoader::inFlight() const {
    std::lock_guard lock(mutex_);
    return std::size_t(std::count_if(handles_.begin(), handles_.end(), [](const JobHandle &h) { return !h.done(); }));
}

}
