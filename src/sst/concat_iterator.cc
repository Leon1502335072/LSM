#include "sst/concat_iterator.h"
#include "sst/sst.h"



ConcatIterator::ConcatIterator(std::vector<std::shared_ptr<SST>> ssts
                                                , uint64_t tranc_id)
                                                : ssts_(std::move(ssts))
                                                , cur_iter_(nullptr, 0)
                                                , cur_idx_(0)
                                                , max_tranc_id_(tranc_id)
{
    if(!ssts_.empty())
    {
        cur_iter_ = ssts_[cur_idx_]->begin(max_tranc_id_);
    }
}

BaseIterator &ConcatIterator::operator++() 
{
    ++cur_iter_;
    if(cur_iter_.is_end() || !cur_iter_.is_valid())
    {
        ++cur_idx_;
        if(cur_idx_ < ssts_.size())
        {
            cur_iter_ = ssts_[cur_idx_]->begin(max_tranc_id_);
        }
        else
        {
            cur_iter_ = SstIterator{nullptr, 0};
        }
    }
    return *this;
}

bool ConcatIterator::operator==(const BaseIterator &other) const 
{
    if (other.get_type() != IteratorType::kConcactIterator) 
    {
        return false;
    }
    if (auto other_iter = dynamic_cast<const ConcatIterator *>(&other)) 
    {
        return cur_iter_ == other_iter->cur_iter_ 
                && cur_idx_ == other_iter->cur_idx_;
    }
    return false;
}

bool ConcatIterator::operator!=(const BaseIterator &other) const 
{
    return !(*this == other);
}

ConcatIterator::value_type ConcatIterator::operator*() const 
{
    return *cur_iter_;
}

IteratorType ConcatIterator::get_type() const 
{
    return IteratorType::kConcactIterator;
}

bool ConcatIterator::is_end() const 
{
    return cur_idx_ >= ssts_.size() && cur_iter_.is_end();
}

bool ConcatIterator::is_valid() const 
{
    return cur_idx_ < ssts_.size() && cur_iter_.is_valid();
}

uint64_t ConcatIterator::get_tranc_id() const 
{
    return max_tranc_id_;
}
