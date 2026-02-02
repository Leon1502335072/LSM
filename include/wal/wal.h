#pragma once
#include "utils/files.h"
#include "record.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// wal 文件格式:
// wal.0 wal.1 wal.2

class Wal
{
public:
    Wal(const std::string &log_dir, size_t buffer_size, uint64_t max_finished_tranc_id,
        size_t file_size_limit, uint64_t clean_interval);
    ~Wal();

    static std::map<uint64_t, std::vector<Record>>
    recover(const std::string &log_dir, uint64_t max_finished_tranc_id);

    void log(const std::vector<Record> &records, bool force_flush = false);
    void flush();
    void set_max_finished_tranc_id(uint64_t max_finished_tranc_id);

private:
    void reset_file_();
    void cleanWalFile();
    void cleanner();

protected:
    std::string active_log_path_;
    FileObj log_file_;
    size_t file_size_limit_;
    std::mutex mutex_;
    size_t buffer_size_;
    std::vector<Record> buffer_;
    std::thread clean_thread_;
    uint64_t max_finished_tranc_id_ = 0;
    std::atomic<bool> stop_cleanner_;
    uint64_t clean_interval_;
};