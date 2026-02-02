#include "engine/transaction.h"
#include "logger/internal_log.h"
#include "engine/engine.h"

#include <mutex>
#include <optional>
#include <shared_mutex>
#include <utility>
#include <filesystem>
#include <algorithm>
#include <chrono>
#include <fstream>

// *********************************** 全局事务表实现 ***********************************

GlobalTransactionTable& GlobalTransactionTable::instance() 
{
    static GlobalTransactionTable instance;
    return instance;
}

void GlobalTransactionTable::register_transaction(uint64_t tranc_id, 
                                            IsolationLevel iso_level) 
{
    std::unique_lock<std::shared_mutex> lock(mutex_);
    
    TransactionInfo info;
    info.tranc_id = tranc_id;
    info.iso_level = iso_level;
    info.status = TranStatus::kActive;
    info.start_timestamp = timestamp_counter_++;
    
    transactions_[tranc_id] = info;
    
    LOG_DEBUG("Registered transaction {} with isolation level {}\n", 
              tranc_id, static_cast<int>(iso_level));
}

void GlobalTransactionTable::update_status(uint64_t tranc_id, TranStatus status) 
{
    std::unique_lock<std::shared_mutex> lock(mutex_);
    
    auto it = transactions_.find(tranc_id);
    if (it != transactions_.end()) 
    {
        it->second.status = status;
        if (status == TranStatus::kCommitted) 
        {
            it->second.commit_timestamp = timestamp_counter_++;
            LOG_DEBUG("Transaction {} committed at timestamp {}\n", 
                      tranc_id, it->second.commit_timestamp);
        } 
        else if (status == TranStatus::kAborted) 
        {
            LOG_DEBUG("Transaction {} aborted\n", tranc_id);
        }
    }
}

TranStatus GlobalTransactionTable::get_status(uint64_t tranc_id) const 
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    
    auto it = transactions_.find(tranc_id);
    if (it != transactions_.end()) 
    {
        return it->second.status;
    }
    return TranStatus::kAborted;  // 未找到视为已中止
}

std::set<uint64_t> GlobalTransactionTable::get_active_transactions() const 
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    
    std::set<uint64_t> active;
    for (const auto& [id, info] : transactions_) 
    {
        if (info.status == TranStatus::kActive) 
        {
            active.insert(id);
        }
    }
    return active;
}

uint64_t GlobalTransactionTable::get_start_timestamp(uint64_t tranc_id) const 
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    
    auto it = transactions_.find(tranc_id);
    if (it != transactions_.end()) 
    {
        return it->second.start_timestamp;
    }
    return 0;
}

// *********************************** 全局写缓冲区实现 ***********************************

GlobalWriteBuffer& GlobalWriteBuffer::instance() 
{
    static GlobalWriteBuffer instance;
    return instance;
}

void GlobalWriteBuffer::add_write(uint64_t tranc_id, 
                                  const std::string& key,
                                  const std::string& value, 
                                  bool is_delete) 
{
    std::unique_lock<std::shared_mutex> lock(mutex_);
    
    WriteEntry entry;
    entry.tranc_id = tranc_id;
    entry.value = value;
    entry.is_delete = is_delete;
    entry.is_committed = false;
    
    auto& writes = write_buffer_[key];
    
    // 移除同一事务的旧写操作（保留最新的）
    // 这点是这个意思，假设原来存的是key1 value1 事务1做update 然后在写缓冲存 key1 value2 然后在同一个事务中又做了update key1 value3
    // 那么此时就需要吧写缓冲中的 key1 value2给删除了
    writes.erase(std::remove_if(writes.begin(), writes.end(),
        [tranc_id](const WriteEntry& e) { return e.tranc_id == tranc_id; }),
        writes.end());
    
    writes.push_back(entry);
    
    LOG_DEBUG("Added uncommitted write: tranc_id={}, key={}, value={}, is_delete={}\n",
              tranc_id, key, value, is_delete);
}

std::optional<std::tuple<uint64_t, std::string, bool, bool>> 
GlobalWriteBuffer::get_uncommitted_write(const std::string& key, uint64_t exclude_tranc_id) const 
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    
    auto it = write_buffer_.find(key);
    if (it != write_buffer_.end() && !it->second.empty()) 
    {
        // 返回最新的未提交写操作
        auto item = it->second.back();
        return std::make_tuple(item.tranc_id, item.value, item.is_delete, item.is_committed);
    }
    return std::nullopt;
}

