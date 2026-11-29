# Memory Maps

Platform assumed: Linux x86_64, gcc, `-std=gnu89 -g` (from the provided `Makefile`).
Pointers are 8 bytes, `int` is 4 bytes, the stack grows toward lower addresses.
Exact addresses change between runs (ASLR); only their relative order matters.

Legend:

- **[STACK]** automatic storage, lives until its function returns
- **[HEAP]** `malloc` storage, lives until `free` is called on it
- **[RODATA]** string literals, live for the whole program

---

## 1. `stack_example.c`: recursion and stack frames

### Execution points

| # | Point | Event |
|---|-------|-------|
| 1 | `main` starts | `main` frame is created (no locals) |
| 2 | `walk_stack(0, 3)` (line 35) | frame W0: `depth=0`, `max_depth=3`, `marker=0` |
| 3 | `dump_frame("enter", 0)` (line 22) | frame D: `label`, `depth`, `local_int`, `local_buf[16]`, `p_local` |
| 4 | `dump_frame` returns | frame D is destroyed, all its locals end their lifetime |
| 5 | recursive call (line 26) | frames W1, W2, W3 are pushed, each with its own `marker` |
| 6 | depth 3 reached | no more recursion, `dump_frame("exit", 3)` runs |
| 7 | unwinding | W3, W2, W1, W0 are popped in reverse order, each calling `dump_frame("exit", d)` first |

### Stack at the deepest point (inside `dump_frame("enter", 3)`)

```
higher addresses
+---------------------------------------------+
| main            (no locals)                 |
+---------------------------------------------+
| walk_stack W0   depth=0 max_depth=3 marker=0  |
+---------------------------------------------+
| walk_stack W1   depth=1 max_depth=3 marker=10 |
+---------------------------------------------+
| walk_stack W2   depth=2 max_depth=3 marker=20 |
+---------------------------------------------+
| walk_stack W3   depth=3 max_depth=3 marker=30 |
+---------------------------------------------+
| dump_frame D    label --> "enter" [RODATA]  |
|                 depth=3                     |
|                 local_int=103               |
|                 local_buf[0]='D' [1]='\0'   |
|                 local_buf[2..15] = garbage  |
|                 p_local --> &local_int      |
+---------------------------------------------+
lower addresses
```

Maximum number of live frames: 6 (`main` + 4 `walk_stack` + 1 `dump_frame`).
The printed `&marker` values decrease as `depth` grows, which confirms the stack grows downward.

### Lifetimes and aliasing

- `marker` of frame Wd lives from the call `walk_stack(d, 3)` until that call returns. It is still valid when "exit" is printed for depth d, because frame Wd has not returned yet.
- `local_int`, `local_buf` and `p_local` live only during one call of `dump_frame`.
- `p_local` is an alias of `local_int`: both refer to the same 4 bytes, so `p_local == &local_int` in every printed line. The alias never escapes the function, so it never dangles.
- `label` points to a string literal in read-only data, not to the stack or the heap.
- No heap memory is used. Valgrind reports no errors for this program.

### AI mistake found and corrected

**AI claim:** "In the `exit` line, `&local_int` has the same address as in the `enter` line for the same depth, so `local_int` kept its value from the first call and was reused."

**Why it is wrong:** each call to `dump_frame` creates a **new** object. The `enter` call's `local_int` ended its lifetime when that call returned. The `exit` call gets a new frame that may land at the same address, because the stack pointer is at the same depth. The value is `100 + depth` because the code assigns it again, not because anything was kept. Same address does not mean same object.

**Second AI claim:** "`local_buf` is zero-initialized."

**Correction:** automatic arrays are not initialized in C. Only `local_buf[0]` and `local_buf[1]` are written. Bytes 2 to 15 are indeterminate. This is safe only because the program never reads past index 1.

---

## 2. `heap_example.c`: allocations and ownership

`sizeof(Person)` is 16: `name` takes 8 bytes, `age` 4 bytes, plus 4 bytes of padding.

### Execution points

| # | Line | Event |
|---|------|-------|
| 1 | 51 | `person_new("Alice", 30)`: `malloc(16)` gives block PA. Then `malloc(6)` gives block NA ("Alice\0"). PA->name = NA |
| 2 | 51 | `person_new` returns, and `p` (a local) dies. Ownership of PA moves to `alice` |
| 3 | 52 | same steps for Bob: block PB (16 bytes) and block NB (4 bytes, "Bob\0") |
| 4 | 66 | `free(bob->name)`: NB is freed. `bob->name` now dangles, but PB is still valid |
| 5 | 67 | `free(bob)`: PB is freed. `bob` now dangles (it is never used again) |
| 6 | 69 | `person_free_partial(alice)`: **only PA is freed**. NA is never freed |
| 7 | return | NA is still allocated and nothing points to it |

