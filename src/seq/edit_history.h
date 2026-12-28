#pragma once

#include <cstddef>
#include <deque>

#include "pattern.h"

namespace deep303 {

// Bounded undo/redo history of pattern snapshots.
//
// Usage: call recordEdit() with the pattern as it was BEFORE each user edit.
// Undo restores the most recent snapshot and moves the replaced state onto the
// redo stack; redo reverses that. Recording a new edit clears the redo stack.
// Both stacks are capped at the configured capacity; when full, the oldest
// snapshot is discarded. Not intended for the audio thread (allocates).
class EditHistory {
public:
    static constexpr std::size_t kDefaultCapacity = 64;
    static constexpr std::size_t kMinCapacity = 1;
    static constexpr std::size_t kMaxCapacity = 256;

    explicit EditHistory(std::size_t capacity = kDefaultCapacity);

    // Changes the capacity (clamped to [kMinCapacity, kMaxCapacity]). Oldest
    // snapshots are discarded when the new limit is smaller than the current depth.
    void setCapacity(std::size_t capacity);
    std::size_t capacity() const noexcept;

    // Records the pre-edit state. Clears the redo stack.
    void recordEdit(const Pattern& beforeEdit);

    // Restores the previous state into current. The replaced state becomes
    // redoable. Returns false (and leaves current untouched) if nothing to undo.
    bool undo(Pattern& current);

    // Re-applies the most recently undone state into current. The replaced
    // state becomes undoable again. Returns false if nothing to redo.
    bool redo(Pattern& current);

    // Discards all snapshots on both stacks.
    void clear() noexcept;

    bool canUndo() const noexcept;
    bool canRedo() const noexcept;
    std::size_t undoDepth() const noexcept;
    std::size_t redoDepth() const noexcept;

private:
    static void trimFront(std::deque<Pattern>& stack, std::size_t limit);

    std::size_t capacity_;
    // Top of each stack is the back() element.
    std::deque<Pattern> undo_;
    std::deque<Pattern> redo_;
};

}  // namespace deep303
