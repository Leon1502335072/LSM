#pragma once
#include "block_iterator.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <optional>

class BlockIterator;

class Block : public std::enable_shared_from_this<Block>
{
public:
    Block() = default;
    Block(size_t capacity);

    size_t cur_size() const;    // 当前block所有的字节数
    size_t size() const;        // number of key-value
    bool is_empty() const;

    std::vector<uint8_t> encode();
    static std::shared_ptr<Block> decode(const std::vector<uint8_t>& encoded, bool with_hash);

    std::string get_first_key() const;
    std::optional<std::string> get_value_binary(const std::string& key, uint64_t tranc_id);

    // 将数组加入到block内部的data_数组 和 offsets_数组中（注意：只是添加，还没encode）
    bool add_entry(const std::string &key, const std::string &value,
                                uint64_t tranc_id, bool force_write);
    
    // 通过key，tranc_id快速定位到block中的位置，即offsets_中的位置
    std::optional<size_t> get_idx_binary(const std::string &key, uint64_t tranc_id);
   
    int compare_key_at(size_t offset, const std::string &target);
    

    std::optional<
    std::pair<std::shared_ptr<BlockIterator>, std::shared_ptr<BlockIterator>>>
    get_monotony_predicate(uint64_t tranc_id,
                         std::function<int(const std::string &)> predicate);

    BlockIterator begin(uint64_t tranc_id = 0);
    BlockIterator end();

private:
    friend class BlockIterator;
    struct Entry
    {
        std::string key;
        std::string value;
        uint64_t tranc_id;
    };
    //在指定的偏移处解码键值对
    size_t get_offset_at(size_t index) const;         
    Entry get_entry_at(size_t offset) const;
    std::string get_key_at(size_t offset) const;
    std::string get_value_at(size_t offset) const;
    uint64_t get_tranc_id_at(size_t offset) const;
    
    int adjust_idx_by_tranc_id(size_t index, uint64_t tranc_id);
    bool is_same_key(size_t index, const std::string &target_key) const;

private:
    std::vector<uint8_t> data_;
    std::vector<uint16_t> offsets_;
    size_t capacity_;
};