#include "engine/engine.h"
#include "consts.h"
#include "logger/internal_log.h"

#include <iomanip>
#include <sstream>

LSMEngine::LSMEngine(const std::string& path) : data_dir_(path)
{
    block_cache_ = std::make_shared<BlockCache>(LSM_BLOCK_CACHE_CAPACITY, 
                                                LSM_BLOCK_CACHE_K);
    if(!std::filesystem::exists(path))
    {
        std::filesystem::create_directories(path);
    }
    else
    {
        for(auto& entry : std::filesystem::directory_iterator(path))
        {
            if(!entry.is_regular_file())
            {
                continue;
            }

            std::string file_name = entry.path().filename().string();
            if(file_name.substr(0, 4) != "sst_")
            {
                continue;
            }

            auto sst_id_str = file_name.substr(4, file_name.size() - 4);
            if(sst_id_str.empty())
            {
                continue;
            }
            auto sst_id = std::stoi(sst_id_str);

            std::unique_lock<std::shared_mutex> locker(ssts_mutex_);
            // test_data/sst_0000
            std::string sst_path = get_sst_path(sst_id);
            auto sst = SST::open(sst_id, FileObj::open(sst_path, false), block_cache_);
            ssts_[sst_id] = sst;

            level_sst_ids_[0].push_back(sst_id);
        }
        std::sort(level_sst_ids_[0].begin(), level_sst_ids_[0].end());
        std::reverse(level_sst_ids_[0].begin(), level_sst_ids_[0].end());
    }
}

LSMEngine::~LSMEngine()
{
    while(memtable_.get_total_size() > 0)
    {
        flush();
    }
}

void LSMEngine::put(const std::string &key, const std::string &value, uint64_t tranc_id)
{
    memtable_.put(key, value, tranc_id);
    
    if(memtable_.get_total_size() >= LSM_TOL_MEM_SIZE_LIMIT)
    {
        flush();
    }
}

void LSMEngine::put_batch(const std::vector<std::pair<std::string, std::string>> &kvs, 
                                                    uint64_t tranc_id)
{
    memtable_.put_batch(kvs, tranc_id);
    
    if(memtable_.get_total_size() >= LSM_TOL_MEM_SIZE_LIMIT)
    {
        flush();
    }
}

std::optional<std::pair<std::string, uint64_t>> 
LSMEngine::get(const std::string &key, uint64_t tranc_id)
{
    // 1 find in memtable
    SkipListIterator iter = memtable_.get(key, tranc_id);
    if(iter.is_valid())
    {
        if(iter.get_value().size() > 0)
        {
            return std::make_pair(iter.get_value(), iter.get_tranc_id());
        }
        else
        {
            return std::nullopt;
        }
    }

    // 2 find in sst L0
    std::shared_lock<std::shared_mutex> rlocker(ssts_mutex_);
    return sst_get_(key, tranc_id);
}

std::optional<std::pair<std::string, uint64_t>>
LSMEngine::sst_get_(const std::string &key, uint64_t tranc_id)
{
    std::shared_lock<std::shared_mutex> rlocker(ssts_mutex_);
    for(auto &sst_id : level_sst_ids_[0])
    {
        std::shared_ptr<SST> sst = ssts_[sst_id];
        SstIterator res = sst->get(key, tranc_id);
        if(res != sst->end(tranc_id))
        {
            if(res->second.size() > 0)
            {
                return std::make_pair(res->second, res.get_tranc_id());
            }
            else
            {
                // 删除标记
                return std::nullopt;
            }
        }
    }

    return std::nullopt;
}

void LSMEngine::remove(const std::string &key, uint64_t tranc_id)
{
    memtable_.remove(key, tranc_id);
    if(memtable_.get_total_size() >= LSM_TOL_MEM_SIZE_LIMIT)
    {
        flush();
    }
}

void LSMEngine::remove_batch(const std::vector<std::string> &keys, uint64_t tranc_id)
{
    memtable_.remove_batch(keys, tranc_id);
    if(memtable_.get_total_size() >= LSM_TOL_MEM_SIZE_LIMIT)
    {
        flush();
    }
}

std::string LSMEngine::get_sst_path(size_t sst_id)
{
    // sst的文件格式: data_dir/sst_<ssd_id> 暂定我们的<ssd_id>为4位
    std::stringstream ss;
    ss << data_dir_ << "/sst_" << std::setfill('0') << std::setw(4) << sst_id;
    return ss.str();
}