### Memory map after line 52 (everything allocated)

```
[STACK] main                     [HEAP]
+----------------+               +------------------------+
| alice  -----------------------> PA (16 B)               |
|                |               |  name ---------------------> NA (6 B) "Alice\0"
|                |               |  age = 30              |
| bob    -----------------------> PB (16 B)               |
+----------------+               |  name ---------------------> NB (4 B) "Bob\0"
                                 |  age = 41              |
                                 +------------------------+
[RODATA] "Alice", "Bob" (copied byte by byte into NA and NB)
```

### Memory map after line 69

```
[STACK] main                     [HEAP]
+----------------+
| alice  ---> (freed PA)         NA (6 B) "Alice\0"  <-- no pointer left
| bob    ---> (freed PB)
+----------------+
```

### Ownership

- `alice` owns PA, and PA owns NA through `PA->name`.
- The **only** pointer to NA is stored **inside** PA.
- When PA is freed, the last reference to NA is destroyed with it. Ownership of NA is lost, so NA can never be freed again. This is a leak due to lost ownership.

### AI mistake found and corrected

**AI claim:** "`person_free_partial(alice)` frees Alice, so all memory is released. Valgrind may only report the stdout buffer as 'still reachable'."

**Why it is wrong:** `person_free_partial` calls `free(p)` only. It never calls `free(p->name)`. After it returns, NA is unreachable. Valgrind classifies this as **definitely lost: 6 bytes in 1 blocks**, not "still reachable", because no pointer to the block exists anywhere in memory at exit.

---

## 3. `aliasing_example.c`: aliasing and use-after-free

### Execution points

| # | Line | Event |
|---|------|-------|
| 1 | 30 | `make_numbers(5)`: `malloc(20)` gives block H = {0, 11, 22, 33, 44}. Local `arr` dies on return. `a` now owns H |
| 2 | 34 | `b = a`: **alias**. `a` and `b` hold the same address. There is still one block and one owner |
| 3 | 36 | reads through `a[2]` and `b[2]` both read the same int (22) |
| 4 | 38 | `free(a)`: H is freed. **Both** `a` and `b` become dangling, because they hold the same address |
| 5 | 40 | prints the value of `b` only, with no dereference |
| 6 | 42 | `b[2]` read: use-after-free, offset 8 in the freed block |
| 7 | 44 | `b[3] = 1234` write: use-after-free, offset 12 |
| 8 | 45 | `b[3]` read: use-after-free, offset 12 |

### Memory map before and after `free(a)`

```
Before line 38:
[STACK] main                [HEAP] H (20 B, valid)
 a ----------------------->  [0][11][22][33][44]
 b ------------------------^

After line 38:
[STACK] main                [HEAP] H (20 B, FREED - owned by the allocator)
 a ----------------------->  [ allocator data | ?? | ?? | ?? ]
 b ------------------------^   (dangling: same address, no valid object)
```

### Lifetimes

- `arr` (stack, in `make_numbers`) lives until `make_numbers` returns. Its value (the address of H) is copied into `a`.
- Block H lives from line 12 until line 38.
- `a` and `b` (stack, in `main`) live until `main` returns, but the object they point to dies at line 38.

### AI mistake found and corrected

**AI claim:** "`free(a)` only invalidates `a`. `b` is a different variable, so `b` still points to valid memory."

**Why it is wrong:** `free` acts on the **block**, not on the variable. `a` and `b` are two copies of the same address, so freeing through one ends the lifetime of the object for every alias. `b` keeps its numeric value, which is why line 40 prints the same address, but that address no longer refers to an object.

**Second AI claim:** "Line 42 will always print 22, because `free` does not erase memory."

**Correction:** the result is undefined. With glibc, the freed 20-byte chunk goes into the tcache, and glibc writes its own bookkeeping into the first 16 bytes of the chunk (a next pointer at offset 0 and a key at offset 8). `b[2]` sits at offset 8, so a normal run usually prints a garbage number. Under Valgrind, `malloc` and `free` are replaced and freed blocks are held in quarantine, so the old value 22 may still appear. The value depends on the allocator, which shows why use-after-free cannot be reasoned about by "what was there before".

**Verified by a real run** (normal run, without Valgrind):

```
  a=0x55accd2626b0 b=0x55accd2626b0 a[2]=22 b[2]=22
  after free(a): b=0x55accd2626b0 (dangling)
  reading b[2]=-1004470144
  wrote b[3]=1234
```

- `a` and `b` print the same address, which confirms the alias.
- Before `free`, `b[2]` is 22. After `free`, it reads `-1004470144`: those are the allocator's tcache key bytes, not the old value. This disproves the AI claim.
- `b[3]=1234` "works" only because the write landed in freed memory that nothing had reused yet. The program did not crash, but the behavior is still undefined.
