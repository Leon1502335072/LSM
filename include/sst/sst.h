#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "utils/bloom_filter.h"
#include "block/block_cache.h"
#include "sst/sst_iterator.h"
#include "block/block_meta.h"
#include "utils/files.h"
#include "block/block.h"

class SstIterator;
class SSTBuilder;

class SST : public std::enable_shared_from_this<SST>
{
private:
    friend std::optional<std::pair<SstIterator, SstIterator>>
    sst_iters_monotony_predicate(
      std::shared_ptr<SST> sst, uint64_t max_tranc_id,
      std::function<int(const std::string &)> predicate);

    friend class SSTBuilder;
public:
    static std::shared_ptr<SST> open(size_t sst_id, FileObj file,
                            std::shared_ptr<BlockCache> cache);

    // 先找block cache，没有的话再从sst中找，这里的block_idx是meta_entries_数组的索引下标
    std::shared_ptr<Block> read_block(size_t block_idx);
    

    SstIterator get(const std::string &key, uint64_t tranc_id);

    SstIterator begin(uint64_t tranc_id);
    SstIterator end(uint64_t tranc_id);
    // 通过key返回所在的block在sst中的位置
    size_t find_block_idx(const std::string &key);

    size_t num_blocks() const;
    std::string get_first_key();
    std::string get_last_key();

    size_t sst_size() const;
    size_t get_sst_id() const;

    std::pair<uint64_t, uint64_t> get_tranc_id_range() const;

    void del_sst();

private:
    FileObj file_;
    std::vector<BlockMeta> meta_entries_; 
    size_t sst_id_;
    uint32_t meta_block_offset_;
    uint32_t bloom_offset_;   
    std::string first_key_;                             // sst中第一个key
    std::string last_key_;                              // sst中最后一个key
    std::shared_ptr<BloomFilter> bloom_filter_;
    std::shared_ptr<BlockCache> block_cache_;
    uint64_t min_tranc_id_ = UINT64_MAX;
    uint64_t max_tranc_id_ = 0;
};

class SSTBuilder
{
public:
    SSTBuilder(size_t block_size, bool with_bloom);
    // 其实内部是调block->add_entry()函数
    void add(const std::string& key, const std::string& value, uint64_t tranc_id);
    size_t estimated_size() const;
    // 将当前block和一个hash值写入std::vector<uint8_t> data_, 然后清空进行下一个block的编码
    void finish_block(); 
    // 组织好结构并写入文件，同时返回一个sst_shared_ptr
    std::shared_ptr<SST> build(size_t sst_id, const std::string &path, 
                                        std::shared_ptr<BlockCache> block_cache);

private:
    Block block_;
    std::string first_key_;                           // 当前block_的第一个key
    std::string last_key_;                            // 当前block_的最后一个key
    std::vector<uint8_t> data_;                       // 已编码的数据
    std::vector<BlockMeta> meta_entries_;             // array
    size_t block_size_;                               // block的容量, 超出这个容量就被编码
    std::shared_ptr<BloomFilter> bloom_filter_;
    uint64_t min_tranc_id_ = UINT64_MAX;
    uint64_t max_tranc_id_ = 0;
};