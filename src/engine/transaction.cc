#include "engine/transaction.h"
#include "logger/internal_log.h"
#include "engine/engine.h"      // 放在源文件，头文件中使用前向声明

#include <mutex>
#include <optional>
#include <shared_mutex>
#include <sys/types.h>
#include <utility>



TranContext::TranContext(uint64_t tranc_id
                        , std::shared_ptr<LSMEngine> engine 
                        , std::shared_ptr<TranManager> manager
                        , const IsolationLevel& isolation_level)
                        : tranc_id_(tranc_id)
                        , engine_(engine)
                        , manager_(manager)
                        , isolation_level_(isolation_level)
{
    // 当构造了一个事件的上下文时就说明创建了一个事件
    operations_.push_back(Record::createRecord(tranc_id_));
}

void TranContext::put(const std::string &key, std::string &value)
{
    // 无论什么隔离级别都需要先插入操作记录到operations_
    // operations_ 会刷入 WAL 日志文件
    operations_.push_back(Record::putRecord(tranc_id_, key, value));

    if(isolation_level_ == IsolationLevel::kReadUncommited)
    {
        if(rollback_map_.find(key) == rollback_map_.end())
        {
            // 如果不存在, 则需要记录这一个`key`的事务操作前的状态 用于回滚
            auto prev_record = engine_->get(key, tranc_id_);
            rollback_map_[key] = prev_record;
        }
        // 如果已经存在, 就表示, 之前已经记录了这一个`key`的事务操作前的状态
        engine_->put(key, value, tranc_id_);
        return;
    }

    // 其他的隔离级别需要将数据暂存到当前的上下文，已实现隔离性
    temp_map_[key] = value;
}

void TranContext::remove(const std::string &key)
{
    // 无论什么隔离级别, 都需要先插入操作记录到 operations_
    // operations_ 会刷入 WAL 日志文件
    operations_.push_back(Record::deleteRecord(tranc_id_, key));
    if(isolation_level_ == IsolationLevel::kReadUncommited)
    {
        if(rollback_map_.find(key) == rollback_map_.end())
        {
            auto prev_record = engine_->get(key, tranc_id_);
            rollback_map_[key] = prev_record;
        }

        engine_->remove(key, tranc_id_);
        return;
    }
    // 其他隔离级别需要将数据暂存到当前上下文, 以实现隔离性
    temp_map_[key] = "";
}

std::optional<std::string> TranContext::get(const std::string &key)
{
    // 1 先从临时缓存temp_map_中找
    // 虽然 ReadUncommitted 隔离级别的 temp_map_ 是空的
    if(temp_map_.find(key) != temp_map_.end())
    {
        return temp_map_[key];
    }

    // 2 如果临时缓存中没有就从数据库中找
    std::optional<std::pair<std::string, uint64_t>> query;
    if(isolation_level_ == IsolationLevel::kReadUncommited)
    {
        //  2.1 ReadUncommitted, 直接从存储引擎中查询
        query = engine_->get(key, tranc_id_);
    }
    else if(isolation_level_ == IsolationLevel::kReadCommited)
    {
        // 2.2 ReadCommitted, 从存储引擎中查询, 并且需要考虑事务隔离性
        query = engine_->get(key, tranc_id_);
    }
    else
    {
        // 2.3 RepeatableRead 或 Serializable, 从存储引擎中查询,
        // 并且需要考虑事务隔离性
        /// current: 100 get kk -> yy
        /// other: 99 put kk -> xx
        /// current: 100 get kk -> yy
        if(read_map_.find(key) != read_map_.end())
        {
            query = read_map_[key];
        }
        else
        {
            query = engine_->get(key, tranc_id_);
            read_map_[key] = query;
        }
    }

    if(query.has_value())
    {
        return query.value().first;
    }
    return std::nullopt;
}
bool TranContext::commit()
{
    if(isolation_level_ == IsolationLevel::kReadUncommited)
    {
        // ReadUncommitted 每次操作都应用到了数据库, 不需要在 commit 时统一操作
        operations_.push_back(Record::commitRecord(tranc_id_));
        auto wal_success = manager_->write_to_wal(operations_);
        if(!wal_success)
        {
            LOG_ERROR("write wal error\n");
            throw std::runtime_error("write wal error");
        }

        manager_->update_max_flushed_tranc_id(tranc_id_);
        return true;
    }

    MemTable &memtable = engine_->memtable_;
    std::unique_lock<std::shared_mutex> wlocker1(engine_->memtable_.cur_mutex_);
    std::unique_lock<std::shared_mutex> wlocker2(engine_->memtable_.frozen_mutex_);
    if(isolation_level_ == IsolationLevel::kRepeatableRead ||
                            isolation_level_ == IsolationLevel::kSerializable)
    {
        // 判断key是否有冲突
        std::shared_lock<std::shared_mutex> rlocker(engine_->ssts_mutex_);
        for(auto &[k, v] : temp_map_)
        {
            // 在memtable中找到最新的记录
            auto res = memtable.get_(k, 0);
            if(res.is_valid() && res.get_tranc_id() > tranc_id_)
            {
                operations_.emplace_back(Record::rollbackRecord(tranc_id_));
                return false;
            }
            else
            {
                if(tranc_id_ >= manager_->get_max_flushed_tranc_id())
                {
                    continue;
                }
                auto res = engine_->sst_get_(k, 0);
                if(res.has_value())
                {
                    auto [v, tranc_id] = res.value();
                    if(tranc_id > this->tranc_id_)
                    {
                        operations_.emplace_back(Record::rollbackRecord(tranc_id_));
                        return false;
                    }
                }
            }
        }
    }

    operations_.emplace_back(Record::commitRecord(tranc_id_));
    auto wal_success = manager_->write_to_wal(operations_);
    if(!wal_success)
    {
        LOG_ERROR("write wal error\n");
        throw std::runtime_error("write wal error");
    }
    // 将缓存数据插入存储引擎
    for(const auto& [key, value] : temp_map_)
    {
        engine_->put(key, value.value(), tranc_id_);
    }
    manager_->update_max_flushed_tranc_id(tranc_id_);
    return true;
}

