#pragma once
#include <fstream>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

class StdFile
{
public:
    StdFile() = default;
    ~StdFile();

    bool open(const std::string &file_name, bool create);
    bool create(const std::string &file_name, std::vector<uint8_t>& buf);
    void close();
    size_t size();
    bool write(size_t offset, const void *data, size_t length);
    std::vector<uint8_t> read(size_t offset, size_t length);
    bool sync();

    bool remove();

private:
    std::fstream file_;
    std::filesystem::path file_name_;
};