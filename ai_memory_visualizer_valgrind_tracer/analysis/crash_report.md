# Crash Report: `crash_example`

## 1. Description of the crash

| Item | Value |
|------|-------|
| Program | `programs/crash_example.c` |
| Build | `make` (`-Wall -Wextra -Werror -pedantic -std=gnu89 -g`) |
| Signal | `SIGSEGV` (signal 11), "Segmentation fault (core dumped)" |
| Faulting line | `crash_example.c:32`: `nums[0] = 42;` |
| Faulting access | **write** of 4 bytes (`int`) at address `0x0` |
| Reproducible | always. The input is fixed (`n = 0`), so the crash is deterministic |

Observed output:

```
crash_example: deterministic NULL dereference (segmentation fault)
  requesting n=0
Segmentation fault (core dumped)
```

The line `nums[0]=...` (line 34) is never printed, so execution stopped between lines 28 and 34.

## 2. Root cause analysis

Causal chain from code to fault:

1. **Line 25:** `int n = 0;` sets the requested size to zero.
2. **Line 30:** `nums = allocate_numbers(n);` is called with `n = 0`.
3. **Line 9 and 10 (in `allocate_numbers`):** `if (n <= 0) return NULL;`. The guard triggers, so the function returns `NULL` **before** reaching `malloc` on line 12. No heap memory is allocated.
4. **Line 30:** `nums` (a local variable on `main`'s stack) now holds `NULL` (address 0).
5. **Line 32:** `nums[0] = 42;` is the same as `*(nums + 0) = 42`, which means "write an int at address 0". `main` never checks the return value of `allocate_numbers`, even though that function's contract says it can return `NULL`.
6. On Linux, the page that contains address 0 is never mapped, so that user programs trap on exactly this mistake. The CPU raises a page fault, the kernel finds no mapping for the address, and it sends `SIGSEGV` to the process. The default action of that signal ends the program.

**Root cause:** a missing NULL check in `main` after calling a function that can return `NULL`. The bug is the unchecked use of the return value on line 32. The segmentation fault is only its visible effect.

## 3. Why the memory access is invalid

- **Category of undefined behavior:** NULL pointer dereference. The C standard says that dereferencing a null pointer is undefined behavior. On Linux x86_64 this undefined behavior shows up as `SIGSEGV`.
- **Stack or heap?** Neither is the *target* of the bad access:
  - The **pointer variable** `nums` lives on the **stack** (in `main`'s frame), and its own storage is perfectly valid.
  - The **address it holds** (0) is not in the stack, not in the heap, and not in any mapped region. No object exists there.
  - The heap is **not involved at all**: `malloc` was never called.
- Valgrind confirms this: "Address 0x0 is not stack'd, malloc'd or (recently) free'd", followed by "Access not within mapped region at address 0x0".
- It is a **write** fault, not a read: line 32 is the first access to `nums[0]`, and it is an assignment.

## 4. Critique of the AI-provided explanations

| AI suggestion | Verdict | Reason |
|---------------|---------|--------|
| "`malloc(0)` returned NULL, which caused the crash" | **Incorrect** | `malloc` is never reached. The guard at line 9 returns first. Also, glibc's `malloc(0)` usually returns a small valid pointer, not NULL |
| "It is a heap buffer overflow: writing index 0 into a 0-byte array" | **Incorrect** | There is no buffer. No heap block exists, and the pointer is NULL, not a pointer to a 0-byte block. An overflow would show in Valgrind as "0 bytes after a block of size 0", not "Address 0x0" |
| "Stack overflow from too much recursion" | **Incorrect** | There is no recursion. The fault address is 0, not near the stack limit |
| "`free(nums)` on a NULL pointer crashes" | **Incorrect** | `free(NULL)` is defined as a no-op. Line 36 is never reached anyway |
| "NULL pointer dereference at line 32 because the return value is not checked" | **Correct** | It matches the code path, the fault address 0, and the Valgrind message |
| Fix: "change `n` to 5" | **Speculative or masking** | It avoids this input, but the unchecked return stays. Any future `n <= 0` or failed `malloc` would crash again |

The AI's first answer pattern-matched "allocation + crash = `malloc` failure" without tracing the actual control flow through `allocate_numbers`.

## 5. Suggested fix (optional, not applied)

> **Suggested fix**, clearly labeled. The source was **not** modified, as the task requires.

```c
nums = allocate_numbers(n);
if (nums == NULL)
{
    fprintf(stderr, "allocation failed or invalid size (n=%d)\n", n);
    return 1;
}
nums[0] = 42;
```

This handles both ways `allocate_numbers` can return `NULL`: an invalid size (`n <= 0`) and a failed `malloc`.
