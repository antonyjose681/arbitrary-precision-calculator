# Arbitrary Precision Calculator (APC)

[![CI](https://github.com/antonyjose681/arbitrary-precision-calculator/actions/workflows/ci.yml/badge.svg)](https://github.com/antonyjose681/arbitrary-precision-calculator/actions/workflows/ci.yml)

A fast, zero-dependency, memory-safe **Arbitrary Precision Calculator** written in portable **C11** using **base-10000 doubly linked lists**. Performs exact arithmetic on arbitrarily large signed integers and decimal numbers limited only by available system memory.

---

## Features

- **Arbitrary-precision arithmetic** — No fixed digit buffer limits (supports numbers with hundreds, thousands, or more digits).
- **Full operator set**:
  - Addition (`+`)
  - Subtraction (`-`)
  - Multiplication (`*`, `x`, `X`)
  - Division (`/`) with configurable fractional precision (`--scale`, default `20`)
  - Integer truncating division (`//`)
  - Modulus / remainder (`%`)
  - Exponentiation (`^`) using binary exponentiation (positive, zero, and negative integer exponents)
- **Signed & decimal support** — Handles negative numbers, leading `+` signs, leading zeros, and arbitrary-precision decimal fractions without floating-point rounding errors (e.g., `0.1 + 0.2 = 0.3`).
- **Multiple usage modes**:
  - Direct CLI arguments: `./apc <num1> <op> <num2>`
  - Single-expression CLI: `./apc "123.45 * -67.89"`
  - Interactive REPL (`./apc`) with runtime `scale` and `debug` commands
  - Piped stdin batch processing (like `bc`)
- **Strict quality & memory safety** — Compiles cleanly under `-std=c11 -Wall -Wextra -Wpedantic -Werror` and passes AddressSanitizer, LeakSanitizer, and UndefinedBehaviorSanitizer checks.

---

## Project Structure

```text
.
├── .github/workflows/ci.yml                # GitHub Actions CI (gcc/clang + tests + ASan/UBSan)
├── docs/
│   └── arbitrary-precision-calculator.pdf  # Requirements & Design specification
├── include/
│   └── apc.h                               # Public data structures and API declarations
├── src/
│   ├── main.c                              # CLI argument parser & interactive REPL
│   ├── bignum.c                            # Doubly linked list primitives, parsing & formatting
│   ├── addition.c                          # Arbitrary-precision addition
│   ├── subtraction.c                       # Arbitrary-precision subtraction
│   ├── multiplication.c                    # Base-10000 schoolbook multiplication (64-bit safe)
│   ├── division.c                          # Long division & divmod (single-chunk & bounded binary search)
│   ├── modulus.c                           # Arbitrary-precision remainder
│   └── power.c                             # Binary exponentiation (exponentiation by squaring)
├── tests/
│   └── test_apc.c                          # Automated unit & regression test suite
├── Makefile                                # Build, debug, test, and sanitizer targets
├── LICENSE                                 # MIT License
└── README.md
```

---

## How It Works

Each number is stored as a `BigNum` wrapping a doubly linked list (`Dlist`) of base-10000 chunks (`0..9999`, i.e., 4 decimal digits per node), together with a `sign` (`+1` or `-1`) and decimal `scale`:

$$\text{value} = \text{sign} \times \frac{\text{integer}(\text{head} \leftrightarrow \dots \leftrightarrow \text{tail})}{10^{\text{scale}}}$$

| Operation | Implementation |
| --- | --- |
| `+` / `-` | Aligns decimal scales, compares magnitudes, adds/subtracts chunk-by-chunk from tail to head with carry/borrow propagation. |
| `*` | Base-10000 long multiplication with `uint64_t` accumulation and per-row carry propagation to prevent overflow. |
| `/` & `//` | Exact `dlist_divmod_raw` with an $O(n)$ single-chunk fast path and tight 2-chunk quotient bounds + binary search for arbitrarily large divisors. |
| `%` | Aligns scales and computes remainder via `dlist_divmod_raw` satisfying $a = \operatorname{trunc}(a / b) \cdot b + (a \bmod b)$. |
| `^` | Binary exponentiation ($O(\log e)$ multiplications), handling positive, zero, and negative integer exponents. |

---

## Building

### Using Make (Linux, macOS, WSL, MSYS2)

```bash
make
```

### Without Make (GCC / Clang / MinGW)

```bash
gcc -std=c11 -Wall -Wextra -Wpedantic -O2 -Iinclude \
    src/bignum.c src/addition.c src/subtraction.c src/multiplication.c \
    src/division.c src/modulus.c src/power.c src/main.c -o apc
```

---

## Usage

### Command-Line Mode

```bash
# Addition
./apc 762345678911232344455522 + 119835485936279949364
# 762465514397168624404886

# Subtraction
./apc 762345678911232344455522 - 119835485936279949364
# 762225843425296064506158

# Multiplication (quote '*' or use 'x')
./apc 762345678911232344455522 '*' 119835485936279949364
# 91356064883750773594387361915825144310188008

# Division (default scale = 20 decimal places)
./apc 762345678911232344455522 / 119835485936279949364
# 6361.60209936974722456957

# Integer division (scale 0 or '//')
./apc -s 0 723489682365828683261324790262851045214441399101 / 801038018301830183030138381811
# 903190193019301391

# Custom precision (50 decimal places)
./apc --scale 50 1 / 7
# 0.14285714285714285714285714285714285714285714285714

# Modulus
./apc 933738391391839183913193819389 % 9810308310831083
# 5314376719615855

# Power (627-digit exact integer)
./apc 123456 ^ 123

# Single quoted expression & linked-list debug view
./apc --debug "9900001200009999 + 0012000000000000"
```

### Interactive REPL & Stdin Mode

```bash
$ ./apc
Arbitrary Precision Calculator (APC) v1.0.0
Type an expression (e.g. 123456 ^ 123), 'help', or 'quit'.
apc> 0.1 + 0.2
0.3
apc> scale 30
scale = 30
apc> 22 / 7
3.142857142857142857142857142857
apc> quit
```

Piped batch input:

```bash
printf "10000 * 10000\n2 ^ -3\n" | ./apc
# 100000000
# 0.125
```

---

## Testing

Run the unit test suite (including all specification examples, sign combinations, decimals, and error cases):

```bash
make test
```

Run with **AddressSanitizer** and **UndefinedBehaviorSanitizer**:

```bash
make sanitize
```

---

## Documentation

The original project requirements and design specification is available in [docs/arbitrary-precision-calculator.pdf](docs/arbitrary-precision-calculator.pdf).

## License

This project is licensed under the [MIT License](LICENSE).
