#include "ledger/file_util.h"

#include <fcntl.h>
#include <unistd.h>

#include <array>
#include <cerrno>

#include "common/unique_fd.h"

namespace bank::ledger {

Status WriteFully(int fd, const Bytes& data, off_t offset) {
  std::size_t done = 0;
  while (done < data.size()) {
    const ssize_t count = ::pwrite(fd, data.data() + done, data.size() - done,
                                   offset + static_cast<off_t>(done));
    if (count > 0) {
      done += static_cast<std::size_t>(count);
    } else if (count == 0 || errno != EINTR) {
      return ErrnoError("pwrite");
    }
  }
  return OkStatus();
}

Result<Bytes> ReadWholeFile(int fd) {
  Bytes content;
  std::array<std::uint8_t, 64 * 1024> chunk;
  while (true) {
    const ssize_t count = ::pread(fd, chunk.data(), chunk.size(),
                                  static_cast<off_t>(content.size()));
    if (count > 0) {
      content.insert(content.end(), chunk.begin(), chunk.begin() + count);
    } else if (count == 0) {
      return content;
    } else if (errno != EINTR) {
      return ErrnoError("pread");
    }
  }
}

Status SyncDirectory(const std::string& directory) {
  const UniqueFd fd(
      ::open(directory.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
  if (!fd.valid()) return ErrnoError("open " + directory);
  if (::fsync(fd.get()) != 0) return ErrnoError("fsync " + directory);
  return OkStatus();
}

}  // namespace bank::ledger