std::vector<std::tuple<uint64_t, std::string, bool, bool>> 
GlobalWriteBuffer::get_all_uncommitted_writes(const std::string& key) const 
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    
    std::vector<std::tuple<uint64_t, std::string, bool, bool>> result;
    auto it = write_buffer_.find(key);
    if (it != write_buffer_.end()) 
    {
        for (const auto& entry : it->second) 
        {
            if (!entry.is_committed) 
            {
                result.push_back(std::make_tuple(
                    entry.tranc_id, entry.value, entry.is_delete, entry.is_committed));
            }
        }
    }
    return result;
}

void GlobalWriteBuffer::commit_writes(uint64_t tranc_id) 
{
    std::unique_lock<std::shared_mutex> lock(mutex_);
    
    for (auto& [key, writes] : write_buffer_) 
    {
        for (auto& entry : writes) 
        {
            if (entry.tranc_id == tranc_id) 
            {
                entry.is_committed = true;
            }
        }
    }
    
    // 清理该事务的锁
    for (auto it = locks_.begin(); it != locks_.end(); ) 
    {
        if (it->second == tranc_id) 
        {
            LOG_DEBUG("Releasing lock for key: {} from transaction {}\n", 
                      it->first, tranc_id);
            it = locks_.erase(it);
        } 
        else 
        {
            ++it;
        }
    }
    
    LOG_DEBUG("Committed writes for transaction {}\n", tranc_id);
}

void GlobalWriteBuffer::abort_writes(uint64_t tranc_id) 
{
    std::unique_lock<std::shared_mutex> lock(mutex_);
    
    size_t removed_count = 0;
    
    // 移除该事务的所有写操作
    for (auto it = write_buffer_.begin(); it != write_buffer_.end(); ) 
    {
        auto& writes = it->second;
        size_t old_size = writes.size();
        writes.erase(std::remove_if(writes.begin(), writes.end(),
            [tranc_id](const WriteEntry& e) { return e.tranc_id == tranc_id; }),
            writes.end());
        
        removed_count += (old_size - writes.size());
        
        if (writes.empty()) 
        {
            it = write_buffer_.erase(it);
        } 
        else 
        {
            ++it;
        }
    }
    
    // 清理该事务的锁
    for (auto it = locks_.begin(); it != locks_.end(); ) 
    {
        if (it->second == tranc_id) 
        {
            LOG_DEBUG("Releasing lock for key: {} from aborted transaction {}\n", 
                      it->first, tranc_id);
            it = locks_.erase(it);
        } 
        else 
        {
            ++it;
        }
    }
    
    LOG_DEBUG("Aborted {} writes for transaction {}\n", removed_count, tranc_id);
}

bool GlobalWriteBuffer::is_locked(const std::string& key) const 
{
    std::shared_lock<std::shared_mutex> lock(mutex_);
    return locks_.find(key) != locks_.end();
}

bool GlobalWriteBuffer::try_lock(uint64_t tranc_id, const std::string& key) 
{
    std::unique_lock<std::shared_mutex> lock(mutex_);
    
    auto it = locks_.find(key);
    if (it != locks_.end()) 
    {
        // 已被其他事务锁定
        LOG_DEBUG("Key {} already locked by transaction {}\n", key, it->second);
        return false;
    }
    
    locks_[key] = tranc_id;
    LOG_DEBUG("Locked key {} for transaction {}\n", key, tranc_id);
    return true;
}

void GlobalWriteBuffer::unlock(uint64_t tranc_id, const std::string& key) 
{
    std::unique_lock<std::shared_mutex> lock(mutex_);
    
    auto it = locks_.find(key);
    if (it != locks_.end() && it->second == tranc_id)
    {
        LOG_DEBUG("Unlocked key {} from transaction {}\n", key, tranc_id);
        locks_.erase(it);
    }
}

// ************************************** 事务上下文实现 *************************************************

