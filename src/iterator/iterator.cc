#include "iterator/iterator.h"
#include "logger/internal_log.h"

#include <utility>

bool operator < (const SearchItem &lhs, const SearchItem &rhs)
{
    if(lhs.key != rhs.key)
    {
        return lhs.key < rhs.key;
    }
    if(lhs.tranc_id > rhs.tranc_id)
    {
        return true;
    }
    if(lhs.level < rhs.level)
    {
        return true;
    }
    return lhs.idx < rhs.idx;
}
bool operator > (const SearchItem &lhs, const SearchItem &rhs)
{
    if(lhs.key != rhs.key)
    {
        return lhs.key > rhs.key;
    }
    if(lhs.tranc_id < rhs.tranc_id)
    {
        return true;
    }
    if(lhs.level > rhs.level)
    {
        return true;
    }
    return lhs.idx > rhs.idx;
}
bool operator == (const SearchItem &lhs, const SearchItem &rhs)
{
    return lhs.key == rhs.key && lhs.value == rhs.value 
                                && lhs.tranc_id == rhs.tranc_id;
}



HeapIterator::HeapIterator(const std::vector<SearchItem>& item_vec, 
                            uint64_t tranc_id) 
                            : tranc_id_(tranc_id)
{
    for(const auto& item : item_vec)
    {
        items_.push(item);
    }

    while(!top_value_legal())
    {
        // 跳过不可见事务的记录
        skip_by_tranc_id();

        // 跳过被标记为删除的记录
        while(!items_.empty() && items_.top().value.empty())
        {
            auto del_key = items_.top().key;
            while (!items_.empty() && items_.top().key == del_key)
            {
                items_.pop();
            }
        }
    }
}

bool HeapIterator::operator==(const BaseIterator &other) const
{
    if (get_type() != other.get_type()) 
    {
        return false;
    }

    auto other2 = dynamic_cast<const HeapIterator &>(other);
    if (items_.empty() && other2.items_.empty()) 
    {
        return true;
    }

    if (items_.empty() || other2.items_.empty()) 
    {
        return false;
    }

    return items_.top().key == other2.items_.top().key &&
            items_.top().value == other2.items_.top().value;

}

bool HeapIterator::operator!=(const BaseIterator &other) const
{
    return !(*this == other);
}

BaseIterator &HeapIterator::operator++()
{
    if(items_.empty())
    {
        LOG_INFO("items priority_queue is nullptr\n")
        return *this;
    }
    
    auto old_item = items_.top();
    while(!items_.empty() && items_.top().key == old_item.key)
    {
        items_.pop();
    }

    while(!top_value_legal())
    {
        skip_by_tranc_id();

        while(!items_.empty() && items_.top().value.empty())
        {
            auto del_key = items_.top().key;
            while (!items_.empty() && items_.top().key == del_key)
            {
                items_.pop();
            }
        }
    }
    return *this;
}

HeapIterator::value_type HeapIterator::operator*() const
{
    update_current();
    if(!current_)
    {
        LOG_INFO("current is nullptr\n")
    }
    return *current_;
}

HeapIterator::pointer HeapIterator::operator->() const
{
    update_current();
    if(!current_)
    {
        LOG_INFO("current is nullptr\n")
    }
    return &(*current_);
}

IteratorType HeapIterator::get_type() const
{
    return IteratorType::kHeapIterator;
}

uint64_t HeapIterator::get_tranc_id() const
{
    return tranc_id_;
}

bool HeapIterator::is_end() const
{
    return items_.empty();
}

bool HeapIterator::is_valid() const
{
    return !items_.empty();
}

bool HeapIterator::top_value_legal() const
{
    if(items_.empty())
    {
        return true;
    }

    if(tranc_id_ == 0)
    {
        return items_.top().value.size() > 0;
    }

    if(items_.top().tranc_id <= tranc_id_)
    {
        return items_.top().value.size() > 0;
    }
    return false;
}

void HeapIterator::update_current() const
{
    if(!items_.empty())
    {
        current_ = std::make_shared<value_type>(items_.top().key, items_.top().value);
    }
    else
    {
        LOG_INFO("items is empty\n")
        current_.reset();
    }
}

void HeapIterator::skip_by_tranc_id()
{
    if(tranc_id_ == 0)
    {
        return;
    }

    while (!items_.empty() && items_.top().tranc_id > tranc_id_)
    {
        items_.pop();
    }
}