#include <cstring>

#include "logger/internal_log.h"
#include "sst/sst.h"
#include "consts.h"

//**************************************** SST *******************************************

std::shared_ptr<SST> SST::open(size_t sst_id, FileObj file,
                               std::shared_ptr<BlockCache> cache)
{
    auto sst = std::make_shared<SST>();
    sst->sst_id_ = sst_id;
    sst->file_ = std::move(file);
    sst->block_cache_ = cache;

    size_t file_size = sst->file_.size();
    if(file_size < sizeof(uint32_t) * 2 + sizeof(uint64_t) * 2)
    {
        LOG_ERROR("File size is too small\n")
        throw std::runtime_error("File size is too small");
    }

    // 0 max and min tranc_id
    std::vector<uint8_t> min_tranc_id = 
            sst->file_.read_to_slice(file_size - sizeof(uint64_t), sizeof(uint64_t));
    memcpy(&sst->min_tranc_id_, min_tranc_id.data(), sizeof(uint64_t));

    std::vector<uint8_t> max_tranc_id = 
            sst->file_.read_to_slice(file_size - sizeof(uint64_t) * 2, sizeof(uint64_t));
    memcpy(&sst->max_tranc_id_, max_tranc_id.data(), sizeof(uint64_t));

    // 1 block_meta offset, bloom_filter offset
    std::vector<uint8_t> bloom_offset_bytes = sst->file_.read_to_slice(
        file_size - sizeof(uint64_t) * 2 - sizeof(uint32_t), sizeof(uint32_t));
    memcpy(&sst->bloom_offset_, bloom_offset_bytes.data(), sizeof(uint32_t));

    std::vector<uint8_t> meta_offset_bytes  = sst->file_.read_to_slice(
        file_size - sizeof(uint64_t) * 2 - sizeof(uint32_t) * 2, sizeof(uint32_t));
    memcpy(&sst->meta_block_offset_, meta_offset_bytes.data(), sizeof(uint32_t));
    
    // 2 bloom_offset + 2 * uint32_t + 2 * uint64_t 应该小于文件的大小 表示存在布隆过滤器 
    if (sst->bloom_offset_ + 2 * sizeof(uint32_t) + 2 * sizeof(uint64_t) < file_size)     
    {
        uint32_t bloom_size = file_size - sizeof(uint64_t) * 2 
                            - sizeof(uint32_t) * 2  - sst->bloom_offset_;
        auto bloom_bytes = sst->file_.read_to_slice(sst->bloom_offset_, bloom_size);

        auto bloom = BloomFilter::decode(bloom_bytes);
        sst->bloom_filter_ = std::make_shared<BloomFilter>(std::move(bloom));
    }

    // 3 block meta data
    uint32_t meta_data_size = sst->bloom_offset_ - sst->meta_block_offset_;
    std::vector<uint8_t> meta_bytes = sst->file_.read_to_slice(
                            sst->meta_block_offset_, meta_data_size);
    sst->meta_entries_ = BlockMeta::decode_meta_from_slice(meta_bytes);

    // 4 set this sst first key last key
    if(!sst->meta_entries_.empty())
    {
        sst->first_key_ = sst->meta_entries_.front().first_key_;
        sst->last_key_ = sst->meta_entries_.back().last_key_;
    }

    return sst;
}

std::shared_ptr<Block> SST::read_block(size_t block_idx)
{
    if(block_idx >= meta_entries_.size())
    {
        LOG_ERROR("Block index out of range\n");
        throw std::out_of_range("Block index out of range");
    }
    
    // 1 search int cache
    if(block_cache_ != nullptr)
    {
        auto cache_ptr = block_cache_->get(sst_id_, block_idx);
        if(cache_ptr)
        {
            return cache_ptr;
        }
    }
    else
    {
        LOG_ERROR("Block cache not set\n");
        throw std::runtime_error("Block cache not set");
    }

    // 2 search int sst
    const auto &meta = meta_entries_[block_idx];
    size_t block_size;
    
    if(block_idx == meta_entries_.size() - 1)
    {
        block_size = meta_block_offset_ - meta.offset_;
    }
    else
    {
        block_size = meta_entries_[block_idx + 1].offset_ - meta.offset_;
    }

    std::vector<uint8_t> block_data = file_.read_to_slice(meta.offset_, block_size);
    std::shared_ptr<Block> block = Block::decode(block_data, true);

    if(block_cache_)
    {
        block_cache_->put(sst_id_, block_idx, block);
    }
    else
    {
        LOG_ERROR("Cache is nullptr\n");
        throw std::runtime_error("Cache is nullptr");
    }

    return block;
}

