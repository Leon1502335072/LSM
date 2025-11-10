#include "block/block.h"
#include "block/block_iterator.h"
#include "logger/internal_log.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <string_view>
#include <vector>



Block::Block(size_t capacity) 
            : capacity_(capacity) {}


size_t Block::cur_size() const
{
    return data_.size() + offsets_.size() * sizeof(uint16_t) + sizeof(uint16_t);
}
size_t Block::size() const
{
    return offsets_.size();
}
bool Block::is_empty() const
{
    return offsets_.empty();
}

std::vector<uint8_t> Block::encode()
{
    size_t total_size = data_.size() * sizeof(uint8_t) +
             offsets_.size() * sizeof(uint16_t) + sizeof(uint16_t);

    std::vector<uint8_t> encoded(total_size, 0);
    
    // 1 copy data
    memcpy(encoded.data(), data_.data(), data_.size());

    // 2 copy offsets
    memcpy(encoded.data() + data_.size(), offsets_.data(), 
                                offsets_.size() * sizeof(uint16_t));
    // 3 copy extra
    size_t pos = data_.size() + offsets_.size() * sizeof(uint16_t);
    uint16_t num_elements = offsets_.size();
    memcpy(encoded.data() + pos, &num_elements, sizeof(uint16_t));

    return encoded;
}

std::shared_ptr<Block> Block::decode(const std::vector<uint8_t>& encoded, bool with_hash)
{
    /*
        --------------------------------------------
        | entries | offset arry | num_extra | hash |  
        --------------------------------------------
        这是得到的一个 encoded data，hash部分不是上面
        编码时加上的是在build的时候加上的
    */

    // 1 create Block
    std::shared_ptr<Block> block = std::make_shared<Block>();
    
    if(encoded.size() < sizeof(uint16_t))
    {
        LOG_ERROR("Invalid encoded block: size too small\n");
        throw std::runtime_error("Invalid encoded block: size too small");
    }

    // 2 get elem num
    uint16_t num_elem;
    size_t num_elem_pos = encoded.size() - sizeof(uint16_t);
    if(with_hash)
    {
        num_elem_pos -= sizeof(uint32_t);
        size_t hash_pos = encoded.size() - sizeof(uint32_t);
        uint32_t hash_value;
        // get hash value
        memcpy(&hash_value, encoded.data() + hash_pos, sizeof(uint32_t));

        uint32_t compute_hash = std::hash<std::string_view>{}(
            std::string_view(reinterpret_cast<const char*>(encoded.data()), 
                            encoded.size() - sizeof(uint32_t)
            )
        );

        if(compute_hash != hash_value)
        {
            LOG_ERROR("Invalid encoded block: hash value mismatch\n");
            throw std::runtime_error("Invalid encoded block: hash value mismatch");
        }
    }
    memcpy(&num_elem, encoded.data() + num_elem_pos, sizeof(uint16_t));

    // 3 check data size
    size_t required_size = sizeof(uint16_t) + sizeof(uint16_t) * num_elem;
    if (encoded.size() < required_size)
    {
        LOG_ERROR("Invalid encoded data size\n");
        throw std::runtime_error("Invalid encoded data size");
    }

    // 4 offset array pos
    size_t offsets_section_pos = num_elem_pos - sizeof(uint16_t) * num_elem;
                  
    // 5 get offsets array
    block->offsets_.resize(num_elem);
    memcpy(block->offsets_.data(), encoded.data() + offsets_section_pos,
                                             sizeof(uint16_t) * num_elem);

    
    // get data entry
    // 第一种    // size_t data_size = encoded.size() - offsets_section_pos;
    size_t data_size = offsets_section_pos;
    block->data_.resize(data_size);
    memcpy(block->data_.data(), encoded.data(), data_size);

    // 第二种
    // block->data_.reserve(offsets_section_pos);
    // block->data_.assign(encoded.begin(), encoded.begin() + offsets_section_pos);

    return block;
}

std::string Block::get_first_key() const
{
    if(data_.empty() || offsets_.empty())
    {
        return "";
    }

    // uint16_t key_len = *reinterpret_cast<const uint16_t *>(data_.data());
    uint16_t key_len;
    memcpy(&key_len, data_.data(), sizeof(uint16_t));

    return std::string(reinterpret_cast<const char *>(
                    data_.data() + sizeof(uint16_t)), key_len);
                                                            
}

