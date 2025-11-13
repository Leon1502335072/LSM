#pragma once
#include "sst_iterator.h"
#include <cstddef>
#include <memory>
#include <vector>


class ConcatIterator : public BaseIterator
{
public:
    ConcatIterator(std::vector<std::shared_ptr<SST>> ssts, uint64_t tranc_id);
    
    BaseIterator &operator++() override;
    bool operator==(const BaseIterator &other) const override;
    bool operator!=(const BaseIterator &other) const override;
    value_type operator*() const override;
    IteratorType get_type() const override;
    bool is_end() const override;
    bool is_valid() const override;
    uint64_t get_tranc_id() const override;


private:
    SstIterator cur_iter_;
    size_t cur_idx_;
    std::vector<std::shared_ptr<SST>> ssts_;
    uint64_t max_tranc_id_;
};