TranContext::TranContext(uint64_t tranc_id,
                        std::shared_ptr<LSMEngine> engine,
                        std::shared_ptr<TranManager> manager,
                        const IsolationLevel& isolation_level)
                        : tranc_id_(tranc_id)
                        , engine_(engine)
                        , manager_(manager)
                        , isolation_level_(isolation_level)
{
    // 注册到全局事务表
    GlobalTransactionTable::instance().register_transaction(tranc_id_, isolation_level_);
    
    // 记录事务开始
    operations_.push_back(Record::createRecord(tranc_id_));
    
    // 创建快照（用于RR和SRI）
    create_snapshot();
    
    LOG_DEBUG("Created transaction context {} with isolation level {}\n", 
              tranc_id_, static_cast<int>(isolation_level_));
}

TranContext::~TranContext() 
{
    // SRI：释放所有锁
    if (isolation_level_ == IsolationLevel::kSerializable) 
    {
        auto& gwb = GlobalWriteBuffer::instance();
        for (const auto& key : locked_keys_) 
        {
            gwb.unlock(tranc_id_, key);
        }
    }
    
    // 如果事务未提交也未回滚，自动回滚
    auto& gtt = GlobalTransactionTable::instance();
    if (gtt.get_status(tranc_id_) == TranStatus::kActive) 
    {
        LOG_WARN("Transaction {} not committed or aborted, auto aborting\n", tranc_id_);
        abort();
    }
}

void TranContext::create_snapshot() 
{
    if (isolation_level_ == IsolationLevel::kRepeatableRead ||
        isolation_level_ == IsolationLevel::kSerializable) 
    {
        // 记录快照时的最大已提交事务ID
        snapshot_tranc_id_ = manager_->get_max_committed_tranc_id();
        
        // 记录快照时的活跃事务
        auto& gtt = GlobalTransactionTable::instance();
        snapshot_active_set_ = gtt.get_active_transactions();
        
        LOG_DEBUG("Created snapshot for transaction {}: snapshot_tranc_id={}, active_set_size={}\n",
                  tranc_id_, snapshot_tranc_id_, snapshot_active_set_.size());
    }
}

bool TranContext::is_visible_tranc(uint64_t other_tranc_id) const 
{
    if (other_tranc_id == tranc_id_) 
    {
        return true;  // 自己的事务总是可见
    }
    
    auto& gtt = GlobalTransactionTable::instance();
    auto status = gtt.get_status(other_tranc_id);
    
    if (status == TranStatus::kCommitted) 
    {
        // 已提交的事务：检查是否在快照之前提交
        return other_tranc_id <= snapshot_tranc_id_;
    } 
    else if (status == TranStatus::kActive) 
    {
        // 活跃事务：不可见
        return false;
    }

    return false;  // 已中止的事务不可见
}

void TranContext::put(const std::string &key, const std::string &value) 
{
    // 记录操作到WAL
    operations_.push_back(Record::putRecord(tranc_id_, key, value));
    
    // SRI：需要加锁
    if (isolation_level_ == IsolationLevel::kSerializable) 
    {
        auto& gwb = GlobalWriteBuffer::instance();
        if (!gwb.try_lock(tranc_id_, key)) 
        {
            throw std::runtime_error("Serializable isolation: failed to lock key: " + key);
        }
        locked_keys_.insert(key);
    }
    
    // RU：记录回滚信息
    if (isolation_level_ == IsolationLevel::kReadUncommited) 
    {
        if (ru_rollback_info_.find(key) == ru_rollback_info_.end()) 
        {
            // 保存当前值用于回滚
            auto current = get(key);
            ru_rollback_info_[key] = current;
        }
    }
    
    // 记录到本地写缓冲区
    local_writes_[key] = value;
    
    // 立即添加到全局写缓冲区（所有隔离级别！）
    auto& gwb = GlobalWriteBuffer::instance();
    gwb.add_write(tranc_id_, key, value, false);
    
    // 更新读快照，这点在RU下read_snapshot_永远是空的
    if (read_snapshot_.find(key) != read_snapshot_.end()) 
    {
        read_snapshot_[key] = value;
    }
    
    LOG_DEBUG("Transaction {} put key={}, value={}\n", tranc_id_, key, value);
}

