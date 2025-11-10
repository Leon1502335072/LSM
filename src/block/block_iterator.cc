#include "block/block_iterator.h"
#include "logger/internal_log.h"


BlockIterator::BlockIterator(std::shared_ptr<Block> b, size_t index, uint64_t id)
                            : block(std::move(b))
                            , current_index(index)
                            , cache_value(std::nullopt)
                            , tranc_id(id) 
                            { skip_by_tranc_id(); }

BlockIterator::BlockIterator(std::shared_ptr<Block> b, const std::string &key, uint64_t id)
                            : block(std::move(b))
                            , cache_value(std::nullopt)
                            , tranc_id(id) 
{
    auto key_idx_pos = block->get_idx_binary(key, tranc_id);
    if(key_idx_pos.has_value())
    {
        current_index = *key_idx_pos;
    }
    else
    {
        current_index = block->size();
    }
}

BlockIterator::pointer BlockIterator::operator->()
{
    update_current();
    return &(*cache_value);
}

BaseIterator& BlockIterator::operator++()
{
    if(block && current_index < block->size())
    {
        auto prev_index = current_index;
        auto prev_offset = block->get_offset_at(prev_index);
        auto prev_entry = block->get_entry_at(prev_offset);

        ++current_index;

        while(block && current_index < block->size())
        {
            auto cur_offset = block->get_offset_at(current_index);
            auto cur_entry = block->get_entry_at(cur_offset);
            if(cur_entry.key != prev_entry.key)
            {
                break;
            }
            ++current_index;
        }
        skip_by_tranc_id();
    }
    return *this;
}

bool BlockIterator::operator==(const BaseIterator &other) const
{
    auto other2 = dynamic_cast<const BlockIterator &>(other);
    if (block == nullptr && other2.block == nullptr)
    {
        return true;
    }
    if (block == nullptr || other2.block == nullptr) 
    {
        return false;
    }
    auto cmp = block == other2.block && current_index == other2.current_index;
    return cmp;

}

bool BlockIterator::operator!=(const BaseIterator &other) const
{
    return !(*this == other);
}

BlockIterator::value_type BlockIterator::operator*() const
{
    if(block == nullptr || current_index < 0 
                        || current_index >= block->size() )
    {
        LOG_ERROR("BlockIterator out of range\n");
        throw std::out_of_range("BlockIterator out of range");
    }    
    if(!cache_value.has_value())
    {
        update_current();
    }

    return *cache_value;
}

IteratorType BlockIterator::get_type() const
{
    return IteratorType::kBlockIterator;
}

bool BlockIterator::is_end() const
{
    if(!block)
    {
        LOG_ERROR("block have problem \n")
    }
    return current_index == block->size();
}

bool BlockIterator::is_valid() const
{
    return block && (current_index >= 0 && current_index <= block->size() - 1);
}

uint64_t BlockIterator::get_tranc_id() const
{
    return tranc_id;
}

void BlockIterator::update_current() const
{
    if(!cache_value && current_index < block->size())
    {
        size_t cur_offset = block->get_offset_at(current_index);
        cache_value = std::make_pair(
            block->get_key_at(cur_offset), 
            block->get_value_at(cur_offset)
        );
    }
}   

void BlockIterator::skip_by_tranc_id()
{
    if (tranc_id == 0)
    {
        cache_value = std::nullopt;
        return;
    }

    while(block && current_index < block->size())
    {
        auto cur_offset = block->get_offset_at(current_index);
        auto cur_tr_id = block->get_tranc_id_at(cur_offset);
        if(tranc_id <= cur_tr_id)
        {
            break;
        }
        ++current_index;
    }
    cache_value = std::nullopt;
}