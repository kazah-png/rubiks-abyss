/-
  Trusted-boundary audit.

  Printing the axioms of the headline theorems makes the trusted computing base
  explicit: every result below depends only on Lean's core axioms (`propext`,
  `Classical.choice`, `Quot.sound`) and on `decide`/native computation over
  closed finite data.
-/
import Abyss.Invariants.Basic

namespace Abyss

#print axioms tables_are_permutations
#print axioms permFn_inverse
#print axioms quarter_turn_order_four
#print axioms applyMove_inverse
#print axioms applyAll_inverse
#print axioms scramble_inverse_returns
#print axioms example_ruf_inverse
#print axioms moves_are_injective

end Abyss
