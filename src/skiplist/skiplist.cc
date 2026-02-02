#include "skiplist/skiplist.h"
#include "logger/internal_log.h"
#include <iostream>

SkipListIterator::SkipListIterator(std::shared_ptr<SkipListNode> ptr)
            : current(ptr)
            , shared_mutex_ptr(std::make_shared<std::shared_mutex>()) {}
                                 

BaseIterator &SkipListIterator::operator++()
{
    if(current)
    {
        current = current->forward[0];
    }
    return *this;
}

bool SkipListIterator::operator==(const BaseIterator &other) const
{
    if(IteratorType::kSkipListIterator != other.get_type())
    {
        return false;
    }
    auto temp_iter = dynamic_cast<const SkipListIterator&>(other);
    return current == temp_iter.current;
}

bool SkipListIterator::operator!=(const BaseIterator &other) const
{
    return !(*this == other);
}

BaseIterator::value_type SkipListIterator::operator*() const
{
    if(!current)
    {
        throw std::runtime_error("SkipListIterator: dereference null pointer");
    }
    return std::make_pair(current->key, current->value);
}

IteratorType SkipListIterator::get_type() const
{
    return IteratorType::kSkipListIterator;
}

bool SkipListIterator::is_end() const  
{
    return current == nullptr;
}

bool SkipListIterator::is_valid() const
{
    return current && !current->key.empty();
}

uint64_t SkipListIterator::get_tranc_id() const
{
    return current->tranc_id;
}

std::string SkipListIterator::get_key() const
{
    return current->key;
}

std::string SkipListIterator::get_value() const
{
    return current->value;
}

//************************** end of skiplist iterator ***************************************

SkipList::SkipList (int level) 
                : max_level_(level)
                , current_level(1)
                , size_bytes_(0)
{
    head_ = std::make_shared<SkipListNode>("", "", max_level_, 0);
    dis_01_ = std::uniform_int_distribution<>(0, 1);
    dis_level_ = std::uniform_int_distribution<>(0, (1 << max_level_) - 1);
    gen_ = std::mt19937(std::random_device()());
}

SkipList::~SkipList()
{
}

int SkipList::randomLevel_()
{
    int level = 1;
    // 通过抛硬币的方式生成随机层数
    // 每一次抛硬币都有50%的概率增加一层
    while (dis_01_(gen_) && level < max_level_) 
    {
        level++;
    }
    return level;
}

void SkipList::put(const std::string &key, const std::string &value, uint64_t tranc_id)
{
    std::vector<std::shared_ptr<SkipListNode>> update(max_level_, nullptr);
    auto current = head_;

    for (int i = current_level - 1; i >= 0; --i)
    {
        while(current->forward[i] && current->forward[i]->key < key)
        {
            current = current->forward[i];
        }
        update[i] = current;
    }
    // 移到最底层
    current = current->forward[0];
    // 如果节点已存在 更新节点信息即可
    if(current && current->key == key && current->tranc_id == tranc_id)
    {
        size_bytes_ += value.size() - current->value.size();
        current->value = value;
        current->tranc_id = tranc_id;
        return;
    }

    int new_level = std::max(randomLevel_(), current_level);
    std::shared_ptr<SkipListNode> new_node = std::make_shared<SkipListNode>(key, value, new_level, tranc_id);
    if(new_level > current_level)
    {
        for (int i = current_level; i < new_level; ++i)
        {
            update[i] = head_;
        }
    }
    size_bytes_ += key.size() + value.size() + sizeof(uint64_t);

    int random_bits = dis_level_(gen_);
    for (int i = 0; i < new_level; ++i)
    {
        bool need_update = false;
        if(i == 0 || (new_level > current_level) || (random_bits & (1 << i)))
        {
            need_update = true;
        }

        if(need_update)
        {
            new_node->forward[i] = update[i]->forward[i];
            if(new_node->forward[i])
            {
                new_node->forward[i]->SetBackward(i, new_node);
            }
            update[i]->forward[i] = new_node;
            new_node->SetBackward(i, update[i]);
        }
        else
        {
            break;
        }
    }
    current_level = new_level;
}

