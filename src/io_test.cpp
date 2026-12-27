#include "io.h"

#include <linux/kvm.h>
#include <stdlib.h>
#include <string.h>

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
    memcpy(mapping.data, "A\0B\n", 4);
    check(io_handle_exit(&run, sizeof(mapping), output) == IO_HANDLED, "COM1 write");
    rewind(output);
    unsigned char bytes[4];
    check(fread(bytes, 1, 4, output) == 4 && memcmp(bytes, mapping.data, 4) == 0,
          "preserve all bytes, including NUL");
    check(io_handle_exit(&run, sizeof(mapping), nullptr) == IO_OUTPUT_ERROR, "missing stream");

    run.io.direction = KVM_EXIT_IO_IN;
    run.io.port = 0x3fd;
    check(io_handle_exit(&run, sizeof(mapping), output) == IO_HANDLED, "COM1 status read");
    for (unsigned char value : mapping.data) {
        check(value == 0x60, "transmitter ready for each transfer");
    }

    run.io.port = 0x80;
    check(io_handle_exit(&run, sizeof(mapping), output) == IO_UNSUPPORTED, "unknown port");
    check(io_handle_exit(&run, sizeof(run) - 1, output) == IO_INVALID, "truncated header");
    run.io.count = 0xffffffff;
    check(io_handle_exit(&run, sizeof(mapping), output) == IO_INVALID, "oversized payload");
    run.io.count = 1;
    run.io.data_offset = 0;
    check(io_handle_exit(&run, sizeof(mapping), output) == IO_INVALID, "overlapping header");
    fclose(output);
}
