#pragma once

#include <string>
#include <vector>
#include <memory>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <shared_mutex>
#include <tuple>
#include <utility>
#include <random>
#include <optional>

#include "iterator/iterator.h"

struct SkipListNode 
{
    std::string key;
    std::string value;
    uint64_t tranc_id;                                  // 事务id
    std::vector<std::shared_ptr<SkipListNode>> forward; // 前向指针
    std::vector<std::weak_ptr<SkipListNode>> backward;
    
    SkipListNode(const std::string& k, const std::string& v, int level, uint64_t id)
        : key(k), value(v), tranc_id(id), forward(level, nullptr), 
        backward(level, std::weak_ptr<SkipListNode>()) {}
    
    void SetBackward(int level, std::shared_ptr<SkipListNode> node)
    {
        backward[level] = node;
    }

    bool operator < (const SkipListNode& other) const
    {
        if(key == other.key)
        {
            return tranc_id > other.tranc_id;
        }
        return key < other.key;
    }

    bool operator > (const SkipListNode& other) const
    {
        if(key == other.key)
        {
            return tranc_id < other.tranc_id;
        }
        return key > other.key; 
    }
    
    bool operator == (const SkipListNode& other) const
    {
        return key == other.key && value == other.value 
                            && tranc_id == other.tranc_id;
    }

    bool operator != (const SkipListNode& other)
    {
        return !(*this == other);
    }
};

// skiplist iterator
class SkipListIterator : public BaseIterator
{
public:
    SkipListIterator(std::shared_ptr<SkipListNode> ptr);

    BaseIterator &operator++() override;
    bool operator==(const BaseIterator &other) const override;
    bool operator!=(const BaseIterator &other) const override;
    value_type operator*() const override;
    IteratorType get_type() const override;

    bool is_end() const override;
    bool is_valid() const override;
    uint64_t get_tranc_id() const override;

    std::string get_key() const;
    std::string get_value() const;
    
private:
    std::shared_ptr<SkipListNode> current;
    std::shared_ptr<std::shared_mutex> shared_mutex_ptr; // 不可拷贝
};

class SkipList 
{
public:
    SkipList(int levev = 16);
    ~SkipList();

    SkipList(const SkipList &) = delete;
    SkipList &operator=(const SkipList &) = delete;

    void put(const std::string &key, const std::string &value, uint64_t id);
    void remove(const std::string& key);
    SkipListIterator get(const std::string &key, uint64_t id);
    void clear();
    
    SkipListIterator begin();
    SkipListIterator end();

    SkipListIterator begin_preffix(const std::string &prefix);
    SkipListIterator end_preffix(const std::string &prefix);

    // 返回的是第一个满足谓词的位置, 和最后一个满足谓词位置的下一个位置 左闭右开
    std::optional<std::pair<SkipListIterator, SkipListIterator>>    
    iters_monotony_predicate(std::function<int(const std::string &)> predicate);

    size_t get_size() const { return size_bytes_; }
    // 将跳表flush成 vector<tuple<key, value, tranx_id>> 
    std::vector<std::tuple<std::string, std::string, uint64_t>> flush();
    void print_skiplist();

private:
    int randomLevel_();

private:
    std::shared_ptr<SkipListNode> head_;            // 跳表头结点
    int max_level_;                                 // 最大层数
    int current_level;                              // 当前层数
    size_t size_bytes_;                             // 存入的总字节数 key value tranc_id的字节数 
    std::random_device rd_;
    std::uniform_int_distribution<> dis_01_;
    std::uniform_int_distribution<> dis_level_;
    std::mt19937 gen_;
};