void TranContext::remove(const std::string &key) 
{
    operations_.push_back(Record::deleteRecord(tranc_id_, key));
    
    // SRI：需要加锁
    if (isolation_level_ == IsolationLevel::kSerializable) 
    {
        auto& gwb = GlobalWriteBuffer::instance();
        if (!gwb.try_lock(tranc_id_, key)) 
        {
            throw std::runtime_error("Serializable isolation: failed to lock key: " + key);
        }
        locked_keys_.insert(key);
    }
    
    // RU：记录回滚信息
    if (isolation_level_ == IsolationLevel::kReadUncommited) 
    {
        if (ru_rollback_info_.find(key) == ru_rollback_info_.end()) 
        {
            auto current = get(key);
            ru_rollback_info_[key] = current;
        }
    }
    
    // 记录到本地写缓冲区
    local_writes_[key] = std::nullopt;
    
    // 立即添加到全局写缓冲区（所有隔离级别！）
    auto& gwb = GlobalWriteBuffer::instance();
    gwb.add_write(tranc_id_, key, "", true);  // 空值表示删除
    
    // 更新读快照
    if (read_snapshot_.find(key) != read_snapshot_.end()) 
    {
        read_snapshot_[key] = std::nullopt;
    }
    
    LOG_DEBUG("Transaction {} remove key={}\n", tranc_id_, key);
}

std::optional<std::string> TranContext::get(const std::string &key) 
{
    // 1. 先查看自己的本地修改
    auto local_it = local_writes_.find(key);
    if (local_it != local_writes_.end()) 
    {
        LOG_DEBUG("Transaction {} get key={} from local writes\n", tranc_id_, key);
        return local_it->second;
    }
    
    // 2. 根据隔离级别处理
    std::optional<std::string> result;
    switch (isolation_level_) 
    {
        case IsolationLevel::kReadUncommited:
            result = get_read_uncommitted(key);
            break;
        case IsolationLevel::kReadCommited:
            result = get_read_committed(key);
            break;
        case IsolationLevel::kRepeatableRead:
        case IsolationLevel::kSerializable:
            result = get_repeatable_read(key);
            break;
    }
    
    LOG_DEBUG("Transaction {} get key={} result={}\n", 
              tranc_id_, key, result.has_value() ? result.value() : "nullopt");
    return result;
}

std::optional<std::string> TranContext::get_read_uncommitted(const std::string& key) 
{
    // RU：读取所有未提交数据 + 已提交数据
    
    // 1. 先查全局写缓冲区（所有事务的未提交数据）
    auto& gwb = GlobalWriteBuffer::instance();
    auto uncommitted = gwb.get_uncommitted_write(key, tranc_id_);
    
    if (uncommitted.has_value()) 
    {
        auto& [other_tranc_id, value, is_delete, is_committed] = uncommitted.value();
        LOG_DEBUG("RU: Found uncommitted write for key={} from tranc_id={}, is_delete={}\n",
                  key, other_tranc_id, is_delete);
                
        if (!is_delete) 
        {
            return value;
        } 
        else 
        {
            return std::nullopt;  // 被其他事务删除
        }
    }
    
    // 2. 查引擎（已提交数据）
    auto engine_val = engine_->get(key, 0);  // 0表示最新
    return engine_val.has_value() ? 
           std::optional<std::string>(engine_val.value().first) : 
           std::nullopt;
}

std::optional<std::string> TranContext::get_read_committed(const std::string& key) 
{
    // RC：只读已提交数据，每次读最新
    
    // 1. 先查全局写缓冲区中的已提交数据
    auto& gwb = GlobalWriteBuffer::instance();
    auto all_writes = gwb.get_all_uncommitted_writes(key);
    
    // 查找最新的已提交写操作
    std::optional<std::string> latest_committed;
    for (const auto& [write_tranc_id, value, is_delete, is_committed] : all_writes) 
    {
        if (is_committed) 
        {
            if (is_delete) 
                latest_committed = std::nullopt;
            else 
                latest_committed = value;
        }
    }
    // 这点假如最新的全局写缓冲区的该条记录是被删除的，那么has_value是false的，不过可以通过下面的2来进行返回也是一样的
    if (latest_committed.has_value()) 
    {
        LOG_DEBUG("RC: Found committed write for key={} in write buffer\n", key);
        return latest_committed;
    }
    
    // 2. 查引擎
    auto engine_val = engine_->get(key, manager_->get_max_committed_tranc_id());
    return engine_val.has_value() ? 
           std::optional<std::string>(engine_val.value().first) : 
           std::nullopt;
}

