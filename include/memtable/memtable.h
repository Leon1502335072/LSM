#pragma once
#include "iterator/iterator.h"
#include "skiplist/skiplist.h"
#include "sst/sst.h"

#include <cstddef>
#include <list>
#include <memory>
#include <shared_mutex>
#include <string>
#include <vector>


class MemTable
{
    friend class TranContext;
public:
    MemTable();
    ~MemTable();
    void put(const std::string &key, const std::string &value, uint64_t tranc_id);
    void put_batch(const std::vector<std::pair<std::string, std::string>> &kvs, 
                                                            uint64_t tranc_id);

    void remove(const std::string &key, uint64_t tranc_id);
    void remove_batch(const std::vector<std::string> &keys, uint64_t tranc_id);

    SkipListIterator get(const std::string &key, uint64_t tranc_id);
    std::vector<SkipListIterator> get_batch(const std::vector<std::string> &keys, uint64_t tranc_id);

    std::shared_ptr<SST> flush_last(SSTBuilder &builder, std::string &sst_path,
                                  size_t sst_id, std::shared_ptr<BlockCache> block_cache);
    size_t get_cur_size();
                                  
    size_t get_frozen_size();
    size_t get_total_size();

    void frozen_cur_table();

    HeapIterator begin(uint64_t tranc_id = 0);
    HeapIterator end();

    void clear();
    // 在memtable中找到符合谓词条件的记录返回两个迭代器
    std::optional<std::pair<HeapIterator, HeapIterator>>
    iters_monotony_predicate(uint64_t tranc_id,
                           std::function<int(const std::string &)> predicate);

private:
    void put_(const std::string &key, const std::string &value, uint64_t tranc_id);
    void remove_(const std::string &key, uint64_t tranc_id);
    SkipListIterator get_(const std::string &key, uint64_t tranc_id);
    SkipListIterator cur_get_(const std::string &key, uint64_t tranc_id);
    SkipListIterator frozen_get_(const std::string &key, uint64_t tranc_id);
    void frozen_cur_table_();

private:
    std::shared_ptr<SkipList> current_table_;
    std::list<std::shared_ptr<SkipList>> frozen_tables_;
    size_t frozen_bytes_;
    std::shared_mutex cur_mutex_;
    std::shared_mutex frozen_mutex_;
};