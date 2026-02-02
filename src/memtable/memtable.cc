#include "memtable/memtable.h"

MemTable::MemTable() 
    : current_table_(std::make_shared<SkipList>())
    , frozen_bytes_(0) { }

MemTable::~MemTable()
{
    clear();
}

void MemTable::put(const std::string &key, const std::string &value, uint64_t tranc_id)
{
    std::unique_lock<std::shared_mutex> locker(cur_mutex_);
    put_(key, value, tranc_id);
}

void MemTable::put_batch(const std::vector<std::pair<std::string, std::string>> &kvs, 
                                                                    uint64_t tranc_id)
{
    std::unique_lock<std::shared_mutex> locker(cur_mutex_);
    for (size_t i = 0; i < kvs.size(); ++i)
    {
        put_(kvs[i].first, kvs[i].second, tranc_id);
    }
}

void MemTable::remove(const std::string &key, uint64_t tranc_id)
{
    std::unique_lock<std::shared_mutex> locker(cur_mutex_);
    remove_(key, tranc_id);
}

void MemTable::remove_batch(const std::vector<std::string> &keys, uint64_t tranc_id)
{
    std::unique_lock<std::shared_mutex> locker(cur_mutex_);
    for(const auto& key : keys)
    {
        remove_(key, tranc_id);
    }
}

SkipListIterator MemTable::get_(const std::string &key, uint64_t tranc_id)
{
    SkipListIterator res = cur_get_(key, tranc_id);
    if(res.is_valid())
    {
        return res;
    }
    res = frozen_get_(key, tranc_id);
    if(res.is_valid())
    {
        return res;
    }
    return SkipListIterator{nullptr};
}

SkipListIterator MemTable::get(const std::string &key, uint64_t tranc_id)
{
    std::shared_lock<std::shared_mutex> locker1(cur_mutex_);
    std::shared_lock<std::shared_mutex> locker2(frozen_mutex_);
    
    return get_(key, tranc_id);
}

std::vector<SkipListIterator> MemTable::get_batch(const std::vector<std::string> &keys, uint64_t tranc_id)
{
    std::shared_lock<std::shared_mutex> locker1(cur_mutex_);
    std::shared_lock<std::shared_mutex> locker2(frozen_mutex_);

    std::vector<SkipListIterator> result;
    for(const auto& key : keys)
    {
        auto res1 = cur_get_(key, tranc_id);
        if(res1.is_valid())
        {
            result.push_back(res1);
            continue;
        }
        auto res2 = frozen_get_(key, tranc_id);
        result.push_back(res2);
    }

    return result;
}

size_t MemTable::get_cur_size()
{
    std::shared_lock<std::shared_mutex> locker(cur_mutex_);
    return current_table_->get_size();
}

size_t MemTable::get_frozen_size()
{
    std::shared_lock<std::shared_mutex> locker(frozen_mutex_);
    return frozen_bytes_;
}

size_t MemTable::get_total_size()
{
    return get_cur_size() + get_frozen_size();
}

void MemTable::frozen_cur_table()
{
    std::unique_lock<std::shared_mutex> locker1(cur_mutex_);
    std::unique_lock<std::shared_mutex> locker2(frozen_mutex_);
    frozen_cur_table_();
}

void MemTable::clear()
{
    std::unique_lock<std::shared_mutex> locker1(cur_mutex_);
    std::unique_lock<std::shared_mutex> locker2(frozen_mutex_);

    current_table_->clear();
    frozen_tables_.clear();
    frozen_bytes_ = 0;
}

void MemTable::put_(const std::string &key, const std::string &value, uint64_t tranc_id)
{
    current_table_->put(key, value, tranc_id);
}

void MemTable::remove_(const std::string &key, uint64_t tranc_id)
{
    current_table_->put(key, "", tranc_id);
}

SkipListIterator MemTable::cur_get_(const std::string &key, uint64_t tranc_id)
{
    auto result = current_table_->get(key, tranc_id);
    if(result.is_valid())
    {
        return result;
    }
    return SkipListIterator{nullptr};
}

SkipListIterator MemTable::frozen_get_(const std::string &key, uint64_t tranc_id)
{
    for(auto &table : frozen_tables_)
    {
        SkipListIterator res = table->get(key, tranc_id);
        if(res.is_valid())
        {
            return res;
        }
    }
    return SkipListIterator{nullptr};
}

void MemTable::frozen_cur_table_()
{
    frozen_bytes_ += current_table_->get_size();
    frozen_tables_.push_front(std::move(current_table_));
    // 创建新的临时表
    current_table_ = std::make_shared<SkipList>();
}

