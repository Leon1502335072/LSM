#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <shared_mutex>
#include <string>
#include <utility>
#include <unordered_map>

#include "block/block_cache.h"
#include "memtable/memtable.h"
#include "engine/two_merge_iterator.h"

enum class IsolationLevel;
class TranContext;
class TranManager;

class LSMEngine
{
    friend class TranContext;

public:
    LSMEngine(const std::string& path);
    ~LSMEngine();

    void put(const std::string &key, const std::string &value, uint64_t tranc_id = 0);
    void put_batch(const std::vector<std::pair<std::string, std::string>> &kvs, 
                                                        uint64_t tranc_id);

    // 通过key 获取value
    std::optional<std::pair<std::string, uint64_t>> 
    get(const std::string &key, uint64_t tranc_id = 0);

    std::vector<
        std::pair<std::string, std::optional<std::pair<std::string, uint64_t>>>>
    get_batch(const std::vector<std::string> &keys, uint64_t tranc_id);

    std::optional<std::pair<std::string, uint64_t>>
    sst_get_(const std::string &key, uint64_t tranc_id);

    void remove(const std::string &key, uint64_t tranc_id = 0);
    void remove_batch(const std::vector<std::string> &keys, uint64_t tranc_id);

    void clear();
    
    std::optional<std::pair<TwoMergeIterator, TwoMergeIterator>>
    lsm_iters_monotony_predicate(uint64_t tranc_id,
            std::function<int(const std::string &)> predicate);
    
    size_t get_sst_size(const size_t &level);

    void flush();    
    void flush_all();

    
private:
    std::string get_sst_path(size_t sst_id);

    void full_compact(size_t src_level);

    std::vector<std::shared_ptr<SST>>
    full_l0_l1_compact(const std::vector<size_t> &l0_ids,
                        const std::vector<size_t> &l1_ids);

    std::vector<std::shared_ptr<SST>>
    full_common_compact(const std::vector<size_t> &lx_ids,
                        const std::vector<size_t> &ly_ids, size_t y_level);

    std::vector<std::shared_ptr<SST>> 
    gen_ssts_from_iter(BaseIterator &iter, size_t target_sst_size,
                                                  size_t target_sst_level);                                
                                                       
private:
    std::string data_dir_;
    MemTable memtable_;

    std::map<size_t, std::deque<size_t>> level_sst_ids_;
    std::unordered_map<size_t, std::shared_ptr<SST>> ssts_;
    std::shared_ptr<BlockCache> block_cache_;
    std::shared_mutex ssts_mutex_;
    size_t cur_max_level_ = 0;
    size_t next_sst_id_ = 0;
};

class LSM
{
public:
    LSM(const std::string& path);

    std::shared_ptr<TranContext>
    begin_transaction(const IsolationLevel &isolation_level);

    std::shared_ptr<LSMEngine> get_engine() const
    {
        return engine_;
    }

    std::shared_ptr<TranManager> get_tran_manager() const
    {
        return tran_manager_;
    }

private:
    std::shared_ptr<LSMEngine> engine_;
    std::shared_ptr<TranManager> tran_manager_;
};
