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

// #include "logger/internal_log.h"
#include "memtable/memtable.h"
#include "engine/two_merge_iterator.h"

class LSMEngine
{
public:
    LSMEngine(const std::string& path);
    ~LSMEngine();

    void put(const std::string &key, const std::string &value, uint64_t tranc_id = 0);
    void put_batch(const std::vector<std::pair<std::string, std::string>> &kvs, 
                                                        uint64_t tranc_id);

    // 通过key 获取value
    std::optional<std::pair<std::string, uint64_t>> 
    get(const std::string &key, uint64_t tranc_id = 0);

    std::optional<std::pair<std::string, uint64_t>>
    sst_get_(const std::string &key, uint64_t tranc_id);

    void remove(const std::string &key, uint64_t tranc_id = 0);
    void remove_batch(const std::vector<std::string> &keys, uint64_t tranc_id);

    void clear();
    
    void full_compact(size_t src_level);
    
    // std::vector<std::shared_ptr<SST>>
    // full_l0_l1_compact(const std::vector<size_t> &l0_ids,
    //                     const std::vector<size_t> &l1_ids);

    // std::vector<std::shared_ptr<SST>>
    // full_lx_ly_compact(const std::vector<size_t> &lx_ids,
    //                     const std::vector<size_t> &ly_ids, size_t y_level);

    // std::vector<std::shared_ptr<SST>> gen_ssts_from_iter(BaseIterator &iter,
    //                                                     size_t target_sst_size,
    //                                                     size_t target_sst_level);

    std::optional<std::pair<TwoMergeIterator, TwoMergeIterator>>
    lsm_iters_monotony_predicate(uint64_t tranc_id,
            std::function<int(const std::string &)> predicate);


private:
    void flush();
    void flush_all();
    std::string get_sst_path(size_t sst_id);

    size_t get_sst_size(const size_t &level);
    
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