size_t SST::find_block_idx(const std::string &key)
{
    // bloom  filter judge
    if (bloom_filter_ != nullptr && !bloom_filter_->possibly_contains(key)) 
    {
        return -1;
    }

    // binary research
    int left = 0;
    int right = meta_entries_.size() - 1;

    while(left <= right)
    {
        size_t mid = left + (right - left) / 2;
        const auto& mid_meta = meta_entries_[mid];
        if(key >= mid_meta.first_key_ && key <= mid_meta.last_key_)
        {
            return mid;
        }
        else if(key < mid_meta.first_key_)
        {
            right = mid - 1;
        }
        else
        {
            left = mid + 1;
        }
    }

    return -1;
}

size_t SST::num_blocks() const
{
    return meta_entries_.size();
}

std::string SST::get_first_key()
{
    return first_key_;
}

std::string SST::get_last_key()
{
    return last_key_;
}

size_t SST::sst_size() const
{
    return file_.size();
}

size_t SST::get_sst_id() const
{
    return sst_id_;
}

std::pair<uint64_t, uint64_t> SST::get_tranc_id_range() const
{
    return std::make_pair(min_tranc_id_, max_tranc_id_);
}

void SST::del_sst()
{
    file_.del_file();
}

SstIterator SST::get(const std::string &key, uint64_t tranc_id)
{
    if(key < first_key_ || key > last_key_)
    {
        return this->end(tranc_id);
    }
    // 在布隆过滤器判断key是否存在
    if (bloom_filter_ != nullptr && !bloom_filter_->possibly_contains(key)) 
    {
        return this->end(tranc_id);
    }
    
    return SstIterator(shared_from_this(), key, tranc_id);
}

SstIterator SST::begin(uint64_t tranc_id)
{
    return SstIterator(shared_from_this(), tranc_id);
}

SstIterator SST::end(uint64_t tranc_id)
{
    auto temp_sst_iter = SstIterator(shared_from_this(), tranc_id);
    temp_sst_iter.sst_ = nullptr;
    temp_sst_iter.block_iter_ptr_ = nullptr;
    temp_sst_iter.block_idx_ = -1;
    temp_sst_iter.cache_value_ = std::nullopt;
    return temp_sst_iter;
}

//******************************* SSTBuilder ************************************

SSTBuilder::SSTBuilder(size_t block_size, bool with_bloom)
            : block_size_(block_size), block_(block_size)
{
    if(with_bloom)
    {
        this->bloom_filter_ 
        = std::make_shared<BloomFilter>(BLOOM_FILTER_EXPECTED_SIZE,
                                        BLOOM_FILTER_EXPECTED_ERROR_RATE);
    }

    meta_entries_.clear();
    data_.clear();
    first_key_.clear();
    last_key_.clear();
}

void SSTBuilder::add(const std::string& key, const std::string& value, uint64_t tranc_id)
{
    if(first_key_.empty())
    {
        first_key_ = key;
    }

    // 在布隆过滤器中添加key
    if (bloom_filter_ != nullptr) 
    {
        bloom_filter_->add(key);
    }

    max_tranc_id_ = std::max(max_tranc_id_, tranc_id);
    min_tranc_id_ = std::min(min_tranc_id_, tranc_id);

    // same key must be write in one block
    bool force_write = key == last_key_;
    if (block_.add_entry(key, value, tranc_id, force_write))
    {
        last_key_ = key;
        return;
    }

    finish_block();
    block_.add_entry(key, value, tranc_id, force_write);
    first_key_ = key;
    last_key_ = key;
}

