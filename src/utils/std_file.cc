#include "logger/internal_log.h"
#include "utils/std_file.h"


StdFile::~StdFile()
{
    if(file_.is_open())
    {
        file_.close();
    }
}

bool StdFile::open(const std::string &filename, bool create)
{
    file_name_ = filename;
    if(create)
    {
        // create and open
        file_.open(filename, std::ios::in | std::ios::out |
                                   std::ios::binary | std::ios::trunc);
    }
    else
    {
        // open
        file_.open(filename, std::ios::in | std::ios::out 
                                                | std::ios::binary);
    }
    bool arg = file_.is_open();
    return file_.is_open();
}

// ccreate/open file -> write buf -> file
bool StdFile::create(const std::string &file_name, std::vector<uint8_t>& buf)
{
    if(!this->open(file_name, true))
    {
        LOG_ERROR("Failed to create file\n");
        return false;
    }

    if(!write(0, buf.data(), buf.size()))
    {
        LOG_ERROR("Failed to write\n");
        return false;
    }

    return true;
}

void StdFile::close()
{
    if(file_.is_open())
    {
        file_.close();
    }
}

size_t StdFile::size()
{
    file_.seekg(0, std::ios::end);
    return file_.tellg();
}

bool StdFile::write(size_t offset, const void *data, size_t length)
{
    if(!file_.is_open())
    {
        LOG_ERROR("this file {} is not open\n", file_name_.filename().string());
        throw std::runtime_error("not open");
    }
    // file ptr 偏移 offset 
    file_.seekg(offset, std::ios::beg);
    file_.write(static_cast<const char *>(data), length);
    sync();
    
    return true;
}

std::vector<uint8_t> StdFile::read(size_t offset, size_t length)
{
    std::vector<uint8_t> result(length);
    if (!file_.is_open())
    {
        LOG_ERROR("this file {} is not open\n", file_name_.filename().string());
        throw std::runtime_error("not open");
    }

    file_.seekg(offset, std::ios::beg);
    if(!file_.read(reinterpret_cast<char*>(result.data()), length))
    {
        LOG_ERROR("Failed to read file\n", file_name_.filename().string());
        throw std::runtime_error("Failed to read file");
    }
    return result;
}

bool StdFile::sync()
{
    if (!file_.is_open())
    {
        LOG_ERROR("this file {} is not open\n", file_name_.filename().string());
        return false;
    }
    file_.flush();
    return file_.good();
}

bool StdFile::remove()
{
    if (file_.is_open())
    {
        file_.close();
    }

    return std::filesystem::remove(file_name_);
}