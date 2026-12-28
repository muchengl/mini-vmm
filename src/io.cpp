#include "io.h"
#include "serial.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/kvm.h>
#include <linux/serial_reg.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <stdexcept>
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

struct IoRequest {
    unsigned long code;
    const char* name;
};

static IoRequest request_for(IoCommand command)
{
    // #code keeps the Linux macro's spelling for error messages.
#define KVM_REQUEST(code) IoRequest{code, #code}
    switch (command) {
    case IoCommand::GetApiVersion:
        return KVM_REQUEST(KVM_GET_API_VERSION);
    case IoCommand::CheckExtension:
        return KVM_REQUEST(KVM_CHECK_EXTENSION);
    case IoCommand::GetVcpuMmapSize:
        return KVM_REQUEST(KVM_GET_VCPU_MMAP_SIZE);
    case IoCommand::CreateVm:
        return KVM_REQUEST(KVM_CREATE_VM);
    case IoCommand::SetUserMemoryRegion:
        return KVM_REQUEST(KVM_SET_USER_MEMORY_REGION);
    case IoCommand::SetTssAddr:
        return KVM_REQUEST(KVM_SET_TSS_ADDR);
    case IoCommand::CreateVcpu:
        return KVM_REQUEST(KVM_CREATE_VCPU);
    case IoCommand::GetSregs:
        return KVM_REQUEST(KVM_GET_SREGS);
    case IoCommand::SetSregs:
        return KVM_REQUEST(KVM_SET_SREGS);
    case IoCommand::SetRegs:
        return KVM_REQUEST(KVM_SET_REGS);
    case IoCommand::Run:
        return KVM_REQUEST(KVM_RUN);
    }
#undef KVM_REQUEST
    throw std::invalid_argument("Unknown KVM command");
}

int io_control(int fd, IoCommand command, unsigned long argument)
{
    const auto request = request_for(command);
    const int result = ::ioctl(fd, request.code, argument);
    if (result == -1) {
        throw std::system_error(errno, std::generic_category(), request.name);
    }
    return result;
}

io_result io_handle_exit(kvm_run* run, size_t mapping_size, SerialConsole& serial)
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
        return serial.write(data, io.count) ? IO_HANDLED : IO_OUTPUT_ERROR;
    }

    if (io.direction == KVM_EXIT_IO_IN && io.port == COM1 + UART_LSR) {
        memset(data, serial.line_status(), io.count);
        return IO_HANDLED;
    }

    if (io.direction == KVM_EXIT_IO_IN && io.port == COM1 + UART_RX) {
        for (unsigned int i = 0; i < io.count; ++i) {
            data[i] = serial.read_byte();
        }
        return IO_HANDLED;
    }

    return IO_UNSUPPORTED;
}
