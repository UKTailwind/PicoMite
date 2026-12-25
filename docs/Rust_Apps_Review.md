# Rust on the PicoMite and the Colour Maximite 2: a review

20 December 2026. The question: could Rust be implemented as an app on the PicoMite and the CMM2?

Written against PicoMite `main` at 9e1e5b7 (`tools/sdk`, `loader/pmimg.h`, `mmb2csub/`) and the CMM2 at `v8-dev`
a8973e7 (`tools/sdk`, `Inc/cmm2img.h`, `docs/C_Compiler_Plan.md`). Nothing was built or run on a board for it.

## The short answer

- **Rust programs built on a PC and run with `RUN "x.app"`: yes, on both, with no firmware change.** Each loader takes
  an ELF linked by `app.ld` with `--emit-relocs`, from any compiler. Rust supports both CPUs, and the services are a
  plain C table that Rust can call directly. This is the route worth taking.
- **USER modules in Rust: yes, by the same route**, but there is less to gain.
- **CSUBs in Rust, the only way onto the RP2040: possible but not worth it.** It needs nightly Rust and strict
  limits, and gives nothing that C and mmb2csub don't.
- **Rust on the board itself (write a `.rs` there and compile it, as `CC` does for C): no.** No Rust compiler fits in
  8 MB, or anywhere near it. Writing a new one would mean writing most of Rust.

## 1. Four things "Rust as an app" could mean

| Route | Where it is compiled | Boards | Verdict |
|---|---|---|---|
| A. A `.app` written in Rust | on the PC | CMM2 G1 and G2; the RP2350 builds that have the loader | Yes |
| B. A USER module (`.mod`) in Rust | on the PC | the same | Yes, little gain |
| C. A CSUB in Rust | on the PC | every PicoMite, the RP2040 included; CMM2 | Possible, not worth it |
| D. A Rust compiler or interpreter as an app | on the board | none | No; see section 5 for the middle grounds |

## 2. Route A: Rust programs as loadable programs

### Why it fits

- **The loader doesn't care what compiler made the program.** `mkimage.py` turns an ELF into the `.app` image: the
  64-byte header, the image, and the relocation words. It reads only sections, symbols and relocations.
- **Both CPUs are standard Rust targets**, tier 2 and installable with `rustup target add`:

| Board | CPU | The SDK's gcc flags | Rust target and flags |
|---|---|---|---|
| CMM2 | Cortex-M7, double FPU | `-mcpu=cortex-m7 -mfpu=fpv5-d16 -mfloat-abi=hard` | `thumbv7em-none-eabihf`, `-C target-cpu=cortex-m7` (the target alone uses only the single-precision FPU) |
| PicoMite (RP2350) | Cortex-M33, single FPU | `-mcpu=cortex-m33 -mfpu=fpv5-sp-d16 -mfloat-abi=softfp` | `thumbv8m.main-none-eabi`, `-C target-cpu=cortex-m33`: the soft-float calling convention with FPU instructions, which is what softfp is |
| PicoMite (RP2040) | Cortex-M0+ | (no loader) | `thumbv6m-none-eabi`, CSUBs only (route C) |

- **The services are a C table.** They are `struct cmm2_services` (about 90 entries on the PicoMite, about 140 on the
  CMM2) and `cmm2img_start`. Both are plain function pointers and C types, so `bindgen` can generate a Rust copy from
  `pmimg.h` and `cmm2img.h`, or it can be written by hand. Because the names are the same on both boards (decision
  D1), one Rust source can build for both, with a cargo feature choosing the table.
- **Rust doesn't need the parts that exist only for C.** `#![no_std]` with the `alloc` crate gives `Vec`, `String`,
  `Box`, `BTreeMap`, `format!`, iterators and closures. A `HashMap` needs the `hashbrown` crate.
- **The licences are fine.** Rust's `core` and `alloc` are MIT/Apache-2.0, so a Rust `.app` raises none of the GPL
  questions the C compiler did.
- **It runs at native speed.** rustc goes through LLVM, which is in gcc -O2's class. `bcrun` reaches only 18% of
  gcc on the CMM2.

### How a program would be put together

