#pragma once

#include "iterator/iterator.h"
#include "block/block.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <optional>
#include <utility>

class Block;

class BlockIterator : public BaseIterator
{
public:
    // value_type = pair<key, value>
    using value_type = std::pair<std::string, std::string>;
    using pointer = value_type *;

    BlockIterator(std::shared_ptr<Block> b, size_t index, uint64_t id);
    BlockIterator(std::shared_ptr<Block> b, const std::string &key, uint64_t id);

    BlockIterator::pointer operator->();

    BaseIterator& operator++() override;
    bool operator==(const BaseIterator &other) const override;
    bool operator!=(const BaseIterator &other) const override;
    value_type operator*() const override;
    IteratorType get_type() const override;
    bool is_end() const override;
    bool is_valid() const override;
    uint64_t get_tranc_id() const override;

private:
    void update_current() const;
    // 跳过当前不可见事务的id（如果开启了事务）
    void skip_by_tranc_id();

private:
    std::shared_ptr<Block> block;
    // 存的是block中offsets_的下标
    size_t current_index; 
    mutable std::optional<value_type> cache_value;
    uint64_t tranc_id;
};