void SkipList::remove(const std::string& key)
{
    std::vector<std::shared_ptr<SkipListNode>> update(max_level_, nullptr);
    auto current = head_;

    for (int i = current_level - 1; i >= 0; --i)
    {
        while(current->forward[i] && current->forward[i]->key < key)
        {
            current = current->forward[i];
        }
        update[i] = current;
    }
    current = current->forward[0];

    if(current && current->key == key)
    {
        for (int i = 0; i < current_level; ++i)
        {
            if(update[i]->forward[i] != current)
            {
                break;
            }
            update[i]->forward[i] = current->forward[i];
        }
        // 更新backward指针
        for (int i = 0; i < current->backward.size() && i < current_level; ++i)
        {
            if(current->forward[i])
            {
                current->forward[i]->SetBackward(i, update[i]);
            }
        }

        size_bytes_ -= key.size() + current->value.size() + sizeof(uint64_t);
        // 如果是最高层的节点
        while(current_level > 1 && head_->forward[current_level - 1] == nullptr)
        {
            --current_level;
        }
    }
}

SkipListIterator SkipList::get(const std::string &key, uint64_t tranc_id)
{
    auto current = head_;
    for (int i = current_level - 1; i >= 0; --i)
    {
        while(current->forward[i] && current->forward[i]->key < key)
        {
            current = current->forward[i];
        }
    }

    current = current->forward[0];
    if(!current)
    {
        return SkipListIterator{nullptr};
    }

    if(tranc_id == 0)
    {
        // tranc_id == 0 表示没有开启事务功能, 直接返回最新的记录
        if(current && current->key == key)
        {
            return SkipListIterator(current);
        }
    }
    else
    {
        while(current && current->key == key)
        {
            // 只返回小于等于事务id的记录 且最接近事务id
            if(tranc_id != 0)
            {
                if(current->tranc_id <= tranc_id)
                {
                    return SkipListIterator{current};
                }
                current = current->forward[0]; 
            }
            else
            {
                return SkipListIterator{current};
            }
        }
    }
    return SkipListIterator{nullptr};
}

SkipListIterator SkipList::begin()
{
    return SkipListIterator{head_->forward[0]};
}
SkipListIterator SkipList::end()
{
    return SkipListIterator{nullptr};
}

void SkipList::clear()
{
    head_ = std::make_shared<SkipListNode>("", "", max_level_, 0);
}
std::vector<std::tuple<std::string, std::string, uint64_t>> SkipList::flush()
{
    std::vector<std::tuple<std::string, std::string, uint64_t>> result;
    auto current = head_->forward[0];
    while(current)
    {
        result.emplace_back(current->key, current->value, current->tranc_id);
        current = current->forward[0];
    }
    return result;
}

