#include "sst/sst_iterator.h"
#include "logger/internal_log.h"

std::optional<std::pair<SstIterator, SstIterator>>
sst_iters_monotony_predicate(std::shared_ptr<SST> sst, uint64_t max_tranc_id,
                             std::function<int(const std::string &)> predicate)
{
    std::optional<SstIterator> final_begin = std::nullopt;
    std::optional<SstIterator> final_end = std::nullopt;

    for (int block_idx = 0; block_idx < sst->meta_entries_.size(); ++block_idx)
    {
        auto block = sst->read_block(block_idx);
        BlockMeta &meta_i = sst->meta_entries_[block_idx];
        //! 这点还要考虑
        if(predicate(meta_i.first_key_) < 0 || predicate(meta_i.last_key_) > 0)
        {
            continue;
        }

        auto result_i = block->get_monotony_predicate(sst->max_tranc_id_, predicate);
        if(result_i.has_value())
        {
            // i_begin i_end -> shared_ptr<blockiterator>
            auto [i_begin, i_end] = result_i.value();
            if(!final_begin.has_value())
            {
                auto tmp_it = SstIterator(sst, max_tranc_id);
                tmp_it.set_block_idx(block_idx);
                tmp_it.set_block_iter(i_begin);
                final_begin = tmp_it;
            }

            auto tmp_it = SstIterator(sst, max_tranc_id);
            tmp_it.set_block_idx(block_idx);
            tmp_it.set_block_iter(i_end);
            if(!tmp_it.is_valid())
            {
                tmp_it.set_block_iter(nullptr);
            }
            final_end = tmp_it;
        }
    }
    
    if(!final_begin.has_value() || !final_end.has_value())
    {
        return std::nullopt;
    }

    return std::make_pair(final_begin.value(), final_end.value());
}

SstIterator::SstIterator(std::shared_ptr<SST> sst, 
                        const std::string& key, 
                        uint64_t tranc_id)
                        : sst_(sst)
                        , cache_value_(std::nullopt)
                        , max_tranc_id_(tranc_id)
{
    if(sst_)
    {
        seek(key);
    }
}

void SstIterator::seek(const std::string &key)
{
    if(!sst_)
    {
        LOG_ERROR("sst_ is null\n");
        block_iter_ptr_ = nullptr;
        return;
    }
    
    try
    {
        block_idx_ = sst_->find_block_idx(key);
        if(block_idx_ == -1 || block_idx_ >= sst_->num_blocks())
        {
            LOG_ERROR("this sst is no key\n");
            block_iter_ptr_ = nullptr;
            block_idx_ = sst_->num_blocks();
            return;
        }
        auto block = sst_->read_block(block_idx_);
        if(!block)
        {   
            LOG_ERROR("failed to get block\n");
            block_iter_ptr_ = nullptr;
            block_idx_ = sst_->num_blocks();
            return;
        }

        block_iter_ptr_ = std::make_shared<BlockIterator>(block, key, max_tranc_id_);
        if(block_iter_ptr_->is_end())
        {
            LOG_ERROR("this block is no key\n");
            block_iter_ptr_ = nullptr;
            block_idx_ = sst_->num_blocks();
            return;
        }
    }
    catch(const std::exception& e)
    {
        block_iter_ptr_ = nullptr;
        return;
    }
}

SstIterator::pointer SstIterator::operator->()
{
    update_current();
    return &(*cache_value_);
}

BaseIterator &SstIterator::operator++() 
{
    if(!block_iter_ptr_)
    {
        LOG_ERROR("Block interator in SstIterator is null\n");
        throw std::runtime_error("Block interator in SstIterator is null");
    }

    // 1 ++block_iter 其实操作的还是最底层记录（*block_iter_ptr_解引用 返回的是block_iter 即 ++block_iter）
    ++(*block_iter_ptr_);

    // 2 block iter is end?
    if(block_iter_ptr_->is_end())
    {
        block_idx_++;
        if(block_idx_ >= 0 || block_idx_ < sst_->num_blocks())
        {
            auto next_block = sst_->read_block(block_idx_);
            BlockIterator new_block_iter(next_block, 0, max_tranc_id_);
            (*block_iter_ptr_) = new_block_iter;
        }
        else
        {
            block_iter_ptr_ = nullptr;
        }
    }
    return *this;
}

bool SstIterator::operator==(const BaseIterator &other) const 
{
    if(other.get_type() != get_type())
    {
        return false;
    }
    auto other2 = dynamic_cast<const SstIterator &>(other);
    if (sst_ != other2.sst_ || block_idx_ != other2.block_idx_) 
    {
        return false;
    }

    if (!block_iter_ptr_ && !other2.block_iter_ptr_)
    {
        return true;
    }

    if (!block_iter_ptr_ && other2.block_iter_ptr_) 
    {
        return false;
    }

    return *block_iter_ptr_ == *other2.block_iter_ptr_;

}

bool SstIterator::operator!=(const BaseIterator &other) const 
{
    return !(*this == other);
}

SstIterator::value_type SstIterator::operator*() const
{
    if(!block_iter_ptr_)
    {
        LOG_ERROR("Block interator in SstIterator is null\n");
        throw std::runtime_error("Block interator in SstIterator is null");
    }
    return *(*block_iter_ptr_);
}

IteratorType SstIterator::get_type() const 
{
    return IteratorType::kSSTIterator;
}

bool SstIterator::is_end() const 
{
    return block_iter_ptr_ == nullptr && block_idx_ == sst_->num_blocks();
}

bool SstIterator::is_valid() const 
{
    return block_iter_ptr_ && !block_iter_ptr_->is_end() 
                        && block_idx_ < sst_->num_blocks();
}

uint64_t SstIterator::get_tranc_id() const 
{
    return max_tranc_id_;
}

uint64_t SstIterator::get_sst_id() const
{
    if(sst_)
    {
        return sst_->get_sst_id();
    }

    LOG_ERROR("is not exist\n");
    return 0;
}

void SstIterator::update_current() const
{
    if(!cache_value_ && block_iter_ptr_ && !block_iter_ptr_->is_end())
    {
        cache_value_ = *(*block_iter_ptr_);
    }
}

void SstIterator::set_block_idx(size_t new_block_idx)
{
    block_idx_ = new_block_idx;
}

void SstIterator::set_block_iter(std::shared_ptr<BlockIterator> new_block_iter)
{
    block_iter_ptr_ = new_block_iter;
}

std::pair<HeapIterator, HeapIterator>
SstIterator::merge_sst_iterator(std::vector<SstIterator> iter_vec, 
                                                uint64_t tranc_id)
{
    if(iter_vec.empty())
    {
        return std::make_pair(HeapIterator{}, HeapIterator{});
    }

    HeapIterator heap_iter_begin;
    for(auto &it : iter_vec)
    {
        while(it.is_valid() && !it.is_end())
        {
            heap_iter_begin.items_.emplace(it->first, it->second, 
                        -it.get_sst_id(), 0, it.get_tranc_id());
            ++it;
        }
    }

    return std::make_pair(heap_iter_begin, HeapIterator{});
}