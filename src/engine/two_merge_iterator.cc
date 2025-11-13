#include "engine/two_merge_iterator.h"


TwoMergeIterator::TwoMergeIterator(uint64_t tranc_id)
                        : max_tranc_id_(tranc_id) { }

TwoMergeIterator::TwoMergeIterator(std::shared_ptr<BaseIterator> a, 
                                   std::shared_ptr<BaseIterator> b,
                                   uint64_t tranc_id)
                                   : it_a_(std::move(a))
                                   , it_b_(std::move(b))
                                   , max_tranc_id_(tranc_id)                                   
{
    skip_it_b();
    choose_a_ = choose_it_a();
}

bool TwoMergeIterator::choose_it_a()
{
    if(it_a_->is_end())
    {
        return false;
    }
    if(it_b_->is_end())
    {
        return true;
    }

    return (**it_a_).first < (**it_b_).first;
}
// 如果it_a，it_b都不是end，且**a，**b的也就是key相等时 ++(*it_b)
void TwoMergeIterator::skip_it_b()
{
    if(!it_a_->is_end() && !it_b_->is_end() && (**it_a_).first == (**it_b_).first)
    {
        ++(*it_b_);
    }
}

TwoMergeIterator::pointer TwoMergeIterator::operator->()
{
    update_current();
    return current_.get();
}

BaseIterator &TwoMergeIterator::operator++()
{
    if(choose_a_)
    {
        ++(*it_a_);
    }
    else
    {
        ++(*it_b_);
    }
    skip_it_b();
    choose_a_ = choose_it_a();
    return *this;
}
bool TwoMergeIterator::operator==(const BaseIterator &other) const 
{
    if (get_type() != other.get_type()) 
    {
        return false;
    }
    auto other2 = dynamic_cast<const TwoMergeIterator &>(other);

    if (is_end() && other2.is_end()) 
    {
        return true;
    }

    if (is_end() || other2.is_end()) 
    {
        return false;
    }

    return (*it_a_) == (*other2.it_a_) && (*it_b_) == (*other2.it_b_);

}
bool TwoMergeIterator::operator!=(const BaseIterator &other) const 
{
    return !(*this == other);
}
TwoMergeIterator::value_type TwoMergeIterator::operator*() const 
{
    if(choose_a_)
    {
        return **it_a_;
    }

    return **it_b_;
}

IteratorType TwoMergeIterator::get_type() const 
{
    return IteratorType::kTwoMergeIterator;
}

bool TwoMergeIterator::is_end() const 
{
    if(it_a_ == nullptr && it_b_ == nullptr)
    {
        return true;
    }
    if(it_a_ == nullptr)
    {
        return it_b_->is_end();
    }
    if(it_b_ == nullptr)
    {
        return it_a_->is_end();
    }

    return it_a_->is_end() && it_b_->is_end();
}
bool TwoMergeIterator::is_valid() const 
{
    if(it_a_ == nullptr && it_b_ == nullptr)
    {
        return false;
    }
    if(it_a_ == nullptr)
    {
        return it_b_->is_valid();
    }
    if(it_b_ == nullptr)
    {
        return it_a_->is_valid();
    }
    return it_a_->is_valid() || it_b_->is_valid();
}
uint64_t TwoMergeIterator::get_tranc_id() const 
{
    return max_tranc_id_;
}

void TwoMergeIterator::update_current() const
{
    if(choose_a_)
    {
        current_ = std::make_shared<value_type>(**it_a_);
    }
    else
    {
        current_ = std::make_shared<value_type>(**it_b_);
    }
}