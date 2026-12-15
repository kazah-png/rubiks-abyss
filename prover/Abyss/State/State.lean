/-
  Cube states as colour assignments to the 54 sticker positions.
-/
import Abyss.Core.Basic

namespace Abyss

/-- A cube state: one colour per facelet. -/
abbrev CubeState := Fin 54 → Face

/-- The solved state: every sticker shows its own face colour. -/
def solved : CubeState := fun i => Face.ofIndex i.val

/-- Predicate form of "this is the solved state". -/
def IsSolved (c : CubeState) : Prop := c = solved

theorem solved_is_solved : IsSolved solved := rfl

/-- Number of stickers of a given colour. -/
def countColour (c : CubeState) (colour : Face) : Nat :=
  ((List.finRange 54).map c).count colour

end Abyss
