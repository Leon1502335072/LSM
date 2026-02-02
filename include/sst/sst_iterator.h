#pragma once
#include "block/block_iterator.h"
#include "iterator/iterator.h"
#include "sst/sst.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class SST;
class SstIterator;

// 返回的是第一个满足谓词的位置, 和最后一个满足谓词位置的下一个位置
// 左闭右开区间
// predicated 返回值:
// 0: 满足条件
// >0: 不满足谓词, 需要往右移动
// <0: 不满足谓词, 需要往左移动
std::optional<std::pair<SstIterator, SstIterator>>
sst_iters_monotony_predicate(std::shared_ptr<SST> sst, uint64_t max_tranc_id,
                             std::function<int(const std::string &)> predicate);

class SstIterator : public BaseIterator
{
private:
    friend std::optional<std::pair<SstIterator, SstIterator>>
    sst_iters_monotony_predicate(std::shared_ptr<SST> sst, uint64_t max_tranc_id,
                             std::function<int(const std::string &)> predicate);

    friend class SST;

public:
    // value_type = pair<key, value>
    using value_type = std::pair<std::string, std::string>;
    // pointer = pair<key, value>*
    using pointer = value_type *;

    SstIterator(std::shared_ptr<SST> sst, uint64_t tranc_id)
        : sst_(sst), max_tranc_id_(tranc_id) {}
    SstIterator(std::shared_ptr<SST> sst, const std::string& key, uint64_t tranc_id);
    
    ~SstIterator() = default;

    pointer operator->();
    BaseIterator &operator++() override;
    bool operator==(const BaseIterator &other) const override;
    bool operator!=(const BaseIterator &other) const override;
    value_type operator*() const override;
    IteratorType get_type() const override;
    bool is_end() const override;
    bool is_valid() const override;
    uint64_t get_tranc_id() const override;

    uint64_t get_sst_id() const;

    static std::pair<HeapIterator, HeapIterator>
    merge_sst_iterator(std::vector<SstIterator> iter_vec, uint64_t tranc_id);

private:
    void update_current() const;
    void seek(const std::string &key);
    void set_block_idx(size_t new_block_idx);
    void set_block_iter(std::shared_ptr<BlockIterator> new_block_iter);

private:
    std::shared_ptr<SST> sst_;
    size_t block_idx_;
    std::shared_ptr<BlockIterator> block_iter_ptr_;
    mutable std::optional<value_type> cache_value_;
    uint64_t max_tranc_id_;
};