// 将frozen_tables中的最老的也就是list末尾的一个跳表刷到磁盘
std::shared_ptr<SST> MemTable::flush_last(SSTBuilder &builder, std::string &sst_path,
                                  size_t sst_id, std::shared_ptr<BlockCache> block_cache)
{
    std::unique_lock<std::shared_mutex> locker(frozen_mutex_);
    if (frozen_tables_.empty())
    {
        std::unique_lock<std::shared_mutex> locker2(cur_mutex_);
        if (current_table_->get_size() == 0)
        {
            return nullptr;
        }
        // 相当于冻结当前表
        frozen_tables_.push_front(current_table_);
        frozen_bytes_ += current_table_->get_size();
        current_table_ = std::make_shared<SkipList>();
    }

    std::shared_ptr<SkipList> frozen_tail_table = frozen_tables_.back();
    frozen_tables_.pop_back();
    frozen_bytes_ -= frozen_tail_table->get_size();

    // memtable 中的还都是跳表所以 -> flush : tuple => key, value, tranc_id 
    auto key_val_tid_tuple_vector = frozen_tail_table->flush();
    for(const auto& [k, v, tid] : key_val_tid_tuple_vector)
    {
        builder.add(k, v, tid);
    }
    
    /*                           /------meta section-----\
        -------------------------------------------------------------------------------------------
        |block0|hash|block1|hash|num_meta| meta data |hash| bloom |offset1|offset2|max_tid|min_tid|
        -------------------------------------------------------------------------------------------
    */
    // 构建完整的文件数据块并写入文件
    auto sst = builder.build(sst_id, sst_path , block_cache);
    return sst;
}

HeapIterator MemTable::begin(uint64_t tranc_id)
{
    std::shared_lock<std::shared_mutex> rlocker1(cur_mutex_);
    std::shared_lock<std::shared_mutex> rlocker2(frozen_mutex_);
    
    std::vector<SearchItem> item_vec;
    for (auto it = current_table_->begin(); it != current_table_->end(); ++it)
    {
        if(tranc_id !=0 && it.get_tranc_id() > tranc_id)
        {
            continue;
        }
        item_vec.emplace_back(it.get_key(), it.get_value(), 0, 0, it.get_tranc_id());
    }

    int table_idx = 1;
    for (auto ft = frozen_tables_.begin(); ft != frozen_tables_.end(); ++ft)
    {
        auto table = *ft;
        // for(auto it = current_table_->begin(); it != current_table_->end(); ++it) // !
        for(auto it = table->begin(); it != table->end(); ++it)
        {
            if(tranc_id !=0 && it.get_tranc_id() > tranc_id)
            {
                continue;
            }
            item_vec.emplace_back(it.get_key(), it.get_value(), 
                                    table_idx, 0, it.get_tranc_id());
        }
        ++table_idx;
    }
    return HeapIterator{item_vec, tranc_id};
}

HeapIterator MemTable::end()
{
    return HeapIterator{};
}

std::optional<std::pair<HeapIterator, HeapIterator>>
MemTable::iters_monotony_predicate(uint64_t tranc_id,
            std::function<int(const std::string &)> predicate)
{
    std::shared_lock<std::shared_mutex> locker1(cur_mutex_);
    std::shared_lock<std::shared_mutex> locker2(frozen_mutex_);

    std::vector<SearchItem> items_vec;
    // 在cur_table中找到符合谓词条件的放到items_vec中
    auto cur_result = current_table_->iters_monotony_predicate(predicate);
    if(cur_result.has_value())
    {
        auto [cur_begin, cur_end] = cur_result.value();
        for (auto iter = cur_begin; iter != cur_end; ++iter)
        {
            if(tranc_id != 0 && iter.get_tranc_id() > tranc_id)
            {
                continue;
            }
            items_vec.emplace_back(iter.get_key(), iter.get_value(), 0, 0,
                            iter.get_tranc_id());

        }
    }
    // 在frozen的集合中找到符合谓词条件的放到items_vec中
    int table_idx = 1;
    for (auto ft = frozen_tables_.begin(); ft != frozen_tables_.end(); ++ft) 
    {
        auto table = *ft;
        auto result = table->iters_monotony_predicate(predicate);
        if (result.has_value()) 
        {
            auto [begin, end] = result.value();
            for (auto iter = begin; iter != end; ++iter) 
            {
                if (tranc_id != 0 && iter.get_tranc_id() > tranc_id) 
                {
                    continue;
                }
                items_vec.emplace_back(iter.get_key(), iter.get_value(), table_idx, 0,
                                    iter.get_tranc_id());
            }
        }
        table_idx++;
    }

    if (items_vec.empty()) 
    {
        return std::nullopt;
    }
    // 用 items_vec创建 HeapIterator 并返回
    return std::make_pair(HeapIterator(items_vec, tranc_id), HeapIterator{});

}
