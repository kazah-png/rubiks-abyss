/-
  Invariants and laws that follow from the permutation structure of the moves.

  Everything here is either pure algebra (the group-action lemmas) or a closed
  finite check over the 54 sticker positions, so the proofs stay cheap and do not
  require Mathlib.
-/
import Abyss.Moves.Apply

namespace Abyss

/-- The solved state is fixed by the empty sequence. -/
theorem applyAll_nil_solved : applyAll [] solved = solved := rfl

/-- A scramble followed by its inverse returns to exactly the starting state. -/
theorem scramble_inverse_returns (ms : List Move) (c : CubeState) :
    applyAll ((ms.reverse).map Move.inverse) (applyAll ms c) = c :=
  applyAll_inverse ms c

/-- Concrete example used in the documentation: `R U F` is undone by `F' U' R'`. -/
theorem example_ruf_inverse (c : CubeState) :
    applyAll [.F3, .U3, .R3] (applyAll [.R, .U, .F] c) = c :=
  applyAll_inverse [.R, .U, .F] c

/-- Two applications of the R half turn fix every sticker (closed check). -/
theorem r_half_turn_twice :
    (List.finRange 54).all (fun i => Move.R2.permFn (Move.R2.permFn i) == i) = true := by
  decide

/-- Four R quarter turns fix every sticker (closed check). -/
theorem r_four_turns :
    (List.finRange 54).all
      (fun i => Move.R.permFn (Move.R.permFn (Move.R.permFn (Move.R.permFn i))) == i) = true := by
  decide

/-- The moves are injective on stickers, therefore inner- and surjective on a
finite type: each one is a bijection. Stated as an explicit finite check. -/
def allMovesInjective : Bool :=
  Move.all.all fun m =>
    (List.range 54).all fun i =>
      (List.range 54).all fun j =>
        if ((m.table.getD i 0) == (m.table.getD j 0)) then i == j else true

theorem moves_are_injective : allMovesInjective = true := by decide

end Abyss
