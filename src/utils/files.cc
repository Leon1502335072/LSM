#include "utils/files.h"
#include "logger/internal_log.h"


FileObj::FileObj() 
    : m_file_ (std::make_unique<StdFile>()), m_size_(0)
{
    
}

FileObj::FileObj(FileObj &&other) noexcept
    : m_file_(std::move(other.m_file_)), m_size_(other.m_size_)
{
    other.m_size_ = 0;
}

FileObj &FileObj::operator=(FileObj &&other) noexcept
{
    if(this == &other)
    {
        return *this;
    }
    m_file_ = std::move(other.m_file_);
    m_size_ = other.m_size_;
    other.m_size_ = 0;
    return *this;
}

size_t FileObj::size() const
{
    return m_file_->size();
}

void FileObj::set_size(size_t new_size)
{
    m_size_ = new_size;
}

// 创建文件对象并写入磁盘
FileObj FileObj::create_and_write(const std::string &path, std::vector<uint8_t> buf)
{
    FileObj flie_obj;
    
    if(!flie_obj.m_file_->create(path, buf))
    {
        LOG_ERROR("Failed to create file\n");
        throw std::runtime_error("Failed to create file");
    }

    // 同步到磁盘
    flie_obj.m_file_->sync();

    return std::move(flie_obj);
}

// 通过path打开一个文件对象
FileObj FileObj::open(const std::string &path, bool create)
{
    FileObj flie_obj;
    if(!flie_obj.m_file_->open(path, create))
    {
        LOG_ERROR("Failed to open file\n");
        throw std::runtime_error("Failed to open file");
    }

    return std::move(flie_obj);
}

// 读取文件
std::vector<uint8_t> FileObj::read_to_slice(size_t offset, size_t length)
{
    if(offset + length > m_file_->size())
    {
        LOG_ERROR("Read out of range\n");
        throw std::out_of_range("Read out of range");
    }

    std::vector<uint8_t> data = m_file_->read(offset, length);
    return data;
}

bool FileObj::write(uint64_t offset, const std::vector<uint8_t> &buf)
{
    return m_file_->write(offset, buf.data(), buf.size());
}

bool FileObj::write_uint64(uint64_t offset, const uint64_t &val)
{
    return m_file_->write(offset, &val, sizeof(uint64_t));
}

bool FileObj::write_uint32(uint64_t offset, const uint32_t &val)
{
    return m_file_->write(offset, &val, sizeof(uint32_t));
}

bool FileObj::write_uint16(uint64_t offset, const uint16_t &val)
{
    return m_file_->write(offset, &val, sizeof(uint16_t));
}

uint64_t FileObj::read_uint64(uint64_t offset)
{
    if(offset + sizeof(uint64_t) > m_file_->size())
    {
        LOG_ERROR("Read out of range\n");
        throw std::runtime_error("Read out of range");
    }

    auto data = m_file_->read(offset, sizeof(uint64_t));
    return *reinterpret_cast<uint64_t *>(data.data());
}
uint32_t FileObj::read_uint32(uint64_t offset)
{
    if(offset + sizeof(uint32_t) > m_file_->size())
    {
        LOG_ERROR("Read out of range\n");
        throw std::runtime_error("Read out of range");
    }

    auto data = m_file_->read(offset, sizeof(uint32_t));
    return *reinterpret_cast<uint32_t *>(data.data());
}
uint32_t FileObj::read_uint16(uint64_t offset)
{
    if(offset + sizeof(uint16_t) > m_file_->size())
    {
        LOG_ERROR("Read out of range\n");
        throw std::runtime_error("Read out of range");
    }

    auto data = m_file_->read(offset, sizeof(uint16_t));
    return *reinterpret_cast<uint16_t *>(data.data());
}

bool FileObj::append(std::vector<uint8_t> buf)
{
    auto file_size = m_file_->size();
    if(!m_file_->write(file_size, buf.data(), buf.size()))
    {
        LOG_ERROR("append failed\n");
        return false;
    }
    return true;
}

bool FileObj::sync()
{
    return m_file_->sync();
}

void FileObj::del_file()
{
    m_file_->remove();
}