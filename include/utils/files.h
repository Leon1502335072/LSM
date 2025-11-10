#pragma once
#include "mmap_file.h"
#include "std_file.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>



class FileObj
{
public:
    FileObj();
    ~FileObj() = default;

    FileObj(const FileObj &) = delete;
    FileObj &operator=(const FileObj &) = delete;

    FileObj(FileObj &&other) noexcept;
    FileObj &operator=(FileObj &&other) noexcept;

    size_t size() const;
    void set_size(size_t new_size);

    // 创建文件对象并写入磁盘
    static FileObj create_and_write(const std::string &path, std::vector<uint8_t> buf);
    // 打开文件对象
    static FileObj open(const std::string &path, bool create);
    // 读取文件
    std::vector<uint8_t> read_to_slice(size_t offset, size_t length);

    bool write(uint64_t offset, const std::vector<uint8_t> &buf);
    bool write_uint64(uint64_t offset, const uint64_t &val);
    bool write_uint32(uint64_t offset, const uint32_t &val);
    bool write_uint16(uint64_t offset, const uint16_t &val);

    uint64_t read_uint64(uint64_t offset);
    uint32_t read_uint32(uint64_t offset);
    uint32_t read_uint16(uint64_t offset);

    bool append(std::vector<uint8_t> buf);
    bool sync();
    void del_file();

private:
    std::unique_ptr<StdFile> m_file_;
    size_t m_size_;
};