void LSMEngine::flush()
{
    if(memtable_.get_total_size()  == 0)
    {
        LOG_INFO("memtable is empty\n");
        return;
    }

    // if (level_sst_ids.find(0) != level_sst_ids.end() &&
    //     level_sst_ids[0].size() > LSM_SST_LEVEL_RATIO) 
    // {
    //     // 说明已经存在了level0的sst
    //     full_compact(0);
    // }

    // 1 创建一个新的sst_id
    size_t new_sst_id = level_sst_ids_[0].empty() ? 0 : level_sst_ids_[0].front() + 1;
    // 可能有多个线程同时进行了Flush, 存在并发安全问题

    // 2 构建 SST
    SSTBuilder builder(LSM_BLOCK_MEM_SIZE_LIMIT, true);

    // 3 将memtable中最旧的一个table写入sst
    auto path = get_sst_path(new_sst_id); // test_data/sst_0000
    auto new_sst = memtable_.flush_last(builder, path, new_sst_id, block_cache_);

    // 4 更新内存索引
    ssts_[new_sst_id] = new_sst;

    // 5 更新id
    level_sst_ids_[0].push_front(new_sst_id);
}

void LSMEngine::full_compact(size_t src_level)
{

}

// LSMEngine::full_l0_l1_compact(const std::vector<size_t> &l0_ids,
//                               const std::vector<size_t> &l1_ids)
// {
// }


// std::vector<std::shared_ptr<SST>>
// LSMEngine::full_lx_ly_compact(const std::vector<size_t> &lx_ids,
//                               const std::vector<size_t> &ly_ids,
//                               size_t y_level)


// std::vector<std::shared_ptr<SST>>
// LSMEngine::gen_ssts_from_iter(BaseIterator &iter, size_t target_sst_size,
//                               size_t target_sst_level) 

size_t LSMEngine::get_sst_size(const size_t &level)
{
    size_t sst_size = LSM_PER_MEM_SIZE_LIMIT;
    for (int i = 1; i < level; ++i)
    {
        sst_size *= LSM_SST_LEVEL_RATIO;
    }
    return sst_size;
}


void LSMEngine::clear()
{
    memtable_.clear();
    level_sst_ids_.clear();
    ssts_.clear();
    try
    {
        for (const auto &entry : std::filesystem::directory_iterator(data_dir_)) 
        {
            if (!entry.is_regular_file()) 
            {
                continue;
            }
            std::filesystem::remove(entry.path());
            LOG_INFO("LSMEngine--clear file {} successfully.\n", entry.path().string());           
        }
    }
    catch(const std::exception& e)
    {
        LOG_ERROR("Error clearing directory: {}\n", e.what());
    }
}

void LSMEngine::flush_all()
{

}

std::optional<std::pair<TwoMergeIterator, TwoMergeIterator>>
LSMEngine::lsm_iters_monotony_predicate(uint64_t tranc_id, 
                std::function<int(const std::string &)> predicate)
{
    // 先从内存中查询
    auto mem_heapIter_monotony = memtable_.iters_monotony_predicate(tranc_id, predicate);

    // 再查sst中的
    std::vector<SearchItem> item_vec;
    for(auto& [sst_idx, sst] : ssts_)
    {
        auto sst_iter_monotony = sst_iters_monotony_predicate(sst, tranc_id, predicate);
        if(!sst_iter_monotony.has_value())
        {
            continue;
        }
        auto [it_begin, it_end] = sst_iter_monotony.value();
        for (; it_begin != it_end && it_begin.is_valid(); ++it_begin)
        {
            if(tranc_id != 0 && tranc_id < it_begin.get_tranc_id())
            {
                continue;
            }
            item_vec.emplace_back(it_begin->first, it_begin->second, 
                                    -sst_idx, 0, tranc_id);
        }
    }

    std::shared_ptr<HeapIterator> l0_iter_ptr = std::make_shared<HeapIterator>(item_vec, tranc_id);

    if(!mem_heapIter_monotony.has_value() && item_vec.empty())
    {
        return std::nullopt;
    }
    if(mem_heapIter_monotony.has_value())
    {
        // mem_start 是HeapIterator
        auto [mem_start, mem_end] = mem_heapIter_monotony.value();
        std::shared_ptr<HeapIterator> mem_start_ptr = std::make_shared<HeapIterator>();
        *mem_start_ptr = mem_start;
        auto start = TwoMergeIterator(mem_start_ptr, l0_iter_ptr, tranc_id);
        auto end = TwoMergeIterator{tranc_id};

        return std::make_pair(start, end);
    }
    else
    {
        auto start = TwoMergeIterator(std::make_shared<HeapIterator>(), 
                                        l0_iter_ptr, tranc_id);
        auto end = TwoMergeIterator{tranc_id};
        return std::make_pair(start, end);
    }
}
