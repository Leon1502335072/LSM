#include "iterator/iterator.h"
#include <cstdint>
#include <memory>
#include <sys/types.h>


class TwoMergeIterator : public BaseIterator
{
public:
    TwoMergeIterator(uint64_t tranc_id);
    TwoMergeIterator(std::shared_ptr<BaseIterator> a, 
                     std::shared_ptr<BaseIterator> b,
                     uint64_t tranc_id);
    ~TwoMergeIterator() = default;

    bool choose_it_a();
    void skip_it_b();

    pointer operator->();

    BaseIterator &operator++() override;
    bool operator==(const BaseIterator &other) const override;
    bool operator!=(const BaseIterator &other) const override;
    value_type operator*() const override;
    IteratorType get_type() const override;
    bool is_end() const override;
    bool is_valid() const override;
    uint64_t get_tranc_id() const override;


private:
    void update_current() const;

private:
    std::shared_ptr<BaseIterator> it_a_;    // example: memtable iterator (Heapiterator)
    std::shared_ptr<BaseIterator> it_b_;    // example: sst iterator (SstIterator)
    bool choose_a_ = false;
    mutable std::shared_ptr<value_type> current_;
    uint64_t max_tranc_id_;
};
