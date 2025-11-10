#pragma once
#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <sys/mman.h>

class MmapFile
{
public:
    MmapFile();
    ~MmapFile();

    MmapFile(const MmapFile &) = delete;
    MmapFile &operator=(const MmapFile &) = delete;

    void close();

    bool open(const std::string &filename, bool create);
    bool create(const std::string &filename, std::vector<uint8_t> &buf);

    bool write(size_t offset, const void *data, size_t size);
    std::vector<uint8_t> read(size_t offset, size_t size);

    bool sync();
    bool remove();
    size_t size() const { return file_size_; }

private:
    void *data() const;
    bool create_and_map(const std::string &path, size_t size);

private:
    int fd_;
    void* mmaped_addr_;
    size_t file_size_;
    std::string file_name_;
};