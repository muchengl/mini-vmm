#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

// A polled COM1 console. The caller owns both streams. Use fd -1 for output only.
class SerialConsole {
public:
    SerialConsole(int input_fd, std::FILE* output) : input_fd_(input_fd), output_(output) {}

    std::uint8_t line_status();
    std::uint8_t read_byte();
    bool write(const std::uint8_t* bytes, std::size_t count);

private:
    void fill_receiver(int timeout_ms);

    int input_fd_;
    std::FILE* output_;
    int pending_ = -1; // -1 means empty. Zero is a valid byte.
};