The cheapest way keeps the whole SDK:

1. cargo builds the Rust code as a `staticlib` (`libapp.a`), with `panic = "abort"`.
2. `build.py` links it with `crt0.c`, `syscalls.c`, newlib-nano and, on the PicoMite, `fwdouble.S`. That needs no
   change: `--ldflag path/libapp.a` already puts the archive into the link. Taking a `.a` among the sources would be
   a small tidy-up.
3. `crt0.c` calls `main(argc, argv)` as it does for C, and Rust provides that `main`.
4. Rust's global allocator is newlib's `malloc`/`free` (or `memalign`), which `syscalls.c` already serves from
   `cmm2_start->heap`.

A first program would look like this:

```rust
#![no_std]
#![no_main]

#[repr(C)]
pub struct Services {
    pub version: u32,
    pub size: u32,
    pub con_putc: extern "C" fn(c: i32),
    pub con_puts: extern "C" fn(s: *const u8),
    // ... the rest of pmimg.h / cmm2img.h, in order (bindgen writes this)
}

extern "C" { static cmm2: *const Services; }   // set by crt0.c

#[no_mangle]
pub extern "C" fn main(_argc: i32, _argv: *const *const u8) -> i32 {
    let s = unsafe { &*cmm2 };
    (s.con_puts)(b"Hello from Rust\r\n\0".as_ptr());
    0
}

#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! {
    let s = unsafe { &*cmm2 };
    (s.con_puts)(b"panic\r\n\0".as_ptr());
    (s.leave)(101);                               // back to MMBasic: "x.app ended with code 101"
    loop {}
}
```

A small crate (`cmm2-rt`, say) would then wrap the services safely:
- `print!` and `println!` on the console;
- `File` with `Read` and `Write` style methods over `file_open`...;
- the screen as a `&mut [u8]` framebuffer from `video_mode`;
- `poll()` and Ctrl-C;
- sound, with the `fill` callback as an `extern "C" fn`, with the same rules as in C: no services, no allocation.

It can grow one service at a time.

### What has to be proved first

1. **MOVW/MOVT.** LLVM loads addresses with MOVW/MOVT pairs on both CPUs, unless it is optimising for size
   (`opt-level = "z"`). GCC on the M33 uses literal pools instead.
   - CMM2: no problem. `mkimage.py` and the loader already patch MOVT and move a program in 64 KB steps.
   - PicoMite: `mkimage.py` accepts MOVT, but then sets `PMIMG_FLAG_MOVT`. That limits moves to 64 KB steps
     (harmless at 0x11000000) and refuses an SRAM part (`--sram`). If a Rust program needs an SRAM part, build it
     with LLVM's `no-movt` feature (`-C target-feature=+no-movt`). rustc warns about that feature because it isn't
     on its list, but passes it on. Or use `opt-level = "z"`. The first build will show which kinds of relocation
     appear. mkimage refuses any kind it doesn't know, at build time, so nothing can fail at load time.
2. **Doubles on the RP2350.** The M33 has no double FPU, so Rust's `f64` arithmetic becomes `__aeabi_d*` calls.
   They should resolve to `fwdouble.S`'s (the firmware's DCP routines), because that object comes before the
   archive. Check the map file, so that the Rust `compiler_builtins` copies are not linked as well and don't clash.
3. **Sections for hot code.** `#[link_section = ".sram.name"]` on the PicoMite, and the CMM2's `.itcm`/`.axi`, by
   section name rather than by object, because `build.py --sram`, `--itcm` and `--axi` name objects. A Rust crate
   is one object, or a few.
4. **Size.** `core::fmt` adds about 10-20 KB. That doesn't matter in the PSRAM or the G2's 8 MB, but matters on a
   PicoMite build that has no PSRAM and loads a program into the SRAM heap.

### What it gains, and what it doesn't

- **Gains:**
  - memory safety in big ports (an out-of-range index panics and returns to MMBasic with a code, where in C it would
    overwrite the heap or restart the board);
  - Rust's library of `no_std` crates: compression, image decoders, parsers, fixed-point maths, embedded-graphics
    and so on;
  - Rust's tooling.