std::optional<std::string> TranContext::get_repeatable_read(const std::string& key) 
{
    // RR/SRI：使用读快照
    
    // 1. 检查读快照
    auto snapshot_it = read_snapshot_.find(key);
    if (snapshot_it != read_snapshot_.end()) 
    {
        LOG_DEBUG("RR/SRI: Found key={} in read snapshot\n", key);
        return snapshot_it->second;
    }
    
    // 2. 第一次读取，创建快照条目
    
    // 2.1 先查全局写缓冲区中可见的写操作
    auto& gwb = GlobalWriteBuffer::instance();
    auto all_writes = gwb.get_all_uncommitted_writes(key);
    
    // 查找快照时可见的最新写操作
    std::optional<std::string> snapshot_value;
    uint64_t latest_visible_tranc = 0;
    
    for (const auto& [write_tranc_id, value, is_delete, is_committed] : all_writes) 
    {
        if (is_visible_tranc(write_tranc_id)) 
        {
            if (write_tranc_id > latest_visible_tranc) 
            {
                latest_visible_tranc = write_tranc_id;
                if (is_delete) 
                    snapshot_value = std::nullopt;
                else 
                    snapshot_value = value;
            }
        }
    }
    
    if (snapshot_value.has_value() || latest_visible_tranc > 0) 
    {
        // 快照中有可见的写操作
        read_snapshot_[key] = snapshot_value;
        LOG_DEBUG("RR/SRI: Added key={} to snapshot from write buffer, value={}\n",
                  key, snapshot_value.has_value() ? snapshot_value.value() : "nullopt");
        return snapshot_value;
    }
    
    // 2.2 查引擎快照
    auto engine_val = engine_->get(key, snapshot_tranc_id_);
    if (engine_val.has_value()) 
    {
        read_snapshot_[key] = engine_val.value().first;
        LOG_DEBUG("RR/SRI: Added key={} to snapshot from engine, value={}\n",
                  key, engine_val.value().first);
        return engine_val.value().first;
    } 
    else 
    {
        read_snapshot_[key] = std::nullopt;
        LOG_DEBUG("RR/SRI: Added key={} to snapshot as nullopt\n", key);
        return std::nullopt;
    }
}

bool TranContext::check_write_conflicts() const 
{
    if (isolation_level_ == IsolationLevel::kReadUncommited ||
        isolation_level_ == IsolationLevel::kReadCommited) 
    {
        // RU和RC不需要检查写冲突
        return true;
    }
    
    auto& gwb = GlobalWriteBuffer::instance();
    
    for (const auto& [key, value] : local_writes_) 
    {
        // 检查该key是否有其他事务的未提交写操作
        auto other_writes = gwb.get_all_uncommitted_writes(key);
        
        for (const auto& [other_tranc_id, other_value, other_is_delete, other_is_committed] : other_writes) 
        {
            if (other_tranc_id != tranc_id_) 
            {
                // RR：检查是否在我们开始后有新事务写入
                if (!is_visible_tranc(other_tranc_id)) 
                {
                    // 有新的事务在我们快照后开始，并且修改了同一key
                    LOG_DEBUG("Write conflict detected: key={}, our_tranc={}, other_tranc={}\n",
                              key, tranc_id_, other_tranc_id);
                    return false;
                }
            }
        }
    }
    
    return true;
}

bool TranContext::check_serializable_conflicts() const 
{
    if (isolation_level_ != IsolationLevel::kSerializable) 
    {
        return true;
    }
    
    // SRI需要检查读写依赖环，这里简化实现：
    // 检查是否有其他事务读取了我们修改的数据，并且那些事务又修改了我们读取的数据
    
    auto& gwb = GlobalWriteBuffer::instance();
    
    for (const auto& [key, snapshot_value] : read_snapshot_) 
    {
        auto other_writes = gwb.get_all_uncommitted_writes(key);
        
        for (const auto& [other_tranc_id, other_value, other_is_delete, other_is_committed] : other_writes) 
        {
            if (other_tranc_id != tranc_id_ && !is_visible_tranc(other_tranc_id)) 
            {
                // 有新事务在我们快照后修改了我们读取的数据
                // 在SRI中，这可能导致不可序列化
                LOG_DEBUG("Serializable conflict detected: key={}, our_tranc={}, other_tranc={}\n",
                          key, tranc_id_, other_tranc_id);
                return false;
            }
        }
    }
    
    return true;
}

