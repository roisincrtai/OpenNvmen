#include "files.hpp"

#include "hash.hpp"
#include "memory.hpp"

#include <algorithm>
#include <cstring>
#include <format>
#include <limits>

namespace numen {

namespace {

constexpr std::byte kMagic[4] = {std::byte('N'), std::byte('U'), std::byte('M'), std::byte('P')};
constexpr std::uint32_t kVersion = 1;
constexpr std::size_t kHeaderSize = 40;
constexpr std::size_t kAlignment = 16;

void put32(std::vector<std::byte> &out, std::size_t at, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) out[at + std::size_t(i)] = std::byte(v >> (8 * i));
}

void put64(std::vector<std::byte> &out, std::size_t at, std::uint64_t v) {
    for (int i = 0; i < 8; ++i) out[at + std::size_t(i)] = std::byte(v >> (8 * i));
}

std::uint32_t get32(std::span<const std::byte> in, std::size_t at) {
    std::uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= std::uint32_t(in[at + std::size_t(i)]) << (8 * i);
    return v;
}

std::uint64_t get64(std::span<const std::byte> in, std::size_t at) {
    std::uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= std::uint64_t(in[at + std::size_t(i)]) << (8 * i);
    return v;
}

void appendVarint(std::vector<std::byte> &out, std::uint64_t v) {
    while (v >= 0x80) {
        out.push_back(std::byte(std::uint8_t(v) | 0x80));
        v >>= 7;
    }
    out.push_back(std::byte(std::uint8_t(v)));
}

bool readVarint(std::span<const std::byte> in, std::size_t &at, std::uint64_t &v) {
    v = 0;
    for (int shift = 0; shift < 64; shift += 7) {
        if (at >= in.size()) return false;
        auto b = std::uint8_t(in[at++]);
        if (shift == 63 && (b & 0x7e)) return false;
        v |= std::uint64_t(b & 0x7f) << shift;
        if (!(b & 0x80)) return true;
    }
    return false;
}

bool under(std::string_view path, std::string_view folder) {
    if (folder.empty()) return true;
    return path.size() > folder.size() && path.compare(0, folder.size(), folder) == 0 && path[folder.size()] == '/';
}

}

Result<std::shared_ptr<PackageFileSystem>> PackageFileSystem::open(const std::filesystem::path &path) {
    auto blob = mapFile(path);
    if (!blob) return blob.error();
    return fromBlob(std::move(*blob), std::format("package {}", path.string()));
}

Result<std::shared_ptr<PackageFileSystem>> PackageFileSystem::fromBlob(Blob blob, std::string description) {
    auto bytes = blob.bytes();
    if (bytes.size() < kHeaderSize || std::memcmp(bytes.data(), kMagic, 4) != 0)
        return Error(Errc::Corrupt, std::format("{} is not an Open Numen package", description));
    std::uint32_t version = get32(bytes, 4);
    if (version == 0 || version > kVersion)
        return Error(Errc::Unsupported, std::format("{} is package version {}, newer than this program reads", description, version));
    std::uint32_t count = get32(bytes, 8);
    std::uint64_t directoryOffset = get64(bytes, 16);
    std::uint64_t directorySize = get64(bytes, 24);
    std::uint64_t directoryHash = get64(bytes, 32);
    if (directoryOffset > bytes.size() || directorySize > bytes.size() - directoryOffset)
        return Error(Errc::Corrupt, std::format("the directory of {} lies outside the file", description));
    auto directory = bytes.subspan(std::size_t(directoryOffset), std::size_t(directorySize));
    if (hash64(directory) != directoryHash)
        return Error(Errc::Corrupt, std::format("the directory of {} does not match its checksum", description));
    if (count > directory.size()) return Error(Errc::Corrupt, std::format("{} claims too many files", description));
    std::shared_ptr<PackageFileSystem> package(new PackageFileSystem());
    package->description_ = std::move(description);
    package->entries_.reserve(count);
    std::size_t at = 0;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint64_t length, offset, size;
        if (!readVarint(directory, at, length) || length > directory.size() - at)
            return Error(Errc::Corrupt, std::format("the directory of {} is cut short", package->description_));
        Entry entry;
        entry.path.assign(reinterpret_cast<const char *>(directory.data() + at), std::size_t(length));
        at += std::size_t(length);
        if (!readVarint(directory, at, offset) || !readVarint(directory, at, size) || directory.size() - at < 8)
            return Error(Errc::Corrupt, std::format("the directory of {} is cut short", package->description_));
        entry.hash = get64(directory, at);
        at += 8;
        if (offset > directoryOffset || size > directoryOffset - offset)
            return Error(Errc::Corrupt, std::format("{} in {} lies outside the data", entry.path, package->description_));
        entry.offset = offset;
        entry.size = size;
        auto normal = normalizePath(entry.path);
        if (!normal || *normal != entry.path || entry.path.empty())
            return Error(Errc::Corrupt, std::format("{} holds a bad path", package->description_));
        if (!package->entries_.empty() && package->entries_.back().path >= entry.path)
            return Error(Errc::Corrupt, std::format("the directory of {} is not in order", package->description_));
        package->entries_.push_back(std::move(entry));
    }
    if (at != directory.size()) return Error(Errc::Corrupt, std::format("the directory of {} has extra bytes", package->description_));
    package->blob_ = std::move(blob);
    return package;
}

