#include "utils/mmap_file.h"
#include "logger/internal_log.h"

#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>


MmapFile::MmapFile()
    : fd_(-1), mmaped_addr_(nullptr), file_size_(0){}

MmapFile::~MmapFile()
{
    close();
}

void *MmapFile::data() const
{
    return mmaped_addr_;
}

bool MmapFile::create_and_map(const std::string &path, size_t size)
{
    fd_ = ::open(path.c_str(), O_RDWR | O_CREAT | O_TRUNC, 0644);
    if(fd_ == -1)
    {
        LOG_ERROR("open file failed\n");
        return false;
    }

    // truncate file size
    if(ftruncate(fd_, size) == -1)
    {
        LOG_ERROR("truncate file size failed\n");
        return false;
    }

    // mmap
    mmaped_addr_ = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
    if(mmaped_addr_ == nullptr)
    {
        LOG_ERROR("mmap failed\n");
        close();
        return false;
    }
    file_size_ = size;
    return true;
}

void MmapFile::close()
{
    if(mmaped_addr_ != nullptr && mmaped_addr_ != MAP_FAILED)
    {
        munmap(mmaped_addr_, file_size_);
        mmaped_addr_ = nullptr;
    }

    if(fd_ != -1)
    {
        ::close(fd_);
        fd_ = -1;
    }
    file_size_ = 0;
}

bool MmapFile::open(const std::string &filename, bool create)
{
    file_name_ = filename;

    // ::open flag
    int flags = O_RDWR;
    if(create)
    {
        flags |= O_CREAT;
    }

    fd_ = ::open(file_name_.c_str(), flags);
    if(fd_ == -1)
    {
        LOG_ERROR("open file failed\n");
        return false;
    }

    // get file size
    struct stat st;
    if(fstat(fd_, &st) == -1)
    {
        LOG_ERROR("get file size failed\n");
        return false;
    }

    // mmap
      // 映射文件
    if (file_size_ > 0) 
    {
        mmaped_addr_ = mmap(nullptr, file_size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);     
        if (mmaped_addr_ == MAP_FAILED) 
        {
            close();
            return false;
        }
    }

    return true;
}
// write to mmap buffer in offset
bool MmapFile::write(size_t offset, const void *data, size_t size)
{
    // truncate file size
    size_t new_size = offset + size;
    if(ftruncate(fd_, new_size) == -1)
    {
        LOG_ERROR("truncate file size failed\n");
        return false;
    }

    if(mmaped_addr_ && mmaped_addr_ != MAP_FAILED)
    {
        munmap(mmaped_addr_, file_size_);
        mmaped_addr_ = nullptr;
    }

    // remmap file
    file_size_ = new_size;
    mmaped_addr_ = mmap(nullptr, file_size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);

    if (mmaped_addr_ == MAP_FAILED) 
    {
        LOG_ERROR("mmap failed\n");
        close();
        return false;
    }

    // write data
    memcpy(static_cast<uint8_t *>(mmaped_addr_) + offset, data, size);
    sync();
    return true;
}

std::vector<uint8_t> MmapFile::read(size_t offset, size_t size)
{
    std::vector<uint8_t> read_buffer;
    memcpy(read_buffer.data(), mmaped_addr_, size);

    return read_buffer;
}

// filename  -> create -> mmap -> mmap buffer -> sync -> disk
bool MmapFile::create(const std::string &filename, std::vector<uint8_t> &buf)
{
    if(!create_and_map(filename, buf.size()))
    {
        LOG_ERROR("failed\n");
        return false;
    }

    // buf -> mmap buffer
    memcpy(mmaped_addr_, buf.data(), buf.size());

    sync();
    return true;
}

// sync to disk
bool MmapFile::sync()
{
    if (mmaped_addr_ != nullptr && mmaped_addr_ != MAP_FAILED) 
    {
        return msync(mmaped_addr_, file_size_, MS_SYNC) == 0;
    }

    return true;
}

bool MmapFile::remove()
{
    if(fd_ != -1)
    {
        close();
    }
    return ::remove(file_name_.c_str()) == 0;
}