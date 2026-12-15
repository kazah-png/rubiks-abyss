/-
  Core vocabulary of the formalisation.

  The formal model is the facelet model: 54 stickers, each carrying a colour.
  Moves are permutations of the sticker positions, exactly as in the C++ engine,
  and the tables are exported from that engine (see Moves/Permutations.lean).
-/
namespace Abyss

/-- The six faces, in the canonical order used everywhere in the project. -/
inductive Face where
  | U | R | F | D | L | B
  deriving DecidableEq, Repr, Inhabited

/-- The eighteen face turns: six faces, three amounts each. -/
inductive Move where
  | U | U2 | U3
  | R | R2 | R3
  | F | F2 | F3
  | D | D2 | D3
  | L | L2 | L3
  | B | B2 | B3
  deriving DecidableEq, Repr, Inhabited

/-- The inverse turn: `U ↔ U3`, `U2 ↔ U2`, and so on. -/
def Move.inverse : Move → Move
  | .U => .U3 | .U2 => .U2 | .U3 => .U
  | .R => .R3 | .R2 => .R2 | .R3 => .R
  | .F => .F3 | .F2 => .F2 | .F3 => .F
  | .D => .D3 | .D2 => .D2 | .D3 => .D
  | .L => .L3 | .L2 => .L2 | .L3 => .L
  | .B => .B3 | .B2 => .B2 | .B3 => .B

theorem Move.inverse_involutive (m : Move) : m.inverse.inverse = m := by
  cases m <;> rfl

/-- Every move, for exhaustive checks. -/
def Move.all : List Move :=
  [.U, .U2, .U3, .R, .R2, .R3, .F, .F2, .F3, .D, .D2, .D3, .L, .L2, .L3, .B, .B2, .B3]

theorem Move.all_length : Move.all.length = 18 := rfl

/-- Colour of a facelet index in the solved cube: facelets 0-8 are U, 9-17 R, … -/
def Face.ofIndex (n : Nat) : Face :=
  if n < 9 then .U
  else if n < 18 then .R
  else if n < 27 then .F
  else if n < 36 then .D
  else if n < 45 then .L
  else .B

end Abyss
