import Lake
open Lake DSL

/-
  The formal side of Rubik's Abyss.

  This project has no dependency on Mathlib: everything here is finite,
  computable and checkable by evaluation. See docs/formal_verification/boundary.md
  for what is (and is not) covered by these proofs.
-/
package «rubiks-abyss» where
  version := v!"0.1.0"
  description := "Formalised cube algebra for the Rubik's Abyss research platform"
  license := "Apache-2.0"

@[default_target]
lean_lib Abyss where
  roots := #[`Abyss]
