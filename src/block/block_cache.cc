#include "block/block_cache.h"
#include "logger/internal_log.h"


BlockCache::BlockCache (size_t capa, size_t k) 
                    : capacity_(capa), k_(k) { }

    
BlockCache::~BlockCache () { }

void BlockCache::put(int sst_id, int block_id, std::shared_ptr<Block> block)
{
    std::lock_guard<std::mutex> locker(mutex_);
    auto new_key = std::make_pair(sst_id, block_id);
    auto it = cache_map_.find(new_key);
    if(it != cache_map_.end())
    {
        it->second->bock_sharedptr = block;
        update_access_count(it->second);
    }
    else
    {
        if(cache_map_.size() >= capacity_)
        {
            if(!cache_list_less_k.empty())
            {
                auto del_key = std::make_pair(cache_list_less_k.back().sst_id, 
                                                cache_list_less_k.back().block_id);
                cache_map_.erase(del_key);
                cache_list_less_k.pop_back();
            }
            else
            {
                auto del_key = std::make_pair(cache_list_greater_k.back().sst_id, 
                                            cache_list_greater_k.back().block_id);
                cache_map_.erase(del_key);
                cache_list_greater_k.pop_back();
            }
        }
        CacheItem item{sst_id, block_id, block, 1};
        cache_list_less_k.push_front(item);
        cache_map_[new_key] = cache_list_less_k.begin();
    }
}

std::shared_ptr<Block> BlockCache::get(int sst_id, int block_id)
{
    std::lock_guard<std::mutex> locker(mutex_);
    ++total_requests;
    auto target_key = std::make_pair(sst_id, block_id);
    auto it = cache_map_.find(target_key);
    if(it == cache_map_.end())
    {
        return nullptr;
    }

    ++hits_requests;
    update_access_count(it->second);
    return it->second->bock_sharedptr;
}

void BlockCache::update_access_count(std::list<CacheItem>::iterator iter)
{
    ++iter->access_count;
    if(iter->access_count < k_)
    {
        cache_list_less_k.splice(cache_list_less_k.begin(), cache_list_less_k, iter);
    }
    else if(iter->access_count == k_)
    {
        auto item = *iter;
        cache_list_less_k.erase(iter);
        cache_list_greater_k.push_front(item);
        cache_map_[std::make_pair(item.sst_id, item.block_id)] = cache_list_greater_k.begin();
    }
    else if(iter->access_count > k_)
    {
        cache_list_greater_k.splice(cache_list_greater_k.begin(), cache_list_greater_k, iter);
    }
}

double BlockCache::hit_rate()
{
    std::lock_guard<std::mutex> locker(mutex_);
    return total_requests == 0 ? 0.0 : static_cast<double>(hits_requests) / total_requests;
}