const PackageFileSystem::Entry *PackageFileSystem::find(std::string_view path) const {
    auto it = std::lower_bound(entries_.begin(), entries_.end(), path,
                               [](const Entry &e, std::string_view p) { return e.path < p; });
    if (it == entries_.end() || it->path != path) return nullptr;
    return &*it;
}

bool PackageFileSystem::isFolder(std::string_view path) const {
    if (path.empty()) return true;
    std::string prefix = std::string(path) + "/";
    auto it = std::lower_bound(entries_.begin(), entries_.end(), prefix,
                               [](const Entry &e, const std::string &p) { return e.path < p; });
    return it != entries_.end() && it->path.compare(0, prefix.size(), prefix) == 0;
}

Result<FileEntry> PackageFileSystem::stat(std::string_view path) const {
    auto normal = normalizePath(path);
    if (!normal) return normal.error();
    if (const Entry *e = find(*normal)) return FileEntry{e->path, EntryKind::File, e->size, 0};
    if (isFolder(*normal)) return FileEntry{*normal, EntryKind::Folder, 0, 0};
    return Error(Errc::NotFound, std::format("{} has no {}", description_, *normal));
}

Result<Blob> PackageFileSystem::load(std::string_view path) const {
    auto normal = normalizePath(path);
    if (!normal) return normal.error();
    const Entry *e = find(*normal);
    if (!e) {
        if (isFolder(*normal)) return Error(Errc::Invalid, std::format("{} is a folder", *normal));
        return Error(Errc::NotFound, std::format("{} has no {}", description_, *normal));
    }
    Blob slice = blob_.slice(std::size_t(e->offset), std::size_t(e->size));
    if (hash64(slice.bytes()) != e->hash)
        return Error(Errc::Corrupt, std::format("{} in {} does not match its checksum", e->path, description_));
    return slice;
}

Result<std::vector<FileEntry>> PackageFileSystem::list(std::string_view folder) const {
    auto normal = normalizePath(folder);
    if (!normal) return normal.error();
    if (!isFolder(*normal)) return Error(Errc::NotFound, std::format("{} has no folder {}", description_, *normal));
    std::vector<FileEntry> out;
    std::size_t skip = normal->empty() ? 0 : normal->size() + 1;
    for (auto &e : entries_) {
        if (!under(e.path, *normal)) continue;
        std::string_view rest = std::string_view(e.path).substr(skip);
        std::size_t slash = rest.find('/');
        if (slash == std::string_view::npos) {
            out.push_back({e.path, EntryKind::File, e.size, 0});
        } else {
            std::string child = joinPath(*normal, rest.substr(0, slash));
            if (out.empty() || out.back().path != child) out.push_back({child, EntryKind::Folder, 0, 0});
        }
    }
    std::sort(out.begin(), out.end(), [](const FileEntry &a, const FileEntry &b) { return a.path < b.path; });
    out.erase(std::unique(out.begin(), out.end(), [](const FileEntry &a, const FileEntry &b) { return a.path == b.path; }),
              out.end());
    return out;
}

