#include "wal/wal.h"
#include <algorithm>
#include <mutex>
#include <string>
#include <vector>

#include "logger/internal_log.h"

Wal::Wal(const std::string &log_dir
        , size_t buffer_size
        , uint64_t max_finished_tranc_id
        , size_t file_size_limit
        , uint64_t clean_interval)
        : buffer_size_(buffer_size)
        , file_size_limit_(file_size_limit)
        , max_finished_tranc_id_(max_finished_tranc_id)
        , stop_cleanner_(false)
        , clean_interval_(clean_interval)
{
    active_log_path_ = log_dir + "/wal.0";
    log_file_ = FileObj::open(active_log_path_, true);

    clean_thread_ = std::thread(&Wal::cleanner, this);
}
Wal::~Wal() 
{
    // 先将缓冲区所有内容强制刷入
    log({}, true);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_cleanner_ = true;
    }

    if (clean_thread_.joinable()) 
    {
        clean_thread_.join();
    }
    log_file_.sync();
}

std::map<uint64_t, std::vector<Record>>
Wal::recover(const std::string &log_dir, uint64_t max_flashed_tranc_id)
{
    std::map<uint64_t, std::vector<Record>> wal_records;
    if (!std::filesystem::exists(log_dir)) 
    {
        return wal_records;
    }

    // 遍历wal文件, 解析
    std::vector<std::string> wal_paths;

    for (auto &entry : std::filesystem::directory_iterator(log_dir)) 
    {
        if (!entry.is_regular_file()) 
        {
            continue;
        }
        std::string filename = entry.path().filename().string();
        if (filename.substr(0, 4) != "wal.") 
        {
            continue;
        }
        wal_paths.push_back(entry.path());
    }

    std::sort(wal_paths.begin(), wal_paths.end(),
        [](const std::string &a, const std::string &b) 
        {
            auto a_seq_str = a.substr(a.find_last_of(".") + 1);
            auto b_seq_str = b.substr(b.find_last_of(".") + 1);
            return std::stoi(a_seq_str) < std::stoi(b_seq_str);
        }
    );

    // 读取所有的记录
    for (const auto &wal_path : wal_paths) 
    {
        FileObj wal_file = FileObj::open(wal_path, false);
        auto wal_file_slice = wal_file.read_to_slice(0, wal_file.size());
        auto records = Record::decode(wal_file_slice);

        for (const auto &record : records) 
        {
            if (record.tranc_id_ > max_flashed_tranc_id) 
            {
                wal_records[record.tranc_id_].push_back(record);
            }
        }
    }
    return wal_records;
}

void Wal::log(const std::vector<Record> &records, bool force_flush)
{
    std::unique_lock<std::mutex> locker(mutex_);
    for(const auto& record : records)
    {
        buffer_.push_back(record);
    }
    
    if (buffer_.size() < buffer_size_ && !force_flush) 
    {
        return;
    }

    // 转移并reset buffer_
    auto prev_buffer = std::move(buffer_);
    if(prev_buffer.empty())
    {
        return;
    }
    for(const auto& record : prev_buffer)
    {
        auto encoded_data = record.encode();
        log_file_.append(encoded_data);
    }
    if(!log_file_.sync())
    {
        LOG_ERROR("log_file_.sync() erroe\n");
        throw std::runtime_error("wal sync error");
    }

    auto cur_wal_size = log_file_.size();
    if(cur_wal_size > file_size_limit_)
    {
        reset_file_();
    }
}

void Wal::flush()
{
    std::unique_lock<std::mutex> locker(mutex_);
    auto prev_buffer = std::move(buffer_);
    if(prev_buffer.empty())
    {
        return;
    }
    for(const auto& record : prev_buffer)
    {
        auto encoded_data = record.encode();
        log_file_.append(encoded_data);
    }
    if(!log_file_.sync())
    {
        LOG_ERROR("log_file_.sync() erroe\n");
        throw std::runtime_error("wal sync error");
    }
    auto cur_wal_size = log_file_.size();
    if(cur_wal_size >= file_size_limit_)
    {
        reset_file_();
    }
}

void Wal::set_max_finished_tranc_id(uint64_t max_finished_tranc_id)
{
    std::unique_lock<std::mutex> lock(mutex_);
    max_finished_tranc_id_ = max_finished_tranc_id;
}

void Wal::reset_file_()
{
    auto old_path = active_log_path_;
    auto seq = std::stoi(old_path.substr(old_path.find_last_of(".") + 1));
    seq++;

    active_log_path_ = old_path.substr(0, old_path.find_last_of(".")) + "." +
                        std::to_string(seq);

    log_file_ = FileObj::open(active_log_path_, true);
}

// 小于已被刷新的最大事务id的文件会被清除
void Wal::cleanWalFile()
{
    std::string dir_path;
    std::unique_lock<std::mutex> locker(mutex_);
    if(active_log_path_.find('/') != std::string::npos)
    {
        dir_path = active_log_path_.substr(0, 
                    active_log_path_.find_last_of('/')) + "/";
    }
    else
    {
        dir_path = "./";
    }
    locker.unlock();

    std::vector<std::pair<size_t, std::string>> wal_paths;
    for(const auto& entry : std::filesystem::directory_iterator(dir_path))
    {
        if(entry.is_regular_file() && 
            entry.path().filename().string().substr(0, 4) == "wal.")
        {
            std::string filename = entry.path().filename().string();
            size_t dot_pos = filename.find_last_of(".");
            std::string seq_str = filename.substr(dot_pos + 1);
            uint64_t seq = std::stoull(seq_str);
            wal_paths.push_back({seq, entry.path().string()});
        }
    }

    std::sort(wal_paths.begin(), wal_paths.end(), []
        (const std::pair<size_t, std::string>& a, 
         const std::pair<size_t, std::string>& b) 
        {
            return a.first < b.first; 
        }
    );

    // 判断是否可删除
    std::vector<FileObj> del_paths;
    for (int idx = 0; idx < wal_paths.size() - 1; ++idx)
    {
        auto cur_path = wal_paths[idx].second;
        FileObj cur_file = FileObj::open(cur_path, false);
        // 遍历文件记录, 读取所有的tranc_id,
        // 判断是否都小于等于max_finished_tranc_id_
        size_t offset = 0;
        bool has_unfinished = false;
        while (offset + sizeof(uint16_t) < cur_file.size()) 
        {
            uint16_t record_size = cur_file.read_uint16(offset);
            uint64_t tranc_id = cur_file.read_uint64(offset + sizeof(uint16_t));
            if (tranc_id > max_finished_tranc_id_) 
            {
                has_unfinished = true;
                break;
            }
            offset += record_size;
        }
        if (!has_unfinished) 
        {
            del_paths.push_back(std::move(cur_file));
        }
    }
    for (auto &del_file : del_paths) 
    {
        del_file.del_file();
    }
}

void Wal::cleanner()
{
    while(true)
    {
        std::this_thread::sleep_for(std::chrono::seconds(clean_interval_));
        if(stop_cleanner_)
        {
            break;
        }
        cleanWalFile();
    }
}