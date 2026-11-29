# Valgrind Analysis

Command used for every program (from `programs/`, after `make`):

```bash
valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes ./<program>
```

- `--leak-check=full` lists each leaked block with its allocation stack.
- `--show-leak-kinds=all` also shows "still reachable" blocks, so they can be told apart from real leaks.
- `--track-origins=yes` shows where uninitialized values come from.

Addresses (`0x...`) and PIDs change between runs. Line numbers refer to the provided sources.
The memory maps used to check each explanation are in `memory_maps.md`.

---

## 1. `heap_example`: memory leak

### Relevant output

```
HEAP SUMMARY:
    in use at exit: 6 bytes in 1 blocks
  total heap usage: 5 allocs, 4 frees, ...

6 bytes in 1 blocks are definitely lost in loss record 1 of 1
   at 0x...: malloc (vg_replace_malloc.c:...)
   by 0x...: person_new (heap_example.c:21)
   by 0x...: main (heap_example.c:51)

LEAK SUMMARY:
   definitely lost: 6 bytes in 1 blocks
ERROR SUMMARY: 1 errors from 1 contexts
```

The 5 allocations are 2 `Person` structs, 2 name strings and the stdio output buffer used by `printf`.
There are 4 frees: `bob->name`, `bob`, `alice`, and the stdio buffer, which Valgrind releases at exit.

### Classification

- **Type:** memory leak, **definitely lost**, caused by **lost ownership**.
- **Memory object:** the 6-byte block holding `"Alice\0"` (`alice->name`), allocated at line 21 in the call from line 51. 6 = `strlen("Alice") + 1`.
- **Misuse:** `person_free_partial` (line 41) frees the `Person` struct but not `p->name`. The only pointer to the name block was stored inside the struct. Freeing the struct destroyed that last reference, so the block can never be freed.
- **Why "definitely lost" and not "still reachable":** at exit, no pointer to the block exists anywhere, not in globals, not on the stack, and not in other live heap blocks. "Still reachable" would mean a pointer still exists but `free` was never called.
- **Not reported:** Bob's struct and name, because lines 66 and 67 free both of them in the correct order (member first, then struct).

### AI explanation and why it was incorrect

**AI said:** "The leak is the `Person` struct of Alice, 16 bytes, because `person_free_partial` is 'partial'."

**Correction:** the struct **is** freed by `free(p)` on line 41. What leaks is the **name** buffer it pointed to. Valgrind confirms this in two ways: the size is 6 bytes, not 16, and the allocation stack points to line 21 (`malloc(len + 1)`), not line 14 (`malloc(sizeof(Person))`). The AI matched the function name ("partial") instead of reading what the function actually frees.

---

## 2. `aliasing_example`: use-after-free through an alias

### Relevant output

```
Invalid read of size 4
   at 0x...: main (aliasing_example.c:42)
 Address 0x... is 8 bytes inside a block of size 20 free'd
   at 0x...: free (vg_replace_malloc.c:...)
   by 0x...: main (aliasing_example.c:38)
 Block was alloc'd at
   at 0x...: malloc (vg_replace_malloc.c:...)
   by 0x...: make_numbers (aliasing_example.c:12)
   by 0x...: main (aliasing_example.c:30)

Invalid write of size 4
   at 0x...: main (aliasing_example.c:44)
 Address 0x... is 12 bytes inside a block of size 20 free'd
   ...

Invalid read of size 4
   at 0x...: main (aliasing_example.c:45)
 Address 0x... is 12 bytes inside a block of size 20 free'd
   ...

All heap blocks were freed -- no leaks are possible
ERROR SUMMARY: 3 errors from 3 contexts
```

### Classification

| Line | Valgrind error | Type | Explanation |
|------|----------------|------|-------------|
| 42 | Invalid read of size 4, 8 bytes inside a 20-byte freed block | use-after-free (read) | `b[2]` is at offset `2 * sizeof(int)` = 8 in block H (`5 * 4` = 20 bytes) |
| 44 | Invalid write of size 4, 12 bytes inside | use-after-free (write) | `b[3] = 1234` writes to offset 12 of the freed block, which can corrupt allocator data |
| 45 | Invalid read of size 4, 12 bytes inside | use-after-free (read) | reads back the value just written to freed memory |

- **Memory object:** block H, 20 bytes, allocated at line 12 (called from line 30) and freed at line 38.
- **Lifetime violation:** `b = a` (line 34) made `b` an alias of `a`. `free(a)` ends the lifetime of the block, not of the variable `a`, so `b` dangles too. Every dereference of `b` after line 38 touches memory the program no longer owns.
- **Size 4** is `sizeof(int)`. The offsets match the indexes exactly, which proves the access is through `b[2]` and `b[3]`.
- Line 40 prints the value of `b` with `%p` but does not dereference it, so Valgrind reports nothing there.
- There is no leak: the block was freed once, at line 38.

### AI explanation and why it was incorrect

**AI said:** "Since `b` is a copy of `a`, it is a separate pointer, so `free(a)` does not affect it. The errors come from line 36, where both `a[2]` and `b[2]` are read."

**Correction:** line 36 runs **before** `free(a)`, while the block is valid, and Valgrind reports nothing there. The first error is at line 42. Copying a pointer copies the address, not the object, so there is only one block, and freeing it through either alias invalidates both. The "Address ... free'd at line 38" part of each Valgrind message shows the link directly.

---

## 3. `stack_example`: no errors

```
All heap blocks were freed -- no leaks are possible
ERROR SUMMARY: 0 errors from 0 contexts
```

The only heap block is the stdio buffer, which is freed at exit. `local_buf` is only partly initialized (2 of 16 bytes), but only `local_buf[0]` is read, so there is **no** "uninitialised value" error. Valgrind reports uninitialized memory only when its value is *used*, not when it merely exists.

---

## 4. `crash_example`: invalid write at address 0

```
Invalid write of size 4
   at 0x...: main (crash_example.c:32)
 Address 0x0 is not stack'd, malloc'd or (recently) free'd

Process terminating with default action of signal 11 (SIGSEGV)
 Access not within mapped region at address 0x0
```

- **Type:** NULL pointer dereference (write of an `int`, size 4).
- `allocate_numbers(0)` returns `NULL` from its guard at line 10, so `malloc` is **never called**.
- "Not stack'd, malloc'd or free'd" means that address 0 belongs to no object at all.

The full root-cause analysis is in `crash_report.md`.