std::optional<std::string> Block::get_value_binary(const std::string& key, uint64_t tranc_id)
{
    auto index = get_idx_binary(key, tranc_id);
    if(!index.has_value())
    {
        return std::nullopt;
    }
    return get_value_at(offsets_[*index]);
}

std::optional<size_t> Block::get_idx_binary(const std::string &key, uint64_t tranc_id)
{
    if(offsets_.size() == 0)
    {
        LOG_INFO("offsets is empty!\n");
        return std::nullopt;
    }

    int left = 0;
    int right = offsets_.size() - 1;
    
    while(left <= right)
    {
        auto mid = left + (right - left) / 2;
        size_t min_offset = offsets_[mid];

        int cmp = compare_key_at(min_offset, key);
        if(cmp == 0)
        {
            // return index of offsets_
            auto new_mid = adjust_idx_by_tranc_id(mid, tranc_id);
            if(new_mid == -1)
            {
                return std::nullopt;
            }
            return new_mid;
        }
        else if(cmp < 0)
        {
            left = mid + 1;
        }
        else
        {
            right = mid - 1;
        }
    }
    return std::nullopt;
}

bool Block::add_entry(const std::string &key, const std::string &value,
                                    uint64_t tranc_id, bool force_write)
{
    if(!force_write && 
    cur_size() + key.size() + value.size() + sizeof(uint16_t) * 3 + sizeof(uint64_t) > capacity_
        && !offsets_.empty())
    {
        return false;
    }

    size_t entry_size = sizeof(uint16_t) * 2 + key.size() 
                                    + value.size() + sizeof(uint64_t);
    size_t old_size = data_.size();
    data_.resize(old_size + entry_size);

    // write key len
    uint16_t key_len = key.size();
    memcpy(data_.data() + old_size, &key_len, sizeof(uint16_t));

    // write key
    memcpy(data_.data() + old_size + sizeof(uint16_t), key.data(), key_len);

    // write value len
    uint16_t value_len = value.size();
    memcpy(data_.data() + old_size + sizeof(uint16_t) + key_len, &value_len, sizeof(uint16_t));

    // write value
    memcpy(data_.data() + old_size + sizeof(uint16_t) * 2 + key_len, value.data(), value_len);

    // write tr id
    size_t tr_id_pos = old_size + sizeof(uint16_t) * 2 + key_len + value_len;
    memcpy(data_.data() + tr_id_pos, &tranc_id, sizeof(uint64_t));

    offsets_.push_back(old_size);
    return true;
}

int Block::compare_key_at(size_t offset, const std::string &target)
{
    std::string key = get_key_at(offset);
    return key.compare(target);
}

BlockIterator Block::begin(uint64_t tranc_id)
{
    return BlockIterator{shared_from_this(), 0, tranc_id};
}
BlockIterator Block::end()
{
    return BlockIterator{shared_from_this(), offsets_.size(), 0};
}

size_t Block::get_offset_at(size_t index) const
{
    if (index > offsets_.size())
    {
        LOG_ERROR("Invalid index\n")
        throw std::runtime_error("Invalid index");
    }

    return offsets_[index];
}
Block::Entry Block::get_entry_at(size_t offset) const
{
    Entry entry;
    entry.key = get_key_at(offset);
    entry.value = get_value_at(offset);
    entry.tranc_id = get_tranc_id_at(offset);
    return entry;
}
std::string Block::get_key_at(size_t offset) const
{
    uint16_t key_len;
    memcpy(&key_len, data_.data() + offset, sizeof(uint16_t));

    return std::string(
        reinterpret_cast<const char*>(data_.data() + offset + sizeof(uint16_t)),
        key_len
    );
}
std::string Block::get_value_at(size_t offset) const
{
    uint16_t key_len;
    memcpy(&key_len, data_.data() + offset, sizeof(uint16_t));
    
    uint16_t value_len;
    size_t value_len_pos = offset + sizeof(uint16_t) + key_len;
    memcpy(&value_len, data_.data() + value_len_pos, sizeof(uint16_t));

    size_t value_pos = value_len_pos + sizeof(uint16_t);
    
    return std::string(
        reinterpret_cast<const char*>(data_.data() + value_pos),
        value_len
    );
}

