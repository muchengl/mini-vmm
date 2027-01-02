# Lesson 7 — Talk to a guest through COM1

[Previous lesson · Run one vCPU](lesson-06-vcpu.md) · [All lessons](../README.md#lessons) · [Next lesson · Prepare guest memory](lesson-08-linux-loader.md)

**Who prints each line of the conversation?** Three participants share the terminal. Watch what the host terminal displays, what the guest sends through COM1 and what the VMM reports.

## 7.1 Try the echo guest

After the [build](../README.md#build-and-run), run the guest from `~/mini-vmm` in an interactive SSH terminal.

```sh
./build/mini-vmm run build/echo.bin
```

Wait for the prompt, type a line and press Enter. Type `exit` on its own line to halt.

```text
Welcome to Mini VMM!
> hello
You typed: hello
> Lesson 7
You typed: Lesson 7
> exit
Guest halted
```

The host terminal displays your keystrokes and handles Backspace before Enter. The guest prints the prompt and each `You typed` reply. The VMM prints `Guest halted` after the guest executes `hlt`.

## 7.2 Follow one byte through COM1

Follow one byte from the keyboard through [serial.cpp](../src/serial.cpp), [io.cpp](../src/io.cpp) and [echo.asm](../src/echo.asm).

| Guest operation | What happens on the host |
| --- | --- |
| Read line status at `0x3fd` | The console waits up to 10 ms for input and buffers one byte. Bit 0 changes the status from `0x60` to `0x61` when a byte is ready. Rechecking status preserves that byte. |
| Read data at `0x3f8` | The I/O handler puts the buffered byte in the shared KVM mapping. On reentry KVM completes the guest's `in` instruction and the byte appears in `AL`. |
| Write data at `0x3f8` | The handler sends the guest's `out` byte to standard output and flushes it so the prompt appears immediately. |

This is a polling console. It implements the data and line status registers and leaves UART interrupts for a later lesson. The guest keeps the first 80 printable ASCII characters of each line. Ctrl-D on an empty terminal line or the end of a pipe sends a single Ctrl-D byte to the guest, which halts.

## 7.3 Check the conversation

```sh
ctest --test-dir build -V -R echo_kvm
```

**Lesson 7 checkpoint.** The live KVM test uses scripted input. In an interactive session, also try correcting a word with Backspace before pressing Enter. Check that the guest replies with the corrected line and halts on `exit`.