bool TranContext::commit() 
{
    LOG_DEBUG("Committing transaction {}\n", tranc_id_);
    
    // 1. 检查冲突
    if (!check_write_conflicts()) 
    {
        LOG_ERROR("Transaction {} write conflict detected\n", tranc_id_);
        operations_.emplace_back(Record::rollbackRecord(tranc_id_));
        manager_->write_to_wal(operations_);
        abort();
        return false;
    }
    
    if (!check_serializable_conflicts()) 
    {
        LOG_ERROR("Transaction {} serializable conflict detected\n", tranc_id_);
        operations_.emplace_back(Record::rollbackRecord(tranc_id_));
        manager_->write_to_wal(operations_);
        abort();
        return false;
    }
    
    // 2. 写提交记录到WAL
    operations_.push_back(Record::commitRecord(tranc_id_));
    if (!manager_->write_to_wal(operations_)) 
    {
        LOG_ERROR("Failed to write to WAL\n");
        throw std::runtime_error("Failed to write to WAL");
    }
    
    // 3. 更新全局事务状态
    auto& gtt = GlobalTransactionTable::instance();
    gtt.update_status(tranc_id_, TranStatus::kCommitted);
    
    // 4. 标记全局写缓冲区中的操作为已提交
    auto& gwb = GlobalWriteBuffer::instance();
    gwb.commit_writes(tranc_id_);
    
    // 5. 将数据写入引擎
    for (const auto& [key, value] : local_writes_) 
    {
        if (value.has_value()) 
        {
            engine_->put(key, value.value(), tranc_id_);
        } 
        else 
        {
            engine_->remove(key, tranc_id_);
        }
    }
    
    // 6. 更新管理器状态
    manager_->update_max_flushed_tranc_id(tranc_id_);
    manager_->update_max_committed_tranc_id(tranc_id_);
    
    // 7. 从活跃事务集中移除
    manager_->remove_active_transaction(tranc_id_);
    
    LOG_INFO("Transaction {} committed successfully\n", tranc_id_);
    return true;
}

bool TranContext::abort() 
{
    LOG_DEBUG("Aborting transaction {}\n", tranc_id_);
    
    // 1. 写回滚记录到WAL
    operations_.push_back(Record::rollbackRecord(tranc_id_));
    manager_->write_to_wal(operations_);  // 即使失败也继续
    
    // 2. 更新全局事务状态
    auto& gtt = GlobalTransactionTable::instance();
    gtt.update_status(tranc_id_, TranStatus::kAborted);
    
    // 3. 清理全局写缓冲区
    auto& gwb = GlobalWriteBuffer::instance();
    gwb.abort_writes(tranc_id_);
    
    // // 4. RU需要回滚到之前的状态
    // if (isolation_level_ == IsolationLevel::kReadUncommited) 
    // {
    //     for (const auto& [key, old_value] : ru_rollback_info_) 
    //     {
    //         if (old_value.has_value()) 
    //         {
    //             // 需要从引擎获取正确的事务ID来恢复
    //             auto engine_val = engine_->get(key, snapshot_tranc_id_);
    //             if (engine_val.has_value()) 
    //             {
    //                 engine_->put(key, old_value.value(), engine_val.value().second);
    //             }
    //         } 
    //         else 
    //         {
    //             engine_->remove(key, tranc_id_);
    //         }
    //     }
    // }

    // 4. 清理内部缓冲
    local_writes_.clear();

    // 5. 从活跃事务集中移除
    manager_->remove_active_transaction(tranc_id_);
    
    LOG_INFO("Transaction {} aborted\n", tranc_id_);
    return true;
}

// ******************************* TranManager实现 *******************************