bool TranContext::abort()
{
    if(isolation_level_ == IsolationLevel::kReadUncommited)
    {
        for(auto &[k, res] : rollback_map_)
        {
            if(res.has_value())
            {
                engine_->put(k, res.value().first, res.value().second);
            }
            else
            {
                engine_->remove(k, tranc_id_);
            }
        }
    }
    return true;
}

// -------------------end of TranContext------------------------------

TranManager::TranManager(const std::string& data_dir, 
                         IsolationLevel iso_level)
{
    auto tranc_id_file_path = get_tranc_id_file_path();
    // 判断文件是否存在
    if(!std::filesystem::exists(tranc_id_file_path))
    {
        tranc_id_file_ = FileObj::open(tranc_id_file_path, true);
    }
    else
    {
        tranc_id_file_ = FileObj::open(tranc_id_file_path, false);
        read_tranc_id_file();
    }
}

void TranManager::set_engine(std::shared_ptr<LSMEngine> engine)
{
    std::unique_lock<std::mutex> locker(mutex_);
    engine_ = engine;
}

std::shared_ptr<TranContext> 
TranManager::new_tranc(const IsolationLevel &iso_level)
{
    std::unique_lock<std::mutex> locker(mutex_);
    auto tranc_id = get_next_tranc_id();
    auto context = std::make_shared<TranContext>(tranc_id, engine_,
                                    shared_from_this(), iso_level);
    return context;
}

std::map<uint64_t, std::vector<Record>> TranManager::check_recover()
{
    std::map<uint64_t, std::vector<Record>> wal_records =
                Wal::recover(data_dir_, max_flushed_tranc_id_);
    return wal_records;
}

uint64_t TranManager::get_max_flushed_tranc_id()
{
    return max_flushed_tranc_id_;
}
// !
void TranManager::init_new_wal()
{
    if(!std::filesystem::exists(data_dir_))
    {
        LOG_ERROR("{} not exist\n", data_dir_);
        return;
    }
    // 先删除旧的wal文件
    for(auto& entry : std::filesystem::directory_iterator(data_dir_))
    {
        if(!entry.is_regular_file())
        {
            continue;
        }

        std::string filename = entry.path().filename().string();
        if(filename.substr(0, 4) != "wal.")
        {
            continue;
        }
        std::filesystem::remove(entry.path());
    }

    wal_ = std::make_shared<Wal>(data_dir_, 128, max_finished_tranc_id_, 4096, 1);
}
bool TranManager::write_to_wal(std::vector<Record> operations)
{
    try
    {
        wal_->log(operations);
    }
    catch(const std::exception& e)
    {
        return false;
    }
    return true;
}

void TranManager::update_max_flushed_tranc_id(uint64_t max_flushed_tranc_id)
{
    std::unique_lock<std::mutex> locker(mutex_);
    max_flushed_tranc_id_ = std::max(max_flushed_tranc_id_, max_flushed_tranc_id);
}
void TranManager::update_max_finished_tranc_id(uint64_t max_finished_tranc_id)
{
    std::unique_lock<std::mutex> locker(mutex_);
    max_finished_tranc_id_ = std::max(max_finished_tranc_id_, max_finished_tranc_id);
}

std::string TranManager::get_tranc_id_file_path()
{
    if(!data_dir_.empty())
    {
        data_dir_ = "./";
    }

    return data_dir_ + "/tranc_id";
}
void TranManager::read_tranc_id_file()
{
    next_tranc_id_ = tranc_id_file_.read_uint64(0);
    max_flushed_tranc_id_ = tranc_id_file_.read_uint64(sizeof(next_tranc_id_));
    max_finished_tranc_id_ = tranc_id_file_.read_uint64(sizeof(next_tranc_id_)
                                             + sizeof(max_flushed_tranc_id_));
}
void TranManager::write_tranc_id_file()
{
    tranc_id_file_.write_uint64(0, next_tranc_id_);
    tranc_id_file_.write_uint64(sizeof(next_tranc_id_), max_flushed_tranc_id_);
    tranc_id_file_.write_uint64(sizeof(next_tranc_id_) 
                      + sizeof(max_flushed_tranc_id_), max_finished_tranc_id_);
}
uint64_t TranManager::get_next_tranc_id()
{
    return next_tranc_id_++;
}
