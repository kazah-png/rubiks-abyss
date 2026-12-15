# Formal verification: scope and trusted boundary

## What is proven

`prover/` is a Lean 4 project (no Mathlib dependency) that formalises the **facelet
permutation algebra** of the cube:

| Theorem | Statement |
|---|---|
| `tables_are_permutations` | every exported move table is a permutation of 54 positions |
| `permFn_inverse` | `m⁻¹ ∘ m` fixes every sticker |
| `quarter_turn_order_four` | four U quarter turns fix every sticker |
| `half_turn_is_involutive` | two U2 turns fix every sticker |
| `moves_are_injective` | each move is injective, hence bijective on a finite set |
| `applyMove_inverse` | a move followed by its inverse fixes every state |
| `applyAll_inverse` | any sequence followed by its inverse sequence fixes every state |
| `scramble_inverse_returns` | the group-action law for arbitrary scrambles |
| `example_ruf_inverse` | `R U F` is undone by `F' U' R'` |

The tables are generated from the C++ engine by `tools/generate_lean_tables.cpp`; the
Lean side *checks* that the data really is a permutation before any theorem uses it.
`Abyss/Verification/Audit.lean` prints the axioms of each theorem; they depend only on
`propext`, `Classical.choice` and `Quot.sound`, which are Lean's standard axioms.

```bash
cd prover && lake build
```

## What is *not* proven

* The cubie-level engine (`cp/co/ep/eo` arithmetic, move tables, validation) is not
  formalised. The Lean model is the facelet model; a refinement proof between the two
  is future work.
* Search algorithms, the two-phase decomposition, pruning-table correctness and
  near-optimality claims are not proven.
* The C++ code is not verified: no proof carries over to the binary automatically.

Therefore the repository never describes the engine as "formally verified". The
honest statement is: *selected algebraic laws are machine-checked in Lean, and the
C++ implementation is tested against published mathematics.*

## Trusted computing base

1. Lean's kernel and its standard axioms.
2. `decide`/`native_decide` evaluation over closed finite data.
3. The generated table file, which is checked by `tables_are_permutations`.
4. The C++ generator itself (if it produced a non-permutation, the Lean check fails).

## Roadmap

1. Formalise the cubie representation and prove the refinement to the facelet model.
2. Prove the coordinate bijections used by the two-phase solver.
3. Prove admissibility of pattern-database heuristics from their breadth-first
   construction.
4. Emit proof certificates from the C++ side (a solved sequence plus a Lean-checkable
   witness) so individual solutions can be verified independently of the solver.