TranManager::TranManager(const std::string& data_dir
                        , IsolationLevel default_iso_level)
                        : data_dir_(data_dir)
                        , default_iso_level_(default_iso_level)
{
    // 确保数据目录存在
    if (!std::filesystem::exists(data_dir_)) 
    {
        std::filesystem::create_directories(data_dir_);
    }
    
    auto tranc_id_file_path = get_tranc_id_file_path();
    
    // 判断文件是否存在
    if (!std::filesystem::exists(tranc_id_file_path)) 
    {
        // 创建新文件
        tranc_id_file_ = FileObj::open(tranc_id_file_path, true);
        // 写入初始值
        write_tranc_id_file();
    } 
    else 
    {
        // 打开现有文件
        tranc_id_file_ = FileObj::open(tranc_id_file_path, false);
        read_tranc_id_file();
    }
    
    LOG_INFO("Transaction manager initialized: data_dir={}, next_tranc_id={}, "
             "max_committed_tranc_id={}\n", 
             data_dir_, next_tranc_id_, max_committed_tranc_id_);
}

TranManager::~TranManager() 
{
    write_tranc_id_file();
    tranc_id_file_.sync();
    
    LOG_INFO("Transaction manager destroyed\n");
}

void TranManager::set_engine(std::shared_ptr<LSMEngine> engine) 
{
    std::unique_lock<std::mutex> locker(mutex_);
    engine_ = engine;
    LOG_DEBUG("Set engine for transaction manager\n");
}

std::shared_ptr<TranContext> 
TranManager::new_tranc(const IsolationLevel &iso_level) 
{
    std::unique_lock<std::mutex> locker(mutex_);
    
    auto tranc_id = get_next_tranc_id();
    auto context = std::make_shared<TranContext>(tranc_id, engine_,
                                    shared_from_this(), iso_level);
    
    // 添加到活跃事务集
    active_trancs_.insert(tranc_id);
    
    LOG_DEBUG("Created new transaction {} with isolation level {}\n", 
              tranc_id, static_cast<int>(iso_level));
    return context;
}

std::shared_ptr<TranContext> TranManager::new_tranc()
{
    return new_tranc(default_iso_level_);
}

std::map<uint64_t, std::vector<Record>> TranManager::check_recover() 
{
    // LOG_INFO("Checking for recovery...\n");
    // std::map<uint64_t, std::vector<Record>> wal_records;
    // try 
    // {
    //     wal_records = Wal::recover(data_dir_, max_flushed_tranc_id_);   
    //     LOG_INFO("Recovered {} transactions from WAL\n", wal_records.size());   
    //     // 处理恢复的事务
    //     for (auto& [tranc_id, records] : wal_records) 
    //     {
    //         if (records.empty()) continue;      
    //         auto last_record = records.back();
    //         if (last_record.get_record_type() == RecordType::COMMIT) 
    //         {
    //             // 已提交的事务，更新最大已提交事务ID
    //             max_committed_tranc_id_ = std::max(max_committed_tranc_id_, tranc_id);
    //             LOG_DEBUG("Recovered committed transaction {}\n", tranc_id);
    //         } 
    //         else if (last_record.get_record_type() == RecordType::ROLLBACK) 
    //         {
    //             // 已回滚的事务，不需要处理
    //             LOG_DEBUG("Recovered rolled back transaction {}\n", tranc_id);
    //         } 
    //         else 
    //         {
    //             // 未完成的事务，需要重新执行或回滚
    //             // 这里简化处理：全部回滚
    //             LOG_WARN("Transaction {} was not completed, needs manual recovery\n", tranc_id);
    //         }
    //     }  
    // } 
    // catch (const std::exception& e) 
    // {
    //     LOG_ERROR("Recovery failed: {}\n", e.what());
    // }
    
    std::map<uint64_t, std::vector<Record>> wal_records = 
                    Wal::recover(data_dir_, max_flushed_tranc_id_);
    return wal_records;
}

uint64_t TranManager::get_max_flushed_tranc_id() const 
{
    std::unique_lock<std::mutex> locker(mutex_);
    return max_flushed_tranc_id_;
}

void TranManager::init_new_wal() 
{
    if (!std::filesystem::exists(data_dir_)) 
    {
        LOG_ERROR("{} not exist\n", data_dir_);
        return;
    }
    
    std::unique_lock<std::mutex> locker(mutex_);
    
    // 先删除旧的wal文件
    size_t removed_count = 0;
    for (auto& entry : std::filesystem::directory_iterator(data_dir_)) 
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
        
        std::filesystem::remove(entry.path());
        removed_count++;
    }
    
    // 创建新的WAL
    wal_ = std::make_shared<Wal>(data_dir_, 128, max_committed_tranc_id_, 4096, 1);
    
    LOG_INFO("Initialized new WAL, removed {} old WAL files\n", removed_count);
}