- **Doesn't gain:**
  - The board's hardware crates (`rp235x-hal`, `embassy-rp`, `stm32h7xx-hal`) can't be used. They take over
    interrupts, DMA, PIO and clocks, which an app must leave to the firmware. Everything goes through the services,
    as it does for C.
  - A `.app` still runs only on the board it was built for (D1). Section 5's WebAssembly route is the only way to
    have one file for both boards.
  - Most of what has been ported so far (Doom, ScummVM, the emulators, curl) is existing C or C++. Rust adds nothing
    to those.

## 3. Route B: USER modules in Rust

The same build with `--module`/`--user`: Rust provides `module_main()` and its table. On top of the services, it
needs bindings to the interpreter's routines (`cmm2_basic`: getargs, evaluate, findvar, error; `pmuser.h`,
`cmm2user.h`). It is feasible. Modules are small, though, and work mostly through MMBasic's own routines, which can't
be made safe from the Rust side. Rust's advantage over C is smallest here.

## 4. Route C: CSUBs in Rust

A CSUB is a single blob of code and constants, reached by PC-relative addressing, with no `.data` or `.bss`
(`armcfgen.py` builds it with `-fpie -mpic-data-is-text-relative -msingle-pic-base`). Rust can meet that only on
nightly:
- `-Z build-std=core` with `-C relocation-model=ropi`;
- no `static`s that are written to;
- `panic_immediate_abort`. Panic messages carry absolute pointers to their text, which a CSUB can't relocate.

That would bring Rust to the RP2040 builds, which have no loader. But a CSUB is short numeric code, mmb2csub already
writes those from MMBasic, and the restrictions remove most of what makes Rust worth using. Not recommended.

## 5. Route D: Rust on the board

The CMM2 can compile C on the board (`CC "prog.c"`, `docs/C_Compiler_Plan.md`) because the Fuzix compiler kit is
small, C89, and needs no assembler or linker. Rust has no such compiler:

- **rustc** is built on LLVM: well over 100 MB of code, needing hundreds of MB of RAM, an operating system and
  threads to compile even a small program. The largest board has 8 MB.
- **mrustc** (Rust to C, written in C++) needs gigabytes to compile. Its C output is C11, which `cc.app` (C89) can't
  take.
- **A new compiler for a subset.** The hard parts of Rust are most of Rust: type inference, traits, generics and
  their monomorphisation, the borrow checker, macros, and `core` itself, which is written in all of those.
  Leaving them out gives a language with Rust's syntax, in which almost no real Rust compiles. That would take
  years, and people would be disappointed by the result.

Two middle grounds, if the point is a Rust-like language to use at the board:

- **Rhai**, an embeddable scripting language written in Rust, with Rust-like syntax and a `no_std` build. As a
  route A app it could run on a G2, and on a PC3 with its PSRAM. It is dynamically typed and interpreted: familiar
  to a Rust user, but not Rust.
- **WebAssembly.** A small Wasm interpreter written in C (wasm3, or WAMR's interpreter) as an app on each board, with
  the services as its host functions. Rust (or C, Zig and others) is compiled on the PC to `wasm32-unknown-unknown`.
  Then **one `.wasm` file runs on both the CMM2 and the PicoMite**, which no native `.app` can. It is several times
  slower than native, but still far faster than interpreted BASIC. It is still compiled on a PC.

## 6. Recommendation

1. **Prove route A** with a `hello.app` on each board: `rustup` with the targets `thumbv7em-none-eabihf` and
   `thumbv8m.main-none-eabi` (not installed on this PC now), a hand-written table for the first few services, cargo
   to `libapp.a`, then `build.py --ldflag`. Then check the relocations mkimage reports, MOVT (section 2, point 1),
   the doubles (point 2), a panic coming back to MMBasic, and `--base` to make the loader move the program.
2. If that works, write the bindings crate (bindgen from both headers) and a Rust chapter for the two
   Loadable Programs guides, and add a Rust example to `tools/sdk/examples` beside the C ones.
3. Leave routes C and D alone. If a language at the board is what's wanted, the WebAssembly app is the only option
   that serves both boards from one file.