Status PackageFileSystem::verify() const {
    for (auto &e : entries_) {
        Blob slice = blob_.slice(std::size_t(e.offset), std::size_t(e.size));
        if (hash64(slice.bytes()) != e.hash)
            return Error(Errc::Corrupt, std::format("{} in {} does not match its checksum", e.path, description_));
    }
    return {};
}

Status PackageWriter::add(std::string_view path, std::span<const std::byte> bytes) {
    auto normal = normalizePath(path);
    if (!normal) return normal.error();
    if (normal->empty()) return Error(Errc::Invalid, "a packaged file needs a name");
    for (auto &f : files_) {
        if (f.path == *normal) return Error(Errc::Exists, std::format("{} is already in the package", *normal));
        if (under(f.path, *normal) || under(*normal, f.path))
            return Error(Errc::Invalid, std::format("{} cannot be both a file and a folder", *normal));
    }
    files_.push_back({*normal, std::vector<std::byte>(bytes.begin(), bytes.end())});
    return {};
}

Status PackageWriter::addText(std::string_view path, std::string_view text) {
    return add(path, {reinterpret_cast<const std::byte *>(text.data()), text.size()});
}

Status PackageWriter::addAll(const FileSystem &source, std::string_view folder, std::string_view prefix) {
    auto entries = source.listAll(folder);
    if (!entries) return entries.error();
    std::size_t skip = folder.empty() ? 0 : folder.size() + 1;
    for (auto &entry : *entries) {
        if (entry.kind != EntryKind::File) continue;
        auto blob = source.load(entry.path);
        if (!blob) return blob.error();
        auto status = add(joinPath(prefix, std::string_view(entry.path).substr(std::min(skip, entry.path.size()))), blob->bytes());
        if (!status) return status;
    }
    return {};
}

std::vector<std::byte> PackageWriter::build() const {
    std::vector<const File *> sorted;
    for (auto &f : files_) sorted.push_back(&f);
    std::sort(sorted.begin(), sorted.end(), [](const File *a, const File *b) { return a->path < b->path; });
    std::vector<std::byte> out(kHeaderSize);
    std::vector<std::byte> directory;
    for (auto *f : sorted) {
        out.resize(alignUp(out.size(), kAlignment));
        std::size_t offset = out.size();
        out.insert(out.end(), f->bytes.begin(), f->bytes.end());
        appendVarint(directory, f->path.size());
        auto *p = reinterpret_cast<const std::byte *>(f->path.data());
        directory.insert(directory.end(), p, p + f->path.size());
        appendVarint(directory, offset);
        appendVarint(directory, f->bytes.size());
        std::size_t at = directory.size();
        directory.resize(at + 8);
        put64(directory, at, hash64(f->bytes));
    }
    out.resize(alignUp(out.size(), kAlignment));
    std::size_t directoryOffset = out.size();
    out.insert(out.end(), directory.begin(), directory.end());
    std::memcpy(out.data(), kMagic, 4);
    put32(out, 4, kVersion);
    put32(out, 8, std::uint32_t(sorted.size()));
    put32(out, 12, 0);
    put64(out, 16, directoryOffset);
    put64(out, 24, directory.size());
    put64(out, 32, hash64(directory));
    return out;
}

Status PackageWriter::save(const std::filesystem::path &path) const {
    auto bytes = build();
    return writeFileBytes(path, bytes);
}

}
