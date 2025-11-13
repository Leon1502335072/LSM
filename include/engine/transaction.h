#pragma once
#include "utils/files.h"
#include "wal/record.h"
#include "wal/wal.h"

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <sys/types.h>
#include <unordered_map>
#include <vector>

enum class IsolationLevel
{
    kReadUncommited,
    kReadCommited,
    kRepeatableRead,
    kSerializable
};

// 前向声明，头文件放在源文件中进行包含
class LSMEngine;
class TranManager;

class TranContext  
{
    friend class TranManager;
public:
    TranContext(uint64_t tranc_id, std::shared_ptr<LSMEngine> engine, 
        std::shared_ptr<TranManager> manager, const IsolationLevel& isolation_level);
    void put(const std::string &key, std::string &value);
    void remove(const std::string &key);
    std::optional<std::string> get(const std::string &key);
    bool commit(); // 提交
    bool abort();  // 回滚

private:
    uint64_t tranc_id_;
    std::shared_ptr<LSMEngine> engine_;
    std::shared_ptr<TranManager> manager_;
    std::vector<Record> operations_;
    IsolationLevel isolation_level_;
    // RU的记录是直接插入到底层的cur_table中，所以为了可以回滚需要有一个地方记录该记录之前在cur_table中的状态
    std::unordered_map<std::string, std::optional<
        std::pair<std::string, uint64_t>>> rollback_map_;
    // 相当于一个读视图，给RR SRI使用
    std::unordered_map<std::string, std::optional<
        std::pair<std::string, uint64_t>>> read_map_;
    // RC RR SRI 使用
    std::unordered_map<std::string, std::optional<std::string>> temp_map_;
};

class TranManager : public std::enable_shared_from_this<TranManager>
{
public:
    TranManager(const std::string& data_dir, IsolationLevel iso_level);
    ~TranManager() = default;

    void set_engine(std::shared_ptr<LSMEngine> engine);
    std::shared_ptr<TranContext> new_tranc(const IsolationLevel &iso_level);

    // TODO 启动前崩溃恢复的检查
    std::map<uint64_t, std::vector<Record>> check_recover();

    uint64_t get_max_flushed_tranc_id();

    void init_new_wal();
    bool write_to_wal(std::vector<Record> operations);

    void update_max_flushed_tranc_id(uint64_t max_flushed_tranc_id);
    void update_max_finished_tranc_id(uint64_t max_finished_tranc_id);
    

private:
    std::string get_tranc_id_file_path();
    void read_tranc_id_file();
    void write_tranc_id_file();
    uint64_t get_next_tranc_id();

private:
    mutable std::mutex mutex_;
    std::shared_ptr<LSMEngine> engine_;
    std::shared_ptr<Wal> wal_;
    std::string data_dir_;
    uint64_t next_tranc_id_ = 1;
    uint64_t max_flushed_tranc_id_  = 0;
    uint64_t max_finished_tranc_id_ = 0;
    FileObj tranc_id_file_;
};