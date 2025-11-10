#pragma once

#include "block/block_iterator.h"

#include <cstddef>
#include <cstdint>
#include <list>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>

struct CacheItem 
{
    int sst_id;
    int block_id;
    std::shared_ptr<Block> bock_sharedptr;
    uint64_t access_count;
};

struct pair_hash
{
    template <typename T1, typename T2>
    std::size_t operator ()(const std::pair<T1, T2>& p) const
    {
        auto h1 = std::hash<T1>{}(p.first);
        auto h2 = std::hash<T2>{}(p.second);
        return h1 ^ h2;
    }
};

struct pair_equal
{
    template <typename T1, typename T2>
    bool operator ()(const std::pair<T1, T2>& lhs,
                        const std::pair<T1, T2>& rhs) const
    {
        return lhs.first == rhs.first 
                && lhs.second == rhs.second;
    }
};

// 内部存的是 sst_id, block_id, shared_ptr<Block>
class BlockCache 
{
public:
    BlockCache (size_t capa, size_t k);
    ~BlockCache ();

    std::shared_ptr<Block> get(int sst_id, int block_id);
    void put(int sst_id, int block_id, std::shared_ptr<Block> block);
    void update_access_count(std::list<CacheItem>::iterator iter);
    double hit_rate();

private:
    std::list<CacheItem> cache_list_greater_k;
    std::list<CacheItem> cache_list_less_k;

    std::unordered_map<std::pair<int, int>, std::list<CacheItem>::iterator, 
                                         pair_hash, pair_equal> cache_map_;

    size_t capacity_;
    size_t k_;
    mutable std::mutex mutex_;
    mutable size_t total_requests = 0;
    mutable size_t hits_requests = 0;
};