uint64_t Block::get_tranc_id_at(size_t offset) const
{
    uint16_t key_len;
    memcpy(&key_len, data_.data() + offset, sizeof(uint16_t));

    uint16_t value_len;
    size_t value_len_pos = offset + sizeof(uint16_t) + key_len;
    memcpy(&value_len, data_.data() + value_len_pos, sizeof(uint16_t));

    uint64_t tranc_id;
    size_t tranc_id_pos = value_len_pos + sizeof(uint16_t) + value_len;
    memcpy(&tranc_id, data_.data() + tranc_id_pos, sizeof(uint64_t));
    return tranc_id;
}

int Block::adjust_idx_by_tranc_id(size_t index, uint64_t tranc_id)
{
    if(index > offsets_.size())
    {
        LOG_ERROR("index out of offsets_ size!\n");
        return -1;
    }

    auto target_key = get_key_at(offsets_[index]);
    if(tranc_id != 0)
    {
        auto cur_tr_id = get_tranc_id_at(offsets_[index]);
        if(cur_tr_id <= tranc_id)
        {
            size_t prev_index = index;
            while(prev_index > 0 && is_same_key(prev_index -1, target_key))
            {
                prev_index--;
                auto new_tr_id = get_tranc_id_at(offsets_[prev_index]);
                if(new_tr_id > tranc_id)
                {
                    return prev_index + 1;
                }
            }
            return prev_index;
        }
        else
        {
            size_t next_index = index + 1;
            while(next_index < offsets_.size() && is_same_key(next_index, target_key))
            {
                auto new_tr_id = get_tranc_id_at(offsets_[next_index]);
                if(new_tr_id <= tranc_id)
                {
                    // find
                    return next_index;
                }
                ++next_index;
            }
            // all new_tr_id > tranc_id 
            return -1;
        }
    }
    else
    {
        size_t prev_index = index;
        while(prev_index > 0 && is_same_key(prev_index - 1, target_key))
        {
            --prev_index;
        }
        return prev_index;
    }
}

bool Block::is_same_key(size_t index, const std::string &target_key) const
{
    if(index > offsets_.size())
    {
        LOG_ERROR("Invalid index\n")
        return false;
    }
    return get_key_at(offsets_[index]) == target_key;
}

std::optional<
std::pair<std::shared_ptr<BlockIterator>, std::shared_ptr<BlockIterator>>>
Block::get_monotony_predicate(uint64_t tranc_id,
                std::function<int(const std::string &)> predicate)
{
    if(offsets_.empty())
    {
        return std::nullopt;
    }
    
    int left = 0;
    int right = offsets_.size() - 1;
    int first = -1;
    int first_first = -1;
    
    while (left <= right)
    {
        int mid = left + (right - left) / 2;
        auto mid_offset = offsets_[mid];
        auto mid_key = get_key_at(mid_offset);
        int direction = predicate(mid_key);
        if(direction < 0)
        {
            right = mid - 1;
        }
        else if(direction > 0)
        {
            left = mid + 1;
        }
        else
        {
            first = mid;
            if(first_first == -1)
            {
                first_first = mid;
            }
            right = mid - 1;
        }
    }

    if(first == -1)
    {
        return std::nullopt;
    }

    left = first_first;
    right = offsets_.size() - 1;
    int last = -1;
    while(left <= right)
    {
        int mid = left + (right - left) / 2;
        auto mid_offset = offsets_[mid];
        auto mid_key = get_key_at(mid_offset);
        
        int direction = predicate(mid_key);
        if(direction < 0)
        {
            // 在左侧
            right = mid - 1;
        }
        else if(direction > 0)
        {
            // 在右侧
            LOG_INFO("block is not sorted\n");
            throw std::runtime_error("block is not sorted");
        }
        else
        {
            last = mid;
            left = mid + 1;
        }
    }

    auto it_begin = std::make_shared<BlockIterator>(shared_from_this(), first, 0);
    auto it_end = std::make_shared<BlockIterator>(shared_from_this(), last + 1, 0);

    return std::make_pair(it_begin, it_end);
}