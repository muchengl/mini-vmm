#include "io.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/kvm.h>
#include <linux/serial_reg.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <string>
#include <system_error>

int io_open_device(const char* path)
{
    if (!path) {
        throw std::system_error(EINVAL, std::generic_category(), "open device");
    }
    const int fd = ::open(path, O_RDWR | O_CLOEXEC);
    if (fd == -1) {
        const int error = errno;
        throw std::system_error(error, std::generic_category(), std::string("open ") + path);
    }
    return fd;
}

void io_close(int fd) noexcept
{
    ::close(fd);
}

int io_control(int fd, unsigned long request, const char* name, unsigned long argument)
{
    const int result = ::ioctl(fd, request, argument);
    if (result == -1) {
        throw std::system_error(errno, std::generic_category(), name);
    }
    return result;
}

io_result io_handle_exit(kvm_run* run, size_t mapping_size, FILE* serial_out)
{
    constexpr unsigned int COM1 = 0x3f8;
    if (!run || mapping_size < sizeof(*run) || run->exit_reason != KVM_EXIT_IO) {
        return IO_INVALID;
    }

    const auto& io = run->io;
    if (io.direction != KVM_EXIT_IO_IN && io.direction != KVM_EXIT_IO_OUT) {
        return IO_INVALID;
    }

    // KVM packs count transfers at a byte offset from the start of the mapping.
    if (io.count == 0 || io.data_offset < sizeof(*run) || io.data_offset > mapping_size) {
        return IO_INVALID;
    }
    if (io.size == 0 || io.count > (mapping_size - io.data_offset) / io.size) {
        return IO_INVALID;
    }
    if (io.size != 1) {
        return IO_UNSUPPORTED;
    }

    auto* data = reinterpret_cast<unsigned char*>(run) + io.data_offset;
    if (io.direction == KVM_EXIT_IO_OUT && io.port == COM1 + UART_TX) {
        if (!serial_out || fwrite(data, 1, io.count, serial_out) != io.count ||
            fflush(serial_out) != 0) {
            return IO_OUTPUT_ERROR;
        }
        return IO_HANDLED;
    }

    if (io.direction == KVM_EXIT_IO_IN && io.port == COM1 + UART_LSR) {
        // Output is synchronous, so the transmitter is always ready.
        memset(data, UART_LSR_THRE | UART_LSR_TEMT, io.count);
        return IO_HANDLED;
    }

    return IO_UNSUPPORTED;
}
