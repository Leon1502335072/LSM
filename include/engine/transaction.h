#pragma once
#include "utils/files.h"
#include "wal/record.h"
#include "wal/wal.h"

#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

enum class IsolationLevel 
{
    kReadUncommited,   
    kReadCommited,     
    kRepeatableRead,   
    kSerializable    
};

enum class TranStatus 
{
    kActive,     // 活跃未提交
    kCommitted,  // 已提交
    kAborted     // 已回滚
};

// 前向声明
class LSMEngine;
class TranManager;
class GlobalTransactionTable;

// 全局事务表 
class GlobalTransactionTable 
{
public:
    static GlobalTransactionTable& instance();
    
    // 禁止拷贝
    GlobalTransactionTable(const GlobalTransactionTable&) = delete;
    GlobalTransactionTable& operator=(const GlobalTransactionTable&) = delete;
    
    // 注册新事务
    void register_transaction(uint64_t tranc_id, IsolationLevel iso_level);
    
    // 更新事务状态
    void update_status(uint64_t tranc_id, TranStatus status);
    
    // 获取事务状态
    TranStatus get_status(uint64_t tranc_id) const;
    
    // 获取活跃事务列表
    std::set<uint64_t> get_active_transactions() const;
    
    // 获取事务开始时间戳（用于快照）
    uint64_t get_start_timestamp(uint64_t tranc_id) const;
    
private:
    GlobalTransactionTable() = default;

    // tranc_id, iso_level, status, start_timestamp, commit_timestamp
    struct TransactionInfo 
    {
        uint64_t tranc_id;
        IsolationLevel iso_level;
        TranStatus status;
        uint64_t start_timestamp;  // 事务开始时间
        uint64_t commit_timestamp; // 提交时间（如果已提交）
    };

private:
    mutable std::shared_mutex mutex_;
    std::unordered_map<uint64_t, TransactionInfo> transactions_;
    std::atomic<uint64_t> timestamp_counter_{0};
};

// 全局写缓冲区 
class GlobalWriteBuffer 
{
public:
    static GlobalWriteBuffer& instance();
    
    // 禁止拷贝
    GlobalWriteBuffer(const GlobalWriteBuffer&) = delete;
    GlobalWriteBuffer& operator=(const GlobalWriteBuffer&) = delete;
    
    // 添加未提交的写操作
    void add_write(uint64_t tranc_id, const std::string& key, 
                  const std::string& value, bool is_delete = false);
    
    // 获取未提交的数据（RU使用）
    // 返回：{事务ID, 值, 是否删除, 是否已提交}
    std::optional<std::tuple<uint64_t, std::string, bool, bool>> 
    get_uncommitted_write(const std::string& key, uint64_t exclude_tranc_id = 0) const;
    
    // 获取key的所有未提交版本（用于冲突检测）
    std::vector<std::tuple<uint64_t, std::string, bool, bool>> 
    get_all_uncommitted_writes(const std::string& key) const;
    
    // 提交事务的所有写操作
    void commit_writes(uint64_t tranc_id);
    
    // 回滚事务的所有写操作
    void abort_writes(uint64_t tranc_id);
    
    // 检查key是否被锁定（SRI使用）
    bool is_locked(const std::string& key) const;
    
    // 尝试加锁（SRI使用）
    bool try_lock(uint64_t tranc_id, const std::string& key);
    
    // 解锁（SRI使用）
    void unlock(uint64_t tranc_id, const std::string& key);
    
private:
    GlobalWriteBuffer() = default;
    
    // tranc_id, value, is_delete, is_commited
    struct WriteEntry 
    {
        uint64_t tranc_id;
        std::string value;
        bool is_delete;
        bool is_committed;
    };

private:
    mutable std::shared_mutex mutex_;
    // key -> 所有未提交的写操作（按事务ID排序）
    std::unordered_map<std::string, std::vector<WriteEntry>> write_buffer_;
    // 锁记录（key -> tranc_id）
    std::unordered_map<std::string, uint64_t> locks_;
};

// 事务上下文
class TranContext 
{
    friend class TranManager;
public:
    TranContext(uint64_t tranc_id, std::shared_ptr<LSMEngine> engine, 
                std::shared_ptr<TranManager> manager, const IsolationLevel& isolation_level);
    ~TranContext();
    
    void put(const std::string &key, const std::string &value);
    void remove(const std::string &key);
    std::optional<std::string> get(const std::string &key);
    
    bool commit();
    bool abort();
    
    uint64_t get_tranc_id() const { return tranc_id_; }
    IsolationLevel get_isolation_level() const { return isolation_level_; }
    
private:
    // RU专用：读取所有未提交数据
    std::optional<std::string> get_read_uncommitted(const std::string& key);
    
    // RC专用：读取最新已提交数据
    std::optional<std::string> get_read_committed(const std::string& key);
    
    // RR/SRI专用：读取快照数据
    std::optional<std::string> get_repeatable_read(const std::string& key);
    
    // 冲突检测
    bool check_write_conflicts() const;
    bool check_serializable_conflicts() const;
    
    // 快照相关
    void create_snapshot();
    bool is_visible_tranc(uint64_t other_tranc_id) const;
    
private:
    uint64_t tranc_id_;
    std::shared_ptr<LSMEngine> engine_;
    std::shared_ptr<TranManager> manager_;
    std::vector<Record> operations_;
    IsolationLevel isolation_level_;
    
    // 事务内修改（所有隔离级别）
    std::unordered_map<std::string, std::optional<std::string>> local_writes_;
    
    // 读快照（RR/SRI使用）
    std::unordered_map<std::string, std::optional<std::string>> read_snapshot_;
    
    // 快照信息
    uint64_t snapshot_tranc_id_;            // 快照时最大已提交事务ID
    std::set<uint64_t> snapshot_active_set_; // 快照时活跃事务集合
    
    // SRI锁记录
    std::unordered_set<std::string> locked_keys_;
    
    // RU回滚信息
    std::unordered_map<std::string, std::optional<std::string>> ru_rollback_info_;
};

// 事务管理器
class TranManager : public std::enable_shared_from_this<TranManager> 
{
public:
    TranManager(const std::string& data_dir, IsolationLevel default_iso_level);
    ~TranManager();
    
    void set_engine(std::shared_ptr<LSMEngine> engine);
    std::shared_ptr<TranContext> new_tranc(const IsolationLevel &iso_level);
    std::shared_ptr<TranContext> TranManager::new_tranc();

    std::map<uint64_t, std::vector<Record>> check_recover();
    uint64_t get_max_committed_tranc_id() const { return max_committed_tranc_id_; }
    uint64_t get_max_flushed_tranc_id() const { return max_flushed_tranc_id_; }
    
    void init_new_wal();
    bool write_to_wal(std::vector<Record> operations);
    
    void update_max_flushed_tranc_id(uint64_t max_flushed_tranc_id);
    void update_max_committed_tranc_id(uint64_t max_committed_tranc_id);
    
    // 快照支持
    std::set<uint64_t> get_active_transactions_snapshot() const;
    uint64_t get_snapshot_max_committed_id() const;

    void TranManager::remove_active_transaction(uint64_t tranc_id);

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
    IsolationLevel default_iso_level_;
    
    uint64_t next_tranc_id_ = 1;
    uint64_t max_flushed_tranc_id_ = 0;    // 已刷入WAL的最大事务ID
    uint64_t max_committed_tranc_id_ = 0;  // 已提交的最大事务ID
    
    FileObj tranc_id_file_;
    
    // 活跃事务（用于快照）
    std::set<uint64_t> active_trancs_;
};