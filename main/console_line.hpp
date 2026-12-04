#pragma once

#include <cstddef>

namespace local_console {
inline bool valid_syntax(const char *text)
{
    enum class State { Space, Word, Quote, AfterQuote };
    State state = State::Space;
    for (size_t i = 0; text[i]; ++i) {
        const char c = text[i];
        if (c == '\\') {
            if (state == State::AfterQuote) return false;
            const char next = text[++i];
            if (next != '\\' && next != '"' && next != ' ') return false;
            if (state == State::Space) state = State::Word;
        } else if (c == '"') {
            if (state == State::Space) state = State::Quote;
            else if (state == State::Quote) state = State::AfterQuote;
            else return false;
        } else if (c == ' ' && state != State::Quote) {
            state = State::Space;
        } else if (state == State::AfterQuote) {
            return false;
        } else if (state == State::Space) {
            state = State::Word;
        }
    }
    return state != State::Quote;
}

class Line {
public:
    static constexpr size_t limit = 1024;
    enum class Result { More, Ready, Invalid };

    Result push(unsigned char c)
    {
        if (c == '\r' || c == '\n') {
            if (c == '\n' && after_cr_) {
                after_cr_ = false;
                return Result::More;
            }
            after_cr_ = c == '\r';
            buffer_[size_] = 0;
            return invalid_ ? Result::Invalid : Result::Ready;
        }
        after_cr_ = false;
        if (c == 8 || c == 127) {
            if (!invalid_ && size_ > 0) buffer_[--size_] = 0;
        } else if (c < 0x20 || c > 0x7e || size_ == limit) {
            invalid_ = true;
        } else if (!invalid_) {
            buffer_[size_++] = static_cast<char>(c);
        }
        return Result::More;
    }
    const char *text() const { return buffer_; }
    void invalidate() { invalid_ = true; }
    void clear()
    {
        volatile char *p = buffer_;
        for (size_t i = 0; i < sizeof(buffer_); ++i) p[i] = 0;
        size_ = 0;
        invalid_ = false;
    }
private:
    char buffer_[limit + 1] = {};
    size_t size_ = 0;
    bool invalid_ = false;
    bool after_cr_ = false;
};
}
