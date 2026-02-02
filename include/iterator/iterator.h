#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <queue>
#include <string>
#include <sys/types.h>
#include <utility>
#include <vector>

enum class IteratorType
{
    kSkipListIterator,
    kBlockIterator,
    kSSTIterator,
    kHeapIterator,
    kTwoMergeIterator,
    kConcactIterator,
};

class BaseIterator
{
public:
    using value_type = std::pair<std::string, std::string>;
    using reference = value_type &;
    using pointer = value_type *;

    virtual BaseIterator &operator++() = 0;
    virtual bool operator==(const BaseIterator &other) const = 0;
    virtual bool operator!=(const BaseIterator &other) const = 0;
    virtual value_type operator*() const = 0;
    virtual IteratorType get_type() const = 0;
    virtual bool is_end() const = 0;
    virtual bool is_valid() const = 0;
    virtual uint64_t get_tranc_id() const = 0;
};

struct SearchItem 
{
    std::string key;
    std::string value;  
    uint64_t tranc_id; 
    int idx;            // cur_table的idx = 0，然后frozen中的依次是 1 2 3 ...
    int level;          // 在memtable中的表的level都是0

    SearchItem() = default;
    SearchItem(const std::string &k, const std::string &v, int i, int l, uint64_t id)
              : key(k), value(v), tranc_id(id), idx(i), level(l) { }
};

bool operator<(const SearchItem &lhs, const SearchItem &rhs);
bool operator>(const SearchItem &lhs, const SearchItem &rhs);
bool operator==(const SearchItem &lhs, const SearchItem &rhs);

class HeapIterator : public BaseIterator
{
    friend class SstIterator;

public:
    // value_type = pair<key, int> 
    using value_type = std::pair<std::string, std::string>;
    using pointer = value_type *;
    using reference = value_type &;

    HeapIterator() = default;
    HeapIterator(const std::vector<SearchItem>& item_vec, uint64_t tranc_id);
    
    bool operator==(const BaseIterator &other) const override;
    bool operator!=(const BaseIterator &other) const override;
    BaseIterator &operator++() override;
    value_type operator*() const override;

    pointer operator->() const;
    IteratorType get_type() const override;
    uint64_t get_tranc_id() const override;

    bool is_end() const override;
    bool is_valid() const override;
    
    ~HeapIterator() = default;

private:
    bool top_value_legal() const;
    void update_current() const;
    void skip_by_tranc_id();

private:
    // 小顶堆，key 越小 tranc_id 越大 idx越小 -> 在堆顶
    std::priority_queue<SearchItem, std::vector<SearchItem>, 
                        std::greater<SearchItem>> items_;
    mutable std::shared_ptr<value_type> current_;
    uint64_t tranc_id_;
};
