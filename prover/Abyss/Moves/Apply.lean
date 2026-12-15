/-
  Applying moves to states, and the group action laws.
-/
import Abyss.Moves.Permutations
import Abyss.State.State

namespace Abyss

/-- Applying a move relabels every sticker by the move's permutation. -/
def applyMove (m : Move) (c : CubeState) : CubeState :=
  fun i => c (m.permFn i)

/-- Applying a list of moves, left to right. -/
def applyAll : List Move → CubeState → CubeState
  | [], c => c
  | m :: ms, c => applyAll ms (applyMove m c)

@[simp] theorem applyAll_nil (c : CubeState) : applyAll [] c = c := rfl

@[simp] theorem applyAll_cons (m : Move) (ms : List Move) (c : CubeState) :
    applyAll (m :: ms) c = applyAll ms (applyMove m c) := rfl

/-- Appending move lists corresponds to composing the state transformations. -/
theorem applyAll_append (a b : List Move) (c : CubeState) :
    applyAll (a ++ b) c = applyAll b (applyAll a c) := by
  induction a generalizing c with
  | nil => rfl
  | cons m ms ih =>
    simp only [List.cons_append, applyAll_cons]
    exact ih (applyMove m c)

/-- A move followed by its inverse is the identity on states. -/
theorem applyMove_inverse (m : Move) (c : CubeState) :
    applyMove m.inverse (applyMove m c) = c := by
  funext i
  unfold applyMove
  have h : m.permFn (m.inverse.permFn i) = i := by
    have h' := permFn_inverse m.inverse i
    simpa [Move.inverse_involutive] using h'
  rw [h]

/-- The inverse sequence undoes any sequence: the group action law. -/
theorem applyAll_inverse : ∀ (ms : List Move) (c : CubeState),
    applyAll ((ms.reverse).map Move.inverse) (applyAll ms c) = c
  | [], c => rfl
  | m :: ms, c => by
    have h : applyAll (m :: ms) c = applyAll ms (applyMove m c) := rfl
    rw [h]
    have reversed : ((m :: ms).reverse).map Move.inverse =
        (ms.reverse.map Move.inverse) ++ [m.inverse] := by
      simp
    rw [reversed, applyAll_append, applyAll_inverse ms (applyMove m c)]
    simp [applyAll, applyMove_inverse]

end Abyss
