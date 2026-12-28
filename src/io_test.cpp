#include "io.h"
#include "serial.h"

#include <linux/kvm.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void check(bool ok, const char* message)
{
    if (!ok) {
        fprintf(stderr, "FAIL: %s\n", message);
        exit(1);
    }
}

int main()
{
    // Model the shared page and a short payload without requiring /dev/kvm.
    struct Mapping {
        kvm_run run;
        unsigned char data[4];
    } mapping{};
    auto& run = mapping.run;
    run.exit_reason = KVM_EXIT_IO;
    run.io.data_offset = offsetof(Mapping, data);
    run.io.size = 1;
    run.io.count = 4;
    run.io.port = 0x3f8;
    run.io.direction = KVM_EXIT_IO_OUT;

    FILE* output = tmpfile();
    check(output != nullptr, "create output stream");
    SerialConsole serial(-1, output);
    memcpy(mapping.data, "A\0B\n", 4);
    check(io_handle_exit(&run, sizeof(mapping), serial) == IO_HANDLED, "COM1 write");
    rewind(output);
    unsigned char bytes[4];
    check(fread(bytes, 1, 4, output) == 4 && memcmp(bytes, mapping.data, 4) == 0,
          "preserve all bytes, including NUL");
    SerialConsole disconnected(-1, nullptr);
    check(io_handle_exit(&run, sizeof(mapping), disconnected) == IO_OUTPUT_ERROR, "missing stream");

    run.io.direction = KVM_EXIT_IO_IN;
    run.io.port = 0x3fd;
    check(io_handle_exit(&run, sizeof(mapping), serial) == IO_HANDLED, "COM1 status read");
    for (unsigned char value : mapping.data) {
        check(value == 0x60, "transmitter ready for each transfer");
    }

    int pipe_fds[2];
    check(pipe(pipe_fds) == 0, "create input pipe");
    SerialConsole console(pipe_fds[0], output);
    run.io.count = 1;
    auto read_port = [&](unsigned short port) {
        run.io.port = port;
        check(io_handle_exit(&run, sizeof(mapping), console) == IO_HANDLED, "COM1 read");
        return mapping.data[0];
    };
    check(read_port(0x3fd) == 0x60, "empty receiver");
    check(read_port(0x3f8) == 0, "empty data read does not block");
    check(write(pipe_fds[1], "A\0B", 3) == 3, "queue input");
    check(read_port(0x3fd) == 0x61 && read_port(0x3fd) == 0x61, "status preserves input");
    check(read_port(0x3f8) == 'A', "receive first byte");
    run.io.count = 2;
    read_port(0x3f8);
    check(mapping.data[0] == 0 && mapping.data[1] == 'B', "receive repeated bytes including NUL");
    run.io.count = 1;
    check(read_port(0x3fd) == 0x60, "receiver drained");
    close(pipe_fds[1]);
    check(read_port(0x3fd) == 0x61 && read_port(0x3f8) == 4, "EOF sends Ctrl-D");
    check(read_port(0x3fd) == 0x60, "EOF is signaled once");
    close(pipe_fds[0]);

    run.io.port = 0x80;
    check(io_handle_exit(&run, sizeof(mapping), serial) == IO_UNSUPPORTED, "unknown port");
    check(io_handle_exit(&run, sizeof(run) - 1, serial) == IO_INVALID, "truncated header");
    run.io.count = 0xffffffff;
    check(io_handle_exit(&run, sizeof(mapping), serial) == IO_INVALID, "oversized payload");
    run.io.count = 1;
    run.io.data_offset = 0;
    check(io_handle_exit(&run, sizeof(mapping), serial) == IO_INVALID, "overlapping header");
    fclose(output);
}
