#include "KrtuworksCore/ProcessScope.h"

#include <cerrno>
#include <chrono>
#include <filesystem>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

#include "KrtuworksCore/Crypto.h"
#include "KrtuworksCore/Error.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace krtu
{
namespace
{
constexpr std::chrono::milliseconds pollEvery{25};

class FreeHold : public ProcessHold
{
};

class SingleProcessScope : public ProcessScope
{
public:
    std::unique_ptr<ProcessHold> take(const std::string&) override { return std::make_unique<FreeHold>(); }
};

#if defined(_WIN32)
std::wstring wideOf(const std::string& utf8)
{
    if (utf8.empty()) return std::wstring();
    const int size = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), size);
    return out;
}

/// The lock file open and locked: LockFileEx on its first byte, held by this handle until it is closed (or its process ends).
class FileHold : public ProcessHold
{
public:
    explicit FileHold(HANDLE file) : file_(file) {}
    ~FileHold() override
    {
        OVERLAPPED at{};
        UnlockFileEx(file_, 0, 1, 0, &at);
        CloseHandle(file_);
    }
    FileHold(const FileHold&) = delete;
    FileHold& operator=(const FileHold&) = delete;

private:
    HANDLE file_;
};

/// A hold when the lock was free; nothing when another process holds it; throws on any other failure.
std::unique_ptr<ProcessHold> tryLockFile(const std::string& path)
{
    HANDLE file = CreateFileW(wideOf(path).c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) throw Error("secret_storage_unavailable", "The identity lock file cannot be opened (" + std::to_string(GetLastError()) + ").");
    OVERLAPPED at{};
    if (LockFileEx(file, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &at)) return std::make_unique<FileHold>(file);
    const DWORD why = GetLastError();
    CloseHandle(file);
    if (why == ERROR_LOCK_VIOLATION || why == ERROR_IO_PENDING) return nullptr;
    throw Error("secret_storage_unavailable", "The identity lock cannot be asked for (" + std::to_string(why) + ").");
}
#else
/// The lock file open and locked with flock: held by this descriptor until it is closed (or its process ends).
class FileHold : public ProcessHold
{
public:
    explicit FileHold(int file) : file_(file) {}
    ~FileHold() override
    {
        flock(file_, LOCK_UN);
        close(file_);
    }
    FileHold(const FileHold&) = delete;
    FileHold& operator=(const FileHold&) = delete;

private:
    int file_;
};

/// A hold when the lock was free; nothing when another process holds it; throws on any other failure.
std::unique_ptr<ProcessHold> tryLockFile(const std::string& path)
{
    const int file = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (file < 0) throw Error("secret_storage_unavailable", "The identity lock file cannot be opened (" + std::to_string(errno) + ").");
    if (flock(file, LOCK_EX | LOCK_NB) == 0) return std::make_unique<FileHold>(file);
    const int why = errno;
    close(file);
    if (why == EWOULDBLOCK) return nullptr;
    throw Error("secret_storage_unavailable", "The identity lock cannot be asked for (" + std::to_string(why) + ").");
}
#endif

class SharedFolderScope : public ProcessScope
{
public:
    SharedFolderScope(std::string directory, std::chrono::milliseconds wait) : directory_(std::move(directory)), wait_(wait) {}

    std::unique_ptr<ProcessHold> take(const std::string& name) override
    {
        std::error_code ignored;
        std::filesystem::create_directories(std::filesystem::path(directory_), ignored);
        const std::string path = directory_ + "/" + base64Url(sha256(name)) + ".lock";
        const auto started = std::chrono::steady_clock::now();
        while (true)
        {
            if (auto hold = tryLockFile(path)) return hold;
            const auto waited = std::chrono::steady_clock::now() - started;
            if (waited >= wait_)
                throw Error("secret_storage_unavailable",
                            "Another copy of the game holds the identity lock of this device (" + name + ", waited " + std::to_string(std::chrono::duration_cast<std::chrono::seconds>(waited).count()) + " s). Try again.");
            std::this_thread::sleep_for(pollEvery);
        }
    }

private:
    std::string directory_;
    std::chrono::milliseconds wait_;
};
}  // namespace

std::shared_ptr<ProcessScope> ProcessScope::single()
{
    static const std::shared_ptr<ProcessScope> one = std::make_shared<SingleProcessScope>();
    return one;
}

std::shared_ptr<ProcessScope> ProcessScope::sharedFolder(const std::string& directory, std::chrono::milliseconds wait)
{
    return std::make_shared<SharedFolderScope>(directory, wait);
}
}  // namespace krtu