std::optional<std::pair<SkipListIterator, SkipListIterator>>    
SkipList::iters_monotony_predicate(std::function<int(const std::string &)> predicate)
{
    auto current = head_;
    SkipListIterator begin_iter{nullptr};
    SkipListIterator end_iter{nullptr};

    bool found = false;
    // 从最高层开始查找可能的起始节点
    for (int i = current_level - 1; i >= 0; --i)
    {
        while(!found)
        {
            auto foreard_i = current->forward[i];
            if(foreard_i == nullptr)
            {
                break;// 本层已到末尾，切换到下一层
            }
            int direction  = predicate(foreard_i->key);
            if(direction == 0) 
            {
                // 找到候选节点，继续在本层向右确认是否有更右侧的候选节点
                current = foreard_i;
                found = true;
                break;
            }
            else if(direction > 0)
            {
                // 谓词指示需要继续向右查找
                current = foreard_i;
            }
            else if(direction  < 0)
            {
                // 本层后续节点不符合，切换到下一层
                break;
            }
        }
    }
    // 无法找到满足条件的第一个迭代器
    if(!found)
    {
        LOG_INFO("No value meeting the specified conditions was found\n");
        return std::nullopt;
    }

    auto current2 = current;
    for (int i = current->backward.size() - 1; i >= 0; --i)
    {
        while(true)
        {
            if(current->backward[i].lock() == nullptr ||
                        current->backward[i].lock() == head_)
            {
                break;
            }
            auto direction = predicate(current->backward[i].lock()->key);
            if(direction == 0)
            {
                // 前一个位置满足条件 继续判断
                current = current->backward[i].lock();
                continue;
            }
            else if(direction > 0)
            {
                // 前一个位置不满足谓词 需要尝试更小的步长(层级)
                break;
            }
            else
            {
                LOG_ERROR("iters_predicate: invalid direction\n");
                throw std::runtime_error("iters_predicate: invalid direction");
            }
        }
    }

    // 此时的current就是满足条件的第一个迭代器的位置
    begin_iter = SkipListIterator{current};

    for (int i = current2->forward.size() - 1; i >= 0; --i)
    {
        while(true)
        {
            if(current2->forward[i] == nullptr)
            {
                break;
            }
            auto direction = predicate(current2->forward[i]->key);
            if(direction == 0)
            {
                current2 = current2->forward[i];
                continue;
            }
            else if(direction < 0)
            {
                break;
            }
            else
            {
                LOG_ERROR("iters_predicate: invalid direction\n");
                throw std::runtime_error("iters_predicate: invalid direction");
            }
        }
    }

    // 找到右边界
    end_iter = SkipListIterator{current2};
    if(end_iter.is_valid())
    {
        // 转化为开区间
        ++end_iter;
    }
    else
    {
        end_iter = SkipListIterator{nullptr}; // 确保end为nullptr表示末尾
    }
    return std::make_optional<std::pair<SkipListIterator, SkipListIterator>>(begin_iter, end_iter);
}

SkipListIterator SkipList::begin_preffix(const std::string &prefix)
{
    auto current = head_;
    for (int i = current_level - 1; i >= 0; --i)
    {
        while(current->forward[i] && current->forward[i]->key < prefix)
        {
            current = current->forward[i];
        }
    }

    current = current->forward[0];
    if(current && current->key == prefix)
    {
        LOG_INFO("SkipList--begin_preffix('{}'): first match at '{}'", prefix, current->key);
    }
    return SkipListIterator{current};
}

SkipListIterator SkipList::end_preffix(const std::string &prefix)
{
    auto current = head_;
    // 从最高层开始查找
    for (int i = current_level - 1; i >= 0; --i) 
    {
        while (current->forward[i] && current->forward[i]->key < prefix) 
        {
            current = current->forward[i];
        }
    }

    // 移动到最底层
    current = current->forward[0];

    // 找到第一个键不以给定前缀开头的节点
    while (current && current->key.substr(0, prefix.size()) == prefix) 
    {
        current = current->forward[0];
    }

    if (current) 
    {
        LOG_INFO("SkipList--begin_preffix('{}'): end at '{}'", prefix, current->key);             
    } 
    else 
    {
        LOG_INFO("SkipList--begin_preffix('{}'): end at the skiplist end", prefix);                
    }

    // 返回当前节点的迭代器
    return SkipListIterator(current);
}


void SkipList::print_skiplist() 
{
    for (int level = 0; level < current_level; level++) 
    {
        std::cout << "Level " << level << ": ";
        auto current = head_->forward[level];
        while (current) 
        {
            std::cout << current->key;
            current = current->forward[level];
            if (current) 
            {
                std::cout << " -> ";
            }
        }
        std::cout << std::endl;
    }
    std::cout << std::endl;
}