size_t SSTBuilder::estimated_size() const
{
    return data_.size();
}

void SSTBuilder::finish_block()
{
    auto old_block = std::move(this->block_);
    std::vector<uint8_t> encoded_block = old_block.encode();

    auto offset = data_.size();
    meta_entries_.emplace_back(offset, first_key_, last_key_);

    // hash 校验
    auto block_hash = static_cast<uint32_t>(std::hash<std::string_view>{}(
        std::string_view(reinterpret_cast<const char *>(encoded_block.data()),
                       encoded_block.size()))
    );

    // sizeof(uint32_t) hash space
    data_.reserve(data_.size() + encoded_block.size() + sizeof(uint32_t));

    data_.insert(data_.end(), encoded_block.begin(), encoded_block.end());
    data_.resize(data_.size() + sizeof(uint32_t));

    memcpy(data_.data() + data_.size() - sizeof(uint32_t), &block_hash, sizeof(uint32_t));
}

std::shared_ptr<SST> SSTBuilder::build(size_t sst_id, const std::string &path,
                                                std::shared_ptr<BlockCache> block_cache)
{
/*                           /------meta section-----\
    -------------------------------------------------------------------------------------------
    |block0|hash|block1|hash|num_meta| meta data |hash| bloom |offset1|offset2|max_tid|min_tid|
    -------------------------------------------------------------------------------------------
*/
    if(!block_.is_empty())
    {
        finish_block();
    }

    if(meta_entries_.size() == 0)
    {
        LOG_ERROR("No data to build SST\n");
        throw std::runtime_error("No data to build SST");
    }

    // 编码元数据数组
    std::vector<uint8_t> meta_block;
    BlockMeta::encode_meta_to_slice(meta_entries_, meta_block);

    // 元数据的偏移位置
    uint32_t meta_data_offset = data_.size();
    
    // 构建文件内容
    // 1 写入数据块
    std::vector<uint8_t> file_content = std::move(data_);
    
    // 2 写入元数据块
    file_content.insert(file_content.end(), meta_block.begin(), meta_block.end());

    // 3. 写入布隆过滤器
    uint32_t bloom_offset = file_content.size();
    if (this->bloom_filter_ != nullptr) 
    {
        auto bf_data = bloom_filter_->encode();
        file_content.insert(file_content.end(), bf_data.begin(), bf_data.end());
    }

    file_content.resize(file_content.size() + sizeof(uint32_t) * 2 + sizeof(uint64_t) * 2);
    
    // 4 元数据的offset1
    memcpy(file_content.data() + file_content.size() - sizeof(uint32_t) * 2 - sizeof(uint64_t) * 2, 
           &meta_data_offset, sizeof(uint32_t));
    
    // 5 bloom的offset 
    memcpy(file_content.data() + file_content.size() - sizeof(uint32_t) - sizeof(uint64_t) * 2, 
           &bloom_offset, sizeof(uint32_t));
    
    // 6 max_id min_id
    memcpy(file_content.data() + file_content.size() - sizeof(uint64_t) * 2, 
           &max_tranc_id_, sizeof(uint64_t));
    memcpy(file_content.data() + file_content.size() - sizeof(uint64_t), 
           &min_tranc_id_, sizeof(uint64_t));

    FileObj file = FileObj::create_and_write(path, file_content);

    auto sst_ptr = std::make_shared<SST>();

    sst_ptr->sst_id_ = sst_id;
    sst_ptr->file_ = std::move(file);
    sst_ptr->first_key_ = meta_entries_.front().first_key_;
    sst_ptr->last_key_ = meta_entries_.back().last_key_;
    sst_ptr->meta_entries_ = std::move(meta_entries_);
    sst_ptr->bloom_filter_ = this->bloom_filter_;
    sst_ptr->bloom_offset_ = bloom_offset;
    sst_ptr->meta_block_offset_ = meta_data_offset;
    sst_ptr->block_cache_ = block_cache;
    sst_ptr->max_tranc_id_ = max_tranc_id_;
    sst_ptr->min_tranc_id_ = min_tranc_id_;

    return sst_ptr;
}