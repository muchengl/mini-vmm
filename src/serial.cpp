#include "serial.h"

#include <linux/serial_reg.h>
#include <poll.h>
#include <unistd.h>

#include <cerrno>
#include <system_error>

void SerialConsole::fill_receiver(int timeout_ms)
{
    if (pending_ >= 0 || input_fd_ < 0) {
        return;
    }

    pollfd input{input_fd_, POLLIN, 0};
    const int ready = ::poll(&input, 1, timeout_ms);
    if (ready == 0 || (ready < 0 && errno == EINTR)) {
        return;
    }
    if (ready < 0) {
        throw std::system_error(errno, std::generic_category(), "poll serial input");
    }

    std::uint8_t byte;
    const auto count = ::read(input_fd_, &byte, 1);
    if (count == 1) {
        pending_ = byte;
    } else if (count == 0) {
        // Translate host EOF to one Ctrl-D for the guest, then detach input.
        pending_ = 0x04;
        input_fd_ = -1;
    } else if (errno != EINTR && errno != EAGAIN) {
        throw std::system_error(errno, std::generic_category(), "read serial input");
    }
}

std::uint8_t SerialConsole::line_status()
{
    // A short wait keeps a polling guest from spinning while the terminal is idle.
    fill_receiver(10);
    return UART_LSR_THRE | UART_LSR_TEMT | (pending_ >= 0 ? UART_LSR_DR : 0);
}

std::uint8_t SerialConsole::read_byte()
{
    fill_receiver(0);
    if (pending_ < 0) {
        return 0;
    }
    const auto byte = static_cast<std::uint8_t>(pending_);
    pending_ = -1;
    return byte;
}

bool SerialConsole::write(const std::uint8_t* bytes, std::size_t count)
{
    return output_ && std::fwrite(bytes, 1, count, output_) == count && std::fflush(output_) == 0;
}