bool TranManager::write_to_wal(std::vector<Record> operations) 
{
    std::unique_lock<std::mutex> locker(mutex_);
    
    if (!wal_) 
    {
        LOG_ERROR("WAL not initialized\n");
        return false;
    }
    
    try 
    {
        wal_->log(operations);
        return true;
    } 
    catch (const std::exception& e) 
    {
        LOG_ERROR("Failed to write to WAL: {}\n", e.what());
        return false;
    }
}

void TranManager::update_max_flushed_tranc_id(uint64_t max_flushed_tranc_id) 
{
    std::unique_lock<std::mutex> locker(mutex_);
    max_flushed_tranc_id_ = std::max(max_flushed_tranc_id_, max_flushed_tranc_id);
    LOG_DEBUG("Updated max_flushed_tranc_id to {}\n", max_flushed_tranc_id_);
}

void TranManager::update_max_committed_tranc_id(uint64_t max_committed_tranc_id) 
{
    std::unique_lock<std::mutex> locker(mutex_);
    max_committed_tranc_id_ = std::max(max_committed_tranc_id_, max_committed_tranc_id);
    LOG_DEBUG("Updated max_committed_tranc_id to {}\n", max_committed_tranc_id_);
}

void TranManager::remove_active_transaction(uint64_t tranc_id) 
{
    std::unique_lock<std::mutex> locker(mutex_);
    active_trancs_.erase(tranc_id);
    LOG_DEBUG("Removed transaction {} from active set\n", tranc_id);
}

std::set<uint64_t> TranManager::get_active_transactions_snapshot() const 
{
    std::unique_lock<std::mutex> locker(mutex_);
    return active_trancs_;
}

uint64_t TranManager::get_snapshot_max_committed_id() const 
{
    std::unique_lock<std::mutex> locker(mutex_);
    return max_committed_tranc_id_;
}

std::string TranManager::get_tranc_id_file_path() 
{
    if (data_dir_.empty()) 
    {
        data_dir_ = "./";
        return data_dir_ + "tranc_id";
    }
    
    // 确保目录分隔符正确
    if (data_dir_.back() != '/') 
    {
        return data_dir_ + "/tranc_id";
    }
    return data_dir_ + "tranc_id";
}

void TranManager::read_tranc_id_file() 
{
    try 
    {
        next_tranc_id_ = tranc_id_file_.read_uint64(0);
        max_flushed_tranc_id_ = tranc_id_file_.read_uint64(sizeof(next_tranc_id_));
        max_committed_tranc_id_ = tranc_id_file_.read_uint64(sizeof(next_tranc_id_)
                                             + sizeof(max_flushed_tranc_id_));
        
        LOG_DEBUG("Read tranc_id file: next_tranc_id={}, max_flushed_tranc_id={}, "
                  "max_committed_tranc_id={}\n",
                  next_tranc_id_, max_flushed_tranc_id_, max_committed_tranc_id_);
    } 
    catch (const std::exception& e) 
    {
        LOG_ERROR("Failed to read tranc_id file: {}\n", e.what());
        // 使用默认值
        next_tranc_id_ = 1;
        max_flushed_tranc_id_ = 0;
        max_committed_tranc_id_ = 0;
    }
}

void TranManager::write_tranc_id_file() 
{
    try 
    {
        tranc_id_file_.write_uint64(0, next_tranc_id_);
        tranc_id_file_.write_uint64(sizeof(next_tranc_id_), max_flushed_tranc_id_);
        tranc_id_file_.write_uint64(sizeof(next_tranc_id_) 
                          + sizeof(max_flushed_tranc_id_), max_committed_tranc_id_);
        
        LOG_DEBUG("Wrote tranc_id file: next_tranc_id={}, max_flushed_tranc_id={}, "
                  "max_committed_tranc_id={}\n",
                  next_tranc_id_, max_flushed_tranc_id_, max_committed_tranc_id_);
    } 
    catch (const std::exception& e) 
    {
        LOG_ERROR("Failed to write tranc_id file: {}\n", e.what());
    }
}

uint64_t TranManager::get_next_tranc_id() 
{
    return next_tranc_id_++;
}