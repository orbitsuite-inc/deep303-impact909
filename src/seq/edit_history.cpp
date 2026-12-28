#include "edit_history.h"

#include <algorithm>
#include <cstddef>
#include <deque>
#include <utility>

#include "pattern.h"

namespace deep303 {

EditHistory::EditHistory(std::size_t capacity)
    : capacity_(std::clamp(capacity, kMinCapacity, kMaxCapacity))
    , undo_()
    , redo_() {
}

void EditHistory::setCapacity(std::size_t capacity) {
    capacity_ = std::clamp(capacity, kMinCapacity, kMaxCapacity);
    trimFront(undo_, capacity_);
    trimFront(redo_, capacity_);
}

std::size_t EditHistory::capacity() const noexcept {
    return capacity_;
}

void EditHistory::recordEdit(const Pattern& beforeEdit) {
    redo_.clear();
    undo_.push_back(beforeEdit);
    trimFront(undo_, capacity_);
}

bool EditHistory::undo(Pattern& current) {
    if (undo_.empty()) {
        return false;
    }
    redo_.push_back(current);
    trimFront(redo_, capacity_);
    current = undo_.back();
    undo_.pop_back();
    return true;
}

bool EditHistory::redo(Pattern& current) {
    if (redo_.empty()) {
        return false;
    }
    undo_.push_back(current);
    trimFront(undo_, capacity_);
    current = redo_.back();
    redo_.pop_back();
    return true;
}

void EditHistory::clear() noexcept {
    undo_.clear();
    redo_.clear();
}

bool EditHistory::canUndo() const noexcept {
    return !undo_.empty();
}

bool EditHistory::canRedo() const noexcept {
    return !redo_.empty();
}

std::size_t EditHistory::undoDepth() const noexcept {
    return undo_.size();
}

std::size_t EditHistory::redoDepth() const noexcept {
    return redo_.size();
}

void EditHistory::trimFront(std::deque<Pattern>& stack, std::size_t limit) {
    while (stack.size() > limit) {
        stack.pop_front();
    }
}

}  // namespace deep303
